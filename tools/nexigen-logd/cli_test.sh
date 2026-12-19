#!/usr/bin/env bash
# nexigen-logd config-error contract (change raise-aggregate-coverage,
# task 2.3).
set -uo pipefail

BIN="${1:?usage: cli_test.sh <nexigen-logd>}"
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
expect_exit 1
expect_exit 1 --config
expect_exit 1 --config "$DIR/absent.json"

printf '{bad json' >"$DIR/bad.json"
expect_exit 1 --config "$DIR/bad.json"

printf '[1]' >"$DIR/array.json"
expect_exit 1 --config "$DIR/array.json"

printf '{"service_name":"","log_directory":"relative"}' >"$DIR/invalid.json"
expect_exit 1 --config "$DIR/invalid.json"

# Oversized names/directories fail field validation.
python3 -c "print('{\"service_name\":\"'+'N'*600+'\",\"log_directory\":\"/tmp/nexigen-logd\"}')" \
    >"$DIR/long-name.json"
expect_exit 1 --config "$DIR/long-name.json"
python3 -c "print('{\"service_name\":\"Nexigen/Test/LogdCli\",\"log_directory\":\"/'+'a'*600+'\"}')" \
    >"$DIR/long-dir.json"
expect_exit 1 --config "$DIR/long-dir.json"

# A service name that passes field validation but exceeds the transport limit
# fails at service-name creation.
python3 -c "print('{\"service_name\":\"N'+'N'*299+'\",\"log_directory\":\"/tmp/nexigen-logd-long\"}')" \
    >"$DIR/service-limit.json"
expect_exit 1 --config "$DIR/service-limit.json"

# A service name that fits the base limit but overflows once "Event" is
# appended fails at event-listener creation.
python3 -c "print('{\"service_name\":\"Nexigen/Test/'+'L'*238+'\",\"log_directory\":\"/tmp/nexigen-logd-event\"}')" \
    >"$DIR/event-limit.json"
expect_exit 1 --config "$DIR/event-limit.json"
grep -q "invalid event service name" "$DIR/out"

# A required main-thread specification that cannot be applied is fatal.
printf '{"service_name":"Nexigen/Test/LogdCli","log_directory":"/tmp/nexigen-logd-ts","main_thread":{"cpus":[999],"mode":"required"}}' \
    >"$DIR/thread.json"
expect_exit 1 --config "$DIR/thread.json"

# A storage failure is visible in the exit code after the graceful stop.
printf '{"service_name":"Nexigen/Test/LogdCli","log_directory":"/proc/nexigen-logd"}' \
    >"$DIR/storage.json"
"$BIN" --config "$DIR/storage.json" >"$DIR/live.out" 2>&1 &
PID=$!
for _ in $(seq 1 50); do
    grep -q "listening on" "$DIR/live.out" && break
    sleep 0.1
done
kill -TERM "$PID"
wait "$PID"
STATUS=$?
PID=""
if [ "$STATUS" -ne 1 ]; then
    echo "expected exit 1 for storage errors, got $STATUS" >&2
    cat "$DIR/live.out" >&2
    exit 1
fi

echo "logd cli checks passed"
