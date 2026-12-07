#!/usr/bin/env bash
# Nightly fuzz matrix (change quality-9-5, design D6).
#
# Replays every committed corpus and then fuzzes for a bounded time, writing
# quality/fuzz-status.tsv (target, last_run, last_crash_date, corpus_size).
# A crash is recorded and the script exits non-zero so the job is red; the
# status gate then keeps the 48-hour and 30-day clean-window rules.
#
# Usage:
#   scripts/run-fuzz-matrix.sh <build-dir> [seconds-per-target] [output]
set -u

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${1:?usage: run-fuzz-matrix.sh <build-dir> [seconds] [output]}"
SECONDS_PER_TARGET="${2:-30}"
OUTPUT="${3:-$ROOT/quality/fuzz-status.tsv}"

cd "$ROOT" || exit 1
mkdir -p "$(dirname "$OUTPUT")"

TARGETS=(
    "http_parse:nexigen_http_parse_fuzz"
    "eds_sdo:nexigen_eds_sdo_fuzz"
    "nxrec_reader:nexigen_nxrec_reader_fuzz"
    "mcap_chunk:nexigen_mcap_chunk_fuzz"
    "settings_json:nexigen_settings_json_fuzz"
    "schema_descriptor:nexigen_schema_descriptor_fuzz"
)

previous="$OUTPUT"
if [ -f "$previous" ]; then
    cp "$previous" "$previous.previous"
fi

now="$(date -u +%Y-%m-%dT%H:%M:%SZ)"
today="$(date -u +%Y-%m-%d)"
printf '# target\tlast_run\tlast_crash_date\tcorpus_size\n' > "$OUTPUT"
crashed=0

for entry in "${TARGETS[@]}"; do
    target="${entry%%:*}"
    executable="${entry#*:}"
    corpus="$ROOT/tests/fuzz/corpus/$target"
    exe="$BUILD_DIR/$executable"
    size=0
    if [ -d "$corpus" ]; then
        size="$(find "$corpus" -type f | wc -l | tr -d ' ')"
    fi

    crash_date="-"
    if [ -f "$previous.previous" ]; then
        crash_date="$(awk -F'\t' -v t="$target" '$1 == t { print $3 }' "$previous.previous")"
        [ -z "$crash_date" ] && crash_date="-"
    fi

    if [ ! -x "$exe" ]; then
        echo "fuzz-matrix: missing ${executable}; recording the target as not run" >&2
        printf '%s\t-\t%s\t%s\n' "$target" "$crash_date" "$size" >> "$OUTPUT"
        crashed=1
        continue
    fi

    echo "fuzz-matrix: ${target} (${SECONDS_PER_TARGET}s, ${size} corpus file(s))"
    if ! "$exe" -max_total_time="$SECONDS_PER_TARGET" "$corpus" \
        >"$BUILD_DIR/fuzz-${target}.log" 2>&1; then
        crash_date="$today"
        crashed=1
        echo "fuzz-matrix: ${target} CRASHED; see $BUILD_DIR/fuzz-${target}.log" >&2
    fi
    printf '%s\t%s\t%s\t%s\n' "$target" "$now" "$crash_date" "$size" >> "$OUTPUT"
done

rm -f "$previous.previous"
echo "fuzz-matrix: wrote $OUTPUT"
exit "$crashed"
