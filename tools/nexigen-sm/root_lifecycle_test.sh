#!/usr/bin/env bash
# nexigen-sm RootFG lifecycle gate (change raise-aggregate-coverage, task 5.2):
# the EM-gated startup sequence (query -> Verify -> Run), its synchronous
# fallback when the EM has no RootFG integration or is absent, and the LSM
# runtime creation path.
set -uo pipefail

export NEXIGEN_RUN_ID="sm-root-$$"

BIN="${1:?usage: root_lifecycle_test.sh <nexigen-sm> <sm_em_mock> <sm_trigger_helper>}"
MOCK="${2:?usage: root_lifecycle_test.sh <nexigen-sm> <sm_em_mock> <sm_trigger_helper>}"
HELPER="${3:?usage: root_lifecycle_test.sh <nexigen-sm> <sm_em_mock> <sm_trigger_helper>}"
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
      "states": ["Off", "Active"],
      "allowed_transitions": [{ "from": "Off", "to": "Active" }],
      "application_group": true,
      "transition_max_time_ms": 200,
      "preparation_timeout_ms": 50
    },
    {
      "name": "RootFG",
      "states": ["Off", "Startup", "Verify", "Run"],
      "allowed_transitions": [
        { "from": "Off", "to": "Startup" },
        { "from": "Startup", "to": "Verify" },
        { "from": "Verify", "to": "Run" }
      ],
      "application_group": false,
      "transition_max_time_ms": 200,
      "preparation_timeout_ms": 50
    }
  ],
  "requester_priorities": [{ "requester_id": "sm-root", "priority": 50 }],
  "metrics_flush_interval_ms": 50,
  "startup_timeout_ms": 200
}
JSON

cat >"$DIR/manifest-lsm.json" <<'JSON'
{
  "function_groups": [
    {
      "name": "lsm_group",
      "states": ["Off", "Active", "Fallback"],
      "allowed_transitions": [
        { "from": "Off", "to": "Active" },
        { "from": "Active", "to": "Fallback" }
      ],
      "application_group": false,
      "transition_max_time_ms": 200,
      "preparation_timeout_ms": 50
    },
    {
      "name": "RootFG",
      "states": ["Off", "Startup", "Verify", "Run"],
      "allowed_transitions": [
        { "from": "Off", "to": "Startup" },
        { "from": "Startup", "to": "Verify" },
        { "from": "Verify", "to": "Run" }
      ],
      "application_group": false,
      "transition_max_time_ms": 200,
      "preparation_timeout_ms": 50
    }
  ],
  "state_machines": [
    {
      "name": "lsm",
      "function_group": "lsm_group",
      "states": ["Off", "Active", "Fallback"],
      "initial_state": "Off",
      "actions": [
        { "type": "PublishState", "function_group": "lsm_group", "target_state": "Off" },
        { "type": "RequestFunctionGroupState", "function_group": "lsm_group",
          "target_state": "Active" }
      ],
      "transitions": [{ "from": "Off", "to": "Active", "actions": [0, 1] }],
      "error_recovery": []
    }
  ],
  "requester_priorities": [{ "requester_id": "sm-root", "priority": 50 }],
  "metrics_flush_interval_ms": 50,
  "startup_timeout_ms": 200
}
JSON

start_mock() {
    local scenario="$1"
    local root_mode="$2"
    local log="$3"
    "$MOCK" "$scenario" 10 "$root_mode" >"$log" 2>&1 &
    MOCK_PID=$!
    for _ in $(seq 1 500); do
        grep -q "ready" "$log" && return 0
        sleep 0.02
    done
    echo "mock EM did not become ready ($scenario/$root_mode)" >&2
    cat "$log" >&2
    exit 1
}

