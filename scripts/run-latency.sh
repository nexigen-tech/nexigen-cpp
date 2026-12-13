#!/usr/bin/env bash
# Run the five pinned-host latency scenarios and publish the artifact atomically.
#
# Usage:
#   scripts/run-latency.sh <build-dir> [output]
#
# <build-dir> must hold an opt-in `nexigen-latency` built with
# -DNEXIGEN_BUILD_LATENCY_BENCHMARKS=ON (the nightly job also enables COM).
# The default output is quality/latency.tsv; the file is a nightly artifact and
# is never committed. A failed scenario removes the temporary file, so a
# partial artifact is never renamed into place.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

HEADER=$'# scenario\tmethod\tsamples\tp50_ns\tp99_ns\tp99_9_ns\tmax_ns\trepeats\thost\tcpu\tlast_run'

die() {
    echo "run-latency: $*" >&2
    exit 1
}

if [ "$#" -lt 1 ] || [ "$#" -gt 2 ]; then
    sed -n '2,12p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//' >&2
    exit 2
fi

BUILD_DIR="$1"
OUTPUT="${2:-quality/latency.tsv}"
BINARY="${BUILD_DIR%/}/benchmarks/latency/nexigen-latency"

[ -x "$BINARY" ] || die "no $BINARY; configure with -DNEXIGEN_BUILD_LATENCY_BENCHMARKS=ON"
mkdir -p "$(dirname "$OUTPUT")"

TMP="$(mktemp "${OUTPUT}.tmp.XXXXXX")"
trap 'rm -f "$TMP"' EXIT

"$BINARY" \
    --samples 10000 \
    --repeats 5 \
    --warmup-pct 25 \
    --file-dir "$BUILD_DIR" \
    --output "$TMP"

LINES="$(wc -l < "$TMP")"
[ "$LINES" -eq 6 ] || die "expected a header and five scenario rows, got $LINES line(s)"
[ "$(head -1 "$TMP")" = "$HEADER" ] || die "the artifact header differs from the spec"

mv "$TMP" "$OUTPUT"
trap - EXIT
echo "run-latency: wrote $OUTPUT"
