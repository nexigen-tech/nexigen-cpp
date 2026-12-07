#!/usr/bin/env bash
# Nightly flake report (change quality-9-5, design D4).
#
# Runs the quarantined tests plus a fixed sample of the suite N times each and
# writes quality/flake-report.tsv (test, runs, failures). The ordinary ctest
# run ignores quarantined tests; this script is meant for a build configured
# with -DNEXIGEN_RUN_QUARANTINE=ON so they are actually executed.
#
# Usage:
#   scripts/run-flake-report.sh <build-dir> [runs]
#
# Environment:
#   FLAKE_REPORT   output path (default: quality/flake-report.tsv)
#   FLAKE_SAMPLE   space-separated test names for the suite sample
set -u

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${1:?usage: run-flake-report.sh <build-dir> [runs]}"
RUNS="${2:-20}"
OUTPUT="${FLAKE_REPORT:-$ROOT/quality/flake-report.tsv}"
SAMPLE="${FLAKE_SAMPLE:-nexigen_core_tests nexigen_chrono_tests nexigen_exec_tests}"

cd "$ROOT" || exit 1
command -v ctest >/dev/null 2>&1 || { echo "flake-report: ctest not found" >&2; exit 2; }

tests=()
for test in $SAMPLE; do
    tests+=("$test")
done
if [ -f cmake/quarantine.tsv ]; then
    while IFS=$'\t' read -r test _owner _deadline _reason; do
        case "$test" in
            ""|"#"*) continue ;;
        esac
        tests+=("$test")
    done < cmake/quarantine.tsv
fi

# Deduplicate while preserving order.
declare -A seen=()
unique=()
for test in "${tests[@]}"; do
    if [ -z "${seen[$test]:-}" ]; then
        seen[$test]=1
        unique+=("$test")
    fi
done

mkdir -p "$(dirname "$OUTPUT")"
printf 'test\truns\tfailures\n' > "$OUTPUT"
for test in "${unique[@]}"; do
    failures=0
    for _ in $(seq 1 "$RUNS"); do
        if ! ctest --test-dir "$BUILD_DIR" -R "^${test}$" --output-on-failure \
            >/dev/null 2>&1; then
            failures=$((failures + 1))
        fi
    done
    printf '%s\t%s\t%s\n' "$test" "$RUNS" "$failures" >> "$OUTPUT"
    printf 'flake-report: %-40s %s/%s failed\n' "$test" "$failures" "$RUNS"
done

echo "flake-report: wrote $OUTPUT"
# The gate decides whether a failure is tolerable (rate ceiling); do not fail
# the job here so the report is always uploaded.
exit 0
