#!/usr/bin/env python3
"""Enforce generated JSON schema descriptor freshness and catalog parity (ADR 0109).

Wraps `cmake/generate_json_schema_contracts.py --check`: validates the catalog
and schema files through the shared engine, verifies the committed descriptor
header and manifest are byte-identical to regenerated deterministic output,
checks manifest rows/hashes/counts against the compiled descriptors, and
reports the schema/descriptor/node/field inventory. It never writes files.

Usage:
  check_json_contract_generated.py [--root DIR] [--registry PATH] [--report]

Exit codes: 0 clean, 1 violation, 2 usage or read error.
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import generate_json_schema_contracts as generator  # noqa: E402
from json_schema_engine import UsageError  # noqa: E402


def check_manifest_parity(compiled: list[dict[str, object]],
                          expected_manifest: str,
                          committed_manifest: str | None) -> list[str]:
    errors: list[str] = []
    lines = expected_manifest.splitlines()
    if len(lines) < 2 or lines[0] != generator.MANIFEST_VERSION_HEADER:
        return ["generated manifest: missing '# json_descriptors 1' header"]
    if lines[1] != generator.MANIFEST_HEADER:
        return [f"generated manifest: header must be '{generator.MANIFEST_HEADER}'"]
    if committed_manifest is None:
        return []
    committed_lines = committed_manifest.splitlines()
    if len(committed_lines) < 2 or committed_lines[0] != generator.MANIFEST_VERSION_HEADER:
        errors.append("generated manifest: committed header/version line is malformed")
    if len(committed_lines) < 2 or committed_lines[1] != generator.MANIFEST_HEADER:
        errors.append("generated manifest: committed column header is malformed")
    expected_rows = generator._manifest_rows(expected_manifest)
    committed_rows = generator._manifest_rows(committed_manifest)
    for descriptor in compiled:
        schema_id = str(descriptor["schema"])
        row = expected_rows.get(schema_id)
        if row is None:
            errors.append(f"schema '{schema_id}': missing descriptor manifest row")
            continue
        counts = descriptor["counts"]
        if (int(row[3]), int(row[4]), int(row[5])) != (
                int(counts["nodes"]), int(counts["fields"]), int(counts["required"])):
            errors.append(
                f"schema '{schema_id}': manifest counts do not match descriptor counts")
        if committed_rows.get(schema_id) != row:
            errors.append(
                f"schema '{schema_id}': stale generated manifest "
                f"{generator.MANIFEST_PATH}")
    extra = sorted(set(committed_rows) - set(expected_rows))
    for schema_id in extra:
        errors.append(
            f"schema '{schema_id}': unexpected row in generated manifest "
            f"{generator.MANIFEST_PATH}")
    return errors


def check_production_manifest_parity(compiled: list[dict[str, object]],
                                     expected_manifest: str,
                                     committed_manifest: str | None) -> list[str]:
    errors: list[str] = []
    lines = expected_manifest.splitlines()
    if (len(lines) < 2
            or lines[0] != generator.PRODUCTION_MANIFEST_VERSION_HEADER):
        return ["generated production manifest: missing "
                "'# production_descriptors 3' header"]
    if lines[1] != generator.PRODUCTION_MANIFEST_HEADER:
        return ["generated production manifest: header must be "
                f"'{generator.PRODUCTION_MANIFEST_HEADER}'"]
    configs = generator._config_descriptors(compiled)
    expected = {str(d["schema"]): d for d in configs}
    expected_rows: dict[tuple[str, str, str], list[str]] = {}
    expected_entries: dict[tuple[str, str, str], dict[str, object]] = {}
    for descriptor in configs:
        owner = generator.production_owner(descriptor)
        schema_id = str(descriptor["schema"])
        for profile in descriptor.get("profiles", []):
            profile_name = str(profile["profile"])
            key = (owner, schema_id, profile_name)
            expected_entries[key] = profile
    expected_rows = generator._production_manifest_rows(expected_manifest)
    if committed_manifest is None:
        return errors
    committed_lines = committed_manifest.splitlines()
    if (len(committed_lines) < 2
            or committed_lines[0] != generator.PRODUCTION_MANIFEST_VERSION_HEADER):
        errors.append(
            "generated production manifest: committed header/version line is "
            "malformed (expected '# production_descriptors 3')")
    if (len(committed_lines) < 2
            or committed_lines[1] != generator.PRODUCTION_MANIFEST_HEADER):
        errors.append("generated production manifest: committed column header is malformed")
    committed_rows = generator._production_manifest_rows(committed_manifest)
    seen_schemas: dict[str, int] = {}
    for key, row in sorted(expected_rows.items()):
        owner, schema_id, profile_name = key
        seen_schemas[schema_id] = seen_schemas.get(schema_id, 0) + 1
        descriptor = expected.get(schema_id)
        if descriptor is None:
            errors.append(
                f"schema '{schema_id}': production manifest row for non-config schema "
                f"(owner '{owner}', profile '{profile_name}')")
            continue
        expected_owner = generator.production_owner(descriptor)
        if owner != expected_owner:
            errors.append(
                f"schema '{schema_id}': production manifest owner '{owner}' does not match "
                f"catalog owner '{expected_owner}'")
        expected_header = generator.production_header_path(expected_owner)
        expected_source = generator.production_unit_path(expected_owner)
        profile = expected_entries.get((expected_owner, schema_id, profile_name))
        if profile is None:
            errors.append(
                f"schema '{schema_id}': unexpected production manifest profile "
                f"'{profile_name}' (owner '{owner}')")
            continue
        expected_normalizer = str(profile["normalizer_symbol"] or "-")
        if row[4] != expected_header:
            errors.append(
                f"schema '{schema_id}': production manifest header '{row[4]}' does not match "
                f"owner header '{expected_header}'")
        if row[5] != expected_source:
            errors.append(
                f"schema '{schema_id}': production manifest source '{row[5]}' does not "
                f"match owner source '{expected_source}'")
        if row[6] != str(profile["validator_symbol"]):
            errors.append(
                f"schema '{schema_id}': production manifest symbol '{row[6]}' does not match "
                f"'{profile['validator_symbol']}'")
        if row[7] != expected_normalizer:
            errors.append(
                f"schema '{schema_id}': production manifest normalizer '{row[7]}' does not "
                f"match '{expected_normalizer}'")
        counts = profile["counts"]
        if (int(row[2]), int(row[8]), int(row[9]), int(row[10])) != (
                int(descriptor["version"]), int(counts["nodes"]),
                int(counts["fields"]), int(counts["required"])):
            errors.append(
                f"schema '{schema_id}': production manifest counts/version for profile "
                f"'{profile_name}' do not match generated descriptors")
        if row[11] != str(profile["sha256"]):
            errors.append(
                f"schema '{schema_id}': production manifest sha256 for profile "
                f"'{profile_name}' does not match descriptor")
        committed_row = committed_rows.get(key)
        if committed_row != row:
            errors.append(
                f"schema '{schema_id}': stale generated production manifest "
                f"{generator.PRODUCTION_MANIFEST_PATH} (owner '{owner}', profile "
                f"'{profile_name}')")
            if committed_row is not None:
                if committed_row[2] != row[2]:
                    errors.append(
                        f"schema '{schema_id}': production manifest version does not match")
                if committed_row[4] != row[4]:
                    errors.append(
                        f"schema '{schema_id}': production manifest header "
                        f"'{committed_row[4]}' does not match owner header '{row[4]}'")
                if committed_row[5] != row[5]:
                    errors.append(
                        f"schema '{schema_id}': production manifest source "
                        f"'{committed_row[5]}' does not match owner source '{row[5]}'")
                if committed_row[6] != row[6]:
                    errors.append(
                        f"schema '{schema_id}': production manifest symbol "
                        f"'{committed_row[6]}' does not match '{row[6]}'")
                if committed_row[7] != row[7]:
                    errors.append(
                        f"schema '{schema_id}': production manifest normalizer "
                        f"'{committed_row[7]}' does not match '{row[7]}'")
                if committed_row[8:11] != row[8:11]:
                    errors.append(
                        f"schema '{schema_id}': production manifest counts do not match "
                        "generated descriptors")
                if committed_row[11] != row[11]:
                    errors.append(
                        f"schema '{schema_id}': production manifest sha256 does not match "
                        "descriptor")
    extra = sorted(set(committed_rows) - set(expected_rows))
    for owner, schema_id, profile_name in extra:
        descriptor = expected.get(schema_id)
        if descriptor is None:
            errors.append(
                f"schema '{schema_id}': unexpected production manifest row for owner "
                f"'{owner}' profile '{profile_name}' in "
                f"{generator.PRODUCTION_MANIFEST_PATH}")
        else:
            expected_owner = generator.production_owner(descriptor)
            errors.append(
                f"schema '{schema_id}': production manifest owner '{owner}' profile "
                f"'{profile_name}' does not match catalog owner '{expected_owner}'")
            committed_row = committed_rows.get((owner, schema_id, profile_name))
            expected_row = expected_rows.get((expected_owner, schema_id, profile_name))
            if committed_row is not None and expected_row is not None:
                if committed_row[4] != expected_row[4]:
                    errors.append(
                        f"schema '{schema_id}': production manifest header "
                        f"'{committed_row[4]}' does not match owner header "
                        f"'{expected_row[4]}'")
                if committed_row[5] != expected_row[5]:
                    errors.append(
                        f"schema '{schema_id}': production manifest source "
                        f"'{committed_row[5]}' does not match owner source "
                        f"'{expected_row[5]}'")
                if committed_row[6] != expected_row[6]:
                    errors.append(
                        f"schema '{schema_id}': production manifest symbol "
                        f"'{committed_row[6]}' does not match '{expected_row[6]}'")
                if committed_row[7] != expected_row[7]:
                    errors.append(
                        f"schema '{schema_id}': production manifest normalizer "
                        f"'{committed_row[7]}' does not match '{expected_row[7]}'")
                if committed_row[11] != expected_row[11]:
                    errors.append(
                        f"schema '{schema_id}': production manifest sha256 does not match "
                        "descriptor")
    for schema_id in sorted(set(expected) - set(seen_schemas)):
        errors.append(
            f"schema '{schema_id}': missing production manifest row "
            f"{generator.PRODUCTION_MANIFEST_PATH}")
    for schema_id, descriptor in sorted(expected.items()):
        expected_profiles = sorted(
            str(item["profile"]) for item in descriptor.get("profiles", []))
        if not expected_profiles:
            errors.append(
                f"schema '{schema_id}': missing production profile descriptors")
    return errors


def production_report(compiled: list[dict[str, object]]) -> list[str]:
    owners: dict[str, list[str]] = {}
    profiles_by_owner: dict[str, int] = {}
    normalizers_by_owner: dict[str, int] = {}
    for descriptor in generator._config_descriptors(compiled):
        owner = generator.production_owner(descriptor)
        owners.setdefault(owner, []).append(str(descriptor["schema"]))
        profiles = descriptor.get("profiles", [])
        profiles_by_owner[owner] = profiles_by_owner.get(owner, 0) + len(profiles)
        normalizers_by_owner[owner] = normalizers_by_owner.get(owner, 0) + sum(
            1 for item in profiles if item.get("normalizer_symbol"))
    lines: list[str] = []
    for owner in sorted(owners):
        schemas = sorted(owners[owner])
        lines.append(
            f"json-contracts: production owner={owner} validators={len(schemas)} "
            f"profiles={profiles_by_owner.get(owner, 0)} "
            f"normalizers={normalizers_by_owner.get(owner, 0)} "
            f"header={generator.production_header_path(owner)} "
            f"source={generator.production_unit_path(owner)} "
            f"schemas={','.join(schemas)}")
    return lines


def run_check(root: Path, report: bool, registry: str | None = None) -> int:
    compiled, errors = generator.compile_contracts(root, registry)
    if errors:
        for message in errors:
            print(message)
        print(f"json-contracts: {len(errors)} violation(s)")
        return 1
    outputs = generator.render_outputs(compiled)
    stale = generator.check_outputs(root, compiled, outputs)
    manifest_path = root / generator.MANIFEST_PATH
    committed_manifest = (manifest_path.read_text(encoding="utf-8", errors="replace")
                          if manifest_path.is_file() else None)
    parity = check_manifest_parity(compiled, outputs[generator.MANIFEST_PATH],
                                   committed_manifest)
    production_path = root / generator.PRODUCTION_MANIFEST_PATH
    committed_production = (production_path.read_text(encoding="utf-8", errors="replace")
                            if production_path.is_file() else None)
    production_parity = check_production_manifest_parity(
        compiled, outputs[generator.PRODUCTION_MANIFEST_PATH], committed_production)
    # Avoid duplicating identical stale-manifest messages from both checks.
    combined: list[str] = []
    for message in stale + parity + production_parity:
        if message not in combined:
            combined.append(message)
    configs = generator._config_descriptors(compiled)
    production_header_lines = generator.production_header_lines(outputs, compiled)
    production_unit_lines = generator.production_unit_lines(outputs, compiled)
    production_lines = generator.production_generated_lines(outputs, compiled)
    runtime_report = (
        f"production_runtime=nexigen/core/json_field.hpp; "
        f"production_engine_copies=0; "
        f"production_header_lines={production_header_lines}; "
        f"production_unit_lines={production_unit_lines}; "
        f"production_lines={production_lines}")
    if report:
        for descriptor in compiled:
            counts = descriptor["counts"]
            print(
                f"json-contracts: schema={descriptor['schema']} "
                f"version={descriptor['version']} kind={descriptor['kind']} "
                f"nodes={counts['nodes']} fields={counts['fields']} "
                f"required={counts['required']} sha256={descriptor['sha256']}")
        for line in production_report(compiled):
            print(line)
        print(f"json-contracts: {runtime_report}")
    if combined:
        for message in combined:
            print(message)
        print(f"json-contracts: {len(combined)} violation(s)")
        return 1
    nodes = sum(int(d["counts"]["nodes"]) for d in compiled)
    fields = sum(int(d["counts"]["fields"]) for d in compiled)
    required = sum(int(d["counts"]["required"]) for d in compiled)
    owners = {generator.production_owner(d) for d in configs}
    profiles = sum(len(d.get("profiles", [])) for d in configs)
    normalizers = sum(
        1 for d in configs for profile in d.get("profiles", [])
        if profile.get("normalizer_symbol"))
    print(
        f"json-contracts: ok ({len(compiled)} schema(s); nodes={nodes}; "
        f"fields={fields}; required={required}; catalog_coverage=all; "
        f"production_validators={len(configs)}; production_profiles={profiles}; "
        f"production_normalizers={normalizers}; production_owners={len(owners)}; "
        f"{runtime_report})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".", help="repository root (default: .)")
    parser.add_argument("--registry", default=None,
                        help="catalog path relative to root")
    parser.add_argument("--report", action="store_true",
                        help="print schema descriptor inventory and counts")
    args = parser.parse_args()
    root = Path(args.root).resolve()
    if not root.is_dir():
        print(f"json-contracts: root directory not found: {root}", file=sys.stderr)
        return 2
    if args.registry:
        # The generator resolves the default catalog; an explicit registry is
        # validated for readability before delegating.
        registry = Path(args.registry)
        if not registry.is_absolute():
            registry = root / registry
        if not registry.is_file():
            print(f"json-contracts: cannot read registry {registry}", file=sys.stderr)
            return 2
    try:
        return run_check(root, args.report, args.registry)
    except (OSError, UsageError, ValueError) as error:
        print(f"json-contracts: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
