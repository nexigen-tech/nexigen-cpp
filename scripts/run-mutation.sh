#!/usr/bin/env bash
# Nightly Mull mutation run for the critical modules (change quality-9-5, D7;
# honest scoring per change honest-mutation-measurement, D1-D4).
#
# Requires a build configured with Mull's compiler plugin:
#   -fpass-plugin=/usr/lib/mull-ir-frontend-18 -grecord-command-line
# and the three test binaries built (NEXIGEN_ENABLE_COM=ON for com). Needs
# python3 to read Mull's Elements JSON report.
#
# `--rescore` skips mull-runner and recomputes the TSV from reports already in
# <build-dir>/mutation-report, preserving each report's mtime as last_run.
# `MUTATION_NO_CACHE=1` disables Mull's result cache for a clean rerun.
# `MUTATION_WORKERS=N` (default 1) sets Mull's parallel workers; serialized
# execution is reproducible for the timing-sensitive suites.
# `MUTATION_RUNS=N` (default 2) runs each module N times and merges mutant
# statuses conservatively: a kill must appear in every run, and a timeout must
# appear in every run; anything mixed counts as survived.
#
# Usage:
#   scripts/run-mutation.sh [--rescore] <build-dir> [output]
set -u

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
RESCORE=0
if [ "${1:-}" = "--rescore" ]; then
    RESCORE=1
    shift
fi
BUILD_DIR="${1:?usage: run-mutation.sh [--rescore] <build-dir> [output]}"
OUTPUT="${2:-$ROOT/quality/mutation.tsv}"
SURVIVORS_OUT="$(dirname "$OUTPUT")/mutation-survivors.tsv"
READER="$ROOT/cmake/mutation_score.py"

if [ "$RESCORE" -eq 0 ]; then
    command -v mull-runner >/dev/null 2>&1 || {
        echo "mutation: mull-runner not found (install mull-18)" >&2
        exit 2
    }
fi
command -v python3 >/dev/null 2>&1 || {
    echo "mutation: python3 not found (needed to read Mull's report)" >&2
    exit 2
}
[ -f "$READER" ] || {
    echo "mutation: missing $READER" >&2
    exit 2
}

mkdir -p "$(dirname "$OUTPUT")"
now="$(date -u +%Y-%m-%dT%H:%M:%SZ)"
printf '# module\tmutants\tkilled\tsurvived\ttimeout\tscore\tborrowed\tlast_run\n' > "$OUTPUT"

survivors_tmp="$(mktemp)"
trap 'rm -f "$survivors_tmp"' EXIT

cache_args=()
if [ "${MUTATION_NO_CACHE:-0}" = "1" ]; then
    cache_args+=(--no-cache)
fi

# Serialized mutation execution is reproducible: parallel workers make the
# timing-sensitive suites flip killed/survived between runs. Keep this at 1
# unless a measured reason to change it is recorded.
workers="${MUTATION_WORKERS:-1}"
case "$workers" in
    ''|*[!0-9]*)
        echo "mutation: MUTATION_WORKERS must be a positive integer" >&2
        exit 2
        ;;
esac
[ "$workers" -ge 1 ] || {
    echo "mutation: MUTATION_WORKERS must be a positive integer" >&2
    exit 2
}
worker_args=(--workers "$workers")

RUNS="${MUTATION_RUNS:-2}"
case "$RUNS" in
    ''|*[!0-9]*)
        echo "mutation: MUTATION_RUNS must be a positive integer" >&2
        exit 2
        ;;
esac
[ "$RUNS" -ge 1 ] || {
    echo "mutation: MUTATION_RUNS must be a positive integer" >&2
    exit 2
}

