#!/usr/bin/env python3
"""Model constants, paths, owner maps and line metrics for JSON contracts.

Private helper module for `cmake/generate_json_schema_contracts.py` (ADR 0127).
Owns no rendering, compilation or file access.
"""

from __future__ import annotations

import re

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


def _ident(schema_id: str) -> str:
    return schema_id.replace("-", "_")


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
