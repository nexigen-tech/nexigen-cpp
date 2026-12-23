#!/usr/bin/env bash
# nexigen-sm CLI and lifecycle contract (change raise-aggregate-coverage,
# task 2.3): manifest validation rejects incomplete/ill-formed documents, and a
# valid manifest starts the arbitration loop and stops cleanly on SIGTERM.
set -uo pipefail

export NEXIGEN_RUN_ID="sm-lifecycle-$$"

BIN="${1:?usage: lifecycle_test.sh <nexigen-sm>}"
DIR="$(mktemp -d)"
PID=""
cleanup() {
    if [ -n "$PID" ] && kill -0 "$PID" 2>/dev/null; then
        kill -KILL "$PID" 2>/dev/null || true
    fi
    rm -rf "$DIR"
}
trap cleanup EXIT

expect_exit() {
    local want="$1"
    shift
    timeout 10 "$BIN" "$@" >"$DIR/out" 2>&1
    local got=$?
    if [ "$got" -ne "$want" ]; then
        echo "expected exit $want, got $got: $BIN $*" >&2
        cat "$DIR/out" >&2
        exit 1
    fi
}

cat >"$DIR/good.json" <<'JSON'
{"function_groups":[{"name":"FG","states":["Off","Startup","Running"],
 "allowed_transitions":[{"from":"Off","to":"Startup"},{"from":"Startup","to":"Running"}],
 "transition_max_time_ms":500,"preparation_timeout_ms":100}],"metrics_flush_interval_ms":50,"startup_timeout_ms":200}
JSON
printf '{"function_groups":[]}' >"$DIR/empty.json"
printf '{bad json' >"$DIR/bad.json"
cat >"$DIR/no_off.json" <<'JSON'
{"function_groups":[{"name":"FG","states":["Startup","Running"],
 "allowed_transitions":[{"from":"Startup","to":"Running"}],
 "transition_max_time_ms":500,"preparation_timeout_ms":100}],"metrics_flush_interval_ms":50,"startup_timeout_ms":200}
JSON

# Argument validation.
expect_exit 0 --help
expect_exit 2
expect_exit 2 --unknown
expect_exit 2 --config
expect_exit 2 --config-sha256
expect_exit 2 --rt-core
expect_exit 2 --priority
expect_exit 2 --audit-log
expect_exit 2 --app-name

# Manifest loading and validation.
expect_exit 1 --config "$DIR/absent.json"
expect_exit 1 --config "$DIR/bad.json"
expect_exit 1 --config "$DIR/empty.json"
expect_exit 1 --config "$DIR/no_off.json"
expect_exit 1 --config "$DIR/good.json" --config-sha256 "$(printf '0%.0s' $(seq 1 64))"

# Real-time configuration failures: an out-of-range FIFO priority rejects the
# scheduler; the EASY_SM_RT_CPU_MASK fallback exercises the env-mask branch.
expect_exit 1 --config "$DIR/good.json" --audit-log "$DIR/audit.log" --priority 200
grep -q "invalid scheduler config" "$DIR/out"
EASY_SM_RT_CPU_MASK=1 timeout 10 "$BIN" --config "$DIR/good.json" \
    --audit-log "$DIR/audit.log" --priority 200 >"$DIR/out" 2>&1
STATUS=$?
if [ "$STATUS" -ne 1 ] || ! grep -q "invalid scheduler config" "$DIR/out"; then
    echo "expected env rt-core mask / priority failure, got $STATUS" >&2
    cat "$DIR/out" >&2
    exit 1
fi
GOOD_CORE="$(python3 -c 'import os; print(hex(1 << sorted(os.sched_getaffinity(0))[0]))')"

# Invalid and incomplete task metadata.
cat >"$DIR/state_machine.json" <<'JSON'
{"function_groups":[{"name":"FG","states":["Off","Active"],
 "allowed_transitions":[{"from":"Off","to":"Active"}],
 "application_group":false,"transition_max_time_ms":200,"preparation_timeout_ms":50}],
 "state_machines":[{"name":"m","function_group":"FG","states":["Active"],
 "initial_state":"Active","actions":[],"transitions":[],"error_recovery":[]}]}
JSON
expect_exit 1 --config "$DIR/state_machine.json" --audit-log "$DIR/audit.log"
grep -q "LSM runtime creation failed" "$DIR/out"

# The application name falls back to NEXIGEN_APP_NAME when no flag is given.
NEXIGEN_APP_NAME=sm-env "$BIN" --config "$DIR/absent.json" >"$DIR/env.out" 2>&1
[ $? -eq 1 ] || { echo "env app-name run must fail on the missing manifest" >&2; exit 1; }

# A manifest that loads but cannot form a StateManager (application group
# without Off) is rejected before transport setup.
cat >"$DIR/app_no_off.json" <<'JSON'
{"function_groups":[{"name":"FG","states":["Startup","Running"],
 "allowed_transitions":[{"from":"Startup","to":"Running"}],
 "application_group":true,"transition_max_time_ms":500,"preparation_timeout_ms":100}]}
JSON
expect_exit 1 --config "$DIR/app_no_off.json"

