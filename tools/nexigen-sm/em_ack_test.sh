#!/usr/bin/env bash
# nexigen-sm EM acknowledgement contract (change raise-aggregate-coverage,
# task 5.2): a scripted Execution Manager mock drives the pending-transition
# branches — InProgress retry, OperationCanceled drop, and failure fallback to
# SafeState — while the daemon stays operational.
set -uo pipefail

export NEXIGEN_RUN_ID="sm-emack-$$"

BIN="${1:?usage: em_ack_test.sh <nexigen-sm> <sm_trigger_helper> <sm_em_mock>}"
HELPER="${2:?usage: em_ack_test.sh <nexigen-sm> <sm_trigger_helper> <sm_em_mock>}"
MOCK="${3:?usage: em_ack_test.sh <nexigen-sm> <sm_trigger_helper> <sm_em_mock>}"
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

run_case() {
    local scenario="$1"
    local expected="$2"
    local manifest="${3:-$DIR/manifest.json}"
    local kill_mock_early="${4:-}"
    local mock_scenario="${5:-$scenario}"
    local mock_log="$DIR/mock-$scenario.log"
    local sm_log="$DIR/sm-$scenario.log"

    "$MOCK" "$mock_scenario" 8 >"$mock_log" 2>&1 &
    MOCK_PID=$!
    for _ in $(seq 1 500); do
        grep -q "ready" "$mock_log" && break
        sleep 0.02
    done
    if ! grep -q "ready" "$mock_log"; then
        echo "$scenario: mock EM did not become ready" >&2
        cat "$mock_log" >&2
        exit 1
    fi

    "$BIN" --config "$manifest" --audit-log "$DIR/$scenario.audit" \
        >"$sm_log" 2>&1 &
    SM_PID=$!
    for _ in $(seq 1 500); do
        grep -q "ready (kRunning)" "$sm_log" && break
        sleep 0.02
    done
    if ! grep -q "ready (kRunning)" "$sm_log"; then
        echo "$scenario: state manager did not reach Running" >&2
        cat "$sm_log" >&2
        exit 1
    fi

    out="$("$HELPER" FG Active sm-test Success 2>&1)"
    status=$?
    if [ "$status" -ne 0 ]; then
        echo "$scenario: trigger failed: '$out'" >&2
        cat "$sm_log" >&2
        exit 1
    fi

    if [ -n "$kill_mock_early" ]; then
        kill -TERM "$MOCK_PID" 2>/dev/null || true
        wait "$MOCK_PID" 2>/dev/null || true
        MOCK_PID=""
    fi

    # Wait for the scripted EM acknowledgement (or, for the timeout cases
    # with the mock killed, for the 200 ms transition timeout to elapse).
    if [ -n "$kill_mock_early" ]; then
        sleep 0.5
    elif [ -n "$expected" ]; then
        local deadline=$((SECONDS + 10))
        while (( SECONDS < deadline )); do
            grep -q "ack $expected" "$mock_log" && break
            kill -0 "$SM_PID" 2>/dev/null || break
            sleep 0.02
        done
    fi

    kill -TERM "$SM_PID" 2>/dev/null || true
    wait "$SM_PID" 2>/dev/null || true
    SM_PID=""

    if [ -n "$MOCK_PID" ]; then
        kill -TERM "$MOCK_PID" 2>/dev/null || true
        wait "$MOCK_PID" 2>/dev/null || true
        MOCK_PID=""
    fi

    if [ -n "$expected" ] && ! grep -q "ack $expected" "$mock_log"; then
        echo "$scenario: expected an '$expected' acknowledgement" >&2
        cat "$mock_log" >&2
        cat "$sm_log" >&2
        exit 1
    fi
    # The daemon must stay operational through every acknowledgement outcome.
    if ! grep -q "nexigen-sm: stopping" "$sm_log"; then
        echo "$scenario: daemon did not stop cleanly" >&2
        cat "$sm_log" >&2
        exit 1
    fi
}

cat >"$DIR/manifest-off.json" <<'JSON'
{
  "function_groups": [
    {
      "name": "FG",
      "states": ["Off", "Active"],
      "allowed_transitions": [
        { "from": "Off", "to": "Active" },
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

run_case inprogress in_progress
run_case canceled operation_canceled
run_case rejected operation_failed
run_case rejected_off operation_failed "$DIR/manifest-off.json" "" rejected
run_case success success
run_case timeout "" "$DIR/manifest.json" early
run_case timeout_off "" "$DIR/manifest-off.json" early

echo "sm EM acknowledgement checks passed"
