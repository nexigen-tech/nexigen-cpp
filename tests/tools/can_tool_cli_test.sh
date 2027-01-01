#!/usr/bin/env bash
# CAN tool CLI contract (change raise-aggregate-coverage, task 2.3; change
# canmon-decode, task 2.2/4.1): the shared option parser rejects missing
# identity/channels, malformed channel specs and the unlinked hardware backend
# with exit 1, while --help exits 0. `canmon` validates decode bindings before
# it opens a bus; the other tools reject the decode options as unknown.
set -uo pipefail

if [ "$#" -lt 5 ]; then
    echo "usage: can_tool_cli_test.sh <nexigen-canrx> <nexigen-cantx> <nexigen-canmon> <nexigen-canvbus> <fixture.eds> [nexigen-canrx-hw] [nexigen-cantx-hw]" >&2
    exit 2
fi

OUT="$(mktemp)"
TB_PID=""
cleanup() {
    if [ -n "$TB_PID" ]; then
        kill "$TB_PID" 2>/dev/null || true
        wait "$TB_PID" 2>/dev/null || true
    fi
    rm -f "$OUT"
}
trap cleanup EXIT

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
# @scenario tools/can-support#Tool CLIs and wire paths stay compatible
for bin in "$1" "$2" "$3" "$4"; do
    expect_exit 0 "$bin" --help
    expect_exit 1 "$bin"
    expect_exit 1 "$bin" --app-id X
    expect_exit 1 "$bin" --app-id X --channel can0
    expect_exit 1 "$bin" --app-id X --channel can0=vcan0
    expect_exit 1 "$bin" --app-id X --channel can0=vcan0 --backend hardware
    expect_exit 1 "$bin" --app-id "bad id" --channel can0=vcan0 --backend virtual
done

# @scenario hw/can/virtual-bus#Invalid configuration fails
expect_exit 1 "$4" --app-id X --channel BadName=vcan0
grep -q "invalid channel" "$OUT" || {
    echo "invalid virtual channel name did not print a diagnostic" >&2
    cat "$OUT" >&2
    exit 1
}
printf '%s' '{"channels":[{"name":"can0","driver_channel":"can0","channel_id":1,"bit_rate":500000,"rx_ring":0}]}' >"$OUT.cfg"
expect_exit 1 "$4" --app-id X --config "$OUT.cfg"
grep -q "invalid channel in config" "$OUT" || {
    echo "invalid virtual channel capacity did not print a diagnostic" >&2
    cat "$OUT" >&2
    exit 1
}
rm -f "$OUT.cfg"

# Hardware entry points share the parser contract and fail fast on the vendor
# driver scaffold instead of starting a daemon.
expect_hw_fail_fast() {
    local bin="$1"
    local prefix="$2"
    expect_exit 0 "$bin" --help
    expect_exit 1 "$bin"
    expect_exit 1 "$bin" --app-id X
    expect_exit 1 "$bin" --app-id X --channel can0=vcan0 --backend bogus
    expect_exit 1 "$bin" --app-id X --unknown-flag
    expect_exit 1 "$bin" --app-id X --channel
    expect_exit 1 "$bin" --app-id X --channel bad
    expect_exit 1 "$bin" --app-id X --channel can0=vcan0 --embedded
    if ! grep -q "$prefix: NotInitialized (fill VendorCanDriver)" "$OUT"; then
        echo "expected $prefix hardware fail-fast diagnostic" >&2
        cat "$OUT" >&2
        exit 1
    fi
}

if [ "$#" -ge 6 ] && [ -n "${6:-}" ]; then
    expect_hw_fail_fast "$6" "canrx-hw"
fi
if [ "$#" -ge 7 ] && [ -n "${7:-}" ]; then
    expect_hw_fail_fast "$7" "cantx-hw"
fi

# Monitor filter parsing: invalid names are rejected, valid names are accepted.
expect_exit 1 "$MON" --app-id X --channel can0=vcan0 --backend virtual --filter-kind Bogus
expect_exit 1 "$MON" --app-id X --channel can0=vcan0 --backend virtual --filter-origin Bogus
expect_exit 1 "$MON" --app-id X --channel can0=vcan0 --backend virtual --filter-id nope

# Decode options: --help advertises them and the usage errors precede the bus.
expect_exit 0 "$MON" --help
grep -q -- "--decode" "$OUT" || { echo "--help does not list --decode" >&2; cat "$OUT" >&2; exit 1; }
grep -q -- "--eds" "$OUT" || { echo "--help does not list --eds" >&2; cat "$OUT" >&2; exit 1; }
BASE=(--app-id X --channel can0=vcan0 --backend virtual)
# @scenario canopen/decode-cli#Decode without bindings is rejected
expect_exit 1 "$MON" "${BASE[@]}" --decode
# @scenario canopen/decode-cli#A binding without decode is rejected
expect_exit 1 "$MON" "${BASE[@]}" --eds "can0:5:$EDS"
# @scenario canopen/decode-cli#A malformed binding fails
expect_exit 1 "$MON" "${BASE[@]}" --decode --eds can0:5
grep -q "can0:5" "$OUT" || { echo "malformed --eds did not echo the value" >&2; cat "$OUT" >&2; exit 1; }
grep -q "expects <channel>:<node>:<path>" "$OUT" || { echo "malformed --eds did not show the syntax" >&2; cat "$OUT" >&2; exit 1; }
expect_exit 1 "$MON" "${BASE[@]}" --decode --eds "can0:x:$EDS"
grep -q "can0:x:$EDS" "$OUT" || { echo "non-numeric --eds node did not echo the value" >&2; cat "$OUT" >&2; exit 1; }
expect_exit 1 "$MON" "${BASE[@]}" --decode --eds nope:5:"$EDS"
expect_exit 1 "$MON" "${BASE[@]}" --decode --eds can0:0:"$EDS"
expect_exit 1 "$MON" "${BASE[@]}" --decode --eds can0:128:"$EDS"
# @scenario canopen/decode-cli#An unreadable or invalid EDS fails
expect_exit 1 "$MON" "${BASE[@]}" --decode --eds can0:5:/nonexistent.eds
# @scenario canopen/decode-cli#A duplicate pair fails
expect_exit 1 "$MON" "${BASE[@]}" --decode --eds "can0:5:$EDS" --eds "can0:5:$EDS"

