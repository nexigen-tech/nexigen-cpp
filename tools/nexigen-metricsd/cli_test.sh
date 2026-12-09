#!/usr/bin/env bash
# nexigen-metricsd config-error contract (change raise-aggregate-coverage,
# task 2.3): missing/malformed configs, rejected fields and unwritable storage
# exit 1 before any transport is opened.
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
{"service_name":"$1","bind_address":"$2","port":0,"endpoint":"/metrics",
 "storage_directory":"$3","max_storage_mb":1,"batch_flush_interval_ms":100,
 "max_metrics":16,"enable_http":false}
EOF
}

write_config "" 127.0.0.1 "$DIR/store"
expect_exit 1 --config "$DIR/config.json"
write_config "Nexigen/Test/MetricsdCli" "" "$DIR/store"
expect_exit 1 --config "$DIR/config.json"
write_config "Nexigen/Test/MetricsdCli" 127.0.0.1 ""
expect_exit 1 --config "$DIR/config.json"
write_config "Nexigen/Test/MetricsdCli" 127.0.0.1 /proc/nexigen-metricsd
expect_exit 1 --config "$DIR/config.json"

# A service name that passes field validation but exceeds the transport limit
# fails at name creation.
LONG_NAME="$(python3 -c "print('N'*300)")"
write_config "$LONG_NAME" 127.0.0.1 "$DIR/store"
expect_exit 1 --config "$DIR/config.json"

# A name whose `Event` companion crosses the transport limit fails at the
# event-service name.
EVENT_NAME="$(python3 -c "print('N'*252)")"
write_config "$EVENT_NAME" 127.0.0.1 "$DIR/store"
expect_exit 1 --config "$DIR/config.json"

# A history path that is a directory fails the history open.
mkdir -p "$DIR/store/metrics_history.jsonl"
write_config "Nexigen/Test/MetricsdCli" 127.0.0.1 "$DIR/store"
expect_exit 1 --config "$DIR/config.json"
rm -rf "$DIR/store"

# Endpoint and storage-directory validation.
cat >"$DIR/config.json" <<EOF
{"service_name":"Nexigen/Test/MetricsdCli","bind_address":"127.0.0.1","port":0,
 "endpoint":"metrics","storage_directory":"$DIR/store","max_storage_mb":1,
 "batch_flush_interval_ms":100,"max_metrics":16,"enable_http":false}
EOF
expect_exit 1 --config "$DIR/config.json"
cat >"$DIR/config.json" <<EOF
{"service_name":"Nexigen/Test/MetricsdCli","bind_address":"127.0.0.1","port":0,
 "endpoint":"/metrics","storage_directory":"relative","max_storage_mb":1,
 "batch_flush_interval_ms":100,"max_metrics":16,"enable_http":false}
EOF
expect_exit 1 --config "$DIR/config.json"

# A bind address the HTTP front cannot parse fails startup.
cat >"$DIR/config.json" <<EOF
{"service_name":"Nexigen/Test/MetricsdCli","bind_address":"999.999.999.999","port":0,
 "endpoint":"/metrics","storage_directory":"$DIR/store","max_storage_mb":1,
 "batch_flush_interval_ms":100,"max_metrics":16,"enable_http":true}
EOF
expect_exit 1 --config "$DIR/config.json"

echo "metricsd cli checks passed"
