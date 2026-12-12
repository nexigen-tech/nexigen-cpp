#!/usr/bin/env bash
# CAN tool CLI contract (change raise-aggregate-coverage, task 2.3; change
# canmon-decode, task 2.2/4.1): the shared option parser rejects missing
# identity/channels, malformed channel specs and the unlinked hardware backend
# with exit 1, while --help exits 0. `canmon` validates decode bindings before
# it opens a bus; the other tools reject the decode options as unknown.
set -uo pipefail

if [ "$#" -lt 5 ]; then
    echo "usage: can_tool_cli_test.sh <nexigen-canrx> <nexigen-cantx> <nexigen-canmon> <nexigen-canvbus> <fixture.eds>" >&2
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

expect_unknown_option() {
    local bin="$1"
    shift
    timeout 5 "$bin" "$@" >"$OUT" 2>&1
    local got=$?
    if [ "$got" -ne 1 ] || ! grep -q "unknown option" "$OUT"; then
        echo "expected an unknown-option rejection, got $got: $bin $*" >&2
        cat "$OUT" >&2
        exit 1
    fi
}

MON="${3:?usage: can_tool_cli_test.sh <canrx> <cantx> <canmon> <canvbus> <fixture.eds>}"
EDS="${5:?usage: can_tool_cli_test.sh <canrx> <cantx> <canmon> <canvbus> <fixture.eds>}"
for bin in "$1" "$2" "$3" "$4"; do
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

# Decode options: --help advertises them and the usage errors precede the bus.
expect_exit 0 "$MON" --help
grep -q -- "--decode" "$OUT" || { echo "--help does not list --decode" >&2; cat "$OUT" >&2; exit 1; }
grep -q -- "--eds" "$OUT" || { echo "--help does not list --eds" >&2; cat "$OUT" >&2; exit 1; }
BASE=(--app-id X --channel can0=vcan0 --backend virtual)
expect_exit 1 "$MON" "${BASE[@]}" --decode
expect_exit 1 "$MON" "${BASE[@]}" --eds "can0:5:$EDS"
expect_exit 1 "$MON" "${BASE[@]}" --decode --eds can0:5
grep -q "can0:5" "$OUT" || { echo "malformed --eds did not echo the value" >&2; cat "$OUT" >&2; exit 1; }
grep -q "expects <channel>:<node>:<path>" "$OUT" || { echo "malformed --eds did not show the syntax" >&2; cat "$OUT" >&2; exit 1; }
expect_exit 1 "$MON" "${BASE[@]}" --decode --eds "can0:x:$EDS"
grep -q "can0:x:$EDS" "$OUT" || { echo "non-numeric --eds node did not echo the value" >&2; cat "$OUT" >&2; exit 1; }
expect_exit 1 "$MON" "${BASE[@]}" --decode --eds nope:5:"$EDS"
expect_exit 1 "$MON" "${BASE[@]}" --decode --eds can0:0:"$EDS"
expect_exit 1 "$MON" "${BASE[@]}" --decode --eds can0:128:"$EDS"
expect_exit 1 "$MON" "${BASE[@]}" --decode --eds can0:5:/nonexistent.eds
expect_exit 1 "$MON" "${BASE[@]}" --decode --eds "can0:5:$EDS" --eds "can0:5:$EDS"

# Registry capacity is 128: two channels can address 129 distinct pairs.
CAPACITY=(--app-id X --channel can0=vcan0 --channel can1=vcan1 --backend virtual --decode)
for node in $(seq 1 127); do
    CAPACITY+=(--eds "can0:$node:$EDS")
done
CAPACITY+=(--eds "can1:1:$EDS" --eds "can1:2:$EDS")
expect_exit 1 "$MON" "${CAPACITY[@]}"
grep -q "capacity" "$OUT" || { echo "capacity overflow did not name the limit" >&2; cat "$OUT" >&2; exit 1; }

# The other CAN tools do not accept the decode options.
for bin in "$1" "$2" "$4"; do
    expect_unknown_option "$bin" "${BASE[@]}" --decode
    expect_unknown_option "$bin" "${BASE[@]}" --eds "can0:5:$EDS"
done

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
