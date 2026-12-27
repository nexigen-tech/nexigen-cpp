#!/usr/bin/env bash
# nexigen-hub CLI smoke test.
set -euo pipefail
BIN="${1:?usage: hub_cli_test.sh <nexigen-hub>}"
BIN="$(realpath "$BIN")"
TEST_TMP="${NEXIGEN_TEST_TMPDIR:-/tmp/opencode}"
mkdir -p "$TEST_TMP"
ROOT="$(mktemp -d "$TEST_TMP/nexigen_hub_cli_XXXXXX")"
OUT="$(mktemp "$TEST_TMP/nexigen_hub_cli_out_XXXXXX")"
cleanup() {
    local rc=$?
    if [[ $rc -ne 0 ]]; then
        echo "hub_cli_test: failed with exit $rc" >&2
        if [[ -f "$OUT" ]]; then
            echo "--- daemon output ---" >&2
            cat "$OUT" >&2
        fi
    fi
    if [[ -n "${HUB_PID:-}" ]]; then kill "$HUB_PID" 2>/dev/null || true; fi
    rm -rf "$ROOT" "$OUT"
}
trap cleanup EXIT

"$BIN" --help >"$OUT"
grep -q -- "--run-dir" "$OUT"
# @scenario hub/http-api#Default listener is localhost
grep -q "Defaults: listen 127.0.0.1:8080" "$OUT"
if "$BIN" >/dev/null 2>&1; then
    echo "missing --run-dir unexpectedly succeeded" >&2
    exit 1
fi

"$BIN" --run-dir "$ROOT" --listen 0.0.0.0:0 --ring-records 16 \
    >"$OUT" 2>&1 &
HUB_PID=$!
# Process startup under a loaded `ctest -j64` can exceed 5 s; allow 15 s.
for _ in {1..750}; do
    grep -q "listening on http://" "$OUT" && break
    sleep 0.02
done
# @scenario hub/http-api#Non-loopback bind warns
grep -q "warning: listening on non-loopback" "$OUT"
grep -q "listening on http://0.0.0.0:" "$OUT"
kill "$HUB_PID"
wait "$HUB_PID" 2>/dev/null || true
HUB_PID=""

# IPv6 loopback (change fix-p1-races-process-correctness, analysis #13): the
# bracket form starts without a non-loopback warning; the wildcard `[::]`
# warns. `::1` must NOT be truncated into `:`.
"$BIN" --run-dir "$ROOT" --listen "[::1]:0" --ring-records 16 \
    >"$OUT" 2>&1 &
HUB_PID=$!
for _ in {1..750}; do
    grep -q "listening on http://" "$OUT" && break
    sleep 0.02
done
# @scenario hub/http-api#Loopback classification does not truncate IPv6 literals
if grep -q "warning: listening on non-loopback" "$OUT"; then
    echo "[::1] must not warn (loopback)" >&2
    exit 1
fi
grep -q "listening on http://\[::1\]:" "$OUT"
kill "$HUB_PID"
wait "$HUB_PID" 2>/dev/null || true
HUB_PID=""

"$BIN" --run-dir "$ROOT" --listen "[::]:0" --ring-records 16 \
    >"$OUT" 2>&1 &
HUB_PID=$!
for _ in {1..750}; do
    grep -q "listening on http://" "$OUT" && break
    sleep 0.02
done
grep -q "warning: listening on non-loopback" "$OUT"
kill "$HUB_PID"
wait "$HUB_PID" 2>/dev/null || true
HUB_PID=""

# Option and listen error contract (change raise-aggregate-coverage).
expect_exit() {
    local want="$1"
    shift
    set +e
    "$BIN" "$@" >"$OUT" 2>&1
    local got=$?
    set -e
    if [ "$got" -ne "$want" ]; then
        echo "expected exit $want, got $got: nexigen-hub $*" >&2
        cat "$OUT" >&2
        exit 1
    fi
}

expect_exit 2 --ring-records
expect_exit 2 --ring-records not-a-number --run-dir "$ROOT"
expect_exit 2 --ring-bytes
expect_exit 2 --ring-bytes not-a-number --run-dir "$ROOT"
expect_exit 2 --max-line-bytes
expect_exit 2 --max-line-bytes not-a-number --run-dir "$ROOT"
expect_exit 2 --listen
expect_exit 2 --run-dir
expect_exit 2 --unknown
expect_exit 1 --run-dir "$ROOT/absent"
expect_exit 1 --run-dir "$ROOT" --listen 999.999.999.999:0
expect_exit 1 --run-dir "$ROOT" --listen 127.0.0.1

# A bare `localhost` host is classified as loopback and starts without the
# non-loopback warning.
"$BIN" --run-dir "$ROOT" --listen localhost:0 --ring-records 16 >"$OUT" 2>&1 &
HUB_PID=$!
for _ in {1..750}; do
    grep -q "listening on http://" "$OUT" && break
    sleep 0.02
done
if grep -q "warning: listening on non-loopback" "$OUT"; then
    echo "localhost must not warn (loopback)" >&2
    exit 1
fi
grep -q "listening on http://localhost:" "$OUT"
kill "$HUB_PID"
wait "$HUB_PID" 2>/dev/null || true
HUB_PID=""

# A stream file that cannot be opened is reported through the CLI diagnostic
# hook while the server still comes up.
mkdir -p "$ROOT/unreadable_run/alpha"
printf '{}' >"$ROOT/unreadable_run/alpha/resource.json"
printf '{"a":1}\n' >"$ROOT/unreadable_run/alpha/app.jsonl"
chmod 000 "$ROOT/unreadable_run/alpha/app.jsonl"
"$BIN" --run-dir "$ROOT/unreadable_run" --listen 127.0.0.1:0 --ring-records 16 \
    >"$OUT" 2>&1 &
HUB_PID=$!
for _ in {1..750}; do
    grep -q "listening on http://" "$OUT" && break
    sleep 0.02
done
grep -q "listening on http://" "$OUT"
# @scenario hub/http-api#Listen override is honored
grep -q "listening on http://127.0.0.1:" "$OUT"
grep -q "event=hub_sync_failed phase=start" "$OUT"
kill "$HUB_PID"
wait "$HUB_PID" 2>/dev/null || true
HUB_PID=""
chmod 600 "$ROOT/unreadable_run/alpha/app.jsonl"

# The hub HTTP control loop stays within the project complexity ceiling.
# @scenario hub/http-api#Post-refactor lizard report
if command -v lizard >/dev/null 2>&1; then
    HUB_COMPLEXITY_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
    python3 "$HUB_COMPLEXITY_ROOT/cmake/check_complexity.py" --threshold 15 \
        "$HUB_COMPLEXITY_ROOT/src/hub/http_server.cpp"
fi

# An empty listen address falls back to the loopback default classification
# before the server rejects the invalid address.
expect_exit 1 --run-dir "$ROOT" --listen ""

echo "hub cli checks passed"
