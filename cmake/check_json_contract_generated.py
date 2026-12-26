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
    # Avoid duplicating identical stale-manifest messages from both checks.
    combined: list[str] = []
    for message in stale + parity:
        if message not in combined:
            combined.append(message)
    if report:
        for descriptor in compiled:
            counts = descriptor["counts"]
            print(
                f"json-contracts: schema={descriptor['schema']} "
                f"version={descriptor['version']} kind={descriptor['kind']} "
                f"nodes={counts['nodes']} fields={counts['fields']} "
                f"required={counts['required']} sha256={descriptor['sha256']}")
    if combined:
        for message in combined:
            print(message)
        print(f"json-contracts: {len(combined)} violation(s)")
        return 1
    nodes = sum(int(d["counts"]["nodes"]) for d in compiled)
    fields = sum(int(d["counts"]["fields"]) for d in compiled)
    required = sum(int(d["counts"]["required"]) for d in compiled)
    print(
        f"json-contracts: ok ({len(compiled)} schema(s); nodes={nodes}; "
        f"fields={fields}; required={required}; catalog_coverage=all)")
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
