#!/usr/bin/env python3
"""Generate deterministic build-tree-only C++ JSON schema contract descriptors (ADR 0109).

Reads `quality/json-schemas.tsv` and every registered schema through the shared
stdlib-only engine `cmake/json_schema_engine.py`, validates the complete input
before touching any output, and emits:

* `tools/json-contracts/include/nexigen/tools/contracts/generated_json_schema_descriptors.hpp`
* `tools/json-contracts/generated/json_schema_descriptors.tsv`

The generated header carries normalized descriptor tables in
`nexigen::tools::contracts` for types, properties, required names,
additionalProperties bool/schema, enum/const literals, unions, local `$ref`,
bounds, lengths, patterns, arrays/prefixItems and local definitions. The
manifest carries one row per schema with a deterministic SHA-256 over the
canonical schema file bytes plus the normalized descriptor JSON.

Output is deterministic: no timestamps, host paths or pointers. Malformed
schemas, unsupported keywords or non-local refs fail before any write.

Usage:
  generate_json_schema_contracts.py [--root DIR] [--write|--check] [--report]

Exit codes: 0 clean, 1 violation, 2 usage or read error.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from json_schema_engine import (  # noqa: E402
    DEFAULT_PROFILES,
    DEFAULT_REGISTRY,
    UsageError,
    _resolve_ref,
    collect_property_pointers,
    load_checked_schema,
    load_profile_schemas,
    parse_catalog,
    parse_profiles,
)

HEADER_PATH = (
    "tools/json-contracts/include/nexigen/tools/contracts/"
    "generated_json_schema_descriptors.hpp"
)
MANIFEST_PATH = "tools/json-contracts/generated/json_schema_descriptors.tsv"
MANIFEST_VERSION_HEADER = "# json_descriptors 1"
MANIFEST_HEADER = (
    "# schema\tversion\tkind\tnodes\tfields\trequired\texamples_sha256"
)
PRODUCTION_MANIFEST_PATH = (
    "tools/json-contracts/generated/json_schema_production_descriptors.tsv"
)
PRODUCTION_MANIFEST_VERSION_HEADER = "# production_descriptors 3"
PRODUCTION_MANIFEST_HEADER = (
    "# owner\tschema\tversion\tprofile\theader\tsource\tvalidator_symbol\t"
    "normalizer_symbol\tnodes\tfields\trequired\tsha256"
)
PRODUCTION_MANIFEST_FIELDS = 12
PROFILE_REGISTRY_COLUMNS = 5
PRODUCTION_HEADER_BASENAME = "generated/json_schema_validation.hpp"
PRODUCTION_UNIT_BASENAME = "generated/json_schema_validation.cpp"
PRODUCTION_HEADER_INCLUDE = '#include "json_schema_validation.hpp"'
PRODUCTION_SHARED_RUNTIME_INCLUDE = "#include <nexigen/core/json_field.hpp>"
PRODUCTION_SHARED_RUNTIME_ALIAS = (
    "using ValidationFailure = "
    "::nexigen::core::detail::json_schema::ValidationFailure;")
PRODUCTION_ENGINE_TOKENS = (
    "validate_node(",
    "PathBuffer",
    "struct ValidationFailure {",
    "struct SchemaDescriptor {",
    "struct NodeDescriptor {",
    "inline bool validate_descriptor(",
    "kMaxRefDepth",
)
PRODUCTION_HEADER_FORBIDDEN_TOKENS = (
    "kStrings_",
    "kLiterals_",
    "kEnumLiterals_",
    "kProperties_",
    "kRequired_",
    "kNodeLists_",
    "kNodes_",
    "kSchema_",
    "constexpr",
    "// node:",
    "// property:",
    "validate_descriptor(",
    "normalize_lowercase_path(",
    "namespace detail",
    "noexcept {",
) + PRODUCTION_ENGINE_TOKENS
MAX_PRODUCTION_HEADER_LINES = 800
MAX_PRODUCTION_UNIT_LINES = 8000
NO_INDEX = 0xFFFFFFFF

TYPE_BITS = {
    "object": 1,
    "array": 2,
    "string": 4,
    "integer": 8,
    "number": 16,
    "boolean": 32,
    "null": 64,
}
FLAG_HAS_CONST = 1 << 0
FLAG_HAS_ENUM = 1 << 1
FLAG_HAS_MINIMUM = 1 << 2
FLAG_HAS_MAXIMUM = 1 << 3
FLAG_HAS_MIN_LENGTH = 1 << 4
FLAG_HAS_MAX_LENGTH = 1 << 5
FLAG_HAS_PATTERN = 1 << 6
FLAG_HAS_MIN_ITEMS = 1 << 7
FLAG_HAS_MAX_ITEMS = 1 << 8
FLAG_HAS_REF = 1 << 9
FLAG_HAS_ITEMS = 1 << 10

LITERAL_NULL = 0
LITERAL_BOOL = 1
LITERAL_INTEGER = 2
LITERAL_NUMBER = 3
LITERAL_STRING = 4

HEADER_SECTION = re.compile(
    r"^// ---- schema: ([a-z0-9-]+)@([0-9]+) ----$", re.MULTILINE)


def _escape_pointer(token: str) -> str:
    return token.replace("~", "~0").replace("/", "~1")


def _pointer_children(pointer: str, name: str) -> str:
    return pointer + "/" + _escape_pointer(name)


def _schema_children(node: dict[str, object], pointer: str
                     ) -> list[tuple[str, dict[str, object]]]:
    children: list[tuple[str, dict[str, object]]] = []
    properties = node.get("properties")
    if isinstance(properties, dict):
        for name, child in properties.items():
            if isinstance(child, dict):
                children.append((pointer + "/properties/" + _escape_pointer(name), child))
    additional = node.get("additionalProperties")
    if isinstance(additional, dict):
        children.append((pointer + "/additionalProperties", additional))
    items = node.get("items")
    if isinstance(items, dict):
        children.append((pointer + "/items", items))
    for key in ("prefixItems", "oneOf", "anyOf", "allOf"):
        branches = node.get(key)
        if isinstance(branches, list):
            for index, child in enumerate(branches):
                if isinstance(child, dict):
                    children.append((pointer + f"/{key}/{index}", child))
    defs = node.get("$defs")
    if isinstance(defs, dict):
        for name, child in defs.items():
            if isinstance(child, dict):
                children.append((pointer + "/$defs/" + _escape_pointer(name), child))
    return children


def _collect_nodes(node: dict[str, object], pointer: str,
                   ordered: list[tuple[str, dict[str, object]]]) -> None:
    ordered.append((pointer, node))
    for child_pointer, child in _schema_children(node, pointer):
        _collect_nodes(child, child_pointer, ordered)


class LiteralEncoder:
    def __init__(self, schema_id: str, schema_file: str, path: str) -> None:
        self.schema_id = schema_id
        self.schema_file = schema_file
        self.path = path
        self.strings: list[str] = []
        self.literals: list[dict[str, object]] = []

    def string(self, value: str) -> int:
        self.strings.append(value)
        return len(self.strings) - 1

    def literal(self, value: object, keyword: str) -> int:
        if value is None:
            entry = {"kind": LITERAL_NULL, "bool": False, "int": 0,
                     "number": 0.0, "string": NO_INDEX}
        elif isinstance(value, bool):
            entry = {"kind": LITERAL_BOOL, "bool": value, "int": 0,
                     "number": 0.0, "string": NO_INDEX}
        elif isinstance(value, int):
            if value < -(1 << 63) or value > (1 << 63) - 1:
                raise ValueError(
                    f"schema '{self.schema_id}': file {self.schema_file} "
                    f"{self.path} [{keyword}]: integer literal out of int64 range")
            entry = {"kind": LITERAL_INTEGER, "bool": False, "int": value,
                     "number": 0.0, "string": NO_INDEX}
        elif isinstance(value, float):
            entry = {"kind": LITERAL_NUMBER, "bool": False, "int": 0,
                     "number": value, "string": NO_INDEX}
        elif isinstance(value, str):
            index = self.string(value)
            entry = {"kind": LITERAL_STRING, "bool": False, "int": 0,
                     "number": 0.0, "string": index}
        else:
            raise ValueError(
                f"schema '{self.schema_id}': file {self.schema_file} "
                f"{self.path} [{keyword}]: non-scalar const/enum value is unsupported")
        self.literals.append(entry)
        return len(self.literals) - 1


def compile_schema(row: dict[str, object], schema: dict[str, object],
                   schema_bytes: bytes,
                   allow_empty_pointers: frozenset[str] = frozenset()) -> dict[str, object]:
    schema_id = str(row["schema"])
    schema_file = str(row["schema_file"])
    ordered: list[tuple[str, dict[str, object]]] = []
    _collect_nodes(schema, "", ordered)
    node_index = {pointer: index for index, (pointer, _node) in enumerate(ordered)}
    encoder = LiteralEncoder(schema_id, schema_file, "$")
    strings = encoder.strings
    literals = encoder.literals
    enum_literals: list[int] = []
    properties: list[dict[str, object]] = []
    required_names: list[int] = []
    node_lists: list[int] = []
    nodes: list[dict[str, object]] = []
    fields_count = 0
    required_count = 0

    for pointer, node in ordered:
        flags = 0
        type_mask = 0
        if "type" in node:
            declared = node["type"]
            types = [declared] if isinstance(declared, str) else list(declared)
            for item in types:
                type_mask |= TYPE_BITS[item]
        ref_node = NO_INDEX
        if isinstance(node.get("$ref"), str):
            ref = str(node["$ref"])
            target_pointer = ref[1:] if ref.startswith("#") else ref
            if target_pointer not in node_index:
                raise ValueError(
                    f"schema '{schema_id}': file {schema_file} {pointer or '$'} "
                    f"[$ref]: unresolved local reference '{ref}'")
            ref_node = node_index[target_pointer]
            flags |= FLAG_HAS_REF
        const_literal = NO_INDEX
        if "const" in node:
            encoder.path = pointer or "$"
            const_literal = encoder.literal(node["const"], "const")
            flags |= FLAG_HAS_CONST
        enum_offset = len(enum_literals)
        enum_count = 0
        if "enum" in node:
            encoder.path = pointer or "$"
            for value in node["enum"]:
                enum_literals.append(encoder.literal(value, "enum"))
                enum_count += 1
            flags |= FLAG_HAS_ENUM
        minimum = 0.0
        maximum = 0.0
        if isinstance(node.get("minimum"), (int, float)) and not isinstance(node.get("minimum"), bool):
            minimum = float(node["minimum"])
            flags |= FLAG_HAS_MINIMUM
        if isinstance(node.get("maximum"), (int, float)) and not isinstance(node.get("maximum"), bool):
            maximum = float(node["maximum"])
            flags |= FLAG_HAS_MAXIMUM
        min_length = 0
        max_length = 0
        if isinstance(node.get("minLength"), (int, float)) and not isinstance(node.get("minLength"), bool):
            if pointer not in allow_empty_pointers:
                min_length = int(node["minLength"])
                flags |= FLAG_HAS_MIN_LENGTH
        if isinstance(node.get("maxLength"), (int, float)) and not isinstance(node.get("maxLength"), bool):
            max_length = int(node["maxLength"])
            flags |= FLAG_HAS_MAX_LENGTH
        min_items = 0
        max_items = 0
        if isinstance(node.get("minItems"), (int, float)) and not isinstance(node.get("minItems"), bool):
            min_items = int(node["minItems"])
            flags |= FLAG_HAS_MIN_ITEMS
        if isinstance(node.get("maxItems"), (int, float)) and not isinstance(node.get("maxItems"), bool):
            max_items = int(node["maxItems"])
            flags |= FLAG_HAS_MAX_ITEMS
        pattern_string = NO_INDEX
        if isinstance(node.get("pattern"), str):
            encoder.path = pointer or "$"
            pattern_string = encoder.string(str(node["pattern"]))
            flags |= FLAG_HAS_PATTERN
        property_offset = len(properties)
        property_count = 0
        props = node.get("properties")
        if isinstance(props, dict):
            for name, child in props.items():
                encoder.path = pointer or "$"
                name_index = encoder.string(str(name))
                child_pointer = pointer + "/properties/" + _escape_pointer(str(name))
                properties.append({"name": name_index, "node": node_index[child_pointer]})
                property_count += 1
                fields_count += 1
        required_offset = len(required_names)
        required_count_for_node = 0
        req = node.get("required")
        if isinstance(req, list):
            for name in req:
                encoder.path = pointer or "$"
                required_names.append(encoder.string(str(name)))
                required_count_for_node += 1
                required_count += 1
        additional_mode = 0
        additional_node = NO_INDEX
        if "additionalProperties" in node:
            additional = node["additionalProperties"]
            if additional is False:
                additional_mode = 1
            elif isinstance(additional, dict):
                additional_mode = 2
                additional_node = node_index[pointer + "/additionalProperties"]
        items_node = NO_INDEX
        if isinstance(node.get("items"), dict):
            items_node = node_index[pointer + "/items"]
            flags |= FLAG_HAS_ITEMS
        prefix_offset = len(node_lists)
        prefix_count = 0
        prefix = node.get("prefixItems")
        if isinstance(prefix, list):
            for index in range(len(prefix)):
                node_lists.append(node_index[pointer + f"/prefixItems/{index}"])
                prefix_count += 1
        branch_specs = {}
        for key in ("oneOf", "anyOf", "allOf"):
            offset = len(node_lists)
            count = 0
            branches = node.get(key)
            if isinstance(branches, list):
                for index in range(len(branches)):
                    node_lists.append(node_index[pointer + f"/{key}/{index}"])
                    count += 1
            branch_specs[key] = (offset, count)
        nodes.append({
            "type_mask": type_mask,
            "flags": flags,
            "ref_node": ref_node,
            "const_literal": const_literal,
            "enum_offset": enum_offset,
            "enum_count": enum_count,
            "property_offset": property_offset,
            "property_count": property_count,
            "required_offset": required_offset,
            "required_count": required_count_for_node,
            "additional_mode": additional_mode,
            "additional_node": additional_node,
            "items_node": items_node,
            "prefix_offset": prefix_offset,
            "prefix_count": prefix_count,
            "oneof_offset": branch_specs["oneOf"][0],
            "oneof_count": branch_specs["oneOf"][1],
            "anyof_offset": branch_specs["anyOf"][0],
            "anyof_count": branch_specs["anyOf"][1],
            "allof_offset": branch_specs["allOf"][0],
            "allof_count": branch_specs["allOf"][1],
            "pattern_string": pattern_string,
            "minimum": minimum,
            "maximum": maximum,
            "min_length": min_length,
            "max_length": max_length,
            "min_items": min_items,
            "max_items": max_items,
        })
    descriptor = {
        "schema": schema_id,
        "version": int(row["version"]),
        "kind": str(row["kind"]),
        "schema_file": schema_file,
        "root_node": node_index[""],
        "nodes": nodes,
        "properties": properties,
        "literals": literals,
        "enum_literals": enum_literals,
        "required_names": required_names,
        "node_lists": node_lists,
        "strings": strings,
        "counts": {
            "nodes": len(nodes),
            "fields": fields_count,
            "required": required_count,
        },
    }
    normalized = {key: value for key, value in descriptor.items()
                  if key not in ("schema_file",)}
    digest = hashlib.sha256()
    digest.update(schema_bytes)
    digest.update(b"\n")
    digest.update(json.dumps(normalized, sort_keys=True, separators=(",", ":")).encode("utf-8"))
    descriptor["sha256"] = digest.hexdigest()
    return descriptor


def _profile_digest(schema_id: str, profile: dict[str, object],
                    descriptor_sha: str, schema_bytes: bytes) -> str:
    payload = {
        "schema": schema_id,
        "profile": str(profile["profile"]),
        "required": str(profile["required"]),
        "allow_empty": list(profile["allow_empty"]),
        "lowercase": list(profile["lowercase"]),
        "descriptor_sha256": descriptor_sha,
    }
    digest = hashlib.sha256()
    digest.update(schema_bytes)
    digest.update(b"\n")
    digest.update(json.dumps(payload, sort_keys=True, separators=(",", ":")).encode("utf-8"))
    return digest.hexdigest()


def compile_contracts(root: Path, registry_path: str | None = None,
                      profiles_path: str | None = None
                      ) -> tuple[list[dict[str, object]], list[str]]:
    registry = Path(registry_path) if registry_path else Path(DEFAULT_REGISTRY)
    if not registry.is_absolute():
        registry = root / registry
    try:
        text = registry.read_text(encoding="utf-8")
    except OSError as error:
        return [], [f"json-descriptors: cannot read registry {registry}: {error}"]
    version, rows, errors = parse_catalog(text, root, check_tree=True)
    if version is None and errors:
        return [], errors
    compiled: list[dict[str, object]] = []
    schema_errors: list[str] = []
    loaded: list[tuple[dict[str, object], dict[str, object], bytes]] = []
    schema_docs: dict[str, dict[str, object]] = {}
    for row in rows:
        schema_id = str(row["schema"])
        schema_path = root / str(row["schema_file"])
        try:
            schema_bytes = schema_path.read_bytes()
        except OSError as error:
            schema_errors.append(
                f"schema '{schema_id}': cannot read {row['schema_file']}: {error}")
            continue
        schema, validation_errors = load_checked_schema(root, row)
        if schema is None:
            schema_errors.extend(validation_errors)
            continue
        if validation_errors:
            schema_errors.extend(
                f"schema '{schema_id}': {message}" for message in validation_errors)
            continue
        loaded.append((row, schema, schema_bytes))
        if str(row["kind"]) == "config":
            schema_docs[schema_id] = schema
    errors.extend(schema_errors)
    if errors:
        return [], errors
    profiles_file = Path(profiles_path) if profiles_path else Path(DEFAULT_PROFILES)
    if not profiles_file.is_absolute():
        profiles_file = root / profiles_file
    try:
        profiles_text = profiles_file.read_text(encoding="utf-8")
    except OSError as error:
        return [], [f"json-schema-profiles: cannot read profiles {profiles_file}: {error}"]
    _profile_version, profile_rows, profile_errors = parse_profiles(
        profiles_text, root, rows, schema_docs, check_tree=True)
    if profile_errors:
        return [], profile_errors
    profiles_by_schema: dict[str, list[dict[str, object]]] = {}
    for item in profile_rows:
        profiles_by_schema.setdefault(str(item["schema"]), []).append(item)
    for row, schema, schema_bytes in sorted(loaded, key=lambda item: str(item[0]["schema"])):
        schema_id = str(row["schema"])
        try:
            descriptor = compile_schema(row, schema, schema_bytes)
            descriptor["owner"] = str(row["owner"])
            if str(row["kind"]) == "config":
                profiles: list[dict[str, object]] = []
                pointers = collect_property_pointers(schema)
                for profile in sorted(profiles_by_schema.get(schema_id, []),
                                      key=lambda item: str(item["profile"])):
                    allow_empty = [str(item) for item in profile["allow_empty"]]
                    allow_pointers = frozenset(
                        pointer for path in allow_empty
                        for pointer in pointers.get(path, []))
                    variant = (compile_schema(row, schema, schema_bytes, allow_pointers)
                               if allow_pointers else descriptor)
                    profile_name = str(profile["profile"])
                    ident = _ident(schema_id)
                    entry = {
                        "profile": profile_name,
                        "required": str(profile["required"]),
                        "allow_empty": allow_empty,
                        "lowercase": [str(item) for item in profile["lowercase"]],
                        "validator_symbol": f"validate_{ident}_{profile_name}",
                        "normalizer_symbol": (
                            f"normalize_{ident}_{profile_name}"
                            if profile["lowercase"] else None),
                        "counts": dict(variant["counts"]),
                        "sha256": _profile_digest(
                            schema_id, profile, str(variant["sha256"]), schema_bytes),
                        "variant": variant if allow_pointers else None,
                    }
                    profiles.append(entry)
                descriptor["profiles"] = profiles
            compiled.append(descriptor)
        except (ValueError, KeyError) as error:
            errors.append(str(error) if str(error) else f"schema '{schema_id}': compile failed")
    return compiled, errors


def _cpp_string(text: str) -> str:
    data = text.encode("utf-8")
    parts = ['"']
    for byte in data:
        if byte == 0x22:
            parts.append('\\"')
        elif byte == 0x5C:
            parts.append("\\\\")
        elif byte == 0x0A:
            parts.append("\\n")
        elif byte == 0x0D:
            parts.append("\\r")
        elif byte == 0x09:
            parts.append("\\t")
        elif 0x20 <= byte <= 0x7E:
            parts.append(chr(byte))
        else:
            parts.append(f"\\{byte:03o}")
    parts.append('"')
    return "".join(parts)


def _ident(schema_id: str) -> str:
    return schema_id.replace("-", "_")


def _view(text: str) -> str:
    return f"std::string_view({_cpp_string(text)}, {len(text.encode('utf-8'))}u)"


def render_header(compiled: list[dict[str, object]]) -> str:
    lines = [
        "// GENERATED FILE - DO NOT EDIT.",
        "// Generated by cmake/generate_json_schema_contracts.py from quality/json-schemas.tsv.",
        "// Deterministic output: no timestamps, host paths or pointers.",
        "#pragma once",
        "// clang-format off",
        "",
        "#include <cstddef>",
        "#include <cstdint>",
        "#include <string_view>",
        "",
        '#include <nexigen/tools/contracts/json_schema_validator.hpp>',
        "",
        "namespace nexigen::tools::contracts {",
        "namespace generated_detail {",
        "",
    ]
    for descriptor in compiled:
        schema_id = str(descriptor["schema"])
        version = int(descriptor["version"])
        ident = _ident(schema_id)
        strings = descriptor["strings"]
        literals = descriptor["literals"]
        enum_literals = descriptor["enum_literals"]
        properties = descriptor["properties"]
        required_names = descriptor["required_names"]
        node_lists = descriptor["node_lists"]
        nodes = descriptor["nodes"]
        lines.append(f"// ---- schema: {schema_id}@{version} ----")
        field_names = [str(strings[int(prop["name"])]) for prop in properties]
        lines.append("// fields: " + ",".join(field_names))
        lines.append(f"inline constexpr std::string_view kStrings_{ident}[] = {{")
        if strings:
            for value in strings:
                lines.append(f"    {_view(str(value))},")
        else:
            lines.append(f"    {_view('')},")
        lines.append("};")
        lines.append(f"inline constexpr LiteralDescriptor kLiterals_{ident}[] = {{")
        if literals:
            for literal in literals:
                string_index = int(literal["string"])
                string_expr = "kNoIndex" if string_index == NO_INDEX else f"{string_index}u"
                bool_expr = "true" if literal["bool"] else "false"
                number = float(literal["number"])
                number_expr = repr(number)
                lines.append(
                    f"    {{LiteralKind::{_literal_kind(int(literal['kind']))}, {bool_expr}, "
                    f"{int(literal['int'])}LL, {number_expr}, {string_expr}}},")
        else:
            lines.append("    {LiteralKind::null_value, false, 0LL, 0.0, kNoIndex},")
        lines.append("};")
        lines.append(f"inline constexpr std::uint32_t kEnumLiterals_{ident}[] = {{")
        if enum_literals:
            for index in enum_literals:
                lines.append(f"    {int(index)}u,")
        else:
            lines.append("    kNoIndex,")
        lines.append("};")
        lines.append(f"inline constexpr PropertyDescriptor kProperties_{ident}[] = {{")
        if properties:
            for prop in properties:
                lines.append(f"    // property: {strings[int(prop['name'])]}")
                lines.append(
                    f"    {{{int(prop['name'])}u, {int(prop['node'])}u}},")
        else:
            lines.append("    {kNoIndex, kNoIndex},")
        lines.append("};")
        lines.append(f"inline constexpr std::uint32_t kRequired_{ident}[] = {{")
        if required_names:
            for index in required_names:
                lines.append(f"    {int(index)}u,")
        else:
            lines.append("    kNoIndex,")
        lines.append("};")
        lines.append(f"inline constexpr std::uint32_t kNodeLists_{ident}[] = {{")
        if node_lists:
            for index in node_lists:
                lines.append(f"    {int(index)}u,")
        else:
            lines.append("    kNoIndex,")
        lines.append("};")
        lines.append(f"inline constexpr NodeDescriptor kNodes_{ident}[] = {{")
        for node_index, node in enumerate(nodes):
            def idx(value: object) -> str:
                return "kNoIndex" if int(value) == NO_INDEX else f"{int(value)}u"
            lines.append(f"    // node: #{node_index}")
            lines.append(
                "    {"
                f"{int(node['type_mask'])}u, {int(node['flags'])}u, "
                f"{idx(node['ref_node'])}, {idx(node['const_literal'])}, "
                f"{int(node['enum_offset'])}u, {int(node['enum_count'])}u, "
                f"{int(node['property_offset'])}u, {int(node['property_count'])}u, "
                f"{int(node['required_offset'])}u, {int(node['required_count'])}u, "
                f"{int(node['additional_mode'])}u, {idx(node['additional_node'])}, "
                f"{idx(node['items_node'])}, {int(node['prefix_offset'])}u, "
                f"{int(node['prefix_count'])}u, {int(node['oneof_offset'])}u, "
                f"{int(node['oneof_count'])}u, {int(node['anyof_offset'])}u, "
                f"{int(node['anyof_count'])}u, {int(node['allof_offset'])}u, "
                f"{int(node['allof_count'])}u, {idx(node['pattern_string'])}, "
                f"{repr(float(node['minimum']))}, {repr(float(node['maximum']))}, "
                f"{int(node['min_length'])}u, {int(node['max_length'])}u, "
                f"{int(node['min_items'])}u, {int(node['max_items'])}u"
                "},")
        lines.append("};")
        lines.append("")
    lines.append("} // namespace generated_detail")
    lines.append("")
    lines.append("inline constexpr SchemaDescriptor kSchemas[] = {")
    for descriptor in compiled:
        schema_id = str(descriptor["schema"])
        ident = _ident(schema_id)
        lines.append("    {")
        lines.append(f"        {_view(schema_id)},")
        lines.append(f"        {int(descriptor['version'])}u,")
        lines.append(f"        {_view(str(descriptor['kind']))},")
        lines.append(f"        generated_detail::kNodes_{ident}, {len(descriptor['nodes'])}u,")
        lines.append(
            f"        generated_detail::kProperties_{ident}, {len(descriptor['properties'])}u,")
        lines.append(
            f"        generated_detail::kLiterals_{ident}, {len(descriptor['literals'])}u,")
        lines.append(
            f"        generated_detail::kNodeLists_{ident}, {len(descriptor['node_lists'])}u,")
        lines.append(
            f"        generated_detail::kRequired_{ident}, {len(descriptor['required_names'])}u,")
        lines.append(
            f"        generated_detail::kEnumLiterals_{ident}, "
            f"{len(descriptor['enum_literals'])}u,")
        lines.append(
            f"        generated_detail::kStrings_{ident}, {len(descriptor['strings'])}u,")
        lines.append(f"        {int(descriptor['root_node'])}u,")
        lines.append("    },")
    lines.append("};")
    lines.append("")
    lines.append("inline constexpr std::size_t kSchemaCount = "
                 f"{len(compiled)}u;")
    lines.append("")
    lines.append("} // namespace nexigen::tools::contracts")
    lines.append("// clang-format on")
    lines.append("")
    return "\n".join(lines)


def _literal_kind(kind: int) -> str:
    return {
        LITERAL_NULL: "null_value",
        LITERAL_BOOL: "boolean",
        LITERAL_INTEGER: "integer",
        LITERAL_NUMBER: "number",
        LITERAL_STRING: "string",
    }[kind]


def render_manifest(compiled: list[dict[str, object]]) -> str:
    lines = [MANIFEST_VERSION_HEADER, MANIFEST_HEADER]
    for descriptor in compiled:
        counts = descriptor["counts"]
        lines.append("\t".join((
            str(descriptor["schema"]),
            str(descriptor["version"]),
            str(descriptor["kind"]),
            str(counts["nodes"]),
            str(counts["fields"]),
            str(counts["required"]),
            str(descriptor["sha256"]),
        )))
    return "\n".join(lines) + "\n"


def production_header_path(owner: str) -> str:
    if owner.startswith("tools/"):
        return f"{owner}/src/{PRODUCTION_HEADER_BASENAME}"
    return f"src/{owner}/{PRODUCTION_HEADER_BASENAME}"


def production_unit_path(owner: str) -> str:
    if owner.startswith("tools/"):
        return f"{owner}/src/{PRODUCTION_UNIT_BASENAME}"
    return f"src/{owner}/{PRODUCTION_UNIT_BASENAME}"


def production_namespace(owner: str) -> str:
    if owner == "tools/nexigen-observe":
        return "nexigen::observe"
    if owner == "tools/nexigen-probe":
        return "nexigen::tools::probe"
    if owner.startswith("tools/"):
        return "nexigen::tools::" + owner.split("/", 1)[1].replace("-", "_")
    return "nexigen::" + owner


def production_symbol(schema_id: str) -> str:
    return "validate_" + _ident(schema_id)


def production_owner(descriptor: dict[str, object]) -> str:
    # The suite manifest and metrics bridge live in exec; the recorder
    # daemon schema is also validated by exec::RecorderConfig, so its
    # generated validator is owned by exec there and mirrored into recorder
    # for recd.json loading.
    if str(descriptor["schema"]) == "recorder-config":
        return "exec"
    return str(descriptor["owner"])


def _config_descriptors(compiled: list[dict[str, object]]) -> list[dict[str, object]]:
    return [d for d in compiled if str(d["kind"]) == "config"]


def production_header_map(
        compiled: list[dict[str, object]]) -> dict[str, tuple[str, list[str]]]:
    """Map each production header to its owner and sorted schema ids."""
    mapping: dict[str, tuple[str, list[str]]] = {}
    for descriptor in _config_descriptors(compiled):
        owner = production_owner(descriptor)
        relative = production_header_path(owner)
        entry = mapping.setdefault(relative, (owner, []))
        entry[1].append(str(descriptor["schema"]))
    recorder_configs = [d for d in _config_descriptors(compiled)
                        if str(d["schema"]) == "recorder-config"]
    if recorder_configs:
        relative = production_header_path("recorder")
        mapping.setdefault(relative, (
            "recorder", [str(d["schema"]) for d in recorder_configs]))
    return {relative: (owner, sorted(schemas))
            for relative, (owner, schemas) in mapping.items()}


def production_output_map(
        compiled: list[dict[str, object]]) -> dict[str, tuple[str, list[str]]]:
    """Map each production header/unit output to its owner and schema ids."""
    mapping: dict[str, tuple[str, list[str]]] = {}
    for descriptor in _config_descriptors(compiled):
        owner = production_owner(descriptor)
        schema = str(descriptor["schema"])
        for relative in (production_header_path(owner),
                         production_unit_path(owner)):
            entry = mapping.setdefault(relative, (owner, []))
            entry[1].append(schema)
    recorder_configs = [d for d in _config_descriptors(compiled)
                        if str(d["schema"]) == "recorder-config"]
    if recorder_configs:
        schemas = [str(d["schema"]) for d in recorder_configs]
        for relative in (production_header_path("recorder"),
                         production_unit_path("recorder")):
            mapping.setdefault(relative, ("recorder", schemas))
    return {relative: (owner, sorted(schemas))
            for relative, (owner, schemas) in mapping.items()}


def production_unit_map(
        compiled: list[dict[str, object]]) -> dict[str, tuple[str, list[str]]]:
    """Map each production source unit to its owner and sorted schema ids."""
    return {relative: entry
            for relative, entry in production_output_map(compiled).items()
            if relative.endswith(".cpp")}


def _production_surface_lines(outputs: dict[str, str],
                              compiled: list[dict[str, object]],
                              suffix: str) -> int:
    mapping = production_output_map(compiled)
    return sum(len(outputs.get(relative, "").splitlines())
               for relative in mapping if relative.endswith(suffix))


def production_header_lines(outputs: dict[str, str],
                            compiled: list[dict[str, object]]) -> int:
    """Return the combined line count of rendered owner production headers."""
    return _production_surface_lines(outputs, compiled, ".hpp")


def production_unit_lines(outputs: dict[str, str],
                          compiled: list[dict[str, object]]) -> int:
    """Return the combined line count of rendered owner production units."""
    return _production_surface_lines(outputs, compiled, ".cpp")


def production_generated_lines(outputs: dict[str, str],
                               compiled: list[dict[str, object]]) -> int:
    """Return the combined header plus compiled-unit production line count."""
    return (production_header_lines(outputs, compiled)
            + production_unit_lines(outputs, compiled))


def _production_declaration_symbols(
        descriptor: dict[str, object]) -> tuple[list[str], list[str]]:
    schema_id = str(descriptor["schema"])
    validators = [production_symbol(schema_id)]
    normalizers: list[str] = []
    for profile in descriptor.get("profiles", []):
        validators.append(str(profile["validator_symbol"]))
        normalizer = profile.get("normalizer_symbol")
        if normalizer:
            normalizers.append(str(normalizer))
    return validators, normalizers


def _production_guard_text_errors(
        relative: str, owner: str, schemas: list[str], text: str,
        compiled_by_schema: dict[str, dict[str, object]],
        *, kind: str) -> list[str]:
    errors: list[str] = []
    schema_text = ",".join(schemas)
    if kind == "header":
        if PRODUCTION_SHARED_RUNTIME_INCLUDE not in text:
            errors.append(
                f"owner '{owner}': generated production header {relative} "
                f"(schemas: {schema_text}) is missing shared runtime include "
                "'<nexigen/core/json_field.hpp>'")
        if PRODUCTION_SHARED_RUNTIME_ALIAS not in text:
            errors.append(
                f"owner '{owner}': generated production header {relative} "
                f"(schemas: {schema_text}) is missing ValidationFailure alias to the "
                "shared runtime")
        for schema_id in schemas:
            descriptor = compiled_by_schema.get(schema_id)
            if descriptor is None:
                continue
            validators, normalizers = _production_declaration_symbols(descriptor)
            for symbol in validators + normalizers:
                if f"{symbol}(" not in text:
                    errors.append(
                        f"owner '{owner}': generated production header {relative} "
                        f"(schemas: {schema_text}): missing declaration '{symbol}'")
        for token in PRODUCTION_HEADER_FORBIDDEN_TOKENS:
            if token not in text:
                continue
            if token in PRODUCTION_ENGINE_TOKENS:
                errors.append(
                    f"owner '{owner}': generated production header {relative} "
                    f"(schemas: {schema_text}): forbidden inline validation engine "
                    f"token '{token}'")
            else:
                errors.append(
                    f"owner '{owner}': generated production header {relative} "
                    f"(schemas: {schema_text}): forbidden generated table/definition "
                    f"token '{token}' in declaration-only header")
    else:
        if PRODUCTION_HEADER_INCLUDE not in text:
            errors.append(
                f"owner '{owner}': generated production unit {relative} "
                f"(schemas: {schema_text}) is missing own header include "
                "'json_schema_validation.hpp'")
        if "constexpr" not in text:
            errors.append(
                f"owner '{owner}': generated production unit {relative} "
                f"(schemas: {schema_text}) is missing compiler-owned constexpr "
                "descriptor tables")
        for schema_id in schemas:
            descriptor = compiled_by_schema.get(schema_id)
            if descriptor is None:
                continue
            validators, normalizers = _production_declaration_symbols(descriptor)
            for symbol in validators + normalizers:
                if f"{symbol}(" not in text:
                    errors.append(
                        f"owner '{owner}': generated production unit {relative} "
                        f"(schemas: {schema_text}): missing definition '{symbol}'")
            if f"kSchema_{_ident(schema_id)}" not in text:
                errors.append(
                    f"owner '{owner}': generated production unit {relative} "
                    f"(schemas: {schema_text}): missing descriptor table "
                    f"'kSchema_{_ident(schema_id)}'")
        for token in PRODUCTION_ENGINE_TOKENS + ("inline bool validate_",):
            if token in text:
                errors.append(
                    f"owner '{owner}': generated production unit {relative} "
                    f"(schemas: {schema_text}): forbidden inline validation engine "
                    f"token '{token}'")
    return errors


def _production_ceiling_error(
        surface: str, total: int, ceiling: int,
        per_owner: dict[str, int], *, committed: bool = False) -> str:
    owner, owner_lines = max(sorted(per_owner.items()),
                             key=lambda item: (item[1], item[0]),
                             default=("unknown", 0))
    prefix = "committed combined" if committed else "combined"
    return (
        f"generated production {surface}: {prefix} lines {total} exceed "
        f"ceiling {ceiling} (surface={surface}; owner '{owner}' has "
        f"{owner_lines} line(s))")


def production_runtime_guard(root: Path, outputs: dict[str, str],
                             compiled: list[dict[str, object]]) -> list[str]:
    """Require paired declaration headers/compiled units and reject engine copies."""
    errors: list[str] = []
    mapping = production_output_map(compiled)
    compiled_by_schema = {str(d["schema"]): d for d in compiled}
    per_surface = {"header": {"expected": {}, "committed": {}},
                   "unit": {"expected": {}, "committed": {}}}
    for relative in sorted(mapping):
        owner, schemas = mapping[relative]
        kind = "header" if relative.endswith(".hpp") else "unit"
        expected = outputs.get(relative, "")
        expected_lines = len(expected.splitlines())
        per_surface[kind]["expected"][owner] = (
            per_surface[kind]["expected"].get(owner, 0) + expected_lines)
        messages = _production_guard_text_errors(
            relative, owner, schemas, expected, compiled_by_schema, kind=kind)
        path = root / relative
        if path.is_file():
            committed = path.read_text(encoding="utf-8", errors="replace")
            committed_lines = len(committed.splitlines())
            per_surface[kind]["committed"][owner] = (
                per_surface[kind]["committed"].get(owner, 0) + committed_lines)
            messages.extend(_production_guard_text_errors(
                relative, owner, schemas, committed, compiled_by_schema, kind=kind))
        for message in messages:
            if message not in errors:
                errors.append(message)
    for kind, surface, ceiling in (
            ("header", "headers", MAX_PRODUCTION_HEADER_LINES),
            ("unit", "units", MAX_PRODUCTION_UNIT_LINES)):
        expected_owners = per_surface[kind]["expected"]
        expected_total = sum(expected_owners.values())
        if expected_total > ceiling:
            errors.append(_production_ceiling_error(
                surface, expected_total, ceiling, expected_owners))
        committed_owners = per_surface[kind]["committed"]
        committed_total = sum(committed_owners.values())
        if committed_total > ceiling:
            errors.append(_production_ceiling_error(
                surface, committed_total, ceiling, committed_owners,
                committed=True))
    return errors


def render_production_header(owner: str, descriptors: list[dict[str, object]]) -> str:
    namespace = production_namespace(owner)
    lines = [
        "// GENERATED FILE - DO NOT EDIT.",
        "// Generated by cmake/generate_json_schema_contracts.py from quality/json-schemas.tsv.",
        "// Private owner-local production validator declarations; deterministic output (no host paths).",
        "#pragma once",
        "// clang-format off",
        "",
        "#include <nlohmann/json.hpp>",
        "#include <nexigen/core/json_field.hpp>",
        "",
        f"namespace {namespace}::generated_json_schema {{",
        "",
        "using ValidationFailure = ::nexigen::core::detail::json_schema::ValidationFailure;",
        "",
    ]
    for descriptor in descriptors:
        schema_id = str(descriptor["schema"])
        version = int(descriptor["version"])
        symbol = production_symbol(schema_id)
        lines.append(f"// ---- schema: {schema_id}@{version} ----")
        lines.append(
            f"/// @brief Validate a document against the generated `{schema_id}` schema.")
        lines.append(f"[[nodiscard]] bool {symbol}(const nlohmann::json& value,")
        lines.append("                               ValidationFailure& failure) noexcept;")
        lines.append("")
        for profile in descriptor.get("profiles", []):
            profile_name = str(profile["profile"])
            validator_symbol = str(profile["validator_symbol"])
            lines.append(
                f"/// @brief Validate a document against the generated `{schema_id}` "
                f"`{profile_name}` profile.")
            lines.append(
                f"[[nodiscard]] bool {validator_symbol}(const nlohmann::json& value,")
            lines.append("                               ValidationFailure& failure) noexcept;")
            lines.append("")
            normalizer = profile.get("normalizer_symbol")
            if normalizer:
                lines.append(
                    f"/// @brief Lowercase declared paths for the generated `{schema_id}` "
                    f"`{profile_name}` profile.")
                lines.append(f"void {normalizer}(nlohmann::json& value) noexcept;")
                lines.append("")
    lines.append(f"}} // namespace {namespace}::generated_json_schema")
    lines.append("// clang-format on")
    lines.append("")
    return "\n".join(lines)


def render_production_unit(owner: str, descriptors: list[dict[str, object]]) -> str:
    namespace = production_namespace(owner)
    lines = [
        "// GENERATED FILE - DO NOT EDIT.",
        "// Generated by cmake/generate_json_schema_contracts.py from quality/json-schemas.tsv.",
        "// Private owner-local compiled production validators; deterministic output (no host paths).",
        "#include \"json_schema_validation.hpp\"",
        "// clang-format off",
        "",
        "#include <cstdint>",
        "#include <string_view>",
        "",
        "#include <nlohmann/json.hpp>",
        "#include <nexigen/core/json_field.hpp>",
        "",
        f"namespace {namespace}::generated_json_schema {{",
        "",
        "namespace detail {",
        "",
        "using ::nexigen::core::detail::json_schema::LiteralDescriptor;",
        "using ::nexigen::core::detail::json_schema::LiteralKind;",
        "using ::nexigen::core::detail::json_schema::NodeDescriptor;",
        "using ::nexigen::core::detail::json_schema::PropertyDescriptor;",
        "using ::nexigen::core::detail::json_schema::SchemaDescriptor;",
        "using ::nexigen::core::detail::json_schema::kNoIndex;",
        "using ::nexigen::core::detail::json_schema::normalize_lowercase_path;",
        "using ::nexigen::core::detail::json_schema::validate_descriptor;",
        "",
    ]

    def append_descriptor_tables(descriptor: dict[str, object], suffix: str) -> None:
        schema_id = str(descriptor["schema"])
        ident = _ident(schema_id) + suffix
        strings = descriptor["strings"]
        literals = descriptor["literals"]
        enum_literals = descriptor["enum_literals"]
        properties = descriptor["properties"]
        required_names = descriptor["required_names"]
        node_lists = descriptor["node_lists"]
        nodes = descriptor["nodes"]
        if not suffix:
            field_names = [str(strings[int(prop["name"])]) for prop in properties]
            lines.append("// fields: " + ",".join(field_names))
        lines.append(f"inline constexpr std::string_view kStrings_{ident}[] = {{")
        if strings:
            for value in strings:
                lines.append(f"    {_view(str(value))},")
        else:
            lines.append(f"    {_view('')},")
        lines.append("};")
        lines.append(f"inline constexpr LiteralDescriptor kLiterals_{ident}[] = {{")
        if literals:
            for literal in literals:
                string_index = int(literal["string"])
                string_expr = "kNoIndex" if string_index == NO_INDEX else f"{string_index}u"
                bool_expr = "true" if literal["bool"] else "false"
                number = float(literal["number"])
                lines.append(
                    f"    {{LiteralKind::{_literal_kind(int(literal['kind']))}, {bool_expr}, "
                    f"{int(literal['int'])}LL, {repr(number)}, {string_expr}}},")
        else:
            lines.append("    {LiteralKind::null_value, false, 0LL, 0.0, kNoIndex},")
        lines.append("};")
        lines.append(f"inline constexpr std::uint32_t kEnumLiterals_{ident}[] = {{")
        if enum_literals:
            for index in enum_literals:
                lines.append(f"    {int(index)}u,")
        else:
            lines.append("    kNoIndex,")
        lines.append("};")
        lines.append(f"inline constexpr PropertyDescriptor kProperties_{ident}[] = {{")
        if properties:
            for prop in properties:
                lines.append(f"    // property: {strings[int(prop['name'])]}")
                lines.append(f"    {{{int(prop['name'])}u, {int(prop['node'])}u}},")
        else:
            lines.append("    {kNoIndex, kNoIndex},")
        lines.append("};")
        lines.append(f"inline constexpr std::uint32_t kRequired_{ident}[] = {{")
        if required_names:
            for index in required_names:
                lines.append(f"    {int(index)}u,")
        else:
            lines.append("    kNoIndex,")
        lines.append("};")
        lines.append(f"inline constexpr std::uint32_t kNodeLists_{ident}[] = {{")
        if node_lists:
            for index in node_lists:
                lines.append(f"    {int(index)}u,")
        else:
            lines.append("    kNoIndex,")
        lines.append("};")
        lines.append(f"inline constexpr NodeDescriptor kNodes_{ident}[] = {{")
        for node_index, node in enumerate(nodes):
            def idx(value: object) -> str:
                return "kNoIndex" if int(value) == NO_INDEX else f"{int(value)}u"
            lines.append(f"    // node: #{node_index}")
            lines.append(
                "    {"
                f"{int(node['type_mask'])}u, {int(node['flags'])}u, "
                f"{idx(node['ref_node'])}, {idx(node['const_literal'])}, "
                f"{int(node['enum_offset'])}u, {int(node['enum_count'])}u, "
                f"{int(node['property_offset'])}u, {int(node['property_count'])}u, "
                f"{int(node['required_offset'])}u, {int(node['required_count'])}u, "
                f"{int(node['additional_mode'])}u, {idx(node['additional_node'])}, "
                f"{idx(node['items_node'])}, {int(node['prefix_offset'])}u, "
                f"{int(node['prefix_count'])}u, {int(node['oneof_offset'])}u, "
                f"{int(node['oneof_count'])}u, {int(node['anyof_offset'])}u, "
                f"{int(node['anyof_count'])}u, {int(node['allof_offset'])}u, "
                f"{int(node['allof_count'])}u, {idx(node['pattern_string'])}, "
                f"{repr(float(node['minimum']))}, {repr(float(node['maximum']))}, "
                f"{int(node['min_length'])}u, {int(node['max_length'])}u, "
                f"{int(node['min_items'])}u, {int(node['max_items'])}u"
                "},")
        lines.append("};")
        lines.append(f"inline constexpr SchemaDescriptor kSchema_{ident} = {{")
        lines.append(f"    kNodes_{ident}, {len(nodes)}u,")
        lines.append(f"    kProperties_{ident}, {len(properties)}u,")
        lines.append(f"    kLiterals_{ident}, {len(literals)}u,")
        lines.append(f"    kNodeLists_{ident}, {len(node_lists)}u,")
        lines.append(f"    kRequired_{ident}, {len(required_names)}u,")
        lines.append(f"    kEnumLiterals_{ident}, {len(enum_literals)}u,")
        lines.append(f"    kStrings_{ident}, {len(strings)}u,")
        lines.append(f"    {int(descriptor['root_node'])}u,")
        lines.append("};")
        lines.append("")

    for descriptor in descriptors:
        schema_id = str(descriptor["schema"])
        version = int(descriptor["version"])
        lines.append(f"// ---- schema: {schema_id}@{version} ----")
        append_descriptor_tables(descriptor, "")
        for profile in descriptor.get("profiles", []):
            variant = profile.get("variant")
            if variant is not None:
                profile_name = str(profile["profile"])
                lines.append(f"// profile: {profile_name}")
                append_descriptor_tables(variant, "_" + profile_name)
    lines.append("} // namespace detail")
    lines.append("")
    for descriptor in descriptors:
        schema_id = str(descriptor["schema"])
        ident = _ident(schema_id)
        symbol = production_symbol(schema_id)
        lines.append(
            f"/// @brief Validate a document against the generated `{schema_id}` schema.")
        lines.append(f"bool {symbol}(const nlohmann::json& value,")
        lines.append("                       ValidationFailure& failure) noexcept {")
        lines.append(f"    return detail::validate_descriptor(detail::kSchema_{ident}, value, failure,")
        lines.append("                                     false);")
        lines.append("}")
        lines.append("")
        for profile in descriptor.get("profiles", []):
            profile_name = str(profile["profile"])
            validator_symbol = str(profile["validator_symbol"])
            table = (f"detail::kSchema_{ident}_{profile_name}"
                     if profile.get("variant") is not None else f"detail::kSchema_{ident}")
            relax = "true" if str(profile["required"]) == "relaxed" else "false"
            lines.append(
                f"/// @brief Validate a document against the generated `{schema_id}` "
                f"`{profile_name}` profile.")
            lines.append(f"bool {validator_symbol}(const nlohmann::json& value,")
            lines.append("                       ValidationFailure& failure) noexcept {")
            lines.append(
                f"    return detail::validate_descriptor({table}, value, failure, {relax});")
            lines.append("}")
            lines.append("")
            normalizer = profile.get("normalizer_symbol")
            if normalizer:
                lines.append(
                    f"/// @brief Lowercase declared paths for the generated `{schema_id}` "
                    f"`{profile_name}` profile.")
                lines.append(f"void {normalizer}(nlohmann::json& value) noexcept {{")
                for path in profile["lowercase"]:
                    lines.append(
                        f"    detail::normalize_lowercase_path(value, {_view(str(path))});")
                lines.append("}")
                lines.append("")
    lines.append(f"}} // namespace {namespace}::generated_json_schema")
    lines.append("// clang-format on")
    lines.append("")
    return "\n".join(lines)


def render_production_manifest(compiled: list[dict[str, object]]) -> str:
    lines = [PRODUCTION_MANIFEST_VERSION_HEADER, PRODUCTION_MANIFEST_HEADER]
    configs = _config_descriptors(compiled)
    rows: list[list[str]] = []
    for descriptor in configs:
        owner = production_owner(descriptor)
        schema_id = str(descriptor["schema"])
        for profile in descriptor.get("profiles", []):
            counts = profile["counts"]
            rows.append([
                owner,
                schema_id,
                str(descriptor["version"]),
                str(profile["profile"]),
                production_header_path(owner),
                production_unit_path(owner),
                str(profile["validator_symbol"]),
                str(profile["normalizer_symbol"] or "-"),
                str(counts["nodes"]),
                str(counts["fields"]),
                str(counts["required"]),
                str(profile["sha256"]),
            ])
    for row in sorted(rows, key=lambda cells: (cells[0], cells[1], cells[3])):
        lines.append("\t".join(row))
    return "\n".join(lines) + "\n"



def render_outputs(compiled: list[dict[str, object]]) -> dict[str, str]:
    outputs = {
        HEADER_PATH: render_header(compiled),
        MANIFEST_PATH: render_manifest(compiled),
        PRODUCTION_MANIFEST_PATH: render_production_manifest(compiled),
    }
    owners: dict[str, list[dict[str, object]]] = {}
    for descriptor in _config_descriptors(compiled):
        owners.setdefault(production_owner(descriptor), []).append(descriptor)
    for owner in sorted(owners):
        descriptors = sorted(owners[owner], key=lambda d: str(d["schema"]))
        outputs[production_header_path(owner)] = render_production_header(owner, descriptors)
        outputs[production_unit_path(owner)] = render_production_unit(owner, descriptors)
    # Mirror recorder-config into the recorder module for recd.json loading.
    recorder_configs = [d for d in _config_descriptors(compiled)
                        if str(d["schema"]) == "recorder-config"]
    if recorder_configs:
        ordered = sorted(recorder_configs, key=lambda d: str(d["schema"]))
        outputs[production_header_path("recorder")] = render_production_header(
            "recorder", ordered)
        outputs[production_unit_path("recorder")] = render_production_unit(
            "recorder", ordered)
    return outputs


def _manifest_rows(text: str) -> dict[str, list[str]]:
    rows: dict[str, list[str]] = {}
    for raw in text.splitlines():
        if not raw.strip() or raw.startswith("#"):
            continue
        cells = raw.split("\t")
        if len(cells) == 7:
            rows[cells[0]] = cells
    return rows


def _header_sections(text: str) -> tuple[str, dict[str, str], str]:
    lines = text.splitlines(keepends=True)
    marker_positions: list[tuple[int, str, int]] = []
    for index, line in enumerate(lines):
        match = HEADER_SECTION.match(line.rstrip("\n"))
        if match is not None:
            marker_positions.append((index, match.group(1), int(match.group(2))))
    if not marker_positions:
        return text, {}, ""
    preamble = "".join(lines[:marker_positions[0][0]])
    sections: dict[str, str] = {}
    for position, (start, schema_id, _version) in enumerate(marker_positions):
        end = (marker_positions[position + 1][0]
               if position + 1 < len(marker_positions) else len(lines))
        # The footer follows the last section after the closing generated_detail
        # namespace; keep each block through the next marker and fold the
        # footer separately below.
        sections[schema_id] = "".join(lines[start:end])
    last_end = marker_positions[-1][0]
    # Split the footer off the final section at the generated_detail closing.
    final_id = marker_positions[-1][1]
    final_block = sections[final_id]
    closing = "} // namespace generated_detail"
    closing_pos = final_block.find(closing)
    if closing_pos != -1:
        sections[final_id] = final_block[:closing_pos]
        footer = final_block[closing_pos:]
    else:
        footer = ""
    return preamble, sections, footer


def _field_hint(line: str) -> str | None:
    candidate = line.strip()
    if candidate.startswith(("// node:", "// property:", "// fields:")):
        return candidate.removeprefix("//").strip()
    match = re.search(r"\b(?:validate|normalize)_[A-Za-z0-9_]+\b", candidate)
    if match is not None:
        return match.group(0)
    return None


def _first_differing_field(expected: str, committed: str) -> str:
    expected_lines = expected.splitlines()
    committed_lines = committed.splitlines()
    for index in range(max(len(expected_lines), len(committed_lines))):
        expected_line = expected_lines[index] if index < len(expected_lines) else ""
        committed_line = committed_lines[index] if index < len(committed_lines) else ""
        if expected_line == committed_line:
            continue
        for candidate in (expected_line, committed_line):
            hint = _field_hint(candidate)
            if hint is not None:
                return hint
        for back in range(index, max(-1, index - 4), -1):
            if back < len(expected_lines):
                hint = _field_hint(expected_lines[back])
                if hint is not None:
                    return hint
        return "descriptor body"
    return "descriptor body"


def _production_manifest_rows(text: str) -> dict[tuple[str, str, str], list[str]]:
    rows: dict[tuple[str, str, str], list[str]] = {}
    for raw in text.splitlines():
        if not raw.strip() or raw.startswith("#"):
            continue
        cells = raw.split("\t")
        if len(cells) == PRODUCTION_MANIFEST_FIELDS:
            rows[(cells[0], cells[1], cells[3])] = cells
    return rows


def _check_manifest_file(root: Path, relative: str, expected: str,
                         kind: str, compiled: list[dict[str, object]]) -> list[str]:
    errors: list[str] = []
    path = root / relative
    schema_files = {str(d["schema"]): str(d["schema_file"]) for d in compiled}
    if not path.is_file():
        if kind == "production":
            configs = _config_descriptors(compiled)
            owners = sorted({str(d["owner"]) for d in configs})
            if owners:
                for owner in owners:
                    schemas = sorted(str(d["schema"]) for d in configs
                                     if str(d["owner"]) == owner)
                    errors.append(
                        f"owner '{owner}': missing generated production manifest {relative} "
                        f"(schemas: {', '.join(schemas)})")
            else:
                errors.append(f"generated production manifest {relative}: missing")
        else:
            errors.append(f"generated manifest {relative}: missing")
        return errors
    committed = path.read_text(encoding="utf-8", errors="replace")
    if committed == expected:
        return errors
    if kind == "production":
        version_header = PRODUCTION_MANIFEST_VERSION_HEADER
        header_line = PRODUCTION_MANIFEST_HEADER
    else:
        version_header = MANIFEST_VERSION_HEADER
        header_line = MANIFEST_HEADER
    lines = committed.splitlines()
    if len(lines) < 2 or lines[0] != version_header:
        errors.append(f"generated {kind} manifest {relative}: malformed version header")
    if len(lines) < 2 or lines[1] != header_line:
        errors.append(f"generated {kind} manifest {relative}: malformed column header")
    if kind == "production":
        expected_rows = _production_manifest_rows(expected)
        committed_rows = _production_manifest_rows(committed)
        named = False
        for key in sorted(set(expected_rows) | set(committed_rows)):
            if expected_rows.get(key) == committed_rows.get(key):
                continue
            owner, schema_id, profile = key
            source = schema_files.get(schema_id, "catalog")
            errors.append(
                f"schema '{schema_id}': stale generated production manifest {relative} "
                f"(owner '{owner}'; profile '{profile}'; field: manifest row; "
                f"descriptor source: {source})")
            named = True
        if not named:
            errors.append(f"generated production manifest {relative}: stale content")
    else:
        expected_rows = _manifest_rows(expected)
        committed_rows = _manifest_rows(committed)
        named = False
        for schema_id in sorted(set(expected_rows) | set(committed_rows)):
            if expected_rows.get(schema_id) != committed_rows.get(schema_id):
                source = schema_files.get(schema_id, "catalog")
                errors.append(
                    f"schema '{schema_id}': stale generated manifest {relative} "
                    f"(field: manifest row; descriptor source: {source})")
                named = True
        if not named:
            errors.append(f"generated manifest {relative}: stale generated manifest content")
    return errors


def _check_header_file(root: Path, relative: str, expected: str,
                       compiled: list[dict[str, object]], *,
                       production: bool) -> list[str]:
    errors: list[str] = []
    path = root / relative
    schema_files = {str(d["schema"]): str(d["schema_file"]) for d in compiled}
    owner_by_schema = {str(d["schema"]): str(d.get("owner", "")) for d in compiled}
    production_map = production_output_map(compiled) if production else {}
    is_unit = production and relative.endswith(".cpp")
    kind_label = "source" if is_unit else "header"
    if not path.is_file():
        if production:
            entry = production_map.get(relative)
            if entry is not None:
                owner, schemas = entry
                for schema_id in schemas:
                    errors.append(
                        f"schema '{schema_id}': missing generated production "
                        f"{kind_label} {relative} (owner '{owner}')")
            else:
                errors.append(
                    f"generated production {kind_label} {relative}: missing")
        else:
            errors.append(f"generated header {relative}: missing")
        return errors
    committed = path.read_text(encoding="utf-8", errors="replace")
    if committed == expected:
        return errors
    expected_pre, expected_sections, expected_footer = _header_sections(expected)
    committed_pre, committed_sections, committed_footer = _header_sections(committed)
    named = False
    owner_text = "unknown"
    if production:
        entry = production_map.get(relative)
        if entry is not None:
            owner_text = entry[0]
    for schema_id in sorted(set(expected_sections) | set(committed_sections)):
        if expected_sections.get(schema_id) == committed_sections.get(schema_id):
            continue
        field = _first_differing_field(expected_sections.get(schema_id, ""),
                                       committed_sections.get(schema_id, ""))
        source = schema_files.get(schema_id, "catalog")
        if production:
            owner = owner_text if owner_text != "unknown" else owner_by_schema.get(
                schema_id, "")
            errors.append(
                f"schema '{schema_id}': stale generated production {kind_label} "
                f"{relative} (owner '{owner}'; field: {field}; descriptor source: {source})")
        else:
            errors.append(
                f"schema '{schema_id}': stale generated header {relative} "
                f"(field: {field}; descriptor source: {source})")
        named = True
    if expected_pre != committed_pre or expected_footer != committed_footer or not named:
        if production:
            errors.append(
                f"owner '{owner_text}': stale generated production {kind_label} "
                f"{relative} (field: descriptor body)")
        else:
            errors.append(f"generated header {relative}: stale generated header content")
    return errors


def check_outputs(root: Path, compiled: list[dict[str, object]],
                  outputs: dict[str, str]) -> list[str]:
    errors: list[str] = []
    errors.extend(_check_manifest_file(root, MANIFEST_PATH, outputs[MANIFEST_PATH],
                                       "test", compiled))
    errors.extend(_check_manifest_file(root, PRODUCTION_MANIFEST_PATH,
                                       outputs[PRODUCTION_MANIFEST_PATH],
                                       "production", compiled))
    errors.extend(_check_header_file(root, HEADER_PATH, outputs[HEADER_PATH],
                                     compiled, production=False))
    for relative in sorted(outputs):
        if relative in (HEADER_PATH, MANIFEST_PATH, PRODUCTION_MANIFEST_PATH):
            continue
        errors.extend(_check_header_file(root, relative, outputs[relative],
                                         compiled, production=True))
    errors.extend(production_runtime_guard(root, outputs, compiled))
    return errors

def run_generate(root: Path, mode: str, report: bool = False) -> int:
    compiled, errors = compile_contracts(root)
    if errors:
        for message in errors:
            print(message)
        print(f"json-descriptors: {len(errors)} violation(s)")
        return 1
    outputs = render_outputs(compiled)
    if mode == "check":
        stale = check_outputs(root, compiled, outputs)
        if report:
            _print_report(compiled)
        if stale:
            for message in stale:
                print(message)
            print(f"json-descriptors: {len(stale)} stale generated file violation(s)")
            return 1
        _print_summary(compiled)
        return 0
    # write mode: validation is complete; only now touch outputs.
    for relative, content in outputs.items():
        path = root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")
    if report:
        _print_report(compiled)
    _print_summary(compiled)
    return 0


def _print_report(compiled: list[dict[str, object]]) -> None:
    for descriptor in compiled:
        counts = descriptor["counts"]
        print(
            f"json-descriptors: {descriptor['schema']} version={descriptor['version']} "
            f"kind={descriptor['kind']} nodes={counts['nodes']} "
            f"fields={counts['fields']} required={counts['required']} "
            f"sha256={descriptor['sha256']}")


def _print_summary(compiled: list[dict[str, object]]) -> None:
    nodes = sum(int(d["counts"]["nodes"]) for d in compiled)
    fields = sum(int(d["counts"]["fields"]) for d in compiled)
    required = sum(int(d["counts"]["required"]) for d in compiled)
    print(
        f"json-descriptors: ok ({len(compiled)} schema(s); nodes={nodes}; "
        f"fields={fields}; required={required})")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".", help="repository root (default: .)")
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--write", action="store_true",
                       help="write generated header and manifest")
    group.add_argument("--check", action="store_true",
                       help="compare committed outputs with generated output")
    parser.add_argument("--report", action="store_true",
                        help="print per-schema descriptor inventory")
    args = parser.parse_args()
    root = Path(args.root).resolve()
    if not root.is_dir():
        print(f"json-descriptors: root directory not found: {root}", file=sys.stderr)
        return 2
    mode = "check" if args.check else "write"
    try:
        return run_generate(root, mode, args.report)
    except (OSError, UsageError, ValueError) as error:
        print(f"json-descriptors: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
