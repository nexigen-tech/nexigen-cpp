#!/usr/bin/env bash
# CLI contract for --ui-scale and the headless/offline entry points:
# help text, strict invalid-value rejection, offline/mock/soak exits and
# configuration warning/error paths.
set -euo pipefail
binary="$1"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

"${binary}" --help | grep -q -- '--ui-scale'
for value in 0.4 5 nan abc; do
    if "${binary}" --ui-scale "${value}" >/dev/null 2>&1; then
        echo "UI_SCALE accepted invalid value: ${value}" >&2
        exit 1
    fi
done
if "${binary}" --ui-scale >/dev/null 2>&1; then
    echo "UI_SCALE accepted a missing value" >&2
    exit 1
fi

printf '%s\n' \
    '{"mono_ns":1000,"app":"Engine","level":"info","message":"one"}' \
    '{"mono_ns":2000,"app":"Viz","level":"warn","message":"two"}' >"${tmp}/records.jsonl"
printf '%s\n' '{broken json' >"${tmp}/corrupt.json"
printf '%s\n' '{"max_memory_mb":8}' >"${tmp}/invalid.json"

expect_exit() {
    local want="$1"
    shift
    set +e
    timeout 20 "${binary}" "$@" >"${tmp}/out" 2>&1
    local got=$?
    set -e
    if [ "$got" -ne "$want" ]; then
        echo "expected exit ${want}, got ${got}: ${binary} $*" >&2
        cat "${tmp}/out" >&2
        exit 1
    fi
}

expect_exit 0 --headless --mock 3 --max-records 2
expect_exit 0 --headless --offline "${tmp}/records.jsonl" --max-records 2
expect_exit 1 --headless --offline "${tmp}/missing.jsonl"
expect_exit 0 --headless --soak 1
expect_exit 0 --headless --mock 1 --config "${tmp}/corrupt.json"
grep -q "ignoring corrupt configuration" "${tmp}/out"
expect_exit 0 --headless --mock 1 --config "${tmp}/absent.json"
expect_exit 1 --headless --mock 1 --config "${tmp}/invalid.json"
# Without --headless a GUI-less binary reports the missing GUI layer; a GUI
# build would open a window instead, so keep that assertion headless-only.
gui_built=0
if command -v ldd >/dev/null 2>&1 && ldd "${binary}" 2>/dev/null | grep -Eq 'libOpenGL|libGL\.'; then
    gui_built=1
fi
if [ "${gui_built}" -eq 0 ]; then
    expect_exit 1 --offline "${tmp}/records.jsonl"
fi
expect_exit 2 --offline
expect_exit 2 --config
expect_exit 2 --memory-mb 0
expect_exit 2 --memory-mb 16385
expect_exit 2 --soak 0
expect_exit 2 --max-records abc
