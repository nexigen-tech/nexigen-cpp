#!/usr/bin/env bash
# Run the canonical eight-cell test matrix sequentially with -j 64.
# See quality/test-matrix.tsv and docs/agents/quality-gates.md.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
exec python3 "$ROOT/cmake/run_test_matrix.py" --root "$ROOT" "$@"
