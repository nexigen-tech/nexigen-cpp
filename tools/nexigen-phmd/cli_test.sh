#!/usr/bin/env bash
# nexigen-phmd argument/manifest error contract (change raise-aggregate-coverage,
# task 2.3).
set -uo pipefail

BIN="${1:?usage: cli_test.sh <nexigen-phmd>}"
DIR="$(mktemp -d)"
trap 'rm -rf "$DIR"' EXIT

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

expect_exit 0 --help
expect_exit 2
expect_exit 2 --manifest
expect_exit 2 --manifest-sha256
expect_exit 2 --core
expect_exit 2 --priority
expect_exit 2 --fault-log
expect_exit 2 --app-name
expect_exit 2 --verify-fault-log
expect_exit 2 --unknown
expect_exit 1 --manifest "$DIR/absent.json"

printf '{bad json' >"$DIR/bad.json"
expect_exit 1 --manifest "$DIR/bad.json"

printf '{}' >"$DIR/empty.json"
expect_exit 1 --manifest "$DIR/empty.json"

expect_exit 1 --verify-fault-log "$DIR/absent.log"

# The verifier reports intact/corrupted/truncated counts for real files.
: >"$DIR/empty.log"
expect_exit 0 --verify-fault-log "$DIR/empty.log"
printf 'garbage' >"$DIR/bad.log"
expect_exit 0 --verify-fault-log "$DIR/bad.log"

# Runtime configuration errors: an impossible FIFO priority and a service name
# that exceeds the transport limit.
printf '{"processes":[{"name":"dummy","service_name":"Nexigen/Test/PhmdCli","checkpoints":[1]}]}' \
    >"$DIR/runtime.json"
expect_exit 1 --manifest "$DIR/runtime.json" --priority 200
python3 -c "print('{\"processes\":[{\"name\":\"dummy\",\"service_name\":\"'+'N'*600+'\",\"checkpoints\":[1]}]}')" \
    >"$DIR/bad-service.json"
expect_exit 1 --manifest "$DIR/bad-service.json"
expect_exit 1 --manifest "$DIR/runtime.json" \
    --manifest-sha256 0000000000000000000000000000000000000000000000000000000000000000

# The app name falls back to NEXIGEN_APP_NAME when no flag is given.
NEXIGEN_APP_NAME=phmd-env "$BIN" --manifest "$DIR/absent.json" >"$DIR/env.out" 2>&1
[ $? -eq 1 ] || { echo "env app-name run must fail on the missing manifest" >&2; exit 1; }

# An enabled watchdog whose device cannot negotiate a timeout is fatal.
printf 'device' >"$DIR/fake-watchdog"
printf '{"processes":[{"name":"dummy","service_name":"Nexigen/Test/PhmdWatchdog","checkpoints":[1]}],"watchdog":{"enabled":true,"device":"%s/fake-watchdog","timeout_ms":1000}}' \
    "$DIR" >"$DIR/watchdog.json"
expect_exit 1 --manifest "$DIR/watchdog.json"

# Invalid thread specs in the manifest are rejected by the strict loader.
for FIELD in main_thread bg_thread fault_storage_thread; do
    printf '{"processes":[{"name":"dummy","service_name":"Nexigen/Test/PhmdCli","checkpoints":[1]}],"%s":{"policy":"fifo","priority":200}}' \
        "$FIELD" >"$DIR/bad-thread.json"
    expect_exit 1 --manifest "$DIR/bad-thread.json" --fault-log "$DIR/faults.log"
done

# Required main-thread failure aborts before readiness.
printf '{"processes":[{"name":"dummy","service_name":"Nexigen/Test/PhmdCli","checkpoints":[1]}],"main_thread":{"cpus":[999],"mode":"required"},"lock_memory":false}' \
    >"$DIR/main-required.json"
expect_exit 1 --manifest "$DIR/main-required.json" --fault-log "$DIR/faults.log"
grep -q "event=thread_spec_failed thread=main" "$DIR/out"
if grep -q "supervising" "$DIR/out"; then
    echo "required main-thread failure still started supervision" >&2
    cat "$DIR/out" >&2
    exit 1
fi

# Best-effort partial failure is logged and supervision starts.
printf '{"processes":[{"name":"dummy","service_name":"Nexigen/Test/PhmdCli","checkpoints":[1]}],"main_thread":{"cpus":[999],"policy":"fifo","priority":80,"mode":"best_effort"},"lock_memory":false}' \
    >"$DIR/main-best-effort.json"
"$BIN" --manifest "$DIR/main-best-effort.json" --fault-log "$DIR/faults.log" \
    >"$DIR/best.out" 2>&1 &
PID=$!
for _ in $(seq 1 500); do
    grep -q "supervising 1 process(es)" "$DIR/best.out" && break
    if ! kill -0 "$PID" 2>/dev/null; then break; fi
    sleep 0.02
done
if ! grep -q "supervising 1 process(es)" "$DIR/best.out"; then
    echo "best-effort PHM did not start supervision" >&2
    cat "$DIR/best.out" >&2
    kill -KILL "$PID" 2>/dev/null || true
    exit 1
fi
grep -q "event=thread_spec_warning thread=main requested=" "$DIR/best.out"
for field in applied= failed= rollback_failed= first_error= rt_sched_applied= rt_sched_failed=; do
    grep -q "$field" "$DIR/best.out" || {
        echo "missing PHM warning field $field" >&2
        cat "$DIR/best.out" >&2
        kill -KILL "$PID" 2>/dev/null || true
        exit 1
    }
done
if grep -q "event=mlockall_failed" "$DIR/best.out"; then
    echo "disabled memory lock emitted mlockall_failed" >&2
    cat "$DIR/best.out" >&2
    kill -KILL "$PID" 2>/dev/null || true
    exit 1
fi
kill -TERM "$PID" 2>/dev/null || true
wait "$PID" 2>/dev/null || true
PID=""
grep -q "mlock_applied=false" "$DIR/best.out"

# A live daemon accepts the optional placement and fault-log flags and stops
# cleanly on SIGTERM.
MASK="$(python3 -c 'import os; print(hex(1 << sorted(os.sched_getaffinity(0))[0]))')"
"$BIN" --manifest "$DIR/runtime.json" --core "$MASK" --priority 85 --app-name phmd-cli \
    --fault-log "$DIR/fault.log" >"$DIR/live.out" 2>&1 &
PID=$!
for _ in $(seq 1 500); do
    grep -q "supervising 1 process(es)" "$DIR/live.out" && break
    sleep 0.02
done
kill -TERM "$PID" 2>/dev/null || true
wait "$PID" 2>/dev/null
LIVE_STATUS=$?
[ "$LIVE_STATUS" -eq 0 ] || { echo "phmd live run exited $LIVE_STATUS" >&2; cat "$DIR/live.out" >&2; exit 1; }

echo "phmd cli checks passed"
