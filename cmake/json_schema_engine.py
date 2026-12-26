#!/usr/bin/env python3
"""Shared stdlib-only JSON Schema catalog, validation and compatibility engine (ADR 0109).

Extracted from the ADR 0107 gate so the compatibility gate, the C++ contract
generator, the drift gate and fixture tests share one implementation:
catalog and schema metadata validation, supported-keyword checks, local-ref
resolution, the deterministic subset instance validator, golden-example
discovery/validation, platform-contract synchronization and baseline
compatibility diff helpers.

The C++ validator in tools/json-contracts implements the same subset with the
same deterministic first-failure (path, keyword) semantics over generated
descriptors; tests/quality/json_schema_engine_test.py binds the parity oracle.
"""

from __future__ import annotations

import json
import re
import subprocess
from pathlib import Path


DEFAULT_REGISTRY = "quality/json-schemas.tsv"
DEFAULT_CONTRACTS = "quality/platform-contracts.tsv"
DEFAULT_GIT_REF = "HEAD"
REGISTRY_HEADER = (
    "# schema\towner\tversion\tschema_file\tkind\tconsumers\tstatus\tadr"
)
CONTRACTS_HEADER = "# contract\towner\tkind\tversion\tsource\tmarker\tadr"
ROW_FIELDS = 8
SCHEMA_VERSION = re.compile(r"^# schemas_version ([1-9][0-9]*)$")
SCHEMA_ID = re.compile(r"^[a-z][a-z0-9-]+$")
VERSION = re.compile(r"^[1-9][0-9]*$")
CONSUMER = re.compile(r"^[a-z][a-z0-9_-]*$")
MODULE_OWNER = re.compile(r"^[a-z][a-z0-9_]*$")
ADR_NAME = re.compile(r"^[0-9]{4}-[^\s/\\]+\.md$")
ADR_ACCEPTED = re.compile(
    r"(?im)^\s*[-*]?\s*\*{0,2}Status:?\*{0,2}\s*Accepted\b")
KINDS = frozenset({
    "http-json",
    "sse-events",
    "snapshot-json",
    "ui-preferences",
    "config",
})
STATUSES = frozenset({"stable", "experimental"})
DRAFT_2020_12 = "https://json-schema.org/draft/2020-12/schema"
ID_BASE = "https://nexigen.local/schemas/"
CATALOG_CONTRACT = "json-schema-catalog"
CATALOG_CONTRACT_KIND = "json-schema-catalog"
CATALOG_CONTRACT_ADR = "0107-json-schema-contracts.md"
ANNOTATIONS = frozenset({"description", "title", "default", "examples", "format"})
METADATA = frozenset({"$schema", "$id", "x-nexigen-schema"})
ALLOWED_KEYWORDS = frozenset({
    "$schema", "$id", "$defs", "$ref", "type", "properties", "required",
    "additionalProperties", "items", "prefixItems", "enum", "const", "oneOf",
    "anyOf", "allOf", "minimum", "maximum", "minLength", "maxLength",
    "pattern", "minItems", "maxItems", "description", "title", "default",
    "examples", "format", "x-nexigen-schema",
})
TYPES = frozenset({"object", "array", "string", "integer", "number", "boolean", "null"})


class UsageError(ValueError):
    """Raised for unreadable files or invalid inputs (exit 2)."""


# ---------------------------------------------------------------------------
# catalog


def _validate_owner(owner: str, root: Path) -> list[str]:
    if not owner:
        return ["owner is required"]
    if owner.startswith("/") or "\\" in owner or ".." in owner.split("/"):
        return [f"owner '{owner}' must be a relative POSIX path"]
    parts = owner.split("/")
    if any(not part for part in parts):
        return [f"owner '{owner}' has an empty path segment"]
    if parts[0] == "tools":
        if len(parts) != 2:
            return [f"owner '{owner}' must be a module or tools/<tool>"]
        if not (root / owner).is_dir():
            return [f"owner directory not found: {owner}"]
        return []
    if not MODULE_OWNER.fullmatch(owner):
        return [f"owner '{owner}' must be a module or tools/<tool>"]
    if not (root / "include" / "nexigen" / owner).is_dir():
        return [f"owner module directory not found: include/nexigen/{owner}"]
    return []


def _validate_schema_file(schema: str, schema_file: str, root: Path,
                          *, check_exists: bool) -> list[str]:
    if not schema_file:
        return ["schema_file is required"]
    if schema_file.startswith("/") or "\\" in schema_file:
        return [f"schema_file '{schema_file}' must be a repo-relative POSIX path"]
    parts = schema_file.split("/")
    if ".." in parts or any(not part for part in parts):
        return [f"schema_file '{schema_file}' must be a repo-relative POSIX path"]
    expected = re.compile(
        r"^schemas/(observe|config)/" + re.escape(schema) + r"\.schema\.json$")
    if expected.fullmatch(schema_file) is None:
        return [
            f"schema_file '{schema_file}' must match "
            f"schemas/(observe|config)/{schema}.schema.json"
        ]
    if check_exists and not (root / schema_file).is_file():
        return [f"schema_file not found: {schema_file}"]
    return []


def _validate_adr(adr: str, schema: str, root: Path,
                  *, check_tree: bool) -> list[str]:
    if not adr:
        return ["adr is required"]
    if "/" in adr or "\\" in adr or ".." in adr or not ADR_NAME.fullmatch(adr):
        return [f"adr '{adr}' must be a file name under docs/adr/"]
    if not check_tree:
        return []
    path = root / "docs" / "adr" / adr
    if not path.is_file():
        return [f"adr '{adr}' not found under docs/adr/"]
    text = path.read_text(encoding="utf-8", errors="ignore")
    errors: list[str] = []
    if ADR_ACCEPTED.search(text) is None:
        errors.append(f"adr '{adr}' is not Accepted")
    if "json-schema-contracts" not in text:
        errors.append(f"adr '{adr}' does not mention json-schema-contracts")
    if schema not in text:
        errors.append(f"adr '{adr}' does not mention schema '{schema}'")
    return errors


