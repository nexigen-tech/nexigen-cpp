#!/usr/bin/env python3
"""Enforce the versioned external JSON Schema catalog and compatibility policy (ADR 0107/0109).

`quality/json-schemas.tsv` is the strict versioned catalog of external JSON
contracts. Schema files live under `schemas/{observe,config}/<schema>.schema.json`
and golden valid/invalid examples under `schemas/examples/<schema>/{valid,invalid}/`.
This gate imports the shared stdlib-only engine `cmake/json_schema_engine.py`
(catalog/schema metadata validation, local references, subset instance
validator, example discovery, platform-contract sync and baseline structural
compatibility) and adds the command-line report. No duplicate local validator
remains here.

Usage:
  check_json_schema_compatibility.py [--root DIR] [--registry PATH]
                                     [--baseline PATH] [--git-ref REF]
                                     [--report]

Exit codes:
  0  clean
  1  policy violation
  2  usage or read error
"""

from __future__ import annotations

import argparse
import json
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from json_schema_engine import (  # noqa: E402
    DEFAULT_GIT_REF,
    DEFAULT_REGISTRY,
    KINDS,
    UsageError,
    check_platform_contract,
    compare_baseline,
    parse_catalog,
    validate_examples,
    validate_schema_document,
)


# ---------------------------------------------------------------------------
# main check


def run_check(root: Path, registry: Path, baseline_path: str | None,
              git_ref: str, report: bool) -> int:
    try:
        text = registry.read_text(encoding="utf-8")
    except OSError as error:
        raise UsageError(f"cannot read registry {registry}: {error}") from error
    schemas_version, rows, errors = parse_catalog(text, root, check_tree=True)
    current_schemas: dict[str, dict[str, object]] = {}
    example_counts: dict[str, tuple[int, int]] = {}
    for row in rows:
        schema_id = str(row["schema"])
        schema_path = root / str(row["schema_file"])
        try:
            schema = json.loads(schema_path.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError) as error:
            errors.append(f"schema '{schema_id}': cannot parse {row['schema_file']}: {error}")
            continue
        if not isinstance(schema, dict):
            errors.append(f"schema '{schema_id}': root must be a JSON object")
            continue
        current_schemas[schema_id] = schema
        errors.extend(validate_schema_document(schema, row, root))
        example_errors, valid_count, invalid_count = validate_examples(root, row, schema)
        errors.extend(example_errors)
        example_counts[schema_id] = (valid_count, invalid_count)
    if schemas_version is not None:
        contract_errors, migration = check_platform_contract(
            root, registry, schemas_version, rows)
        errors.extend(contract_errors)
        compat_errors, compatibility, _ = compare_baseline(
            root, registry, git_ref, schemas_version, rows, baseline_path,
            current_schemas)
        errors.extend(compat_errors)
    else:
        migration = []
        compatibility = []
    kind_counts = Counter(str(row["kind"]) for row in rows)
    if report:
        for row in rows:
            schema_id = str(row["schema"])
            valid_count, invalid_count = example_counts.get(schema_id, (0, 0))
            print(
                f"json-schemas: {schema_id} version={row['version']} "
                f"kind={row['kind']} status={row['status']} "
                f"valid_examples={valid_count} invalid_examples={invalid_count}")
        print(
            f"json-schemas: schemas={len(rows)} schemas_version={schemas_version} "
            f"valid_examples={sum(v for v, _ in example_counts.values())} "
            f"invalid_examples={sum(i for _, i in example_counts.values())}")
        for kind in sorted(KINDS):
            print(f"json-schemas: kind {kind}={kind_counts.get(kind, 0)}")
        print(f"json-schemas: migration_candidates={len(migration)}")
        for candidate in migration:
            print(f"json-schemas: migration_candidate {candidate}")
        for item in compatibility:
            print(f"json-schemas: compatibility {item}")
    if errors:
        for message in errors:
            print(message)
        print(f"json-schemas: {len(errors)} violation(s)")
        return 1
    summary = " ".join(
        f"{kind}={kind_counts.get(kind, 0)}" for kind in sorted(KINDS))
    print(
        f"json-schemas: ok ({len(rows)} schema(s); schemas_version "
        f"{schemas_version}; valid_examples="
        f"{sum(v for v, _ in example_counts.values())} invalid_examples="
        f"{sum(i for _, i in example_counts.values())}; migration_candidates="
        f"{len(migration)}; {summary})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".", help="repository root (default: .)")
    parser.add_argument(
        "--registry", default=None,
        help=f"catalog path relative to root (default: {DEFAULT_REGISTRY})")
    parser.add_argument(
        "--baseline", default=None,
        help="baseline catalog file or directory (default: git show <git-ref>:<registry>)")
    parser.add_argument(
        "--git-ref", default=DEFAULT_GIT_REF,
        help=f"revision holding the accepted baseline (default: {DEFAULT_GIT_REF})")
    parser.add_argument(
        "--report", action="store_true",
        help="print schema inventory, example counts, kinds and compatibility")
    args = parser.parse_args()
    root = Path(args.root).resolve()
    if not root.is_dir():
        print(f"json-schemas: root directory not found: {root}", file=sys.stderr)
        return 2
    registry = Path(args.registry) if args.registry else Path(DEFAULT_REGISTRY)
    if not registry.is_absolute():
        registry = root / registry
    try:
        return run_check(root, registry, args.baseline, args.git_ref, args.report)
    except UsageError as error:
        print(f"json-schemas: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