status=0
for module in core chrono com; do
    binary="$BUILD_DIR/tests/nexigen_${module}_tests"
    report_dir="$BUILD_DIR/mutation-report"
    report_args=()
    last_run=""
    last_log=""

    if [ "$RESCORE" -eq 0 ]; then
        if [ ! -x "$binary" ]; then
            echo "mutation: missing $binary" >&2
            printf '%s\t0\t0\t0\t0\t0.0\t0\t%s\n' "$module" "$now" >> "$OUTPUT"
            status=1
            continue
        fi

        mkdir -p "$report_dir"
        last_run="$now"
        failed=0
        for run in $(seq 1 "$RUNS"); do
            report="$report_dir/${module}-run${run}.json"
            log="$BUILD_DIR/mutation-${module}-run${run}.log"
            rm -f "$report"
            echo "mutation: ${module} run ${run}/${RUNS} -> ${log}"
            # `--allow-surviving` keeps mull-runner's exit status about execution
            # failures only; the score floor is enforced by cmake/check_mutation.py.
            # The Elements JSON is Mull's machine-readable report: Mull's stdout only
            # prints counts for non-empty statuses, so a fully killed module (com)
            # reports no mutant numbers at all.
            if ! mull-runner "$binary" --allow-surviving "${cache_args[@]}" \
                "${worker_args[@]}" --reporters Elements --report-dir "$report_dir" \
                --report-name "${module}-run${run}" >"$log" 2>&1; then
                echo "mutation: mull-runner failed for ${module} run ${run}; see ${log}" >&2
                failed=1
                break
            fi
            if [ ! -f "$report" ]; then
                echo "mutation: mull-runner produced no report for ${module} run ${run}" >&2
                failed=1
                break
            fi
            report_args+=(--report "$report")
            last_log="$log"
        done
        if [ "$failed" -ne 0 ]; then
            printf '%s\t0\t0\t0\t0\t0.0\t0\t%s\n' "$module" "$now" >> "$OUTPUT"
            status=1
            continue
        fi
    else
        for report in "$report_dir/${module}"-run*.json; do
            [ -f "$report" ] || continue
            report_args+=(--report "$report")
            stamp="$(date -u -r "$report" +%Y-%m-%dT%H:%M:%SZ)"
            if [ -z "$last_run" ] || [ "$stamp" \> "$last_run" ]; then
                last_run="$stamp"
            fi
        done
        if [ "${#report_args[@]}" -eq 0 ]; then
            legacy="$report_dir/${module}.json"
            if [ ! -f "$legacy" ]; then
                echo "mutation: missing report $legacy (--rescore)" >&2
                printf '%s\t0\t0\t0\t0\t0.0\t0\t%s\n' "$module" "$now" >> "$OUTPUT"
                status=1
                continue
            fi
            report_args+=(--report "$legacy")
            last_run="$(date -u -r "$legacy" +%Y-%m-%dT%H:%M:%SZ)"
        fi
    fi

    if ! row="$(python3 "$READER" "${report_args[@]}" --module "$module" \
        --root "$ROOT" --format tsv --last-run "$last_run")"; then
        echo "mutation: cannot score ${module}'s reports; see $report_dir" >&2
        printf '%s\t0\t0\t0\t0\t0.0\t0\t%s\n' "$module" "$last_run" >> "$OUTPUT"
        status=1
        continue
    fi
    printf '%s\n' "$row" >> "$OUTPUT"
    python3 "$READER" "${report_args[@]}" --module "$module" --root "$ROOT" \
        --format survivors >> "$survivors_tmp" || status=1

    mutants="$(printf '%s\n' "$row" | cut -f2)"
    if [ "$RESCORE" -eq 0 ] && [ "$mutants" -eq 0 ] && [ -n "$last_log" ] \
        && ! grep -q "No mutants found" "$last_log"; then
        # Unparsable report: keep the 0-score row so the gate fails loudly
        # instead of recording a phantom score.
        echo "mutation: no mutants parsed for ${module}; see ${last_log}" >&2
        status=1
    fi
done

{
    printf '# module\tfile\tsurvivors\n'
    sort -t$'\t' -k3,3nr -k2,2 "$survivors_tmp"
} > "$SURVIVORS_OUT"

echo "mutation: wrote $OUTPUT"
echo "mutation: wrote $SURVIVORS_OUT"
exit "$status"