def parse_catalog(text: str, root: Path, *, check_tree: bool,
                  prefix: str = "json-schemas"
                  ) -> tuple[int | None, list[dict[str, object]], list[str]]:
    version: int | None = None
    rows: list[dict[str, object]] = []
    errors: list[str] = []
    seen_version = False
    seen_header = False
    seen_ids: set[str] = set()
    for number, raw in enumerate(text.splitlines(), start=1):
        if not seen_version:
            if raw.strip() == "":
                continue
            match = SCHEMA_VERSION.fullmatch(raw)
            if match is None:
                errors.append(
                    f"{prefix}:{number}: first non-empty line must be "
                    "'# schemas_version N'")
                return None, rows, errors
            version = int(match.group(1))
            seen_version = True
            continue
        if not seen_header:
            if raw.strip() == "":
                continue
            if raw != REGISTRY_HEADER:
                errors.append(f"{prefix}:{number}: header must be '{REGISTRY_HEADER}'")
                return version, rows, errors
            seen_header = True
            continue
        if raw.strip() == "" or raw.startswith("#"):
            continue
        cells = raw.split("\t")
        if len(cells) != ROW_FIELDS:
            errors.append(
                f"{prefix}:{number}: expected {ROW_FIELDS} tab-separated fields, "
                f"got {len(cells)}")
            continue
        schema, owner, version_text, schema_file, kind, consumers, status, adr = cells
        label = schema if schema else f"@{number}"
        row_errors: list[str] = []
        for name, cell in (
            ("schema", schema), ("owner", owner), ("version", version_text),
            ("schema_file", schema_file), ("kind", kind), ("consumers", consumers),
            ("status", status), ("adr", adr),
        ):
            if cell == "":
                row_errors.append(f"schema '{label}': {name} is required")
            elif cell != cell.strip():
                row_errors.append(
                    f"schema '{label}': {name} has surrounding whitespace")
        if schema and not SCHEMA_ID.fullmatch(schema):
            row_errors.append(
                f"schema '{label}': must match ^[a-z][a-z0-9-]+$")
        if schema and schema in seen_ids:
            row_errors.append(f"schema '{schema}': duplicate schema id")
        if owner:
            row_errors.extend(f"schema '{label}': {m}" for m in
                              _validate_owner(owner, root)) if check_tree else None
        if version_text and not VERSION.fullmatch(version_text):
            row_errors.append(
                f"schema '{label}': version '{version_text}' must be a positive integer")
        if schema_file:
            row_errors.extend(
                f"schema '{label}': {m}" for m in
                _validate_schema_file(schema, schema_file, root,
                                      check_exists=check_tree))
        if kind and kind not in KINDS:
            row_errors.append(f"schema '{label}': unknown kind '{kind}'")
        if consumers:
            tokens = consumers.split(",")
            if any(token == "" for token in tokens):
                row_errors.append(
                    f"schema '{label}': consumers '{consumers}' has an empty entry")
            bad = [token for token in tokens if token and not CONSUMER.fullmatch(token)]
            if bad:
                row_errors.append(
                    f"schema '{label}': invalid consumer token(s) {', '.join(bad)}")
            duplicates = sorted({t for t in tokens if tokens.count(t) > 1})
            if duplicates:
                row_errors.append(
                    f"schema '{label}': duplicate consumer(s) {', '.join(duplicates)}")
        if status and status not in STATUSES:
            row_errors.append(f"schema '{label}': unknown status '{status}'")
        if adr and schema:
            row_errors.extend(
                f"schema '{label}': {m}" for m in
                _validate_adr(adr, schema, root, check_tree=check_tree))
        for message in row_errors:
            errors.append(f"{prefix}:{number}: {message}")
        if not row_errors:
            seen_ids.add(schema)
            rows.append({
                "number": number,
                "schema": schema,
                "owner": owner,
                "version": int(version_text),
                "version_text": version_text,
                "schema_file": schema_file,
                "kind": kind,
                "consumers": consumers,
                "status": status,
                "adr": adr,
            })
    if not seen_version:
        errors.append(f"{prefix}: missing '# schemas_version N' header")
    elif not seen_header:
        errors.append(f"{prefix}: missing catalog header '{REGISTRY_HEADER}'")
    return version, rows, errors


# ---------------------------------------------------------------------------
# validation profiles

DEFAULT_PROFILES = "quality/json-schema-profiles.tsv"
PROFILES_VERSION = re.compile(r"^# schema_profiles ([1-9][0-9]*)$")
PROFILES_HEADER = "# schema\tprofile\trequired\tallow_empty\tlowercase"
PROFILE_NAME = re.compile(r"^[a-z][a-z0-9_]*$")
PROFILE_TOKENS = frozenset({"full", "partial", "manifest"})
PROFILE_REQUIRED_MODES = frozenset({"enforced", "relaxed"})


def _profile_tokens(value: str) -> tuple[list[str], str | None]:
    if value == "-":
        return [], None
    if value == "":
        return [], "empty profile token list must be '-'"
    if value != value.strip():
        return [], "profile token list has surrounding whitespace"
    tokens = value.split(",")
    cleaned: list[str] = []
    seen: set[str] = set()
    for token in tokens:
        if token == "":
            return [], "profile token list has an empty entry"
        if token != token.strip() or any(ch.isspace() for ch in token):
            return [], f"profile token '{token}' has whitespace"
        if token in seen:
            return [], f"duplicate profile token '{token}'"
        seen.add(token)
        cleaned.append(token)
    return cleaned, None


def _effective_schema_node(schema: dict[str, object], node: object,
                           stack: tuple[str, ...] = ()) -> dict[str, object] | None:
    if not isinstance(node, dict):
        return None
    ref = node.get("$ref")
    if isinstance(ref, str) and ref not in stack:
        target = _resolve_ref(ref, schema)
        if isinstance(target, dict):
            resolved = _effective_schema_node(schema, target, stack + (ref,))
            if resolved is not None:
                return resolved
    return node


def _node_type_set(node: dict[str, object]) -> set[str]:
    declared = node.get("type")
    if isinstance(declared, str):
        return {declared}
    if isinstance(declared, list):
        return {str(item) for item in declared if isinstance(item, str)}
    return set()


def collect_property_nodes(schema: dict[str, object]) -> dict[str, list[dict[str, object]]]:
    """Map canonical field-coverage property paths to their schema nodes."""
    paths: dict[str, list[dict[str, object]]] = {}

    def add(path: str, node: dict[str, object]) -> None:
        paths.setdefault(path, []).append(node)

    def join(path: str, segment: str) -> str:
        if not path:
            return segment
        if segment.startswith("["):
            return path + segment
        return path + "." + segment

    def walk(node: object, path: str, stack: tuple[str, ...]) -> None:
        if not isinstance(node, dict):
            return
        ref = node.get("$ref")
        if isinstance(ref, str):
            if ref in stack:
                return
            target = _resolve_ref(ref, schema)
            if isinstance(target, dict):
                walk(target, path, stack + (ref,))
        properties = node.get("properties")
        if isinstance(properties, dict):
            for name, child in properties.items():
                child_path = join(path, str(name))
                if isinstance(child, dict):
                    add(child_path, child)
                    walk(child, child_path, stack)
        items = node.get("items")
        if isinstance(items, dict):
            walk(items, path + "[]", stack)
        prefix_items = node.get("prefixItems")
        if isinstance(prefix_items, list):
            for index, child in enumerate(prefix_items):
                if isinstance(child, dict):
                    walk(child, f"{path}[{index}]", stack)
        for keyword in ("oneOf", "anyOf", "allOf"):
            branches = node.get(keyword)
            if not isinstance(branches, list):
                continue
            for index, branch in enumerate(branches):
                if not isinstance(branch, dict):
                    continue
                title = branch.get("title")
                if keyword == "allOf":
                    if isinstance(title, str):
                        walk(branch, join(path, title), stack)
                    else:
                        walk(branch, path, stack)
                elif isinstance(title, str):
                    walk(branch, join(path, title), stack)
                elif isinstance(branch.get("$ref"), str):
                    ref = str(branch["$ref"])
                    name = ref.rsplit("/", 1)[-1]
                    walk(branch, join(path, name), stack)
                elif isinstance(branch.get("properties"), dict) and branch["properties"]:
                    walk(branch, join(path, f"{keyword}[{index}]"), stack)
                else:
                    walk(branch, path, stack)

    walk(schema, "", ())
    return paths


