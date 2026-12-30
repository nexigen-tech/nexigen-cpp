#!/usr/bin/env python3
"""Enforce the unified public construction-config API registry (ADR 0114/0120/0121).

`quality/config-api.tsv` (`# config_api 3`) pins validated configs, immutable
policy value types, immutable loader result snapshots and every nested builder
public method.  Every row names the owning module, header (relative to
`include/nexigen/`), type, member, role and accepted ADR.

This deterministic, compiler- and build-tree-free gate:

* validates the registry version, header, module/header ownership, unique
  module/type/member rows, identifiers, role tokens and accepted ADR naming;
* locates registered type definitions (including qualified nested
  `Outer::Inner` types) with a comment/string-safe brace scan;
* verifies validated-config, validated-policy and validated-loader types expose
  no public data members, no mutable storage, no public setters, have private
  storage and a nested `Builder`; validated-config and validated-policy types
  also declare static `from_json` and `to_json`;
* extracts public builder methods (including qualified nested builders such as
  `Settings::Options::Builder`) and compares the exact set with the
  `builder-setter` / `builder-build` rows, naming module/type/method on drift;
* verifies builders return `core::Result<Outer>` from `build()` and expose no
  public data members or mutable storage;
* rejects removed raw policy-option/loader-dto member rows, removed raw
  top-level construction config types, raw compatibility methods
  (`config_error`, raw supervision resolution), alias/shim headers and removed
  config headers anywhere in the public include tree.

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
VERSION_LINE = "# config_api 3"
REGISTRY_HEADER = "# module\theader\ttype\tmember\trole\tadr"
ROW_FIELDS = 6
MODULE_PATTERN = re.compile(r"^[a-z][a-z0-9_]*$")
TYPE_PATTERN = re.compile(r"^[A-Z][A-Za-z0-9_]*(?:::[A-Z][A-Za-z0-9_]*)*$")
MEMBER_PATTERN = re.compile(r"^[a-z][a-z0-9_]*$")
HEADER_PATTERN = re.compile(r"^[a-z0-9][a-z0-9_/-]*\.hpp$")
ROLE_PATTERN = re.compile(r"^[a-z][a-z0-9_-]*$")
ADR_PATTERN = re.compile(r"^[0-9]{4}-[a-z0-9][a-z0-9-]*\.md$")
ADR_ACCEPTED = re.compile(r"(?im)^\s*[-*]?\s*\*{0,2}Status:?\*{0,2}\s*Accepted\b")
ALLOWED_ROLES = {
    "validated-config", "validated-policy", "validated-loader",
    "builder-setter", "builder-build",
}
VALIDATED_ROLES = {"validated-config", "validated-policy", "validated-loader"}
CONFIG_OWNERS = ("logging", "metrics", "tracing", "chrono", "com", "app")

# Removed raw construction config DTOs (ADR 0120): any token reference in a
# public header is a hard failure.
REMOVED_RAW_TYPES = {
    "logging": (
        "FileLoggerConfig", "ConsoleLoggerConfig", "ComLoggerConfig",
        "Iceoryx2LoggerConfig", "LogDaemonConfig",
    ),
    "metrics": (
        "MetricProviderConfig", "MetricDaemonConfig", "ComMetricSinkConfig",
        "Iceoryx2MetricSinkConfig",
    ),
    "tracing": (
        "TracerProviderConfig", "TraceDaemonConfig", "ComTraceSinkConfig",
        "Iceoryx2TraceSinkConfig",
    ),
    "chrono": ("ProviderConfig", "TimeBaseDaemonConfig"),
    "com": ("TelemetrySpoolConfig",),
    "app": (),
}
ALL_REMOVED_RAW_TYPES = tuple(
    name for module in CONFIG_OWNERS for name in REMOVED_RAW_TYPES.get(module, ())
)

# Data-driven per-module policy rules. `removed_headers` must never reappear;
# `required_validated` lists validated types that must stay registered.
MODULE_RULES: dict[str, dict[str, object]] = {
    "logging": {
        "removed_headers": (
            "logging/file_logger_config.hpp",
            "logging/console_logger_config.hpp",
            "logging/iceoryx2_logger_config.hpp",
        ),
        "required_validated": (
            "ValidatedFileLoggerConfig", "ValidatedConsoleLoggerConfig",
            "ValidatedComLoggerConfig", "ValidatedLogDaemonConfig",
        ),
        "required_policy": (
            "LoggerPolicyConfig", "FileLogPolicy", "RotationConfig",
            "ThrottleConfig", "SpamProtectionConfig",
        ),
        "required_loader": ("Settings", "Sinks", "LoggerOptions"),
    },
    "metrics": {
        "removed_headers": (),
        "required_validated": (
            "ValidatedMetricProviderConfig", "ValidatedMetricDaemonConfig",
            "ValidatedComMetricSinkConfig",
        ),
        "required_policy": ("MetricCapacityConfig",),
        "required_loader": ("Settings", "Settings::Options", "Sinks"),
    },
    "tracing": {
        "removed_headers": (),
        "required_validated": (
            "ValidatedTracerProviderConfig", "ValidatedTraceDaemonConfig",
            "ValidatedComTraceSinkConfig",
        ),
        "required_policy": (),
        "required_loader": ("Settings", "Settings::Options", "Sinks"),
    },
    "chrono": {
        "removed_headers": (),
        "required_validated": (
            "ValidatedProviderConfig", "ValidatedTimeBaseDaemonConfig",
        ),
        "required_policy": ("HardwareDomainConfig",),
        "required_loader": ("Settings", "Settings::Options"),
    },
    "com": {
        "removed_headers": (),
        "required_validated": ("ValidatedTelemetrySpoolConfig",),
        "required_policy": (),
        "required_loader": (),
    },
    "app": {
        "removed_headers": (),
        "required_validated": (
            "ValidatedSupervisionSettings", "ValidatedAppSettings",
        ),
        "required_policy": (),
        "required_loader": ("Settings", "SupervisionSettings",
                            "SupervisionSettings::Claim"),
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


def _find_direct_simple_type_definition(body: str, type_name: str
                                        ) -> tuple[str, int, str] | None:
    """Find a type defined directly inside a class body.

    Nested type bodies are skipped so `Settings::Builder` does not resolve to a
    `Builder` nested inside `Settings::Options`.
    """
    start = 0
    index = 0
    length = len(body)
    paren = 0
    bracket = 0
    while index < length:
        char = body[index]
        if char == "(":
            paren += 1
        elif char == ")" and paren > 0:
            paren -= 1
        elif char == "[":
            bracket += 1
        elif char == "]" and bracket > 0:
            bracket -= 1
        if char == "{" and paren == 0 and bracket == 0:
            prefix = body[start:index]
            matches = list(re.finditer(
                r"\b(struct|class)\s+([A-Za-z_][A-Za-z0-9_]*)\b", prefix))
            end = _matching_brace(body, index)
            if end is None:
                return None
            if matches:
                kind, name = matches[-1].group(1), matches[-1].group(2)
                if name == type_name:
                    return kind, index, body[index + 1:end]
            index = end + 1
            start = index
            continue
        if char == ";" and paren == 0 and bracket == 0:
            start = index + 1
        index += 1
    return None


def _find_type_definition(code: str, type_name: str) -> tuple[str, int, str] | None:
    parts = type_name.split("::")
    found = _find_simple_type_definition(code, parts[0])
    if found is None:
        return None
    for part in parts[1:]:
        found = _find_direct_simple_type_definition(found[2], part)
        if found is None:
            return None
    return found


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


def _builder_public_methods(body: str) -> list[str]:
    public_data, _private, public_functions = extract_member_sections(body, False)
    methods: list[str] = []
    for name in public_functions:
        if name in ("Builder", "build"):
            if name == "build":
                methods.append(name)
            continue
        if name == "from_json":
            methods.append(name)
            continue
        methods.append(name)
    # De-duplicate overload declarations while preserving order.
    seen: set[str] = set()
    unique: list[str] = []
    for name in methods:
        if name not in seen:
            seen.add(name)
            unique.append(name)
    return unique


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
    seen_type_owner: dict[tuple[str, str], tuple[str, str]] = {}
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
        if not ROLE_PATTERN.fullmatch(role) or role not in ALLOWED_ROLES:
            errors.append(
                f"config-api:{number}: role '{role}' is not one of "
                + ",".join(sorted(ALLOWED_ROLES)))
        if member == "-":
            if role not in VALIDATED_ROLES:
                errors.append(
                    f"config-api:{number}: member '-' is allowed only with "
                    "role validated-config/validated-policy/validated-loader")
        elif not MEMBER_PATTERN.fullmatch(member):
            errors.append(
                f"config-api:{number}: member '{member}' is not a member identifier")
        if role in VALIDATED_ROLES and member != "-":
            errors.append(
                f"config-api:{number}: role {role} requires member '-'")
        if role in ("builder-setter", "builder-build"):
            if not type_name.endswith("::Builder"):
                errors.append(
                    f"config-api:{number}: role {role} requires a nested "
                    "Outer::Builder type")
            if member == "-":
                errors.append(
                    f"config-api:{number}: role {role} requires a method member")
        if role == "builder-build" and member != "build":
            errors.append(
                f"config-api:{number}: role builder-build requires member 'build'")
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
        previous_owner = seen_type_owner.get((module, type_name))
        if previous_owner is not None and previous_owner != (module, header):
            errors.append(
                f"config-api:{number}: type '{type_name}' is owned by both "
                f"{previous_owner[0]}:{previous_owner[1]} and {module}:{header}")
        seen_type_owner[(module, type_name)] = (module, header)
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


def check_public_headers(root: Path) -> list[str]:
    """Reject removed raw types/overloads/shims anywhere in public headers."""
    errors: list[str] = []
    include_root = root / "include" / "nexigen"
    if not include_root.is_dir():
        return errors
    for module, removed in REMOVED_RAW_TYPES.items():
        for header in _rules(module).get("removed_headers", ()):  # type: ignore[union-attr]
            if (root / "include" / "nexigen" / header).exists():
                errors.append(
                    f"config-api: {module}: removed config header present: "
                    f"include/nexigen/{header}")
    for path in sorted(include_root.rglob("*.hpp")):
        relative = path.relative_to(include_root).as_posix()
        code = strip_comments_and_literals(
            path.read_text(encoding="utf-8", errors="ignore"))
        for raw_type in ALL_REMOVED_RAW_TYPES:
            if re.search(r"\b" + re.escape(raw_type) + r"\b", code):
                errors.append(
                    f"config-api: {relative}: removed raw construction config "
                    f"type '{raw_type}' is forbidden")
        if re.search(r"\bconfig_error\s*\(", code):
            errors.append(
                f"config-api: {relative}: raw compatibility helper 'config_error' is forbidden")
        if re.search(r"\bresolve_supervision_channels\s*\(\s*const\s+SupervisionSettings\s*&",
                     code):
            errors.append(
                f"config-api: {relative}: raw supervision resolution overload "
                "'resolve_supervision_channels(const SupervisionSettings&)' is forbidden")
        raw_text = path.read_text(encoding="utf-8", errors="ignore")
        if re.search(r"\busing\s+[A-Za-z_][A-Za-z0-9_]*\s*=\s*(?:const\s+)?"
                     r"(?:[A-Za-z_][A-Za-z0-9_]*::)*" + re.escape("Validated")
                     + r"[A-Za-z0-9_]*[^;]*;\s*//\s*shim", raw_text):
            errors.append(
                f"config-api: {relative}: alias/shim header declaration is forbidden")
    return errors


def check_tree(rows: list[dict[str, str]], root: Path) -> tuple[list[str], int, int, int]:
    errors: list[str] = []
    errors.extend(check_public_headers(root))

    # Required validated/policy/loader types per module must remain registered
    # with their immutable role.
    for module, rules in MODULE_RULES.items():
        module_rows = [row for row in rows if row["module"] == module]
        for role_key, role in (("required_validated", "validated-config"),
                               ("required_policy", "validated-policy"),
                               ("required_loader", "validated-loader")):
            required = rules.get(role_key, ())
            registered = {row["type"] for row in module_rows if row["role"] == role}
            for type_name in required:  # type: ignore[union-attr]
                if type_name not in registered:
                    errors.append(
                        f"config-api: {module}: required {role} type "
                        f"'{type_name}' is missing")

    by_type: dict[tuple[str, str], list[dict[str, str]]] = {}
    for row in rows:
        by_type.setdefault((row["module"], row["type"]), []).append(row)

    headers_code: dict[str, str] = {}

    def header_code(header: str) -> str:
        if header not in headers_code:
            path = root / "include" / "nexigen" / header
            headers_code[header] = strip_comments_and_literals(
                path.read_text(encoding="utf-8", errors="ignore"))
        return headers_code[header]

    validated_headers: dict[tuple[str, str], str] = {}
    builder_count = 0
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
        code = header_code(header)
        roles = {row["role"] for row in type_rows}
        if type_name.endswith("::Builder"):
            if not roles <= {"builder-setter", "builder-build"}:
                errors.append(
                    f"config-api: {module}: {header}: type={type_name}: builder rows mix roles "
                    + ",".join(sorted(roles)))
        elif len(roles) != 1:
            errors.append(
                f"config-api: {module}: {header}: type={type_name}: rows mix roles "
                + ",".join(sorted(roles)))
        validated_role = next((role for role in VALIDATED_ROLES if role in roles), None)
        if validated_role is not None:
            validated_headers[(module, type_name)] = header
        definition = _find_type_definition(code, type_name)
        if definition is None or not definition[2].strip():
            errors.append(
                f"config-api: {module}: {header}: type={type_name}: "
                "type definition not found")
            continue
        kind, _cursor, type_body = definition
        if validated_role is not None:
            public_data, private_data, public_functions = extract_member_sections(
                type_body, kind == "struct")
            if public_data:
                for member in public_data:
                    errors.append(
                        f"config-api: {module}: {header}: type={type_name} member={member}: "
                        "public data member is forbidden on an immutable validated type")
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
            nested = _find_type_definition(code, type_name + "::Builder")
            if nested is None:
                errors.append(
                    f"config-api: {module}: {header}: type={type_name}: "
                    f"missing nested Builder definition {type_name}::Builder")
            if validated_role in ("validated-config", "validated-policy"):
                if re.search(r"\bstatic\b[^;{]*\bfrom_json\s*\(", type_body) is None:
                    errors.append(
                        f"config-api: {module}: {header}: type={type_name}: "
                        "missing static from_json factory declaration")
                if re.search(r"\bto_json\s*\(\s*(?:nlohmann::json\s*&)[^;]*const\s*"
                             + re.escape(type_name) + r"\s*&", code) is None:
                    errors.append(
                        f"config-api: {module}: {header}: type={type_name}: "
                        "missing validated to_json declaration")
            if not any(r["type"] == type_name + "::Builder" for r in rows):
                errors.append(
                    f"config-api: {module}: {header}: type={type_name}: "
                    "nested Builder has no registry rows")
            continue
        if type_name.endswith("::Builder"):
            builder_count += 1
            public_data, private_data, public_functions = extract_member_sections(
                type_body, kind == "struct")
            if public_data:
                for member in public_data:
                    errors.append(
                        f"config-api: {module}: {header}: type={type_name} member={member}: "
                        "public data member is forbidden on a builder")
            if not private_data:
                errors.append(
                    f"config-api: {module}: {header}: type={type_name}: "
                    "builder has no private staged storage")
            if re.search(r"\bmutable\b", type_body):
                errors.append(
                    f"config-api: {module}: {header}: type={type_name}: "
                    "mutable storage is forbidden on a builder")
            methods = _builder_public_methods(type_body)
            registered_methods = {row["member"] for row in type_rows}
            for method in methods:
                if method not in registered_methods:
                    errors.append(
                        f"config-api: {module}: {header}: type={type_name} "
                        f"member={method}: public builder method is not registered")
            for row in type_rows:
                if row["member"] not in methods:
                    errors.append(
                        f"config-api: {module}: {header}: type={type_name} "
                        f"member={row['member']}: registered builder method is missing or stale")
                expected_role = "builder-build" if row["member"] == "build" else "builder-setter"
                if row["role"] != expected_role:
                    errors.append(
                        f"config-api: {module}: {header}: type={type_name} "
                        f"member={row['member']}: role must be {expected_role}")
            if "build" not in methods:
                errors.append(
                    f"config-api: {module}: {header}: type={type_name}: "
                    "builder has no build() method")
            outer = type_name.rsplit("::Builder", 1)[0]
            if (module, outer) not in by_type:
                errors.append(
                    f"config-api: {module}: {header}: type={type_name}: "
                    f"builder outer type '{outer}' has no immutable validated row")
            outer_short = outer.rsplit("::", 1)[-1]
            outer_pattern = "(?:" + re.escape(outer) + "|" + re.escape(outer_short) + ")"
            if re.search(r"core::Result\s*<\s*" + outer_pattern
                         + r"\s*>\s*build\s*\(", type_body) is None:
                errors.append(
                    f"config-api: {module}: {header}: type={type_name}: "
                    f"builder build() must return core::Result<{outer}>")
            continue
        errors.append(
            f"config-api: {module}: {header}: type={type_name}: "
            f"unsupported immutable/registry role {','.join(sorted(roles))}")

    # Every validated outer with a Builder must cover the builder's methods.
    for (module, type_name), header in sorted(validated_headers.items()):
        builder_key = (module, type_name + "::Builder")
        if builder_key not in by_type:
            errors.append(
                f"config-api: {module}: {header}: type={type_name}: "
                "missing builder registry rows")

    return errors, len(by_type), len(rows), builder_count


def _module_counts(rows: list[dict[str, str]]
                   ) -> list[tuple[str, int, int, int, int, int, int]]:
    counts: list[tuple[str, int, int, int, int, int, int]] = []
    for module in sorted({row["module"] for row in rows}):
        module_rows = [row for row in rows if row["module"] == module]
        types = len({row["type"] for row in module_rows})
        validated = len({row["type"] for row in module_rows
                         if row["role"] == "validated-config"})
        builders = len({row["type"] for row in module_rows
                        if row["role"] in ("builder-setter", "builder-build")})
        policy = len({row["type"] for row in module_rows
                      if row["role"] == "validated-policy"})
        loader = len({row["type"] for row in module_rows
                      if row["role"] == "validated-loader"})
        headers = len({row["header"] for row in module_rows})
        counts.append((module, types, len(module_rows), validated, builders, policy, loader,
                       headers))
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
        tree_errors, type_count, row_count, builder_count = check_tree(rows, root)
        errors.extend(tree_errors)
    else:
        type_count = len({row["type"] for row in rows})
        row_count = len(rows)
        builder_count = 0
    if errors:
        for message in errors:
            print(message)
        print(f"config-api: {len(errors)} violation(s)")
        return 1
    files = sorted({row["header"] for row in rows})
    modules = sorted({row["module"] for row in rows})
    validated_types = len({row["type"] for row in rows
                           if row["role"] == "validated-config"})
    builder_types = len({(row["module"], row["type"]) for row in rows
                         if row["role"] in ("builder-setter", "builder-build")})
    policy_types = len({(row["module"], row["type"]) for row in rows
                        if row["role"] == "validated-policy"})
    loader_types = len({(row["module"], row["type"]) for row in rows
                        if row["role"] == "validated-loader"})
    builder_methods = sum(1 for row in rows
                          if row["role"] in ("builder-setter", "builder-build"))
    print(f"config-api: ok (modules={len(modules)}, types={type_count}, "
          f"members={row_count}, raw_members=0, validated_types={validated_types}, "
          f"policy_types={policy_types}, loader_types={loader_types}, "
          f"builders={builder_types}, builder_methods={builder_methods}, "
          f"headers={len(files)})")
    if report:
        for module, types, members, validated, builders, policy, loader, headers in \
                _module_counts(rows):
            print(f"  module {module}: types={types}, members={members}, "
                  f"raw_members=0, validated_types={validated}, "
                  f"builders={builders}, policy_types={policy}, "
                  f"loader_types={loader}, headers={headers}")
        by_type: dict[tuple[str, str], list[dict[str, str]]] = {}
        for row in rows:
            by_type.setdefault((row["module"], row["type"]), []).append(row)
        for module, type_name in sorted(by_type):
            type_rows = by_type[(module, type_name)]
            role = type_rows[0]["role"]
            if role in VALIDATED_ROLES:
                print(f"  {module}: {type_rows[0]['header']} {type_name}: {role}")
            elif role in ("builder-setter", "builder-build"):
                print(f"  {module}: {type_rows[0]['header']} {type_name}: "
                      f"{len(type_rows)} method(s)")
            else:
                print(f"  {module}: {type_rows[0]['header']} {type_name}: "
                      f"{len(type_rows)} {role} row(s)")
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
