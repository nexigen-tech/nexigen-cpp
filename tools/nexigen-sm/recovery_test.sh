#!/usr/bin/env bash
# nexigen-sm recovery actuation (change raise-aggregate-coverage, task 5.2):
# a PHM-style notification is handed to the EM emergency channel, and the
# acknowledgement reflects Accepted / EmUnavailable / EmRejected.
set -uo pipefail

export NEXIGEN_RUN_ID="sm-recovery-$$"

BIN="${1:?usage: recovery_test.sh <nexigen-sm> <sm_em_mock> <sm_recovery_helper>}"
MOCK="${2:?usage: recovery_test.sh <nexigen-sm> <sm_em_mock> <sm_recovery_helper>}"
HELPER="${3:?usage: recovery_test.sh <nexigen-sm> <sm_em_mock> <sm_recovery_helper>}"
DIR="$(mktemp -d)"
SM_PID=""
MOCK_PID=""

cleanup() {
    if [ -n "$SM_PID" ] && kill -0 "$SM_PID" 2>/dev/null; then
        kill -KILL "$SM_PID" 2>/dev/null || true
    fi
    if [ -n "$MOCK_PID" ] && kill -0 "$MOCK_PID" 2>/dev/null; then
        kill -KILL "$MOCK_PID" 2>/dev/null || true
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
  "requester_priorities": [{ "requester_id": "sm-test", "priority": 50 }],
  "metrics_flush_interval_ms": 50,
  "startup_timeout_ms": 200
}
JSON

wait_ready() {
    for _ in $(seq 1 500); do
        grep -q "ready (kRunning)" "$1" && return 0
        sleep 0.02
    done
    return 1
}

start_sm() {
    local log="$1"
    "$BIN" --config "$DIR/manifest.json" --audit-log "$DIR/audit.log" >"$log" 2>&1 &
    SM_PID=$!
    if ! wait_ready "$log"; then
        echo "state manager did not reach Running" >&2
        cat "$log" >&2
        exit 1
    fi
}

stop_all() {
    if [ -n "$SM_PID" ] && kill -0 "$SM_PID" 2>/dev/null; then
        kill -TERM "$SM_PID" 2>/dev/null || true
    fi
    wait "$SM_PID" 2>/dev/null || true
    SM_PID=""
    if [ -n "$MOCK_PID" ] && kill -0 "$MOCK_PID" 2>/dev/null; then
        kill -TERM "$MOCK_PID" 2>/dev/null || true
    fi
    wait "$MOCK_PID" 2>/dev/null || true
    MOCK_PID=""
}

# 1. A healthy EM accepts the recovery command.
"$MOCK" success 10 success >"$DIR/mock-ok.log" 2>&1 &
MOCK_PID=$!
start_sm "$DIR/sm-ok.log"
out="$("$HELPER" FG 42 2>&1)"
[ $? -eq 0 ] || { echo "recovery helper failed: $out" >&2; exit 1; }
case "$out" in
    *"outcome=Accepted"*) ;;
    *) echo "expected Accepted, got '$out'" >&2; exit 1 ;;
esac
stop_all

# 2. Without an EM the SM cannot actuate and rejects with a reason.
start_sm "$DIR/sm-noem.log"
out="$("$HELPER" FG 43 2>&1)"
[ $? -eq 0 ] || { echo "recovery helper failed: $out" >&2; exit 1; }
case "$out" in
    *"outcome=Rejected"*"EmUnavailable"*) ;;
    *"outcome=Rejected"*"EmRejected"*) ;;
    *) echo "expected a rejected acknowledgement, got '$out'" >&2; exit 1 ;;
esac
stop_all

# 3. A rejecting EM maps to EmRejected.
"$MOCK" rejected 10 success >"$DIR/mock-no.log" 2>&1 &
MOCK_PID=$!
start_sm "$DIR/sm-no.log"
out="$("$HELPER" FG 44 2>&1)"
[ $? -eq 0 ] || { echo "recovery helper failed: $out" >&2; exit 1; }
case "$out" in
    *"outcome=Rejected"*"EmRejected"*) ;;
    *) echo "expected EmRejected, got '$out'" >&2; exit 1 ;;
esac
stop_all

# 4. A pending EM acknowledgement is reported as InProgress.
"$MOCK" inprogress 10 success >"$DIR/mock-progress.log" 2>&1 &
MOCK_PID=$!
start_sm "$DIR/sm-progress.log"
out="$("$HELPER" FG 45 2>&1)"
[ $? -eq 0 ] || { echo "recovery helper failed: $out" >&2; exit 1; }
case "$out" in
    *"outcome=InProgress"*) ;;
    *) echo "expected InProgress, got '$out'" >&2; exit 1 ;;
esac
stop_all

echo "sm recovery actuation checks passed"