def parse_profiles(text: str, root: Path,
                   catalog_rows: list[dict[str, object]],
                   schemas: dict[str, dict[str, object]],
                   *, check_tree: bool = True,
                   prefix: str = "json-schema-profiles"
                   ) -> tuple[int | None, list[dict[str, object]], list[str]]:
    version: int | None = None
    rows: list[dict[str, object]] = []
    errors: list[str] = []
    seen_version = False
    seen_header = False
    seen_keys: set[tuple[str, str]] = set()
    catalog = {str(row["schema"]): row for row in catalog_rows}
    for number, raw in enumerate(text.splitlines(), start=1):
        if not seen_version:
            if raw.strip() == "":
                continue
            match = PROFILES_VERSION.fullmatch(raw)
            if match is None or int(match.group(1)) != 1:
                errors.append(
                    f"{prefix}:{number}: first non-empty line must be "
                    "'# schema_profiles 1'")
                return None, rows, errors
            version = int(match.group(1))
            seen_version = True
            continue
        if not seen_header:
            if raw.strip() == "":
                continue
            if raw != PROFILES_HEADER:
                errors.append(
                    f"{prefix}:{number}: header must be '{PROFILES_HEADER}'")
                return version, rows, errors
            seen_header = True
            continue
        if raw.strip() == "" or raw.startswith("#"):
            continue
        cells = raw.split("\t")
        if len(cells) != 5:
            errors.append(
                f"{prefix}:{number}: expected 5 tab-separated fields, got {len(cells)}")
            continue
        schema_id, profile, required, allow_empty, lowercase = cells
        row_errors: list[str] = []
        label = f"schema '{schema_id}' profile '{profile}'"
        for name, cell in (("schema", schema_id), ("profile", profile),
                           ("required", required), ("allow_empty", allow_empty),
                           ("lowercase", lowercase)):
            if cell == "":
                row_errors.append(f"{prefix}:{number}: {label}: {name} is required")
            elif cell != cell.strip():
                row_errors.append(
                    f"{prefix}:{number}: {label}: {name} has surrounding whitespace")
        catalog_row = catalog.get(schema_id)
        if schema_id and catalog_row is None:
            row_errors.append(
                f"{prefix}:{number}: {label}: unknown schema '{schema_id}'")
        elif catalog_row is not None and str(catalog_row["kind"]) != "config":
            row_errors.append(
                f"{prefix}:{number}: {label}: schema '{schema_id}' is not a config schema")
        if profile and PROFILE_NAME.fullmatch(profile) is None:
            row_errors.append(
                f"{prefix}:{number}: {label}: profile name must match ^[a-z][a-z0-9_]*$")
        elif profile and profile not in PROFILE_TOKENS:
            row_errors.append(
                f"{prefix}:{number}: {label}: unknown profile token '{profile}' "
                f"(expected {', '.join(sorted(PROFILE_TOKENS))})")
        if (schema_id, profile) in seen_keys:
            row_errors.append(
                f"{prefix}:{number}: {label}: duplicate (schema, profile) row")
        if required and required not in PROFILE_REQUIRED_MODES:
            row_errors.append(
                f"{prefix}:{number}: {label}: required '{required}' must be "
                "'enforced' or 'relaxed'")
        if profile == "partial" and required and required != "relaxed":
            row_errors.append(
                f"{prefix}:{number}: {label}: partial profile must be 'relaxed'")
        allow_tokens, allow_error = _profile_tokens(allow_empty)
        lower_tokens, lower_error = _profile_tokens(lowercase)
        if allow_error:
            row_errors.append(f"{prefix}:{number}: {label}: allow_empty: {allow_error}")
        if lower_error:
            row_errors.append(f"{prefix}:{number}: {label}: lowercase: {lower_error}")
        schema = schemas.get(schema_id)
        path_nodes = collect_property_nodes(schema) if isinstance(schema, dict) else {}
        for kind, tokens in (("allow_empty", allow_tokens), ("lowercase", lower_tokens)):
            for token in tokens:
                nodes = path_nodes.get(token)
                if not nodes:
                    row_errors.append(
                        f"{prefix}:{number}: {label}: {kind} path '{token}' is absent "
                        f"from schema '{schema_id}'")
                    continue
                for node in nodes:
                    effective = _effective_schema_node(schema or {}, node)
                    if effective is None:
                        continue
                    types = _node_type_set(effective)
                    if "string" not in types and "enum" not in effective:
                        row_errors.append(
                            f"{prefix}:{number}: {label}: {kind} path '{token}' must resolve "
                            "to a string-valued schema node")
                    if kind == "lowercase" and "enum" in effective:
                        enum_values = effective.get("enum")
                        if isinstance(enum_values, list) and any(
                                not isinstance(value, str) for value in enum_values):
                            row_errors.append(
                                f"{prefix}:{number}: {label}: lowercase path '{token}' "
                                "enum must be string-valued")
                    if kind == "allow_empty" and (
                            "string" not in types and "minLength" not in effective):
                        row_errors.append(
                            f"{prefix}:{number}: {label}: allow_empty path '{token}' must "
                            "resolve to a minLength-constrained string property")
        for message in row_errors:
            errors.append(message)
        if not row_errors:
            seen_keys.add((schema_id, profile))
            rows.append({
                "number": number,
                "schema": schema_id,
                "profile": profile,
                "required": required,
                "allow_empty": allow_tokens,
                "lowercase": lower_tokens,
            })
    if not seen_version:
        errors.append(f"{prefix}: missing '# schema_profiles 1' header")
    elif not seen_header:
        errors.append(f"{prefix}: missing profile header '{PROFILES_HEADER}'")
    else:
        for row in catalog_rows:
            schema_id = str(row["schema"])
            if str(row["kind"]) != "config":
                continue
            if (schema_id, "partial") not in seen_keys and not any(
                    str(item["schema"]) == schema_id and str(item["profile"]) == "partial"
                    for item in rows):
                errors.append(
                    f"{prefix}: config schema '{schema_id}' is missing mandatory "
                    "'partial' profile")
    return version, rows, errors


def load_profile_schemas(root: Path, catalog_rows: list[dict[str, object]]
                         ) -> tuple[dict[str, dict[str, object]], list[str]]:
    schemas: dict[str, dict[str, object]] = {}
    errors: list[str] = []
    for row in catalog_rows:
        schema_id = str(row["schema"])
        if str(row["kind"]) != "config":
            continue
        schema, schema_errors = load_checked_schema(root, row)
        if schema is None:
            errors.extend(schema_errors)
        elif schema_errors:
            errors.extend(f"schema '{schema_id}': {message}" for message in schema_errors)
        else:
            schemas[schema_id] = schema
    return schemas, errors


def load_profiles(root: Path, profiles_path: str | None,
                  catalog_rows: list[dict[str, object]],
                  schemas: dict[str, dict[str, object]] | None = None,
                  *, check_tree: bool = True
                  ) -> tuple[int | None, list[dict[str, object]], list[str]]:
    path = Path(profiles_path) if profiles_path else Path(DEFAULT_PROFILES)
    if not path.is_absolute():
        path = root / path
    try:
        text = path.read_text(encoding="utf-8")
    except OSError as error:
        return None, [], [f"json-schema-profiles: cannot read profiles {path}: {error}"]
    if schemas is None:
        schemas, load_errors = load_profile_schemas(root, catalog_rows)
        if load_errors:
            return None, [], load_errors
    return parse_profiles(text, root, catalog_rows, schemas, check_tree=check_tree)


# ---------------------------------------------------------------------------
# schema metadata and keyword validation


def _resolve_ref(ref: str, root: dict[str, object]) -> object | None:
    if not ref.startswith("#/"):
        return None
    node: object = root
    for part in ref[2:].split("/"):
        token = part.replace("~1", "/").replace("~0", "~")
        if isinstance(node, dict) and token in node:
            node = node[token]
        elif isinstance(node, list):
            try:
                node = node[int(token)]
            except (ValueError, IndexError):
                return None
        else:
            return None
    return node


