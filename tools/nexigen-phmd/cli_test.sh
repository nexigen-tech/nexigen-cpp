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

# A live daemon accepts the optional placement and fault-log flags and stops
# cleanly on SIGTERM.
"$BIN" --manifest "$DIR/runtime.json" --core 0 --priority 85 \
    --fault-log "$DIR/fault.log" >"$DIR/live.out" 2>&1 &
PID=$!
for _ in $(seq 1 100); do
    grep -q "ready" "$DIR/live.out" && break
    sleep 0.1
done
kill -TERM "$PID" 2>/dev/null || true
wait "$PID" 2>/dev/null
LIVE_STATUS=$?
[ "$LIVE_STATUS" -eq 0 ] || { echo "phmd live run exited $LIVE_STATUS" >&2; cat "$DIR/live.out" >&2; exit 1; }

echo "phmd cli checks passed"
