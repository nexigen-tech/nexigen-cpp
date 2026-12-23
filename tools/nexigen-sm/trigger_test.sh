#!/usr/bin/env bash
# nexigen-sm TriggerIn arbitration contract (change raise-aggregate-coverage,
# task 2.3): a live daemon arbitrates known/unknown groups and targets through
# the standard TriggerIn service, completes the EM handshake timeout, and stops
# cleanly on SIGTERM.
set -uo pipefail

export NEXIGEN_RUN_ID="sm-trigger-$$"

BIN="${1:?usage: trigger_test.sh <nexigen-sm> <sm_trigger_helper>}"
HELPER="${2:?usage: trigger_test.sh <nexigen-sm> <sm_trigger_helper>}"
DIR="$(mktemp -d)"
PID=""
cleanup() {
    if [ -n "$PID" ] && kill -0 "$PID" 2>/dev/null; then
        kill -KILL "$PID" 2>/dev/null || true
    fi
    rm -rf "$DIR"
}
trap cleanup EXIT

cat >"$DIR/manifest.json" <<'JSON'
{
  "function_groups": [
    {
      "name": "FG",
      "states": ["Off", "Active", "SafeState"],
      "allowed_transitions": [
        { "from": "Off", "to": "Active" },
        { "from": "Active", "to": "SafeState" },
        { "from": "SafeState", "to": "Active" },
        { "from": "Active", "to": "Off" }
      ],
      "application_group": true,
      "transition_max_time_ms": 200,
      "preparation_timeout_ms": 50
    }
  ],
  "requester_priorities": [{ "requester": "sm-test", "priority": 50 }],
  "metrics_flush_interval_ms": 50,
  "startup_timeout_ms": 200
}
JSON

"$BIN" --config "$DIR/manifest.json" --audit-log "$DIR/audit.log" \
    >"$DIR/out" 2>&1 &
PID=$!
for _ in $(seq 1 500); do
    grep -q "ready (kRunning)" "$DIR/out" && break
    sleep 0.02
done
if ! grep -q "ready (kRunning)" "$DIR/out"; then
    echo "state manager did not reach Running" >&2
    cat "$DIR/out" >&2
    exit 1
fi

expect_result() {
    local group="$1"
    local target="$2"
    local expected="$3"
    local out
    out="$("$HELPER" "$group" "$target" sm-test "$expected" 2>&1)"
    local status=$?
    if [ "$status" -ne 0 ]; then
        echo "trigger $group->$target expected $expected, got '$out' (rc=$status)" >&2
        cat "$DIR/out" >&2
        exit 1
    fi
}

expect_result FG Active Success
expect_result FG SafeState Success
expect_result FG Active Success
expect_result Nope Active InvalidGraph
expect_result FG Nope InvalidGraph
expect_result FG Startup InvalidGraph

kill -TERM "$PID"
wait "$PID"
STATUS=$?
PID=""
if [ "$STATUS" -ne 0 ]; then
    echo "state manager exited with $STATUS after SIGTERM" >&2
    cat "$DIR/out" >&2
    exit 1
fi
grep -q "nexigen-sm: stopping" "$DIR/out"

# EM-gated startup fallback: with --app-name the daemon creates the lifecycle
# client, times out waiting for the EM, and falls back synchronously.
"$BIN" --config "$DIR/manifest.json" --audit-log "$DIR/audit2.log" \
    --app-name SM-COVERAGE >"$DIR/lifecycle.out" 2>&1 &
PID=$!
for _ in $(seq 1 500); do
    grep -q "ready (kRunning)" "$DIR/lifecycle.out" && break
    sleep 0.02
done
if ! grep -q "ready (kRunning)" "$DIR/lifecycle.out"; then
    echo "state manager did not reach Running with a lifecycle client" >&2
    cat "$DIR/lifecycle.out" >&2
    exit 1
fi
kill -TERM "$PID"
wait "$PID"
STATUS=$?
PID=""
if [ "$STATUS" -ne 0 ]; then
    echo "state manager exited with $STATUS after the lifecycle run" >&2
    cat "$DIR/lifecycle.out" >&2
    exit 1
fi

echo "sm trigger checks passed"