def _validate_schema_node(node: object, root: dict[str, object], path: str,
                          errors: list[str], *, top: bool = False) -> None:
    if not isinstance(node, dict):
        errors.append(f"{path}: schema node must be an object")
        return
    for key in node:
        if key.startswith("x-nexigen-") and not (top and key == "x-nexigen-schema"):
            errors.append(f"{path}: unknown x-nexigen metadata '{key}'")
            continue
        if key not in ALLOWED_KEYWORDS:
            errors.append(f"{path}: unsupported JSON Schema keyword '{key}'")
    if top and "x-nexigen-schema" not in node:
        errors.append(f"{path}: missing x-nexigen-schema metadata")
    keyword = node.get("$ref")
    if keyword is not None:
        if not isinstance(keyword, str):
            errors.append(f"{path}.$ref: must be a string")
        elif not keyword.startswith("#/"):
            errors.append(f"{path}.$ref: only local '#/...' references are allowed, got '{keyword}'")
        elif _resolve_ref(keyword, root) is None:
            errors.append(f"{path}.$ref: unresolved local reference '{keyword}'")
    schema_type = node.get("type")
    if schema_type is not None:
        if isinstance(schema_type, str):
            if schema_type not in TYPES:
                errors.append(f"{path}.type: unknown type '{schema_type}'")
        elif isinstance(schema_type, list):
            if not schema_type or any(not isinstance(t, str) or t not in TYPES
                                      for t in schema_type):
                errors.append(f"{path}.type: invalid type list")
        else:
            errors.append(f"{path}.type: must be a string or array of strings")
    for key in ("properties", "$defs"):
        value = node.get(key)
        if value is not None:
            if not isinstance(value, dict):
                errors.append(f"{path}.{key}: must be an object")
            else:
                for name, child in value.items():
                    _validate_schema_node(child, root, f"{path}.{key}.{name}", errors)
    additional = node.get("additionalProperties")
    if additional is not None:
        if isinstance(additional, dict):
            _validate_schema_node(additional, root, f"{path}.additionalProperties", errors)
        elif not isinstance(additional, bool):
            errors.append(f"{path}.additionalProperties: must be boolean or a schema")
    items = node.get("items")
    if items is not None:
        if not isinstance(items, dict):
            errors.append(f"{path}.items: must be a schema object")
        else:
            _validate_schema_node(items, root, f"{path}.items", errors)
    prefix_items = node.get("prefixItems")
    if prefix_items is not None:
        if not isinstance(prefix_items, list) or not all(isinstance(x, dict) for x in prefix_items):
            errors.append(f"{path}.prefixItems: must be an array of schema objects")
        else:
            for index, child in enumerate(prefix_items):
                _validate_schema_node(child, root, f"{path}.prefixItems[{index}]", errors)
    for key in ("oneOf", "anyOf", "allOf"):
        branches = node.get(key)
        if branches is not None:
            if not isinstance(branches, list) or not all(isinstance(x, dict) for x in branches):
                errors.append(f"{path}.{key}: must be an array of schema objects")
            else:
                for index, child in enumerate(branches):
                    _validate_schema_node(child, root, f"{path}.{key}[{index}]", errors)
    required = node.get("required")
    if required is not None and (
        not isinstance(required, list) or any(not isinstance(x, str) for x in required)
    ):
        errors.append(f"{path}.required: must be an array of strings")
    enum = node.get("enum")
    if enum is not None and not isinstance(enum, list):
        errors.append(f"{path}.enum: must be an array")
    pattern = node.get("pattern")
    if pattern is not None:
        if not isinstance(pattern, str):
            errors.append(f"{path}.pattern: must be a string")
        else:
            try:
                re.compile(pattern)
            except re.error as error:
                errors.append(f"{path}.pattern: invalid regular expression: {error}")
    for key in ("minimum", "maximum", "minLength", "maxLength", "minItems", "maxItems"):
        value = node.get(key)
        if value is not None and (isinstance(value, bool) or not isinstance(value, (int, float))):
            errors.append(f"{path}.{key}: must be a number")


def validate_schema_document(schema: dict[str, object], row: dict[str, object],
                             root: Path) -> list[str]:
    errors: list[str] = []
    schema_id = str(row["schema"])
    schema_file = str(row["schema_file"])
    expected_id = ID_BASE + schema_file.removeprefix("schemas/")
    if schema.get("$schema") != DRAFT_2020_12:
        errors.append(
            f"schema '{schema_id}': $schema must be '{DRAFT_2020_12}'")
    if schema.get("$id") != expected_id:
        errors.append(
            f"schema '{schema_id}': $id must be '{expected_id}'")
    if schema.get("type") != "object":
        errors.append(f"schema '{schema_id}': root type must be 'object'")
    expected_marker = f"{schema_id}@{row['version_text']}"
    if schema.get("x-nexigen-schema") != expected_marker:
        errors.append(
            f"schema '{schema_id}': x-nexigen-schema must be '{expected_marker}', "
            f"got '{schema.get('x-nexigen-schema')}'")
    _validate_schema_node(schema, schema, "$", errors, top=True)
    return [f"schema file {schema_file}: {message}" for message in errors]


# ---------------------------------------------------------------------------
# built-in subset validator


class ValidationFailure:
    __slots__ = ("path", "keyword", "message")

    def __init__(self, path: str, keyword: str, message: str) -> None:
        self.path = path
        self.keyword = keyword
        self.message = message

    def __str__(self) -> str:
        return f"{self.path or '$'} [{self.keyword}]: {self.message}"


def _display_path(path: str) -> str:
    return path if path else "$"


def _json_type_matches(instance: object, expected: str) -> bool:
    if expected == "object":
        return isinstance(instance, dict)
    if expected == "array":
        return isinstance(instance, list)
    if expected == "string":
        return isinstance(instance, str)
    if expected == "boolean":
        return isinstance(instance, bool)
    if expected == "null":
        return instance is None
    if expected == "integer":
        return (isinstance(instance, int) and not isinstance(instance, bool)) or (
            isinstance(instance, float) and instance.is_integer())
    if expected == "number":
        return isinstance(instance, (int, float)) and not isinstance(instance, bool)
    return False


def _json_equal(left: object, right: object) -> bool:
    if isinstance(left, bool) != isinstance(right, bool):
        return False
    if isinstance(left, (int, float)) and isinstance(right, (int, float)):
        return left == right
    return left == right


def validate_instance(instance: object, schema: object, root: dict[str, object],
                      path: str = "", *, relax_required: bool = False,
                      allow_empty: frozenset[str] = frozenset()) -> list[ValidationFailure]:
    errors: list[ValidationFailure] = []
    if not isinstance(schema, dict):
        return [ValidationFailure(path, "schema", "schema must be an object")]
    ref = schema.get("$ref")
    if isinstance(ref, str):
        target = _resolve_ref(ref, root)
        if target is None:
            return [ValidationFailure(path, "$ref", f"unresolved reference '{ref}'")]
        errors.extend(validate_instance(instance, target, root, path,
                                        relax_required=relax_required,
                                        allow_empty=allow_empty))
    if "type" in schema:
        expected = schema["type"]
        types = [expected] if isinstance(expected, str) else list(expected)
        if not any(_json_type_matches(instance, item) for item in types):
            errors.append(ValidationFailure(
                path, "type", f"expected {'/'.join(types)}, got {type(instance).__name__}"))
            return errors
    if "const" in schema and not _json_equal(instance, schema["const"]):
        errors.append(ValidationFailure(
            path, "const", f"expected const {schema['const']!r}, got {instance!r}"))
    if "enum" in schema:
        if not any(_json_equal(instance, value) for value in schema["enum"]):
            errors.append(ValidationFailure(
                path, "enum", f"value {instance!r} not in enum"))
    if isinstance(instance, (int, float)) and not isinstance(instance, bool):
        if "minimum" in schema and instance < schema["minimum"]:
            errors.append(ValidationFailure(
                path, "minimum", f"{instance} < minimum {schema['minimum']}"))
        if "maximum" in schema and instance > schema["maximum"]:
            errors.append(ValidationFailure(
                path, "maximum", f"{instance} > maximum {schema['maximum']}"))
    if isinstance(instance, str):
        if ("minLength" in schema and path not in allow_empty
                and len(instance) < schema["minLength"]):
            errors.append(ValidationFailure(
                path, "minLength", f"length {len(instance)} < minLength {schema['minLength']}"))
        if "maxLength" in schema and len(instance) > schema["maxLength"]:
            errors.append(ValidationFailure(
                path, "maxLength", f"length {len(instance)} > maxLength {schema['maxLength']}"))
        if "pattern" in schema and re.search(schema["pattern"], instance) is None:
            errors.append(ValidationFailure(
                path, "pattern", f"value {instance!r} does not match pattern"))
    if isinstance(instance, list):
        if "minItems" in schema and len(instance) < schema["minItems"]:
            errors.append(ValidationFailure(
                path, "minItems", f"items {len(instance)} < minItems {schema['minItems']}"))
        if "maxItems" in schema and len(instance) > schema["maxItems"]:
            errors.append(ValidationFailure(
                path, "maxItems", f"items {len(instance)} > maxItems {schema['maxItems']}"))
        prefix = schema.get("prefixItems")
        start = 0
        if isinstance(prefix, list):
            for index, child in enumerate(prefix):
                if index < len(instance):
                    child_path = f"{path}[{index}]"
                    errors.extend(validate_instance(
                        instance[index], child, root, child_path,
                        relax_required=relax_required, allow_empty=allow_empty))
            start = len(prefix)
        items = schema.get("items")
        if isinstance(items, dict):
            for index in range(start, len(instance)):
                child_path = f"{path}[{index}]"
                errors.extend(validate_instance(
                    instance[index], items, root, child_path,
                    relax_required=relax_required, allow_empty=allow_empty))
    if isinstance(instance, dict):
        required = schema.get("required")
        if isinstance(required, list) and not relax_required:
            for key in required:
                if key not in instance:
                    errors.append(ValidationFailure(
                        path, "required", f"missing required property '{key}'"))
        properties = schema.get("properties")
        property_names = set(properties) if isinstance(properties, dict) else set()
        if isinstance(properties, dict):
            for key, child in properties.items():
                if key in instance:
                    child_path = key if not path else f"{path}.{key}"
                    errors.extend(validate_instance(
                        instance[key], child, root, child_path,
                        relax_required=relax_required, allow_empty=allow_empty))
        additional = schema.get("additionalProperties", True)
        if additional is False:
            for key in instance:
                if key not in property_names:
                    errors.append(ValidationFailure(
                        path, "additionalProperties",
                        f"additional property '{key}' is not allowed"))
        elif isinstance(additional, dict):
            for key, value in instance.items():
                if key not in property_names:
                    child_path = key if not path else f"{path}.{key}"
                    errors.extend(validate_instance(
                        value, additional, root, child_path,
                        relax_required=relax_required, allow_empty=allow_empty))
    for key in ("allOf",):
        branches = schema.get(key)
        if isinstance(branches, list):
            for child in branches:
                errors.extend(validate_instance(instance, child, root, path,
                                                relax_required=relax_required,
                                                allow_empty=allow_empty))
    for key in ("anyOf", "oneOf"):
        branches = schema.get(key)
        if not isinstance(branches, list):
            continue
        valid = 0
        for child in branches:
            if not validate_instance(instance, child, root, path,
                                     relax_required=relax_required,
                                     allow_empty=allow_empty):
                valid += 1
        if key == "anyOf":
            if valid == 0:
                errors.append(ValidationFailure(
                    path, "anyOf", "value does not match any branch"))
        elif valid != 1:
            errors.append(ValidationFailure(
                path, "oneOf", f"value matched {valid} branches (expected 1)"))
    return errors


