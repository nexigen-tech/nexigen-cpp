#!/usr/bin/env bash
# nexigen-logd storage-failure exit-status test (change
# fix-logd-storage-exit-status; spec logging/log-daemon, requirement "Daemon
# reports storage failures", scenarios "Storage failure makes graceful shutdown
# non-zero" and "Clean shutdown remains zero").
#
# A regular file used as `log_directory` makes the initial `mkdir`/`open` fail
# while the daemon still starts and drains frames. SIGTERM must then take the
# graceful path, print the storage diagnostic and the final summary, and exit
# non-zero because the storage-error counter is non-zero.
set -euo pipefail

BIN="${1:?usage: storage_exit_test.sh <nexigen-logd>}"
DIR="$(mktemp -d)"
trap 'rm -rf "$DIR"' EXIT

# A regular file, not a directory: every mkdir/open below it fails with ENOTDIR.
LOGS="$DIR/logs-not-a-dir"
: >"$LOGS"

CFG="$DIR/config.json"
cat >"$CFG" <<EOF
{"service_name":"Nexigen/Test/LogdStorageExit","log_directory":"$LOGS","batch_flush_interval_ms":50}
EOF

if ! command -v stdbuf >/dev/null 2>&1; then
    echo "stdbuf is required to observe daemon startup readiness" >&2
    exit 2
fi
# Line-buffer stdout so the listening line is observable before SIGTERM; the
# test must send the signal only after startup has finished. stdbuf preloads
# libstdbuf, so let the sanitizer runtime accept a preloaded helper library.
if [[ "${ASAN_OPTIONS:-}" != *verify_asan_link_order=* ]]; then
    export ASAN_OPTIONS="${ASAN_OPTIONS:+${ASAN_OPTIONS}:}verify_asan_link_order=0"
fi
stdbuf -oL -eL "$BIN" --config "$CFG" >"$DIR/out" 2>&1 &
PID=$!

# Wait for both startup completion and the first storage diagnostic. Sending
# SIGTERM before the WaitSet is attached is timing-dependent under coverage/load.
for _ in $(seq 1 150); do
    if grep -q "nexigen-logd: listening on" "$DIR/out" &&
       grep -q "nexigen-logd: storage:" "$DIR/out"; then
        break
    fi
    if ! kill -0 "$PID" 2>/dev/null; then
        echo "daemon exited before becoming ready:" >&2
        cat "$DIR/out" >&2
        exit 1
    fi
    sleep 0.1
done
if ! grep -q "nexigen-logd: storage:" "$DIR/out"; then
    echo "missing storage diagnostic before shutdown:" >&2
    cat "$DIR/out" >&2
    kill -9 "$PID" 2>/dev/null || true
    exit 1
fi
if ! grep -q "nexigen-logd: listening on" "$DIR/out"; then
    echo "daemon did not reach listening state before shutdown:" >&2
    cat "$DIR/out" >&2
    kill -9 "$PID" 2>/dev/null || true
    exit 1
fi

kill -TERM "$PID"
# Coverage instrumentation and parallel CTest can delay the graceful stop;
# allow a generous poll window while keeping the test's 60-second CTest timeout.
for _ in $(seq 1 150); do
    if ! kill -0 "$PID" 2>/dev/null; then
        break
    fi
    sleep 0.1
done
if kill -0 "$PID" 2>/dev/null; then
    echo "daemon did not stop on SIGTERM:" >&2
    cat "$DIR/out" >&2
    kill -9 "$PID"
    exit 1
fi

set +e
wait "$PID"
STATUS=$?
set -e
if [ "$STATUS" -eq 0 ]; then
    echo "daemon exited 0 despite storage failures:" >&2
    cat "$DIR/out" >&2
    exit 1
fi

if ! grep -q "nexigen-logd: storage:" "$DIR/out"; then
    echo "missing storage diagnostic:" >&2
    cat "$DIR/out" >&2
    exit 1
fi

if ! grep -q "nexigen-logd: listening on" "$DIR/out"; then
    echo "daemon never reached the listening state:" >&2
    cat "$DIR/out" >&2
    exit 1
fi

SUMMARY="$(grep "nexigen-logd: stopped" "$DIR/out" || true)"
if [ -z "$SUMMARY" ]; then
    echo "graceful shutdown did not run (no 'stopped' line):" >&2
    cat "$DIR/out" >&2
    exit 1
fi
STORAGE_ERRORS="$(sed -n 's/.*storage_errors=\([0-9][0-9]*\).*/\1/p' <<<"$SUMMARY")"
if [ -z "$STORAGE_ERRORS" ] || [ "$STORAGE_ERRORS" -eq 0 ]; then
    echo "summary does not report a non-zero storage-error counter:" >&2
    cat "$DIR/out" >&2
    exit 1
fi

echo "logd storage exit: storage diagnostic, storage_errors=$STORAGE_ERRORS, exit $STATUS"