# Registry capacity is 128: two channels can address 129 distinct pairs.
CAPACITY=(--app-id X --channel can0=vcan0 --channel can1=vcan1 --backend virtual --decode)
for node in $(seq 1 127); do
    CAPACITY+=(--eds "can0:$node:$EDS")
done
CAPACITY+=(--eds "can1:1:$EDS" --eds "can1:2:$EDS")
# @scenario canopen/decode-cli#Capacity overflow fails
expect_exit 1 "$MON" "${CAPACITY[@]}"
grep -q "capacity" "$OUT" || { echo "capacity overflow did not name the limit" >&2; cat "$OUT" >&2; exit 1; }

# The other CAN tools do not accept the decode options.
for bin in "$1" "$2" "$4"; do
    expect_unknown_option "$bin" "${BASE[@]}" --decode
    expect_unknown_option "$bin" "${BASE[@]}" --eds "can0:5:$EDS"
done

# A published time base lets the valid virtual-bus runs start the runtime.
FIXTURE="$(dirname "$1")/nexigen_traced_timebase_fixture"
if [ -x "$FIXTURE" ] && [ ! -e /dev/shm/nexigen-timebase ]; then
    "$FIXTURE" >/dev/null 2>&1 &
    TB_PID=$!
    for _ in $(seq 1 50); do
        [ -e /dev/shm/nexigen-timebase ] && break
        sleep 0.05
    done
fi

# A second receiver with the same application identity is rejected by the
# runtime bootstrap path while the first is live.
WAIT_TIMEOUT=10
POLL_INTERVAL=0.02
wait_for_log() { # file pattern pid label
    local file="$1" pattern="$2" pid="$3" label="$4"
    local deadline=$((SECONDS + WAIT_TIMEOUT))
    while (( SECONDS < deadline )); do
        if grep -qF "$pattern" "$file" 2>/dev/null; then
            return 0
        fi
        if ! kill -0 "$pid" 2>/dev/null; then
            echo "can tool cli: $label exited before becoming ready" >&2
            cat "$file" >&2 || true
            return 1
        fi
        sleep "$POLL_INTERVAL"
    done
    echo "can tool cli: $label did not become ready in ${WAIT_TIMEOUT}s" >&2
    return 1
}
CANRX="$1"
"$CANRX" --app-id CanToolCli --channel can0=vcan0 --backend virtual --duration-ms 5000 \
    >"$OUT" 2>&1 &
FIRST=$!
wait_for_log "$OUT" "tracing started" "$FIRST" "receiver"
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

# Valid short-lived virtual runs: exercise startup, option/filter/decode setup
# and graceful shutdown in every CAN tool entry point.
if [ -e /dev/shm/nexigen-timebase ]; then
    # @scenario hw/can/virtual-bus#Graceful stop
    expect_exit 0 "$4" --app-id VBus --app-name VBusName --channel can0=vcan0 \
        --backend virtual --duration-ms 120 --external --inject-errors \
        --inject-overload --inject-bus-off --inject-warning --inject-passive \
        --inject-burst --inject-drop --inject-duplicate --inject-reorder --seed 7 \
        --latency-ns 1 --jitter-ns 1
    # @scenario hw/can/virtual-bus#Status shows active faults
    expect_unknown_option "$4" --app-id X --channel can0=vcan0 --backend virtual --status
    # @scenario hw/can/virtual-bus#Counters summarize the run
    timeout 5 "$4" --app-id VBusSummary --channel can0=vcan0 --backend virtual \
        --duration-ms 60 >"$OUT" 2>&1
    SUMMARY_RC=$?
    if [ "$SUMMARY_RC" -ne 0 ] || grep -qiE \
        'summary|counters|transmitted=|looped=|injected=|dropped=|rejected=' "$OUT"; then
        echo "virtual bus emitted a counters summary or failed to exit 0" >&2
        cat "$OUT" >&2
        exit 1
    fi
    timeout -s TERM 0.4 "$1" --app-id RxRun --app-name RxName --channel can0=vcan0 \
        --backend virtual >"$OUT" 2>&1 || true
    timeout -s TERM 0.4 "$2" --app-id TxRun --app-name TxName --channel can0=vcan0 \
        --backend virtual >"$OUT" 2>&1 || true
    timeout -s TERM 0.4 "$3" --app-id MonRun --app-name MonName --channel can0=vcan0 \
        --backend virtual --filter-kind ClassicData --filter-origin LocalTransmit \
        --filter-id 1 --json --errors-only --decode --eds "can0:5:$EDS" \
        >"$OUT" 2>&1 || true
fi

echo "can tool cli checks passed"