def _profile_path_segments(path: str) -> list[tuple[str, list[int | None]]]:
    segments: list[tuple[str, list[int | None]]] = []
    for part in path.split("."):
        match = re.fullmatch(r"([^\[]*)((?:\[[0-9]*\])*)", part)
        if match is None:
            return []
        key = match.group(1)
        brackets = re.findall(r"\[([0-9]*)\]", match.group(2))
        indices: list[int | None] = [int(item) if item else None for item in brackets]
        segments.append((key, indices))
    return segments


def normalize_instance(instance: object, paths: list[str]) -> None:
    """Lowercase string values at declarative profile paths (in place)."""
    def normalize_brackets(value: object, brackets: list[int | None],
                           rest: list[tuple[str, list[int | None]]]) -> object:
        if not brackets:
            return normalize_value(value, rest)
        if not isinstance(value, list):
            return value
        spec = brackets[0]
        if spec is None:
            for position in range(len(value)):
                value[position] = normalize_brackets(value[position], brackets[1:], rest)
        elif spec < len(value):
            value[spec] = normalize_brackets(value[spec], brackets[1:], rest)
        return value

    def normalize_value(node: object, steps: list[tuple[str, list[int | None]]]) -> object:
        if not steps:
            return node.lower() if isinstance(node, str) else node
        key, brackets = steps[0]
        rest = steps[1:]
        if key:
            if not isinstance(node, dict) or key not in node:
                return node
            node[key] = normalize_brackets(node[key], brackets, rest)
            return node
        return normalize_brackets(node, brackets, rest)

    for path in paths:
        segments = _profile_path_segments(path)
        if segments and isinstance(instance, (dict, list)):
            normalize_value(instance, segments)


def validate_with_profile(instance: object, schema: dict[str, object],
                          root: dict[str, object],
                          profile: dict[str, object]) -> list[ValidationFailure]:
    paths = list(profile.get("lowercase", []))
    if paths and isinstance(instance, (dict, list)):
        normalize_instance(instance, paths)
    return validate_instance(
        instance, schema, root,
        relax_required=str(profile.get("required", "enforced")) == "relaxed",
        allow_empty=frozenset(str(item) for item in profile.get("allow_empty", [])))


# ---------------------------------------------------------------------------
# field-coverage property paths


def collect_property_paths(schema: dict[str, object]) -> list[str]:
    """Enumerate canonical property paths reachable from a schema root.

    Traversal follows ``properties``, ``items`` (``[]``), ``prefixItems``
    (``[n]``), local ``$ref``, and union branches. Titled union branches
    (``oneOf``/``anyOf``/``allOf``) contribute a ``<branch-title>.`` prefix;
    ``allOf`` merges into the surrounding object path.
    """
    paths: list[str] = []
    seen: set[str] = set()

    def add(path: str) -> None:
        if path not in seen:
            seen.add(path)
            paths.append(path)

    def join(path: str, segment: str) -> str:
        if not path:
            return segment
        if segment.startswith("["):
            return path + segment
        return path + "." + segment

    def walk(node: object, path: str, stack: tuple[str, ...]) -> None:
        if not isinstance(node, dict):
            return
        ref = node.get("$ref")
        if isinstance(ref, str):
            if ref in stack:
                return
            target = _resolve_ref(ref, schema)
            if isinstance(target, dict):
                walk(target, path, stack + (ref,))
        properties = node.get("properties")
        if isinstance(properties, dict):
            for name, child in properties.items():
                child_path = join(path, str(name))
                add(child_path)
                if isinstance(child, dict):
                    walk(child, child_path, stack)
        items = node.get("items")
        if isinstance(items, dict):
            walk(items, path + "[]", stack)
        prefix_items = node.get("prefixItems")
        if isinstance(prefix_items, list):
            for index, child in enumerate(prefix_items):
                if isinstance(child, dict):
                    walk(child, f"{path}[{index}]", stack)
        for keyword in ("oneOf", "anyOf", "allOf"):
            branches = node.get(keyword)
            if not isinstance(branches, list):
                continue
            for index, branch in enumerate(branches):
                if not isinstance(branch, dict):
                    continue
                title = branch.get("title")
                if keyword == "allOf":
                    if isinstance(title, str):
                        walk(branch, join(path, title), stack)
                    else:
                        walk(branch, path, stack)
                elif isinstance(title, str):
                    walk(branch, join(path, title), stack)
                elif isinstance(branch.get("$ref"), str):
                    ref = str(branch["$ref"])
                    name = ref.rsplit("/", 1)[-1]
                    walk(branch, join(path, name), stack)
                elif isinstance(branch.get("properties"), dict) and branch["properties"]:
                    walk(branch, join(path, f"{keyword}[{index}]"), stack)
                else:
                    walk(branch, path, stack)

    walk(schema, "", ())
    return paths


