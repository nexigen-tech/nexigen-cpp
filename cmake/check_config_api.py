#!/usr/bin/env python3
"""Enforce the unified public construction-config API registry (ADR 0114).

`quality/config-api.tsv` is the strict field-surface registry for public
construction-configuration types across modules.  Every row names the owning
module, header (relative to `include/nexigen/`), type, member (`-` for
validated types), role and accepted ADR.

This deterministic, compiler- and build-tree-free gate:

* validates the registry version, header, module/header ownership, unique
  module/type/member rows, identifiers, role tokens and accepted ADR naming;
* locates each registered type's `struct`/`class` definition in its owning
  header using a comment/string-safe brace scan and extracts its public data
  members;
* compares the exact member set per type with the registry rows, naming the
  module, header, type and member for extra, missing, duplicate or stale rows;
* verifies the per-module rule table (`MODULE_RULES`): required nested policy
  members, forbidden flattened duplicate fields, removed config headers and
  validated-type factory naming; and
* verifies validated-config rows require zero public data members, private
  immutable storage, no mutable fields or public setters and a matching
  factory declaration in the owning header.

New modules add a `MODULE_RULES` table entry plus registry rows; the parser,
extractor, validated-type checks and reporting stay shared.

Usage:
  check_config_api.py [--root DIR] [--registry PATH] [--report]

Exit codes:
  0  clean
  1  policy violation
  2  usage or read error
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

DEFAULT_REGISTRY = "quality/config-api.tsv"
VERSION_LINE = "# config_api 1"
REGISTRY_HEADER = "# module\theader\ttype\tmember\trole\tadr"
ROW_FIELDS = 6
MODULE_PATTERN = re.compile(r"^[a-z][a-z0-9_]*$")
TYPE_PATTERN = re.compile(r"^[A-Z][A-Za-z0-9_]*(?:::[A-Z][A-Za-z0-9_]*)*$")
MEMBER_PATTERN = re.compile(r"^[a-z][a-z0-9_]*$")
HEADER_PATTERN = re.compile(r"^[a-z0-9][a-z0-9_/-]*\.hpp$")
ROLE_PATTERN = re.compile(r"^[a-z][a-z0-9_-]*$")
ADR_PATTERN = re.compile(r"^[0-9]{4}-[a-z0-9][a-z0-9-]*\.md$")
ADR_ACCEPTED = re.compile(r"(?im)^\s*[-*]?\s*\*{0,2}Status:?\*{0,2}\s*Accepted\b")

# Data-driven per-module policy rules. A module with generic-checked config
# rows needs no entry; add one only for module-specific nested-policy,
# flattened-field, removed-header or explicit-factory policy.
MODULE_RULES: dict[str, dict[str, object]] = {
    "logging": {
        "required_nested": {
            "FileLoggerConfig": ("policy", "file"),
            "ConsoleLoggerConfig": ("policy",),
            "Iceoryx2LoggerConfig": ("policy",),
            "LoggerPolicyConfig": (
                "initial_level", "worker_poll_interval_us", "spam_protection"),
            "FileLogPolicy": (
                "rotation", "max_file_size_bytes", "max_files", "max_total_bytes"),
        },
        "forbidden_flat": {
            "FileLoggerConfig": frozenset({
                "initial_level", "worker_poll_interval_us", "spam_protection",
                "rotation", "max_file_size_bytes", "max_files", "max_total_bytes",
                "background_cpus", "bg_cpu_affinity",
            }),
            "ConsoleLoggerConfig": frozenset({
                "initial_level", "worker_poll_interval_us", "spam_protection",
                "rotation", "max_file_size_bytes", "max_files", "max_total_bytes",
                "background_cpus", "bg_cpu_affinity",
            }),
            "Iceoryx2LoggerConfig": frozenset({
                "initial_level", "worker_poll_interval_us", "spam_protection",
                "rotation", "max_file_size_bytes", "max_files", "max_total_bytes",
                "background_cpus", "bg_cpu_affinity",
            }),
            "LogDaemonConfig": frozenset({"bg_cpu_affinity"}),
        },
        "removed_headers": (
            "logging/file_logger_config.hpp",
            "logging/console_logger_config.hpp",
            "logging/iceoryx2_logger_config.hpp",
        ),
        "factories": {},
    },
    "metrics": {
        "required_nested": {
            "MetricProviderConfig": ("capacity",),
        },
        "forbidden_flat": {
            "MetricProviderConfig": frozenset({
                "max_meters", "max_counters", "max_gauges", "max_states",
                "max_statistics", "max_explicit_histograms",
                "max_exponential_histograms", "max_observable_counters",
            }),
        },
        "removed_headers": (),
        "factories": {},
    },
    "tracing": {
        "required_nested": {},
        "forbidden_flat": {
            "TracerProviderConfig": frozenset({"bg_cpu_affinity"}),
            "TraceDaemonConfig": frozenset({"background_cpus", "worker_thread", "main_thread"}),
            "Iceoryx2TraceSinkConfig": frozenset({
                "background_cpus", "bg_cpu_affinity", "worker_thread", "main_thread",
            }),
        },
        "removed_headers": (),
        "factories": {},
    },
    "chrono": {
        "required_nested": {
            "TimeBaseDaemonConfig": ("time_sync", "domains"),
        },
        "forbidden_flat": {
            "ProviderConfig": frozenset({"core_mask"}),
            "TimeBaseDaemonConfig": frozenset({"bg_cpu_affinity", "background_cpus"}),
        },
        "removed_headers": (),
        "factories": {},
    },
    "com": {
        "required_nested": {},
        "forbidden_flat": {},
        "removed_headers": (),
        "factories": {
            "ValidatedTelemetrySpoolConfig": "make_validated_telemetry_spool_config",
        },
    },
    "app": {
        "required_nested": {
            "SupervisionSettings": ("claim",),
        },
        "forbidden_flat": {
            "SupervisionSettings": frozenset({
                "claim_channel", "claim_event", "claim_interval",
            }),
        },
        "removed_headers": (),
        "factories": {
            "ValidatedSupervisionSettings": "make_validated_supervision_settings",
            "ValidatedAppSettings": "make_validated_app_settings",
        },
    },
}


class UsageError(ValueError):
    """Raised for unreadable files or invalid CLI inputs (exit 2)."""


def _rules(module: str) -> dict[str, object]:
    return MODULE_RULES.get(module, {})


def strip_comments_and_literals(text: str) -> str:
    """Blank comments and string/char literal contents while preserving layout."""
    out: list[str] = []
    index = 0
    length = len(text)
    state = "code"
    while index < length:
        char = text[index]
        if state == "code":
            if char == "/" and index + 1 < length and text[index + 1] == "/":
                state = "line"
                out.append("  ")
                index += 2
                continue
            if char == "/" and index + 1 < length and text[index + 1] == "*":
                state = "block"
                out.append("  ")
                index += 2
                continue
            if char == '"':
                state = "string"
                out.append(" ")
                index += 1
                continue
            if char == "'":
                state = "char"
                out.append(" ")
                index += 1
                continue
            out.append(char)
            index += 1
            continue
        if state == "line":
            if char == "\n":
                out.append("\n")
                state = "code"
            else:
                out.append(" ")
            index += 1
            continue
        if state == "block":
            if char == "*" and index + 1 < length and text[index + 1] == "/":
                out.append("  ")
                state = "code"
                index += 2
            else:
                out.append("\n" if char == "\n" else " ")
                index += 1
            continue
        # string or char literal
        if char == "\\" and index + 1 < length:
            out.append("  ")
            index += 2
            continue
        if (state == "string" and char == '"') or (state == "char" and char == "'"):
            out.append(" ")
            state = "code"
        else:
            out.append("\n" if char == "\n" else " ")
        index += 1
    return "".join(out)


def _matching_brace(text: str, start: int) -> int | None:
    if start >= len(text) or text[start] != "{":
        return None
    depth = 0
    for index in range(start, len(text)):
        char = text[index]
        if char == "{":
            depth += 1
        elif char == "}":
            depth -= 1
            if depth == 0:
                return index
    return None


def _find_simple_type_definition(code: str, type_name: str) -> tuple[str, int, str] | None:
    pattern = re.compile(r"\b(struct|class)\s+" + re.escape(type_name) + r"\b")
    for match in pattern.finditer(code):
        kind = match.group(1)
        cursor = match.end()
        while cursor < len(code) and code[cursor] in " \t\r\n":
            cursor += 1
        # Skip forward declarations / base lists / attributes until ; or {.
        while cursor < len(code) and code[cursor] not in "{;":
            if code[cursor] == "(":
                break
            cursor += 1
        if cursor >= len(code) or code[cursor] == ";":
            continue
        if code[cursor] != "{":
            continue
        end = _matching_brace(code, cursor)
        if end is None:
            return None
        return kind, cursor, code[cursor + 1:end]
    return None


def _find_type_definition(code: str, type_name: str) -> tuple[str, int, str] | None:
    """Locate a top-level or qualified nested type definition.

    Qualified names (`Outer::Inner`) locate the outer body first and then scan
    recursively inside each enclosing body, so nested guardrail rows resolve
    deterministically without matching an unrelated same-named sibling.
    """
    parts = type_name.split("::")
    scope = code
    found: tuple[str, int, str] | None = None
    for part in parts:
        found = _find_simple_type_definition(scope, part)
        if found is None:
            return None
        scope = found[2]
    return found


def _find_struct_body(code: str, type_name: str) -> tuple[int, str] | None:
    found = _find_type_definition(code, type_name)
    if found is None:
        return None, ""
    _kind, cursor, body = found
    return cursor, body


def _parse_member_declaration(statement: str) -> str | None:
    text = statement.strip()
    if not text:
        return None
    while text.startswith("[["):
        end = text.find("]]")
        if end < 0:
            return None
        text = text[end + 2:].strip()
    if re.match(r"^(?:using|typedef|friend|template|static_assert|enum|struct|class|"
                r"union|return|public|private|protected)\b", text):
        return None
    if re.match(r"^static\b", text):
        return None
    cut = len(text)
    for marker in ("{", "="):
        index = text.find(marker)
        if index >= 0 and index < cut:
            cut = index
    head = text[:cut].strip()
    if "(" in head or ")" in head:
        return None
    tokens = re.findall(r"[A-Za-z_][A-Za-z0-9_]*", head)
    if not tokens:
        return None
    return tokens[-1]


def extract_public_members(body: str) -> list[str]:
    """Extract public data-member names from a comment/literal-free struct body."""
    cleaned = re.sub(r"\b(?:public|private|protected)\s*:", " ", body)
    members: list[str] = []
    statement_start = 0
    paren = 0
    bracket = 0
    index = 0
    length = len(cleaned)
    while index < length:
        char = cleaned[index]
        if char == "{" and paren == 0 and bracket == 0:
            prefix = cleaned[statement_start:index].strip()
            if re.search(r"\b(?:struct|class|union|enum)\b", prefix) and "=" not in prefix:
                end = _matching_brace(cleaned, index)
                if end is None:
                    break
                index = end + 1
                statement_start = index
                continue
            if "(" in prefix and "=" not in prefix:
                end = _matching_brace(cleaned, index)
                if end is None:
                    break
                index = end + 1
                statement_start = index
                continue
            end = _matching_brace(cleaned, index)
            if end is None:
                break
            index = end + 1
            continue
        if char == "(":
            paren += 1
        elif char == ")" and paren > 0:
            paren -= 1
        elif char == "[":
            bracket += 1
        elif char == "]" and bracket > 0:
            bracket -= 1
        if char == ";" and paren == 0 and bracket == 0:
            statement = cleaned[statement_start:index]
            member = _parse_member_declaration(statement)
            if member is not None:
                members.append(member)
            statement_start = index + 1
        index += 1
    return members


def extract_member_sections(body: str, default_public: bool
                            ) -> tuple[list[str], list[str], list[str]]:
    """Extract (public_data, private_data, public_functions) from a type body."""
    public_data: list[str] = []
    private_data: list[str] = []
    public_functions: list[str] = []
    current_public = default_public
    statement_start = 0
    paren = 0
    bracket = 0
    index = 0
    length = len(body)
    while index < length:
        char = body[index]
        if paren == 0 and bracket == 0 and char == ":":
            statement = body[statement_start:index].strip()
            if statement in ("public", "private", "protected"):
                current_public = statement == "public"
                index += 1
                statement_start = index
                continue
        if char == "{" and paren == 0 and bracket == 0:
            prefix = body[statement_start:index].strip()
            if re.search(r"\b(?:struct|class|union|enum)\b", prefix) and "=" not in prefix:
                end = _matching_brace(body, index)
                if end is None:
                    break
                index = end + 1
                statement_start = index
                continue
            if "(" in prefix and "=" not in prefix:
                name_match = re.search(
                    r"([A-Za-z_][A-Za-z0-9_]*)\s*\([^()]*\)\s*"
                    r"(?:const|noexcept|override|final|\s)*$", prefix)
                if current_public and name_match is not None:
                    public_functions.append(name_match.group(1))
                end = _matching_brace(body, index)
                if end is None:
                    break
                index = end + 1
                statement_start = index
                continue
            end = _matching_brace(body, index)
            if end is None:
                break
            index = end + 1
            continue
        if char == "(":
            paren += 1
        elif char == ")" and paren > 0:
            paren -= 1
        elif char == "[":
            bracket += 1
        elif char == "]" and bracket > 0:
            bracket -= 1
        if char == ";" and paren == 0 and bracket == 0:
            statement = body[statement_start:index]
            text = statement.strip()
            if text:
                if "(" in text:
                    name_match = re.search(r"([A-Za-z_][A-Za-z0-9_]*)\s*\(", text)
                    if current_public and name_match is not None:
                        public_functions.append(name_match.group(1))
                else:
                    member = _parse_member_declaration(text)
                    if member is not None:
                        if current_public:
                            public_data.append(member)
                        else:
                            private_data.append(member)
            statement_start = index + 1
        index += 1
    return public_data, private_data, public_functions


def camel_to_snake(name: str) -> str:
    out: list[str] = []
    for index, char in enumerate(name):
        if char.isupper() and index > 0:
            prev = name[index - 1]
            nxt = name[index + 1] if index + 1 < len(name) else ""
            if prev.islower() or prev.isdigit() or (prev.isupper() and nxt.islower()):
                out.append("_")
        out.append(char.lower())
    return "".join(out)


def validate_adr(adr: str, root: Path) -> list[str]:
    if not adr:
        return ["adr is required"]
    if adr != adr.strip() or "/" in adr or "\\" in adr or ".." in adr:
        return [f"adr '{adr}' must be a file name under docs/adr/"]
    if not ADR_PATTERN.fullmatch(adr):
        return [f"adr '{adr}' is not a docs/adr file name"]
    path = root / "docs" / "adr" / adr
    if not path.is_file():
        return [f"adr '{adr}' not found under docs/adr/"]
    text = path.read_text(encoding="utf-8", errors="ignore")
    errors: list[str] = []
    if ADR_ACCEPTED.search(text) is None:
        errors.append(f"adr '{adr}' is not Accepted")
    # Accepts the unified capability spellings (`config-api`, `quality/config-api`)
    # and legacy migrated logging ADR records that still contain `config-api`.
    if "config-api" not in text:
        errors.append(f"adr '{adr}' does not mention config-api")
    return errors


def validate_module(module: str, root: Path) -> list[str]:
    if not module:
        return ["module is required"]
    if module != module.strip():
        return [f"module '{module}' has surrounding whitespace"]
    if not MODULE_PATTERN.fullmatch(module):
        return [f"module '{module}' must match ^[a-z][a-z0-9_]*$"]
    if not (root / "include" / "nexigen" / module).is_dir():
        return [f"module '{module}' directory not found under include/nexigen/"]
    return []


def validate_header(header: str, module: str, root: Path) -> list[str]:
    if not header:
        return ["header is required"]
    if header != header.strip():
        return [f"header '{header}' has surrounding whitespace"]
    if header.startswith("/") or "\\" in header or ".." in header.split("/"):
        return [f"header '{header}' must be a relative include/nexigen/ path"]
    if not HEADER_PATTERN.fullmatch(header):
        return [f"header '{header}' must be a relative .hpp path under include/nexigen/"]
    if module and not header.startswith(module + "/"):
        return [f"header '{header}' must be owned by module '{module}'"]
    if not (root / "include" / "nexigen" / header).is_file():
        return [f"header '{header}' not found under include/nexigen/"]
    return []


def parse_registry(text: str, root: Path) -> tuple[list[dict[str, str]], list[str]]:
    rows: list[dict[str, str]] = []
    errors: list[str] = []
    seen_pairs: set[tuple[str, str, str]] = set()
    seen_files: dict[tuple[str, str], str] = {}
    seen_type_owner: dict[str, tuple[str, str]] = {}
    content_seen = False
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw.strip() == "":
            continue
        if not content_seen:
            content_seen = True
            if raw != VERSION_LINE:
                errors.append(
                    f"config-api:{number}: first non-empty line must be "
                    f"'{VERSION_LINE}'")
                return rows, errors
            continue
        if not header_seen:
            header_seen = True
            if raw != REGISTRY_HEADER:
                errors.append(
                    f"config-api:{number}: header must be "
                    "'# module<TAB>header<TAB>type<TAB>member<TAB>role<TAB>adr'")
                return rows, errors
            continue
        if raw.startswith("#"):
            continue
        cells = raw.split("\t")
        if len(cells) != ROW_FIELDS:
            errors.append(
                f"config-api:{number}: expected {ROW_FIELDS} tab-separated "
                f"fields, got {len(cells)}")
            continue
        module, header, type_name, member, role, adr = cells
        for label, cell in (("module", module), ("header", header),
                            ("type", type_name), ("member", member),
                            ("role", role), ("adr", adr)):
            if cell == "":
                errors.append(f"config-api:{number}: {label} is required")
            elif cell != cell.strip():
                errors.append(
                    f"config-api:{number}: {label} '{cell}' has surrounding whitespace")
        if not module or not header or not type_name or not member or not role or not adr:
            continue
        errors.extend(
            f"config-api:{number}: {message}"
            for message in validate_module(module, root))
        if not TYPE_PATTERN.fullmatch(type_name):
            errors.append(
                f"config-api:{number}: type '{type_name}' is not a type identifier")
        if member == "-":
            if role != "validated-config":
                errors.append(
                    f"config-api:{number}: member '-' is allowed only with "
                    "role validated-config")
        elif not MEMBER_PATTERN.fullmatch(member):
            errors.append(
                f"config-api:{number}: member '{member}' is not a member identifier")
        if role == "validated-config" and member != "-":
            errors.append(
                f"config-api:{number}: role validated-config requires member '-'")
        if not ROLE_PATTERN.fullmatch(role):
            errors.append(
                f"config-api:{number}: role '{role}' must match "
                r"^[a-z][a-z0-9_-]*$")
        errors.extend(
            f"config-api:{number}: {message}"
            for message in validate_header(header, module, root))
        errors.extend(
            f"config-api:{number}: {message}"
            for message in validate_adr(adr, root))
        key = (module, type_name, member)
        if key in seen_pairs:
            errors.append(
                f"config-api:{number}: duplicate row for "
                f"module={module} header={header} type={type_name} member={member}")
        seen_pairs.add(key)
        previous_header = seen_files.get((module, type_name))
        if previous_header is not None and previous_header != header:
            errors.append(
                f"config-api:{number}: type '{type_name}' maps to multiple headers "
                f"'{previous_header}' and '{header}'")
        seen_files[(module, type_name)] = header
        previous_owner = seen_type_owner.get(type_name)
        if previous_owner is not None and previous_owner != (module, header):
            errors.append(
                f"config-api:{number}: type '{type_name}' is owned by both "
                f"{previous_owner[0]}:{previous_owner[1]} and {module}:{header}")
        seen_type_owner[type_name] = (module, header)
        rows.append({
            "number": str(number),
            "module": module,
            "header": header,
            "type": type_name,
            "member": member,
            "role": role,
            "adr": adr,
        })
    if not content_seen:
        errors.append("config-api: registry is empty")
    elif not header_seen:
        errors.append("config-api: missing the registry header")
    return rows, errors


def check_tree(rows: list[dict[str, str]], root: Path) -> tuple[list[str], int, int]:
    errors: list[str] = []
    for module in sorted(MODULE_RULES):
        for removed in _rules(module).get("removed_headers", ()):  # type: ignore[union-attr]
            if (root / "include" / "nexigen" / removed).exists():
                errors.append(
                    f"config-api: {module}: removed config header present: "
                    f"include/nexigen/{removed}")

    by_type: dict[tuple[str, str], list[dict[str, str]]] = {}
    for row in rows:
        by_type.setdefault((row["module"], row["type"]), []).append(row)

    for module, type_name in sorted(by_type):
        type_rows = by_type[(module, type_name)]
        header = type_rows[0]["header"]
        header_path = root / "include" / "nexigen" / header
        if not header_path.is_file():
            for row in type_rows:
                errors.append(
                    f"config-api: {module}: {header}: type={type_name} "
                    f"member={row['member']}: header file is missing")
            continue
        code = strip_comments_and_literals(
            header_path.read_text(encoding="utf-8", errors="ignore"))
        definition = _find_type_definition(code, type_name)
        if definition is None or not definition[2].strip():
            errors.append(
                f"config-api: {module}: {header}: type={type_name}: "
                "struct definition not found")
            continue
        kind, _cursor, type_body = definition
        rules = _rules(module)
        is_validated = any(row["role"] == "validated-config" for row in type_rows)
        if is_validated:
            public_data, private_data, public_functions = extract_member_sections(
                type_body, kind == "struct")
            if public_data:
                for member in public_data:
                    errors.append(
                        f"config-api: {module}: {header}: type={type_name} member={member}: "
                        "public data member is forbidden on a validated type")
            if not private_data:
                errors.append(
                    f"config-api: {module}: {header}: type={type_name}: "
                    "validated type has no private storage")
            if re.search(r"\bmutable\b", type_body):
                errors.append(
                    f"config-api: {module}: {header}: type={type_name}: "
                    "mutable storage is forbidden on a validated type")
            for function in public_functions:
                if function.startswith("set_"):
                    errors.append(
                        f"config-api: {module}: {header}: type={type_name} "
                        f"member={function}: public setter is forbidden on a "
                        "validated type")
            for row in type_rows:
                if row["member"] != "-":
                    errors.append(
                        f"config-api: {module}: {header}: type={type_name} "
                        f"member={row['member']}: validated type row must use member '-'")
            factories = rules.get("factories", {})
            factory = factories.get(type_name) if isinstance(factories, dict) else None
            if not factory:
                factory = "make_" + camel_to_snake(type_name)
            if re.search(r"\b" + re.escape(factory) + r"\s*\(", code) is None:
                errors.append(
                    f"config-api: {module}: {header}: type={type_name}: "
                    f"missing factory declaration '{factory}' in owning header")
            if re.search(r"core::Result\s*<\s*" + re.escape(type_name) + r"\s*>",
                         code) is None:
                errors.append(
                    f"config-api: {module}: {header}: type={type_name}: "
                    f"missing core::Result<{type_name}> factory declaration in owning header")
            continue
        members = extract_public_members(type_body)
        member_set = set(members)
        if len(members) != len(member_set):
            duplicates = sorted(
                member for member in member_set if members.count(member) > 1)
            for duplicate in duplicates:
                errors.append(
                    f"config-api: {module}: {header}: type={type_name} member={duplicate}: "
                    "duplicate public data member in header")
        registry_members = {row["member"] for row in type_rows}
        for member in members:
            if member not in registry_members:
                errors.append(
                    f"config-api: {module}: {header}: type={type_name} member={member}: "
                    "public data member is not registered")
        for row in type_rows:
            member = row["member"]
            if member not in member_set:
                errors.append(
                    f"config-api: {module}: {row['header']}: type={type_name} member={member}: "
                    "registered member is missing or stale in header")
        required_nested = rules.get("required_nested", {})
        required = required_nested.get(type_name, ()) if isinstance(required_nested, dict) else ()
        for member in required:
            if member not in member_set:
                errors.append(
                    f"config-api: {module}: {header}: type={type_name} member={member}: "
                    "required nested policy member is missing")
        forbidden_flat = rules.get("forbidden_flat", {})
        forbidden_members = (forbidden_flat.get(type_name, frozenset())
                             if isinstance(forbidden_flat, dict) else frozenset())
        for forbidden in sorted(forbidden_members):
            if forbidden in member_set:
                errors.append(
                    f"config-api: {module}: {header}: type={type_name} member={forbidden}: "
                    "flattened duplicate field is forbidden; use nested policy composition")

    return errors, len(by_type), len(rows)


def _module_counts(rows: list[dict[str, str]]) -> list[tuple[str, int, int, int, int]]:
    counts: list[tuple[str, int, int, int, int]] = []
    for module in sorted({row["module"] for row in rows}):
        module_rows = [row for row in rows if row["module"] == module]
        types = len({row["type"] for row in module_rows})
        validated = len({row["type"] for row in module_rows
                         if row["role"] == "validated-config"})
        raw_members = sum(1 for row in module_rows
                          if row["role"] != "validated-config")
        headers = len({row["header"] for row in module_rows})
        counts.append((module, types, raw_members, validated, headers))
    return counts


def run(root: Path, registry_path: Path, report: bool) -> int:
    try:
        text = registry_path.read_text(encoding="utf-8")
    except OSError as error:
        print(f"config-api: cannot read {registry_path}: {error}", file=sys.stderr)
        return 2
    if not root.is_dir():
        print(f"config-api: root is not a directory: {root}", file=sys.stderr)
        return 2
    rows, errors = parse_registry(text, root)
    if not errors:
        tree_errors, type_count, row_count = check_tree(rows, root)
        errors.extend(tree_errors)
    else:
        type_count = len({row["type"] for row in rows})
        row_count = len(rows)
    if errors:
        for message in errors:
            print(message)
        print(f"config-api: {len(errors)} violation(s)")
        return 1
    files = sorted({row["header"] for row in rows})
    modules = sorted({row["module"] for row in rows})
    validated_types = len({row["type"] for row in rows
                           if row["role"] == "validated-config"})
    raw_members = sum(1 for row in rows if row["role"] != "validated-config")
    print(f"config-api: ok (modules={len(modules)}, types={type_count}, "
          f"members={raw_members}, raw_members={raw_members}, "
          f"validated_types={validated_types}, headers={len(files)})")
    if report:
        for module, types, members, validated, headers in _module_counts(rows):
            print(f"  module {module}: types={types}, members={members}, "
                  f"raw_members={members}, validated_types={validated}, "
                  f"headers={headers}")
        by_type: dict[tuple[str, str], list[dict[str, str]]] = {}
        for row in rows:
            by_type.setdefault((row["module"], row["type"]), []).append(row)
        for module, type_name in sorted(by_type):
            type_rows = by_type[(module, type_name)]
            if any(row["role"] == "validated-config" for row in type_rows):
                print(f"  {module}: {type_rows[0]['header']} {type_name}: "
                      "validated-config")
            else:
                print(f"  {module}: {type_rows[0]['header']} {type_name}: "
                      f"{len(type_rows)} member(s)")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".", help="repository root")
    parser.add_argument("--registry", default=DEFAULT_REGISTRY,
                        help="registry path relative to root (or absolute)")
    parser.add_argument("--report", action="store_true",
                        help="print per-module/per-type member counts")
    args = parser.parse_args()
    root = Path(args.root).resolve()
    registry = Path(args.registry)
    if not registry.is_absolute():
        registry = root / registry
    try:
        return run(root, registry, args.report)
    except UsageError as error:
        print(f"config-api: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
