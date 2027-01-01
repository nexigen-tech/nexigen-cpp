#!/usr/bin/env bash
# nexigen-metricsd config-error contract (change raise-aggregate-coverage,
# task 2.3; change retire-prometheus-exposition): missing/malformed configs,
# rejected service/storage values and unwritable storage exit 1 before any
# transport is opened.
set -uo pipefail

BIN="${1:?usage: cli_test.sh <nexigen-metricsd>}"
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

printf '{not json' >"$DIR/bad.json"
expect_exit 1 --config "$DIR/bad.json"

write_config() {
    cat >"$DIR/config.json" <<EOF
{"service_name":"$1","storage_directory":"$2","max_storage_mb":1,
 "batch_flush_interval_ms":100,"max_metrics":16}
EOF
}

write_config "" "$DIR/store"
expect_exit 1 --config "$DIR/config.json"
# @scenario metrics/metrics-daemon#Invalid config is rejected
if [ ! -s "$DIR/out" ] || [ -e "$DIR/store" ]; then
    echo "invalid config did not fail before side effects" >&2
    cat "$DIR/out" >&2
    exit 1
fi
write_config "Nexigen/Test/MetricsdCli" ""
expect_exit 1 --config "$DIR/config.json"
if [ "$(cat "$DIR/out")" = "" ]; then
    echo "non-absolute storage directory produced no error" >&2
    exit 1
fi
write_config "Nexigen/Test/MetricsdCli" /proc/nexigen-metricsd
expect_exit 1 --config "$DIR/config.json"

# A service name that passes field validation but exceeds the transport limit
# fails at name creation.
LONG_NAME="$(python3 -c "print('N'*300)")"
write_config "$LONG_NAME" "$DIR/store"
expect_exit 1 --config "$DIR/config.json"

# A name whose `Event` companion crosses the transport limit fails at the
# event-service name.
EVENT_NAME="$(python3 -c "print('N'*252)")"
write_config "$EVENT_NAME" "$DIR/store"
expect_exit 1 --config "$DIR/config.json"

# A history path that is a directory fails the history open.
mkdir -p "$DIR/store/metrics_history.jsonl"
write_config "Nexigen/Test/MetricsdCli" "$DIR/store"
expect_exit 1 --config "$DIR/config.json"
rm -rf "$DIR/store"

# Storage-directory validation.
cat >"$DIR/config.json" <<EOF
{"service_name":"Nexigen/Test/MetricsdCli","storage_directory":"relative","max_storage_mb":1,
 "batch_flush_interval_ms":100,"max_metrics":16}
EOF
expect_exit 1 --config "$DIR/config.json"

echo "metricsd cli checks passed"