def collect_property_pointers(schema: dict[str, object]) -> dict[str, list[str]]:
    """Map canonical field-coverage property paths to JSON pointers in schema."""
    pointers: dict[str, list[str]] = {}

    def escape(token: str) -> str:
        return token.replace("~", "~0").replace("/", "~1")

    def add(path: str, pointer: str) -> None:
        pointers.setdefault(path, [])
        if pointer not in pointers[path]:
            pointers[path].append(pointer)

    def join(path: str, segment: str) -> str:
        if not path:
            return segment
        if segment.startswith("["):
            return path + segment
        return path + "." + segment

    def walk(node: object, path: str, pointer: str, stack: tuple[str, ...]) -> None:
        if not isinstance(node, dict):
            return
        ref = node.get("$ref")
        if isinstance(ref, str):
            if ref in stack:
                return
            target = _resolve_ref(ref, schema)
            if isinstance(target, dict):
                walk(target, path, ref[1:] if ref.startswith("#") else ref,
                     stack + (ref,))
        properties = node.get("properties")
        if isinstance(properties, dict):
            for name, child in properties.items():
                child_path = join(path, str(name))
                child_pointer = pointer + "/properties/" + escape(str(name))
                add(child_path, child_pointer)
                if isinstance(child, dict):
                    walk(child, child_path, child_pointer, stack)
        items = node.get("items")
        if isinstance(items, dict):
            walk(items, path + "[]", pointer + "/items", stack)
        prefix_items = node.get("prefixItems")
        if isinstance(prefix_items, list):
            for index, child in enumerate(prefix_items):
                if isinstance(child, dict):
                    walk(child, f"{path}[{index}]",
                         pointer + f"/prefixItems/{index}", stack)
        for keyword in ("oneOf", "anyOf", "allOf"):
            branches = node.get(keyword)
            if not isinstance(branches, list):
                continue
            for index, branch in enumerate(branches):
                if not isinstance(branch, dict):
                    continue
                branch_pointer = pointer + f"/{keyword}/{index}"
                title = branch.get("title")
                if keyword == "allOf":
                    if isinstance(title, str):
                        walk(branch, join(path, title), branch_pointer, stack)
                    else:
                        walk(branch, path, branch_pointer, stack)
                elif isinstance(title, str):
                    walk(branch, join(path, title), branch_pointer, stack)
                elif isinstance(branch.get("$ref"), str):
                    ref = str(branch["$ref"])
                    name = ref.rsplit("/", 1)[-1]
                    walk(branch, join(path, name), branch_pointer, stack)
                elif isinstance(branch.get("properties"), dict) and branch["properties"]:
                    walk(branch, join(path, f"{keyword}[{index}]"), branch_pointer, stack)
                else:
                    walk(branch, path, branch_pointer, stack)

    walk(schema, "", "", ())
    return pointers


# ---------------------------------------------------------------------------
# examples


def validate_examples(root: Path, row: dict[str, object],
                      schema: dict[str, object]) -> tuple[list[str], int, int]:
    errors: list[str] = []
    schema_id = str(row["schema"])
    base = root / "schemas" / "examples" / schema_id
    valid_dir = base / "valid"
    invalid_dir = base / "invalid"
    valid_count = 0
    invalid_count = 0
    for kind, directory in (("valid", valid_dir), ("invalid", invalid_dir)):
        if not directory.is_dir():
            errors.append(
                f"schema '{schema_id}': missing examples directory "
                f"{directory.relative_to(root).as_posix()}")
            continue
        files = sorted(p for p in directory.glob("*.json")
                       if not p.name.endswith(".expect.json"))
        if not files:
            errors.append(
                f"schema '{schema_id}': no {kind} examples in "
                f"{directory.relative_to(root).as_posix()}")
        for path in files:
            relative = path.relative_to(root).as_posix()
            try:
                instance = json.loads(path.read_text(encoding="utf-8"))
            except (OSError, json.JSONDecodeError) as error:
                errors.append(f"{relative}: invalid JSON: {error}")
                continue
            failures = validate_instance(instance, schema, schema)
            if kind == "valid":
                valid_count += 1
                if failures:
                    first = failures[0]
                    errors.append(
                        f"schema '{schema_id}': valid example {relative} failed at "
                        f"{_display_path(first.path)} [{first.keyword}]: {first.message}")
            else:
                invalid_count += 1
                if not failures:
                    errors.append(
                        f"schema '{schema_id}': invalid example {relative} was accepted")
                    continue
                expect_path = path.with_suffix(".expect.json")
                if expect_path.is_file():
                    try:
                        expectation = json.loads(expect_path.read_text(encoding="utf-8"))
                    except (OSError, json.JSONDecodeError) as error:
                        errors.append(f"{relative}: invalid expect metadata: {error}")
                        continue
                    if not isinstance(expectation, dict):
                        errors.append(f"{relative}: expect metadata must be an object")
                        continue
                    want_path = expectation.get("path")
                    want_keyword = expectation.get("keyword")
                    matched = [
                        failure for failure in failures
                        if (want_path is None or _display_path(failure.path) == want_path)
                        and (want_keyword is None or failure.keyword == want_keyword)
                    ]
                    if not matched:
                        actual = "; ".join(str(failure) for failure in failures[:3])
                        errors.append(
                            f"schema '{schema_id}': invalid example {relative} did not fail "
                            f"at expected path={want_path!r} keyword={want_keyword!r}; "
                            f"actual: {actual}")
    return errors, valid_count, invalid_count


# ---------------------------------------------------------------------------
# platform contract synchronization


def _read_contract_rows(path: Path) -> tuple[list[dict[str, object]], list[str]]:
    try:
        text = path.read_text(encoding="utf-8")
    except OSError as error:
        return [], [f"{DEFAULT_CONTRACTS}: cannot read platform-contracts registry: {error}"]
    rows: list[dict[str, object]] = []
    errors: list[str] = []
    content_seen = False
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw.strip() == "" or (header_seen and raw.startswith("#")):
            continue
        if not content_seen:
            content_seen = True
            if raw != CONTRACTS_HEADER:
                errors.append(
                    f"{DEFAULT_CONTRACTS}:{number}: header must be '{CONTRACTS_HEADER}'")
                return rows, errors
            header_seen = True
            continue
        cells = raw.split("\t")
        if len(cells) != 7:
            errors.append(
                f"{DEFAULT_CONTRACTS}:{number}: expected 7 tab-separated fields, "
                f"got {len(cells)}")
            continue
        contract, owner, kind, version, source, marker, adr = cells
        rows.append({
            "number": number,
            "contract": contract,
            "owner": owner,
            "kind": kind,
            "version": version,
            "source": source,
            "marker": marker,
            "adr": adr,
        })
    if not content_seen:
        errors.append(f"{DEFAULT_CONTRACTS}: missing platform contracts header")
    return rows, errors


def check_platform_contract(root: Path, registry: Path, schemas_version: int,
                            rows: list[dict[str, object]]
                            ) -> tuple[list[str], list[str]]:
    errors: list[str] = []
    migration: list[str] = []
    contracts, parse_errors = _read_contract_rows(root / DEFAULT_CONTRACTS)
    errors.extend(parse_errors)
    if parse_errors and not contracts:
        return errors, migration
    try:
        registry_relative = registry.relative_to(root).as_posix()
    except ValueError:
        registry_relative = DEFAULT_REGISTRY
    matches = [row for row in contracts if row["contract"] == CATALOG_CONTRACT]
    if not matches:
        errors.append(
            f"{DEFAULT_CONTRACTS}: missing '{CATALOG_CONTRACT}' row")
    elif len(matches) > 1:
        errors.append(
            f"{DEFAULT_CONTRACTS}: duplicate '{CATALOG_CONTRACT}' rows at lines "
            f"{', '.join(str(row['number']) for row in matches)}")
    else:
        row = matches[0]
        prefix = f"{DEFAULT_CONTRACTS}:{row['number']}: {CATALOG_CONTRACT} row"
        if row["kind"] != CATALOG_CONTRACT_KIND:
            errors.append(
                f"{prefix}: kind '{row['kind']}' must be '{CATALOG_CONTRACT_KIND}'")
        if row["version"] != str(schemas_version):
            errors.append(
                f"{prefix}: version '{row['version']}' does not match "
                f"schemas_version {schemas_version}")
        if row["source"] != registry_relative:
            errors.append(
                f"{prefix}: source '{row['source']}' must be '{registry_relative}'")
        expected_marker = f"schemas_version {schemas_version}"
        if row["marker"] != expected_marker:
            errors.append(
                f"{prefix}: marker '{row['marker']}' does not match "
                f"'{expected_marker}'")
        if row["adr"] != CATALOG_CONTRACT_ADR:
            errors.append(
                f"{prefix}: adr '{row['adr']}' must be '{CATALOG_CONTRACT_ADR}'")
    by_id = {str(row["schema"]): row for row in rows}
    for row in contracts:
        if row["contract"] == CATALOG_CONTRACT:
            continue
        if row["kind"] == "json-schema":
            schema_id = str(row["contract"])
            registered = by_id.get(schema_id)
            if registered is None:
                migration.append(
                    f"{schema_id} (row {row['number']}, version {row['version']})")
            elif str(row["version"]) != str(registered["version"]):
                errors.append(
                    f"{DEFAULT_CONTRACTS}:{row['number']}: json-schema row '{schema_id}' "
                    f"version '{row['version']}' does not match catalog version "
                    f"{registered['version']}")
    return errors, migration


