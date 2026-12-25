#!/usr/bin/env bash
set -euo pipefail
binary="$1"
source_root="$2"
build_dir="${3:-}"
# @scenario tools/nexigen-metrics-bridge#COM build includes bridge without probe server binary
# @scenario tools/nexigen-metrics-bridge#COM-free and unprivileged boundary
test -x "$binary"
if [ -n "$build_dir" ]; then
    grep -q 'NEXIGEN_BUILD_BRIDGE:BOOL=ON' "$build_dir/CMakeCache.txt"
    if grep -q 'NEXIGEN_BUILD_PROBE:BOOL=OFF' "$build_dir/CMakeCache.txt" &&
       [ -f "$build_dir/build.ninja" ]; then
        targets="$(ninja -C "$build_dir" -t targets all)"
        if ! grep -q 'tools/nexigen-metrics-bridge/nexigen-metrics-bridge:' <<<"$targets"; then
            echo 'bridge binary target missing' >&2
            exit 1
        fi
        if grep -q 'tools/nexigen-probe/nexigen-probe:' <<<"$targets"; then
            echo 'probe binary target unexpectedly present' >&2
            exit 1
        fi
    fi
fi
# The COM-free configure fixture must omit every bridge library target.
if grep -qE '^nexigen_metrics_bridge_|^nexigen_probe_protocol[[:space:]]' \
        "$source_root/tests/quality/fixtures/configure-baseline-nocom.tsv"; then
    echo 'bridge targets leaked into COM-free configure fixture' >&2
    exit 1
fi
