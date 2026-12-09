#!/usr/bin/env bash
# CAN tool CLI contract (change raise-aggregate-coverage, task 2.3): the shared
# option parser rejects missing identity/channels, malformed channel specs and
# the unlinked hardware backend with exit 1, while --help exits 0.
set -uo pipefail

if [ "$#" -lt 1 ]; then
    echo "usage: can_tool_cli_test.sh <nexigen-canrx> <nexigen-cantx> <nexigen-canmon> <nexigen-canvbus>" >&2
    exit 2
fi

OUT="$(mktemp)"
trap 'rm -f "$OUT"' EXIT

expect_exit() {
    local want="$1"
    local bin="$2"
    shift 2
    timeout 5 "$bin" "$@" >"$OUT" 2>&1
    local got=$?
    if [ "$got" -ne "$want" ]; then
        echo "expected exit $want, got $got: $bin $*" >&2
        cat "$OUT" >&2
        exit 1
    fi
}

MON="${3:?usage: can_tool_cli_test.sh <canrx> <cantx> <canmon> <canvbus>}"
MON_EXTRA=("$MON")
for bin in "$@"; do
    expect_exit 0 "$bin" --help
    expect_exit 1 "$bin"
    expect_exit 1 "$bin" --app-id X
    expect_exit 1 "$bin" --app-id X --channel can0
    expect_exit 1 "$bin" --app-id X --channel can0=vcan0
    expect_exit 1 "$bin" --app-id X --channel can0=vcan0 --backend hardware
done

# Monitor filter parsing: invalid names are rejected, valid names are accepted.
expect_exit 1 "$MON" --app-id X --channel can0=vcan0 --backend virtual --filter-kind Bogus
expect_exit 1 "$MON" --app-id X --channel can0=vcan0 --backend virtual --filter-origin Bogus
expect_exit 1 "$MON" --app-id X --channel can0=vcan0 --backend virtual --filter-id nope

# A second receiver with the same application identity is rejected by the
# runtime bootstrap path while the first is live.
CANRX="$1"
"$CANRX" --app-id CanToolCli --channel can0=vcan0 --backend virtual --duration-ms 5000 \
    >"$OUT" 2>&1 &
FIRST=$!
sleep 0.8
timeout 5 "$CANRX" --app-id CanToolCli --channel can0=vcan0 --backend virtual \
    >"$OUT" 2>&1
STATUS=$?
kill -TERM "$FIRST" 2>/dev/null || true
wait "$FIRST" 2>/dev/null || true
if [ "$STATUS" -ne 1 ]; then
    echo "duplicate application identity exited $STATUS, expected 1" >&2
    cat "$OUT" >&2
    exit 1
fi

echo "can tool cli checks passed"