wait_ready() {
    local log="$1"
    for _ in $(seq 1 500); do
        grep -q "ready (kRunning)" "$log" && return 0
        sleep 0.02
    done
    return 1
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

# 1. Full EM-gated startup: query, Verify and Run all succeed.
start_mock success success "$DIR/mock-success.log"
"$BIN" --config "$DIR/manifest.json" --audit-log "$DIR/success.audit" \
    --app-name sm-root >"$DIR/sm-success.log" 2>&1 &
SM_PID=$!
if ! wait_ready "$DIR/sm-success.log"; then
    echo "success: daemon did not reach Running" >&2
    cat "$DIR/sm-success.log" >&2
    exit 1
fi
grep -q "query success" "$DIR/mock-success.log"
grep -q "target=Verify" "$DIR/mock-success.log"
grep -q "target=Run" "$DIR/mock-success.log"
stop_all

# 2. No RootFG integration: InvalidArgument closes the gate to the fallback.
start_mock success invalid "$DIR/mock-invalid.log"
"$BIN" --config "$DIR/manifest.json" --audit-log "$DIR/invalid.audit" \
    --app-name sm-root >"$DIR/sm-invalid.log" 2>&1 &
SM_PID=$!
if ! wait_ready "$DIR/sm-invalid.log"; then
    echo "invalid: daemon did not fall back to Running" >&2
    cat "$DIR/sm-invalid.log" >&2
    exit 1
fi
grep -q "no RootFG integration" "$DIR/sm-invalid.log"
stop_all

# 3. A failed initial RootFG transition is fatal.
start_mock success failed "$DIR/mock-failed.log"
"$BIN" --config "$DIR/manifest.json" --audit-log "$DIR/failed.audit" \
    --app-name sm-root >"$DIR/sm-failed.log" 2>&1
FAILED_STATUS=$?
if [ "$FAILED_STATUS" -ne 1 ] || ! grep -q "initial RootFG transition failed" "$DIR/sm-failed.log"; then
    echo "failed: expected exit 1 with a RootFG failure diagnostic" >&2
    cat "$DIR/sm-failed.log" >&2
    exit 1
fi
stop_all

# 4. A failed Verify transition is fatal.
start_mock verify_fail success "$DIR/mock-verify.log"
"$BIN" --config "$DIR/manifest.json" --audit-log "$DIR/verify.audit" \
    --app-name sm-root >"$DIR/sm-verify.log" 2>&1
VERIFY_STATUS=$?
if [ "$VERIFY_STATUS" -ne 1 ] || ! grep -q "RootFG Verify failed" "$DIR/sm-verify.log"; then
    echo "verify_fail: expected exit 1 with a Verify diagnostic" >&2
    cat "$DIR/sm-verify.log" >&2
    exit 1
fi
stop_all

# 4b. A failed Run transition is fatal.
start_mock run_fail success "$DIR/mock-run.log"
"$BIN" --config "$DIR/manifest.json" --audit-log "$DIR/run.audit" \
    --app-name sm-root >"$DIR/sm-run.log" 2>&1
RUN_STATUS=$?
if [ "$RUN_STATUS" -ne 1 ] || ! grep -q "RootFG Run failed" "$DIR/sm-run.log"; then
    echo "run_fail: expected exit 1 with a Run diagnostic" >&2
    cat "$DIR/sm-run.log" >&2
    exit 1
fi
stop_all

# 5. An absent EM query service falls back synchronously.
start_mock success none "$DIR/mock-none.log"
"$BIN" --config "$DIR/manifest.json" --audit-log "$DIR/none.audit" \
    --app-name sm-root >"$DIR/sm-none.log" 2>&1 &
SM_PID=$!
if ! wait_ready "$DIR/sm-none.log"; then
    echo "none: daemon did not reach Running" >&2
    cat "$DIR/sm-none.log" >&2
    exit 1
fi
grep -q "EM lifecycle unavailable" "$DIR/sm-none.log"
stop_all

# 6. A declared state machine creates the LSM runtime before the loop starts.
start_mock success success "$DIR/mock-lsm.log"
"$BIN" --config "$DIR/manifest-lsm.json" --audit-log "$DIR/lsm.audit" \
    --app-name sm-root >"$DIR/sm-lsm.log" 2>&1 &
SM_PID=$!
if ! wait_ready "$DIR/sm-lsm.log"; then
    echo "lsm: daemon did not reach Running" >&2
    cat "$DIR/sm-lsm.log" >&2
    exit 1
fi
if grep -q "LSM runtime creation failed" "$DIR/sm-lsm.log"; then
    echo "lsm: runtime creation failed" >&2
    cat "$DIR/sm-lsm.log" >&2
    exit 1
fi
# The declared machine handles its group's trigger requests itself.
"$HELPER" lsm_group Active sm-test Success >/dev/null 2>&1
if [ $? -ne 0 ]; then
    echo "lsm: machine-handled trigger failed" >&2
    cat "$DIR/sm-lsm.log" >&2
    exit 1
fi
stop_all

echo "sm RootFG lifecycle checks passed"