# ---------------------------------------------------------------------------
# structural compatibility


def _branch_key(branch: object) -> tuple[str, str]:
    if isinstance(branch, dict):
        properties = branch.get("properties")
        if isinstance(properties, dict):
            literal = [key for key, value in properties.items()
                       if isinstance(value, dict) and "const" in value]
            if len(literal) == 1:
                key = literal[0]
                return (f"const:{key}", repr(properties[key]["const"]))
        title = branch.get("title")
        if isinstance(title, str):
            return ("title", title)
    return ("canonical", json.dumps(branch, sort_keys=True, separators=(",", ":")))


def diff_schema(base: object, current: object, status: str,
                path: str = "root") -> list[str]:
    breaking: list[str] = []
    if not isinstance(base, dict) or not isinstance(current, dict):
        if base != current:
            breaking.append(f"{path}: schema shape changed")
        return breaking
    for key in base:
        if key in ANNOTATIONS or key in METADATA:
            continue
        if key not in current:
            if key in ("$ref", "type", "const"):
                breaking.append(f"{path}: '{key}' removed")
            elif key == "properties":
                props = base.get("properties")
                if isinstance(props, dict):
                    for name in props:
                        breaking.append(f"{path}: property '{name}' removed or renamed")
            elif key == "enum":
                pass  # dropping the enum constraint is a compatible relaxation
            elif key == "pattern":
                pass
            elif key in ("minimum", "minLength", "minItems"):
                pass  # removing a lower bound relaxes the constraint
            elif key in ("maximum", "maxLength", "maxItems"):
                pass
            elif key == "required":
                pass
            elif key == "$defs":
                defs = base.get("$defs")
                if isinstance(defs, dict):
                    for name in defs:
                        breaking.append(f"{path}: definition '{name}' removed")
            elif key in ("oneOf", "anyOf"):
                pass  # removing the entire union keyword is a widening
            elif key == "allOf":
                pass
            elif key == "additionalProperties":
                pass
            elif key == "items":
                pass
            elif key == "prefixItems":
                pass
            continue
    for key, base_value in base.items():
        if key in ANNOTATIONS or key in METADATA:
            continue
        current_value = current.get(key)
        if key == "$ref":
            if base_value != current_value:
                breaking.append(
                    f"{path}: $ref changed from {base_value!r} to {current_value!r}")
        elif key == "type":
            if base_value != current_value:
                breaking.append(
                    f"{path}: type changed from {base_value!r} to {current_value!r}")
        elif key == "properties":
            base_props = base_value if isinstance(base_value, dict) else {}
            current_props = current_value if isinstance(current_value, dict) else {}
            for name, base_child in base_props.items():
                child_path = f"{path}.properties.{name}"
                if name not in current_props:
                    breaking.append(
                        f"{path}: property '{name}' removed or renamed ({child_path})")
                else:
                    breaking.extend(diff_schema(
                        base_child, current_props[name], status, child_path))
        elif key == "required":
            base_required = set(base_value) if isinstance(base_value, list) else set()
            current_required = (set(current_value)
                                if isinstance(current_value, list) else set())
            for name in sorted(current_required - base_required):
                breaking.append(f"{path}: new required property '{name}'")
        elif key == "enum":
            if base_value is None or current_value is None:
                if base_value is None and isinstance(current_value, list):
                    breaking.append(f"{path}: enum constraint added")
            elif isinstance(base_value, list) and isinstance(current_value, list):
                for value in base_value:
                    if not any(_json_equal(value, item) for item in current_value):
                        breaking.append(
                            f"{path}: enum value {value!r} removed")
                if status == "stable":
                    for value in current_value:
                        if not any(_json_equal(value, item) for item in base_value):
                            breaking.append(
                                f"{path}: enum value {value!r} added on stable schema")
            elif base_value != current_value:
                breaking.append(f"{path}: enum changed")
        elif key == "const":
            if "const" in current:
                if not _json_equal(base_value, current["const"]):
                    breaking.append(
                        f"{path}: const changed from {base_value!r} to {current['const']!r}")
            else:
                breaking.append(f"{path}: const removed")
        elif key in ("minimum", "minLength", "minItems"):
            if current_value is not None:
                if not isinstance(current_value, (int, float)):
                    continue
                if base_value is None:
                    breaking.append(
                        f"{path}: {key} constraint added ({current_value})")
                elif current_value > base_value:
                    breaking.append(
                        f"{path}: {key} tightened from {base_value} to {current_value}")
        elif key in ("maximum", "maxLength", "maxItems"):
            if current_value is not None:
                if not isinstance(current_value, (int, float)):
                    continue
                if base_value is None:
                    breaking.append(
                        f"{path}: {key} constraint added ({current_value})")
                elif current_value < base_value:
                    breaking.append(
                        f"{path}: {key} tightened from {base_value} to {current_value}")
        elif key == "pattern":
            if base_value != current_value:
                if base_value is None:
                    breaking.append(f"{path}: pattern constraint added")
                elif current_value is not None:
                    breaking.append(
                        f"{path}: pattern changed from {base_value!r} to {current_value!r}")
        elif key == "additionalProperties":
            if base_value is True and current_value is False:
                breaking.append(f"{path}: additionalProperties switched to false")
            elif isinstance(base_value, dict) and isinstance(current_value, dict):
                breaking.extend(diff_schema(
                    base_value, current_value, status,
                    f"{path}.additionalProperties"))
            elif base_value is True and isinstance(current_value, dict):
                breaking.append(f"{path}: additionalProperties constraint tightened")
            elif isinstance(base_value, dict) and current_value is False:
                breaking.append(f"{path}: additionalProperties switched to false")
            elif base_value is False and current_value is True:
                pass  # widening
        elif key == "items":
            if isinstance(base_value, dict):
                if isinstance(current_value, dict):
                    breaking.extend(diff_schema(
                        base_value, current_value, status, f"{path}.items"))
                elif current_value is None:
                    pass
            elif isinstance(current_value, dict):
                breaking.append(f"{path}: items constraint added")
        elif key == "prefixItems":
            base_items = base_value if isinstance(base_value, list) else []
            current_items = current_value if isinstance(current_value, list) else []
            for index, base_child in enumerate(base_items):
                child_path = f"{path}.prefixItems[{index}]"
                if index >= len(current_items):
                    pass  # dropping a positional constraint is a relaxation
                else:
                    breaking.extend(diff_schema(
                        base_child, current_items[index], status, child_path))
            if len(current_items) > len(base_items):
                breaking.append(f"{path}: prefixItems constraint added")
        elif key in ("oneOf", "anyOf"):
            base_branches = base_value if isinstance(base_value, list) else []
            current_branches = current_value if isinstance(current_value, list) else []
            current_map = {_branch_key(branch): branch for branch in current_branches}
            for base_branch in base_branches:
                branch_key = _branch_key(base_branch)
                if branch_key not in current_map:
                    breaking.append(
                        f"{path}: {key} branch '{branch_key[1]}' removed or narrowed")
                else:
                    breaking.extend(diff_schema(
                        base_branch, current_map[branch_key], status,
                        f"{path}.{key}[{branch_key[1]}]"))
        elif key == "allOf":
            base_branches = base_value if isinstance(base_value, list) else []
            current_branches = current_value if isinstance(current_value, list) else []
            if len(current_branches) > len(base_branches):
                breaking.append(f"{path}: allOf constraint added")
            for index, base_child in enumerate(base_branches):
                if index < len(current_branches):
                    breaking.extend(diff_schema(
                        base_child, current_branches[index], status,
                        f"{path}.allOf[{index}]"))
        elif key == "$defs":
            base_defs = base_value if isinstance(base_value, dict) else {}
            current_defs = current_value if isinstance(current_value, dict) else {}
            for name, base_child in base_defs.items():
                child_path = f"{path}.$defs.{name}"
                if name not in current_defs:
                    breaking.append(f"{child_path}: definition removed")
                else:
                    breaking.extend(diff_schema(
                        base_child, current_defs[name], status, child_path))
    # Keywords added in current that were absent in base.
    for key, current_value in current.items():
        if key in base or key in ANNOTATIONS or key in METADATA:
            continue
        if key in ("required", "minimum", "maximum", "minLength", "maxLength",
                   "minItems", "maxItems", "pattern", "const", "enum"):
            # Processed above only when the keyword exists in base; handle additions.
            if key in ("minimum", "minLength", "minItems", "maximum", "maxLength",
                       "maxItems", "pattern", "const") and current_value is not None:
                if key == "const":
                    breaking.append(f"{path}: const added ({current_value!r})")
                elif key == "pattern":
                    breaking.append(f"{path}: pattern constraint added")
                else:
                    breaking.append(
                        f"{path}: {key} constraint added ({current_value})")
            elif key == "enum" and isinstance(current_value, list):
                breaking.append(f"{path}: enum constraint added")
            elif key == "required" and isinstance(current_value, list):
                for name in current_value:
                    breaking.append(f"{path}: new required property '{name}'")
        elif key == "additionalProperties":
            if current_value is False:
                breaking.append(f"{path}: additionalProperties switched to false")
            elif isinstance(current_value, dict):
                breaking.append(f"{path}: additionalProperties constraint added")
        elif key == "items" and isinstance(current_value, dict):
            breaking.append(f"{path}: items constraint added")
        elif key == "prefixItems" and isinstance(current_value, list) and current_value:
            for index in range(len(current_value)):
                breaking.append(f"{path}: prefixItems[{index}] constraint added")
        elif key in ("allOf",) and isinstance(current_value, list) and current_value:
            breaking.append(f"{path}: allOf constraint added")
    return breaking


