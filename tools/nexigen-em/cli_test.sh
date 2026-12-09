#!/usr/bin/env bash
# nexigen-em argument/manifest error contract (change raise-aggregate-coverage,
# task 2.3).
set -uo pipefail

BIN="${1:?usage: cli_test.sh <nexigen-em>}"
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
expect_exit 2 --manifest-sha256
expect_exit 2 --machine
expect_exit 2 --run-id
expect_exit 2 --run-dir
expect_exit 2 --service
expect_exit 2 --instance
expect_exit 2 --unknown
expect_exit 1 --config "$DIR/absent.json"
expect_exit 1 --config "$DIR/absent.json" --run-id run --run-dir "$DIR/run" \
    --service svc --instance inst
expect_exit 1 --config "$DIR/absent.json" --manifest-sha256 abc --machine "$DIR/machine"

# A valid suite plus a missing/bad machine manifest takes the machine-load path.
cat >"$DIR/suite.json" <<EOF
{"version":1,"suite_id":"em","run_id":"r","run_dir":"$DIR","artifacts_path":"$DIR/art",
 "log_level":"info","suite_restart_attempts":0,"suite_restart_delay_s":0,
 "function_groups":[{"name":"fg","states":["Off","Running"],"initial_state":"Running"}],
 "apps":[{"app":"a","instance":"1","command":"/bin/true","function_group":"fg",
          "startup_configs":[{"state":"Running","args":[],"restart_attempts":0,
                              "restart_delay_s":0}],
          "impact_on_app_suite_operability":"not_impact"}]}
EOF
expect_exit 1 --config "$DIR/suite.json" --machine "$DIR/absent-machine.json"
printf '{bad machine' >"$DIR/bad-machine.json"
expect_exit 1 --config "$DIR/suite.json" --machine "$DIR/bad-machine.json"

printf '{bad json' >"$DIR/bad.json"
expect_exit 1 --config "$DIR/bad.json"

echo "em cli checks passed"