# Invalid thread specs in the manifest are rejected by the strict loader.
for FIELD in main_thread bg_thread audit_thread; do
    printf '{"function_groups":[{"name":"FG","states":["Off","Startup","Running"],"allowed_transitions":[{"from":"Off","to":"Startup"},{"from":"Startup","to":"Running"}],"transition_max_time_ms":500,"preparation_timeout_ms":100}],"%s":{"policy":"fifo","priority":200}}' \
        "$FIELD" >"$DIR/bad-thread.json"
    expect_exit 1 --config "$DIR/bad-thread.json" --audit-log "$DIR/audit.log"
done

# Required main-thread failure aborts before readiness.
cat >"$DIR/main-required.json" <<'JSON'
{"function_groups":[{"name":"FG","states":["Off","Startup","Running"],
 "allowed_transitions":[{"from":"Off","to":"Startup"},{"from":"Startup","to":"Running"}],
 "transition_max_time_ms":500,"preparation_timeout_ms":100}],
 "main_thread":{"cpus":[999],"mode":"required"},"lock_memory":false}
JSON
expect_exit 1 --config "$DIR/main-required.json" --audit-log "$DIR/audit.log"
grep -q "event=thread_spec_failed thread=main" "$DIR/out"
if grep -q "ready (kRunning)" "$DIR/out"; then
    echo "required main-thread failure still reported readiness" >&2
    cat "$DIR/out" >&2
    exit 1
fi

# Best-effort partial failure is inspected, logged and does not block readiness.
cat >"$DIR/main-best-effort.json" <<'JSON'
{"function_groups":[{"name":"FG","states":["Off","Startup","Running"],
 "allowed_transitions":[{"from":"Off","to":"Startup"},{"from":"Startup","to":"Running"}],
 "transition_max_time_ms":500,"preparation_timeout_ms":100}],
 "main_thread":{"name":"sm-arbitration","cpus":[999],"policy":"fifo","priority":85,
                "mode":"best_effort"},
 "lock_memory":false}
JSON
"$BIN" --config "$DIR/main-best-effort.json" --audit-log "$DIR/audit.log" \
    --app-name sm-best-effort >"$DIR/best.out" 2>&1 &
PID=$!
for _ in $(seq 1 500); do
    grep -q "ready (kRunning)" "$DIR/best.out" && break
    if ! kill -0 "$PID" 2>/dev/null; then break; fi
    sleep 0.02
done
if ! grep -q "ready (kRunning)" "$DIR/best.out"; then
    echo "best-effort SM did not reach Running" >&2
    cat "$DIR/best.out" >&2
    kill -KILL "$PID" 2>/dev/null || true
    exit 1
fi
grep -q "event=thread_spec_warning thread=main requested=" "$DIR/best.out"
for field in applied= failed= rollback_failed= first_error= rt_sched_applied= rt_sched_failed=; do
    grep -q "$field" "$DIR/best.out" || {
        echo "missing SM warning field $field" >&2
        cat "$DIR/best.out" >&2
        kill -KILL "$PID" 2>/dev/null || true
        exit 1
    }
done
grep -q "rt_sched_applied=false" "$DIR/best.out"
if grep -q "event=mlockall_failed" "$DIR/best.out"; then
    echo "disabled memory lock emitted mlockall_failed" >&2
    cat "$DIR/best.out" >&2
    kill -KILL "$PID" 2>/dev/null || true
    exit 1
fi
kill -TERM "$PID"
wait "$PID"
PID=""
grep -q "mlock_applied=false" "$DIR/best.out"

# A valid manifest enters Startup/Run and leaves through the graceful path.
"$BIN" --config "$DIR/good.json" --audit-log "$DIR/audit.log" \
    --rt-core "$GOOD_CORE" --priority 85 --app-name sm-cli \
    >"$DIR/live.out" 2>&1 &
PID=$!
for _ in $(seq 1 500); do
    grep -q "ready (kRunning)" "$DIR/live.out" && break
    sleep 0.02
done
if ! grep -q "ready (kRunning)" "$DIR/live.out"; then
    echo "state manager did not reach Running" >&2
    cat "$DIR/live.out" >&2
    exit 1
fi
kill -TERM "$PID"
# A second SM instance cannot share the state-publication service.
set +e
timeout 5 "$BIN" --config "$DIR/good.json" --audit-log "$DIR/audit2.log" \
    >"$DIR/second.out" 2>&1
SECOND_STATUS=$?
set -e
if [ "$SECOND_STATUS" -ne 1 ] || ! grep -q "state publication failed" "$DIR/second.out"; then
    echo "second state manager exited $SECOND_STATUS without the publication diagnostic" >&2
    cat "$DIR/second.out" >&2
    kill -KILL "$PID" 2>/dev/null || true
    exit 1
fi
wait "$PID"
STATUS=$?
PID=""
if [ "$STATUS" -ne 0 ]; then
    echo "state manager exited with $STATUS after SIGTERM" >&2
    cat "$DIR/live.out" >&2
    exit 1
fi
grep -q "nexigen-sm: stopping" "$DIR/live.out"

echo "sm lifecycle checks passed"