def load_baseline(root: Path, baseline_path: str | None, git_ref: str,
                  registry: Path) -> tuple[int | None, list[dict[str, object]],
                                          Path | None] | None:
    try:
        registry_relative = registry.relative_to(root).as_posix()
    except ValueError:
        registry_relative = DEFAULT_REGISTRY
    if baseline_path:
        path = Path(baseline_path)
        if not path.is_absolute():
            path = root / path
        baseline_dir: Path | None = None
        if path.is_dir():
            baseline_dir = path
            catalog_path = path / registry_relative
        else:
            catalog_path = path
        try:
            text = catalog_path.read_text(encoding="utf-8")
        except OSError as error:
            raise UsageError(f"cannot read baseline {catalog_path}: {error}") from error
        version, rows, errors = parse_catalog(
            text, root, check_tree=False, prefix="baseline")
        if errors:
            raise UsageError("invalid baseline: " + "; ".join(errors))
        return version, rows, baseline_dir
    try:
        result = subprocess.run(
            ["git", "-C", str(root), "show", f"{git_ref}:{registry_relative}"],
            capture_output=True, text=True)
    except OSError:
        return None
    if result.returncode != 0:
        return None
    version, rows, errors = parse_catalog(
        result.stdout, root, check_tree=False, prefix="baseline")
    if errors:
        return None
    return version, rows, None


def load_baseline_schema(root: Path, git_ref: str, row: dict[str, object],
                         baseline_dir: Path | None) -> dict[str, object] | None:
    schema_file = str(row["schema_file"])
    if baseline_dir is not None:
        path = baseline_dir / schema_file
        try:
            text = path.read_text(encoding="utf-8")
        except OSError:
            return None
    else:
        try:
            result = subprocess.run(
                ["git", "-C", str(root), "show", f"{git_ref}:{schema_file}"],
                capture_output=True, text=True)
        except OSError:
            return None
        if result.returncode != 0:
            return None
        text = result.stdout
    try:
        parsed = json.loads(text)
    except json.JSONDecodeError:
        return None
    return parsed if isinstance(parsed, dict) else None


def compare_baseline(root: Path, registry: Path, git_ref: str,
                     schemas_version: int, rows: list[dict[str, object]],
                     baseline_path: str | None,
                     current_schemas: dict[str, dict[str, object]]
                     ) -> tuple[list[str], list[str], list[str]]:
    loaded = load_baseline(root, baseline_path, git_ref, registry)
    compatibility: list[str] = []
    if loaded is None:
        return [], [], compatibility
    baseline_version, baseline_rows, baseline_dir = loaded
    errors: list[str] = []
    if baseline_version is not None and schemas_version < baseline_version:
        errors.append(
            f"schemas_version decreased from baseline {baseline_version} "
            f"to {schemas_version}")
    current_by_id = {str(row["schema"]): row for row in rows}
    baseline_ids = {str(row["schema"]) for row in baseline_rows}
    for base in baseline_rows:
        schema_id = str(base["schema"])
        current = current_by_id.get(schema_id)
        if current is None:
            errors.append(
                f"schema '{schema_id}' removed from catalog "
                f"(baseline version {base['version']})")
            continue
        base_version = int(base["version"])
        current_version = int(current["version"])
        if current_version < base_version:
            errors.append(
                f"schema '{schema_id}' version decreased from baseline "
                f"{base_version} to {current_version}")
        meta_changed = []
        for field in ("owner", "schema_file", "kind", "consumers", "status"):
            if base[field] != current[field]:
                meta_changed.append(
                    f"{field} '{base[field]}' -> '{current[field]}'")
        base_schema = load_baseline_schema(root, git_ref, base, baseline_dir)
        current_schema = current_schemas.get(schema_id)
        breaking: list[str] = []
        if (base_schema is not None and current_schema is not None):
            breaking = diff_schema(base_schema, current_schema, str(current["status"]))
        if meta_changed or breaking:
            if current_version <= base_version:
                if meta_changed:
                    errors.append(
                        f"schema '{schema_id}' changed metadata "
                        f"({', '.join(meta_changed)}) without increasing version "
                        f"above baseline {base_version} (current {current_version})")
                if breaking:
                    errors.append(
                        f"schema '{schema_id}' has breaking change(s) "
                        f"({'; '.join(breaking)}) without increasing version above "
                        f"baseline {base_version} (current {current_version})")
            if current["adr"] == base["adr"]:
                errors.append(
                    f"schema '{schema_id}' requires a new accepted ADR different "
                    f"from baseline '{base['adr']}' naming schema '{schema_id}' "
                    f"and json-schema-contracts")
            elif current_version > base_version:
                compatibility.append(f"schema '{schema_id}' breaking-versioned")
            else:
                compatibility.append(f"schema '{schema_id}' compatible")
        elif current_version > base_version:
            compatibility.append(
                f"schema '{schema_id}' version-bumped {base_version}->{current_version}")
        elif base_schema is not None and current_schema is not None and base_schema != current_schema:
            compatibility.append(f"schema '{schema_id}' compatible")
        else:
            compatibility.append(f"schema '{schema_id}' unchanged")
    for current in rows:
        schema_id = str(current["schema"])
        if schema_id not in baseline_ids:
            compatibility.append(f"schema '{schema_id}' new")
    return errors, compatibility, []

def load_checked_schema(root: Path, row: dict[str, object]) -> tuple[dict[str, object] | None, list[str]]:
    """Parse one catalog row's schema file and validate its metadata."""
    schema_id = str(row["schema"])
    schema_path = root / str(row["schema_file"])
    try:
        schema = json.loads(schema_path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        return None, [f"schema '{schema_id}': cannot parse {row['schema_file']}: {error}"]
    if not isinstance(schema, dict):
        return None, [f"schema '{schema_id}': root must be a JSON object"]
    return schema, validate_schema_document(schema, row, root)


def discover_examples(root: Path, schema_id: str) -> tuple[list[Path], list[Path]]:
    """Return sorted valid and invalid golden example files for one schema."""
    base = root / "schemas" / "examples" / schema_id
    valid = sorted(p for p in (base / "valid").glob("*.json")
                   if not p.name.endswith(".expect.json")) if (base / "valid").is_dir() else []
    invalid = sorted(p for p in (base / "invalid").glob("*.json")
                     if not p.name.endswith(".expect.json")) if (base / "invalid").is_dir() else []
    return valid, invalid

