#!/usr/bin/env bash
# Nightly Mull mutation run for the critical modules (change quality-9-5, D7).
#
# Requires a build configured with Mull's compiler plugin:
#   -fpass-plugin=/usr/lib/mull-ir-frontend-18 -grecord-command-line
# and the three test binaries built (NEXIGEN_ENABLE_COM=ON for com).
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
    echo "mutation: ${module} -> ${log}"
    if ! mull-runner "$binary" >"$log" 2>&1; then
        echo "mutation: mull-runner failed for ${module}; see ${log}" >&2
        printf '%s\t0\t0\t0.0\t%s\n' "$module" "$now" >> "$OUTPUT"
        status=1
        continue
    fi

    score="$(sed -n 's/.*Mutation score: \([0-9][0-9.]*\)%.*/\1/p' "$log" | tail -1)"
    if [ -z "$score" ]; then
        if grep -q "No mutants found" "$log"; then
            score="100.0"
        else
            echo "mutation: cannot parse the score for ${module}; see ${log}" >&2
            score="0.0"
            status=1
        fi
    fi
    killed="$(sed -n 's/.*Killed mutants (\([0-9][0-9]*\)\/\([0-9][0-9]*\)).*/\1/p' "$log" | tail -1)"
    total="$(sed -n 's/.*Killed mutants (\([0-9][0-9]*\)\/\([0-9][0-9]*\)).*/\2/p' "$log" | tail -1)"
    [ -n "$killed" ] || killed="0"
    [ -n "$total" ] || total="0"
    printf '%s\t%s\t%s\t%s\t%s\n' "$module" "$total" "$killed" "$score" "$now" >> "$OUTPUT"
done

echo "mutation: wrote $OUTPUT"
exit "$status"
