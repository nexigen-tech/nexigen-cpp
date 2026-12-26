#!/usr/bin/env python3
"""Enforce JSON schema field-coverage manifest and probe registry (ADR 0110).

Scans every registered schema through `cmake/json_schema_engine.py`, validates
`quality/json-schema-field-coverage.tsv` (strict TSV rows schema/path/direction/
probe), enforces mandatory directions (config -> emitter+parser, other ->
emitter), resolves paths and probe ids against
`tests/contracts/fixtures/field-coverage-probes.tsv`, and reports counts.

Usage:
  check_json_schema_field_coverage.py [--root DIR] [--registry PATH]
      [--probes PATH] [--manifest PATH] [--report]

Exit codes: 0 clean, 1 violation, 2 usage or read error.
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from json_schema_engine import (  # noqa: E402
    DEFAULT_REGISTRY,
    UsageError,
    collect_property_paths,
    load_checked_schema,
    parse_catalog,
)

MANIFEST_PATH = "quality/json-schema-field-coverage.tsv"
PROBES_PATH = "tests/contracts/fixtures/field-coverage-probes.tsv"
MANIFEST_VERSION = "# field_coverage 1"
MANIFEST_HEADER = "# schema\tpath\tdirection\tprobe"
PROBES_VERSION = "# coverage_probes 1"
PROBES_HEADER = "# probe\tschema\tdirection\ttest_target\tfixture"
PROBE_ID = re.compile(r"^[a-z][a-z0-9_]+$")
DIRECTIONS = ("emitter", "parser", "parser-partial")


def _read_required(root: Path, relative: str, label: str) -> str:
    path = Path(relative)
    if not path.is_absolute():
        path = root / path
    if not path.is_file():
        raise UsageError(f"cannot read {label} {path}")
    try:
        return path.read_text(encoding="utf-8")
    except OSError as error:
        raise UsageError(f"cannot read {label} {path}: {error}") from error


def _parse_manifest(text: str) -> tuple[list[dict[str, object]], list[str]]:
    rows: list[dict[str, object]] = []
    errors: list[str] = []
    seen_version = False
    seen_header = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if not seen_version:
            if raw.strip() == "":
                continue
            if raw != MANIFEST_VERSION:
                errors.append(
                    f"field-coverage:{number}: first non-empty line must be "
                    f"'{MANIFEST_VERSION}'")
                return rows, errors
            seen_version = True
            continue
        if not seen_header:
            if raw.strip() == "":
                continue
            if raw != MANIFEST_HEADER:
                errors.append(
                    f"field-coverage:{number}: header must be '{MANIFEST_HEADER}'")
                return rows, errors
            seen_header = True
            continue
        if raw.strip() == "" or raw.startswith("#"):
            continue
        cells = raw.split("\t")
        if len(cells) != 4:
            errors.append(
                f"field-coverage:{number}: expected 4 tab-separated fields, "
                f"got {len(cells)}")
            continue
        schema_id, path, direction, probe = cells
        row_errors: list[str] = []
        label = f"row {number} (schema '{schema_id}', path '{path}')"
        for name, cell in (("schema", schema_id), ("path", path),
                           ("direction", direction), ("probe", probe)):
            if cell == "":
                row_errors.append(f"{label}: {name} is required")
            elif cell != cell.strip():
                row_errors.append(f"{label}: {name} has surrounding whitespace")
        if direction and direction not in DIRECTIONS:
            row_errors.append(
                f"{label}: direction '{direction}' must be emitter, parser or parser-partial")
        if probe and PROBE_ID.fullmatch(probe) is None:
            row_errors.append(
                f"{label}: probe '{probe}' must match ^[a-z][a-z0-9_]+$")
        for message in row_errors:
            errors.append(f"field-coverage:{number}: {message}")
        if not row_errors:
            rows.append({
                "number": number,
                "schema": schema_id,
                "path": path,
                "direction": direction,
                "probe": probe,
            })
    if not seen_version:
        errors.append(f"field-coverage: missing '{MANIFEST_VERSION}' header")
    elif not seen_header:
        errors.append(f"field-coverage: missing header '{MANIFEST_HEADER}'")
    return rows, errors


def _parse_probes(text: str) -> tuple[dict[str, dict[str, object]], list[str]]:
    probes: dict[str, dict[str, object]] = {}
    errors: list[str] = []
    seen_version = False
    seen_header = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if not seen_version:
            if raw.strip() == "":
                continue
            if raw != PROBES_VERSION:
                errors.append(
                    f"coverage-probes:{number}: first non-empty line must be "
                    f"'{PROBES_VERSION}'")
                return probes, errors
            seen_version = True
            continue
        if not seen_header:
            if raw.strip() == "":
                continue
            if raw != PROBES_HEADER:
                errors.append(
                    f"coverage-probes:{number}: header must be '{PROBES_HEADER}'")
                return probes, errors
            seen_header = True
            continue
        if raw.strip() == "" or raw.startswith("#"):
            continue
        cells = raw.split("\t")
        if len(cells) != 5:
            errors.append(
                f"coverage-probes:{number}: expected 5 tab-separated fields, "
                f"got {len(cells)}")
            continue
        probe, schema_id, direction, test_target, fixture = cells
        row_errors: list[str] = []
        label = f"probe '{probe}'"
        for name, cell in (("probe", probe), ("schema", schema_id),
                           ("direction", direction), ("test_target", test_target),
                           ("fixture", fixture)):
            if cell == "":
                row_errors.append(f"coverage-probes:{number}: {label}: {name} is required")
            elif cell != cell.strip():
                row_errors.append(
                    f"coverage-probes:{number}: {label}: {name} has surrounding whitespace")
        if probe and PROBE_ID.fullmatch(probe) is None:
            row_errors.append(
                f"coverage-probes:{number}: {label}: must match ^[a-z][a-z0-9_]+$")
        if probe and probe in probes:
            row_errors.append(
                f"coverage-probes:{number}: duplicate probe id '{probe}'")
        if direction and direction not in DIRECTIONS:
            row_errors.append(
                f"coverage-probes:{number}: {label}: direction '{direction}' must be "
                "emitter, parser or parser-partial")
        for message in row_errors:
            errors.append(message)
        if not row_errors:
            probes[probe] = {
                "number": number,
                "probe": probe,
                "schema": schema_id,
                "direction": direction,
                "test_target": test_target,
                "fixture": fixture,
            }
    if not seen_version:
        errors.append(f"coverage-probes: missing '{PROBES_VERSION}' header")
    elif not seen_header:
        errors.append(f"coverage-probes: missing header '{PROBES_HEADER}'")
    return probes, errors


def run_check(root: Path, registry: str | None, probes_path: str | None,
              manifest_path: str | None, report: bool) -> int:
    registry_arg = registry or DEFAULT_REGISTRY
    catalog_path = Path(registry_arg)
    if not catalog_path.is_absolute():
        catalog_path = root / catalog_path
    if not catalog_path.is_file():
        raise UsageError(f"cannot read registry {catalog_path}")
    catalog_text = catalog_path.read_text(encoding="utf-8")
    version, catalog_rows, errors = parse_catalog(catalog_text, root, check_tree=True)
    if version is None and errors:
        for message in errors:
            print(message)
        print(f"field-coverage: {len(errors)} violation(s)")
        return 1
    manifest_text = _read_required(
        root, manifest_path or MANIFEST_PATH, "field-coverage manifest")
    probes_text = _read_required(root, probes_path or PROBES_PATH, "probe registry")
    rows, manifest_errors = _parse_manifest(manifest_text)
    probes, probe_errors = _parse_probes(probes_text)
    errors.extend(manifest_errors)
    errors.extend(probe_errors)

    rows_by_schema = {str(row["schema"]): row for row in catalog_rows}
    schema_paths: dict[str, list[str]] = {}
    schema_kinds: dict[str, str] = {}
    for row in catalog_rows:
        schema_id = str(row["schema"])
        schema_kinds[schema_id] = str(row["kind"])
        schema, schema_errors = load_checked_schema(root, row)
        if schema is None:
            errors.extend(schema_errors)
            continue
        if schema_errors:
            errors.extend(f"schema '{schema_id}': {message}" for message in schema_errors)
            continue
        schema_paths[schema_id] = collect_property_paths(schema)

    probes_by_schema_direction: dict[tuple[str, str], int] = {}
    for probe, entry in sorted(probes.items()):
        schema_id = str(entry["schema"])
        direction = str(entry["direction"])
        if schema_id not in rows_by_schema:
            errors.append(
                f"probe '{probe}': unknown schema '{schema_id}' "
                f"(coverage-probes:{entry['number']})")
            continue
        kind = schema_kinds.get(schema_id, "")
        if kind != "config" and direction in ("parser", "parser-partial"):
            errors.append(
                f"probe '{probe}': {direction} direction is not valid for non-config "
                f"schema '{schema_id}'")
        probes_by_schema_direction[(schema_id, direction)] = (
            probes_by_schema_direction.get((schema_id, direction), 0) + 1)
        fixture_path = (root / "tests" / "contracts" / "fixtures"
                        / str(entry["fixture"]))
        if not fixture_path.is_file():
            errors.append(
                f"probe '{probe}': fixture file not found "
                f"'{entry['fixture']}' (coverage-probes:{entry['number']})")
    for row in catalog_rows:
        schema_id = str(row["schema"])
        if str(row["kind"]) != "config":
            continue
        for direction in ("parser", "parser-partial"):
            if probes_by_schema_direction.get((schema_id, direction), 0) == 0:
                errors.append(
                    f"schema '{schema_id}': missing {direction} probe in coverage-probes")

    seen_rows: set[tuple[str, str, str]] = set()
    row_keys_by_schema: dict[str, set[str]] = {schema_id: set() for schema_id in schema_paths}
    rows_by_probe: dict[str, int] = {probe: 0 for probe in probes}
    reported_schema: set[str] = set()
    for row in rows:
        schema_id = str(row["schema"])
        path = str(row["path"])
        direction = str(row["direction"])
        probe = str(row["probe"])
        number = int(row["number"])
        if schema_id not in rows_by_schema:
            errors.append(
                f"field-coverage:{number}: schema '{schema_id}' is not in the catalog")
            continue
        key = (schema_id, path, direction)
        if key in seen_rows:
            errors.append(
                f"field-coverage:{number}: duplicate row schema '{schema_id}' "
                f"path '{path}' direction '{direction}'")
            continue
        seen_rows.add(key)
        kind = schema_kinds.get(schema_id, "")
        if kind != "config" and direction in ("parser", "parser-partial"):
            errors.append(
                f"field-coverage:{number}: schema '{schema_id}' path '{path}': "
                f"{direction} coverage is only allowed for config schemas")
        known_paths = schema_paths.get(schema_id)
        if known_paths is not None and path not in known_paths:
            errors.append(
                f"field-coverage:{number}: stale path schema '{schema_id}' "
                f"path '{path}' is absent from the schema")
            row_keys_by_schema.setdefault(schema_id, set()).add(path)
            continue
        row_keys_by_schema.setdefault(schema_id, set()).add(path)
        probe_entry = probes.get(probe)
        if probe_entry is None:
            errors.append(
                f"field-coverage:{number}: unknown probe id '{probe}' for "
                f"schema '{schema_id}' path '{path}'")
            continue
        if str(probe_entry["schema"]) != schema_id:
            errors.append(
                f"field-coverage:{number}: probe '{probe}' schema "
                f"'{probe_entry['schema']}' does not match schema '{schema_id}'")
        if str(probe_entry["direction"]) != direction:
            errors.append(
                f"field-coverage:{number}: probe '{probe}' direction "
                f"'{probe_entry['direction']}' does not match row direction "
                f"'{direction}'")
        rows_by_probe[probe] = rows_by_probe.get(probe, 0) + 1

    for probe, count in sorted(rows_by_probe.items()):
        if count == 0:
            errors.append(
                f"probe '{probe}': registered probe is not referenced by the "
                "field-coverage manifest")

    for row in catalog_rows:
        schema_id = str(row["schema"])
        if schema_id not in schema_paths:
            continue
        kind = str(row["kind"])
        required_directions = (["emitter", "parser", "parser-partial"]
                               if kind == "config" else ["emitter"])
        present_paths = row_keys_by_schema.get(schema_id, set())
        for path in schema_paths[schema_id]:
            for direction in required_directions:
                if path in present_paths:
                    # A path present in another direction must not mask a missing one.
                    if (schema_id, path, direction) in seen_rows:
                        continue
                if not any(
                        str(r["schema"]) == schema_id and str(r["path"]) == path
                        and str(r["direction"]) == direction for r in rows):
                    errors.append(
                        f"schema '{schema_id}': property path '{path}' is missing "
                        f"{direction} coverage (missing probe)")
                    reported_schema.add(schema_id)
        for row in rows:
            if str(row["schema"]) != schema_id:
                continue
            path = str(row["path"])
            if path not in schema_paths[schema_id]:
                continue
            direction = str(row["direction"])
            if direction not in required_directions:
                errors.append(
                    f"field-coverage:{row['number']}: schema '{schema_id}' path "
                    f"'{path}' has unexpected direction '{direction}' for kind "
                    f"'{kind}'")

    for message in errors:
        print(message)
    if report:
        for schema_id in sorted(schema_paths):
            schema_rows = [r for r in rows if str(r["schema"]) == schema_id]
            emitter = sum(1 for r in schema_rows if str(r["direction"]) == "emitter")
            parser = sum(1 for r in schema_rows if str(r["direction"]) == "parser")
            partial = sum(1 for r in schema_rows
                          if str(r["direction"]) == "parser-partial")
            print(
                f"field-coverage: schema={schema_id} kind={schema_kinds.get(schema_id)} "
                f"paths={len(schema_paths[schema_id])} rows={len(schema_rows)} "
                f"emitter={emitter} parser={parser} partial={partial}")
    if errors:
        print(f"field-coverage: {len(errors)} violation(s)")
        return 1
    total_paths = sum(len(paths) for paths in schema_paths.values())
    print(
        f"field-coverage: ok ({len(schema_paths)} schema(s); paths={total_paths}; "
        f"rows={len(rows)}; probes={len(probes)}; config="
        f"{sum(1 for k in schema_kinds.values() if k == 'config')})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".", help="repository root (default: .)")
    parser.add_argument("--registry", default=None,
                        help="schema catalog path relative to root")
    parser.add_argument("--probes", default=None,
                        help="probe registry path relative to root")
    parser.add_argument("--manifest", default=None,
                        help="field-coverage manifest path relative to root")
    parser.add_argument("--report", action="store_true",
                        help="print per-schema field-coverage counts")
    args = parser.parse_args()
    root = Path(args.root).resolve()
    if not root.is_dir():
        print(f"field-coverage: root directory not found: {root}", file=sys.stderr)
        return 2
    try:
        return run_check(root, args.registry, args.probes, args.manifest, args.report)
    except (OSError, UsageError, ValueError) as error:
        print(f"field-coverage: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
