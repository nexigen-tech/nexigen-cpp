#!/usr/bin/env bash
# nexigen-export argument/open-error contract (change raise-aggregate-coverage,
# task 2.2).
set -uo pipefail

BIN="${1:?usage: cli_errors_test.sh <nexigen-export>}"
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

# @scenario recorder/export#Help is successful
expect_exit 0 --help
expect_exit 2
expect_exit 2 bogus
expect_exit 2 list --bogus
expect_exit 1 list "$DIR/absent"
expect_exit 1 verify "$DIR/absent"
expect_exit 1 inspect "$DIR/absent"
expect_exit 1 extract "$DIR/absent" --format jsonl
expect_exit 1 list "$DIR/absent" --format bogus
expect_exit 1 video "$DIR/absent" --dataset x --output "$DIR/out.bin"

echo "export cli errors passed"
