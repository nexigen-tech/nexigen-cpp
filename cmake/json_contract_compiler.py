#!/usr/bin/env python3
"""Schema traversal and contract/profile compilation for JSON contracts.

Private helper module for `cmake/generate_json_schema_contracts.py` (ADR 0127).
Imports the shared engine and the contract model; validates all inputs and
profiles before any output write.
"""

from __future__ import annotations

import hashlib
import json
from pathlib import Path

from json_schema_engine import (
    DEFAULT_PROFILES,
    DEFAULT_REGISTRY,
    UsageError,
    collect_property_pointers,
    load_checked_schema,
    parse_catalog,
    parse_profiles,
)
from json_contract_model import (
    FLAG_HAS_CONST,
    FLAG_HAS_ENUM,
    FLAG_HAS_ITEMS,
    FLAG_HAS_MAX_ITEMS,
    FLAG_HAS_MAX_LENGTH,
    FLAG_HAS_MAXIMUM,
    FLAG_HAS_MIN_ITEMS,
    FLAG_HAS_MIN_LENGTH,
    FLAG_HAS_MINIMUM,
    FLAG_HAS_PATTERN,
    FLAG_HAS_REF,
    LITERAL_BOOL,
    LITERAL_INTEGER,
    LITERAL_NULL,
    LITERAL_NUMBER,
    LITERAL_STRING,
    NO_INDEX,
    TYPE_BITS,
    _ident,
)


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
