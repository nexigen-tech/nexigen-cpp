#!/usr/bin/env bash
# nexigen-traced config-error contract (change raise-aggregate-coverage,
# task 2.3): argument and configuration rejection returns the documented code
# before the session opens any transport.
set -uo pipefail

BIN="${1:?usage: cli_test.sh <nexigen-traced>}"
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
expect_exit 2 --config
expect_exit 2 --unknown
expect_exit 1 --config "$DIR/absent.json"

printf '{not json' >"$DIR/bad.json"
expect_exit 1 --config "$DIR/bad.json"

cat >"$DIR/invalid.json" <<EOF
{"service_name":"","drain_interval_ms":1,"ring_capacity_records":0,
 "dump_directory":"relative","max_dump_files":0,"app_name":""}
EOF
expect_exit 1 --config "$DIR/invalid.json"

echo "traced cli checks passed"
