#!/usr/bin/env bash
# Nightly Mull mutation run for the critical modules (change quality-9-5, D7).
#
# Requires a build configured with Mull's compiler plugin:
#   -fpass-plugin=/usr/lib/mull-ir-frontend-18 -grecord-command-line
# and the three test binaries built (NEXIGEN_ENABLE_COM=ON for com). Needs
# python3 to read Mull's Elements JSON report.
#
# Usage:
#   scripts/run-mutation.sh <build-dir> [output]
set -u

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${1:?usage: run-mutation.sh <build-dir> [output]}"
OUTPUT="${2:-$ROOT/quality/mutation.tsv}"

command -v mull-runner >/dev/null 2>&1 || {
    echo "mutation: mull-runner not found (install mull-18)" >&2
    exit 2
}
command -v python3 >/dev/null 2>&1 || {
    echo "mutation: python3 not found (needed to read Mull's report)" >&2
    exit 2
}

mkdir -p "$(dirname "$OUTPUT")"
now="$(date -u +%Y-%m-%dT%H:%M:%SZ)"
printf '# module\tmutants\tkilled\tscore\tlast_run\n' > "$OUTPUT"

status=0
for module in core chrono com; do
    binary="$BUILD_DIR/tests/nexigen_${module}_tests"
    if [ ! -x "$binary" ]; then
        echo "mutation: missing $binary" >&2
        printf '%s\t0\t0\t0.0\t%s\n' "$module" "$now" >> "$OUTPUT"
        status=1
        continue
    fi

    log="$BUILD_DIR/mutation-${module}.log"
    report_dir="$BUILD_DIR/mutation-report"
    report="$report_dir/${module}.json"
    mkdir -p "$report_dir"
    rm -f "$report"
    echo "mutation: ${module} -> ${log}"
    # `--allow-surviving` keeps mull-runner's exit status about execution
    # failures only; the score floor is enforced by cmake/check_mutation.py.
    # The Elements JSON is Mull's machine-readable report: Mull's stdout only
    # prints counts for non-empty statuses, so a fully killed module (com)
    # reports no mutant numbers at all.
    if ! mull-runner "$binary" --allow-surviving \
        --reporters Elements --report-dir "$report_dir" --report-name "$module" \
        >"$log" 2>&1; then
        echo "mutation: mull-runner failed for ${module}; see ${log}" >&2
        printf '%s\t0\t0\t0.0\t%s\n' "$module" "$now" >> "$OUTPUT"
        status=1
        continue
    fi

    total=0
    killed=0
    score="0.0"
    read -r total killed score < <(python3 - "$report" <<'PY'
import json
import sys

try:
    with open(sys.argv[1], encoding="utf-8") as handle:
        report = json.load(handle)
    mutants = [m for f in report.get("files", {}).values() for m in f.get("mutants", [])]
except (OSError, ValueError, AttributeError):
    print("0 0 0.0")
    raise SystemExit(0)

total = len(mutants)
# Mull's "Mutation score" treats a timed-out mutant as detected, so `killed`
# is every mutant that did not survive (Killed + Timeout + runtime errors).
survived = sum(1 for m in mutants if m.get("status") == "Survived")
killed = total - survived
score = killed * 100.0 / total if total else 100.0
print(total, killed, f"{score:.1f}")
PY
)
    if [ "$total" -eq 0 ] && [ "$killed" -eq 0 ] && ! grep -q "No mutants found" "$log"; then
        # Unparsable report: keep the 0-score row so the gate fails loudly
        # instead of recording a phantom score.
        echo "mutation: cannot parse the mutants for ${module}; see ${log}" >&2
        status=1
    fi
    printf '%s\t%s\t%s\t%s\t%s\n' "$module" "$total" "$killed" "$score" "$now" >> "$OUTPUT"
done

echo "mutation: wrote $OUTPUT"
exit "$status"
