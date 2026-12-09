#!/usr/bin/env bash
# nexigen-sm CLI and lifecycle contract (change raise-aggregate-coverage,
# task 2.3): manifest validation rejects incomplete/ill-formed documents, and a
# valid manifest starts the arbitration loop and stops cleanly on SIGTERM.
set -uo pipefail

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
 "transition_max_time_ms":500,"preparation_timeout_ms":100}]}
JSON
printf '{"function_groups":[]}' >"$DIR/empty.json"
printf '{bad json' >"$DIR/bad.json"
cat >"$DIR/no_off.json" <<'JSON'
{"function_groups":[{"name":"FG","states":["Startup","Running"],
 "allowed_transitions":[{"from":"Startup","to":"Running"}],
 "transition_max_time_ms":500,"preparation_timeout_ms":100}]}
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

# A valid manifest enters Startup/Run and leaves through the graceful path.
"$BIN" --config "$DIR/good.json" --audit-log "$DIR/audit.log" \
    --rt-core 0 --priority 85 --app-name sm-cli \
    >"$DIR/live.out" 2>&1 &
PID=$!
for _ in $(seq 1 100); do
    grep -q "ready (kRunning)" "$DIR/live.out" && break
    sleep 0.1
done
if ! grep -q "ready (kRunning)" "$DIR/live.out"; then
    echo "state manager did not reach Running" >&2
    cat "$DIR/live.out" >&2
    exit 1
fi
kill -TERM "$PID"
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
