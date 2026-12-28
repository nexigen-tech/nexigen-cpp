#!/usr/bin/env python3
"""Runtime/engine guards and drift diagnostics for JSON contracts.

Private helper module for `cmake/generate_json_schema_contracts.py` (ADR 0127).
Imports the contract model only; performs no writing.
"""

from __future__ import annotations

import re
from pathlib import Path

from json_contract_model import (
    HEADER_PATH,
    HEADER_SECTION,
    MANIFEST_HEADER,
    MANIFEST_PATH,
    MANIFEST_VERSION_HEADER,
    MAX_PRODUCTION_HEADER_LINES,
    MAX_PRODUCTION_UNIT_LINES,
    PRODUCTION_HEADER_INCLUDE,
    PRODUCTION_MANIFEST_FIELDS,
    PRODUCTION_MANIFEST_HEADER,
    PRODUCTION_MANIFEST_PATH,
    PRODUCTION_MANIFEST_VERSION_HEADER,
    PRODUCTION_SHARED_RUNTIME_ALIAS,
    PRODUCTION_SHARED_RUNTIME_INCLUDE,
    _config_descriptors,
    _ident,
    production_output_map,
    production_symbol,
)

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
