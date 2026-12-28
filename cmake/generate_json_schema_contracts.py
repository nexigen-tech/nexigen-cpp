#!/usr/bin/env python3
"""Generate deterministic build-tree-only C++ JSON schema contract descriptors (ADR 0109).

Reads `quality/json-schemas.tsv` and every registered schema through the shared
stdlib-only engine `cmake/json_schema_engine.py`, validates the complete input
before touching any output, and emits the test-support descriptor header and
manifest plus the paired owner-local production declaration headers and
compiled units.

The generator is a thin CLI facade over the private bounded modules
`json_contract_model.py`, `json_contract_compiler.py`,
`json_contract_render.py` and `json_contract_guard.py` (ADR 0127).

Output is deterministic: no timestamps, host paths or pointers. Malformed
schemas, unsupported keywords or non-local refs fail before any write.

Usage:
  generate_json_schema_contracts.py [--root DIR] [--write|--check] [--report]

Exit codes: 0 clean, 1 violation, 2 usage or read error.
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from json_contract_compiler import (  # noqa: E402
    UsageError,
    compile_contracts,
)
from json_contract_guard import check_outputs  # noqa: E402
from json_contract_render import render_outputs  # noqa: E402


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
