#!/usr/bin/env bash
# Virtual-hardware end-to-end: control sender -> cantx -> canvbus -> canrx -> canmon.
set -euo pipefail
vbus_bin="$1"
rx_bin="$2"
tx_bin="$3"
mon_bin="$4"
sender_bin="$5"
root="$(mktemp -d /tmp/opencode/can-e2e.XXXXXX)"
pids=()
cleanup() {
    for pid in "${pids[@]}"; do kill -TERM "$pid" 2>/dev/null || true; done
    wait 2>/dev/null || true
    rm -rf "$root"
}
trap cleanup EXIT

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
            echo "can e2e: $label exited before becoming ready" >&2
            cat "$file" >&2 || true
            return 1
        fi
        sleep "$POLL_INTERVAL"
    done
    echo "can e2e: $label did not become ready in ${WAIT_TIMEOUT}s" >&2
    return 1
}

wait_for_sender_output() { # monitor-file monitor-pid text-file monitor-pid
    local mon_file="$1" mon_pid="$2" text_file="$3" text_pid="$4"
    local deadline=$((SECONDS + WAIT_TIMEOUT))
    while (( SECONDS < deadline )); do
        if grep -q '"kind":"ClassicData"' "$mon_file" 2>/dev/null &&
            grep -q '"kind":"BusIdle"' "$mon_file" 2>/dev/null &&
            [[ "$(grep -c '"kind":"ClassicData"' "$mon_file" 2>/dev/null || true)" -ge 10 ]] &&
            grep -q '^\[can0\]' "$text_file" 2>/dev/null; then
            return 0
        fi
        if ! kill -0 "$mon_pid" 2>/dev/null || ! kill -0 "$text_pid" 2>/dev/null; then
            echo "can e2e: a monitor exited before collecting the sender stream" >&2
            return 1
        fi
        sleep "$POLL_INTERVAL"
    done
    echo "can e2e: monitor did not collect the sender stream in ${WAIT_TIMEOUT}s" >&2
    return 1
}

# @scenario hw/can/transport#Missing identity is rejected
if "$vbus_bin" --channel can0=can0 --embedded >"$root/no-app-id.out" 2>&1; then
    echo "can e2e: missing --app-id was accepted" >&2
    exit 1
fi
if ! grep -q -- "--app-id" "$root/no-app-id.out"; then
    echo "can e2e: missing --app-id diagnostic did not name --app-id" >&2
    cat "$root/no-app-id.out" >&2
    exit 1
fi

args=(--app-id VBUS --app-name VbusApp --channel can0=can0 --channel can1=can1 --embedded --seed 42 --inject-errors --inject-overload --inject-warning --inject-passive --inject-bus-off --inject-duplicate --inject-reorder --inject-burst --inject-drop --latency-ns 1000 --jitter-ns 500 --external)
"$vbus_bin" "${args[@]}" >"$root/vbus.out" 2>&1 & pids+=($!)
wait_for_log "$root/vbus.out" "tracing started" "${pids[-1]}" "virtual bus"
"$rx_bin" --app-id CANRX --channel can0=can0 --channel can1=can1 --backend virtual --embedded >"$root/rx.out" 2>&1 & pids+=($!)
wait_for_log "$root/rx.out" "tracing started" "${pids[-1]}" "receiver"
"$tx_bin" --app-id CANTX --channel can0=can0 --channel can1=can1 --backend virtual --embedded >"$root/tx.out" 2>&1 & pids+=($!)
wait_for_log "$root/tx.out" "tracing started" "${pids[-1]}" "transmitter"
"$mon_bin" --app-id CANMON --channel can0=can0 --channel can1=can1 --embedded --json >"$root/mon.out" 2>&1 & mon_pid=$!; pids+=($mon_pid)
"$mon_bin" --app-id CANMONTXT --app-name MonTxt --channel can0=can0 --channel can1=can1 --embedded \
    --filter-kind ClassicData --filter-origin LocalTransmit >"$root/mon-txt.out" 2>&1 & txt_pid=$!; pids+=($txt_pid)
wait_for_log "$root/mon.out" "tracing started" "$mon_pid" "monitor"
wait_for_log "$root/mon-txt.out" "tracing started" "$txt_pid" "text monitor"
"$sender_bin" --app-id CANSND --channel can0=can0 --channel can1=can1 --embedded >"$root/sender.out" 2>&1
wait_for_sender_output "$root/mon.out" "$mon_pid" "$root/mon-txt.out" "$txt_pid"
for pid in "${pids[@]}"; do kill -TERM "$pid" 2>/dev/null || true; done
for pid in "${pids[@]}"; do wait "$pid" 2>/dev/null || true; done
if ! grep -q '"kind":"ClassicData"' "$root/mon.out"; then
    echo "can e2e: monitor did not receive a data frame" >&2
    cat "$root/mon.out" >&2
    exit 1
fi
if ! grep -q '"kind":"BusIdle"' "$root/mon.out"; then
    echo "can e2e: monitor did not receive a heartbeat" >&2
    cat "$root/mon.out" >&2
    exit 1
fi
if ! grep -q '^\[can0\]' "$root/mon-txt.out"; then
    echo "can e2e: text monitor produced no filtered output" >&2
    cat "$root/mon-txt.out" >&2
    exit 1
fi
data_count=$(grep -c '"kind":"ClassicData"' "$root/mon.out" || true)
if [[ "$data_count" -lt 10 ]]; then
    echo "can e2e: expected a full batch, got $data_count data frames" >&2
    cat "$root/mon.out" >&2
    exit 1
fi

# Second phase: a full sender batch with burst injection fills the loopback
# output batch, exercising the batch-flush and burst-echo branches.
pids=()
"$vbus_bin" --app-id VBUS2 --channel can0=can0 --embedded --seed 7 --inject-burst \
    >"$root/vbus2.out" 2>&1 & pids+=($!)
wait_for_log "$root/vbus2.out" "tracing started" "${pids[-1]}" "virtual bus 2"
"$tx_bin" --app-id CANTX2 --channel can0=can0 --backend virtual --embedded \
    >"$root/tx2.out" 2>&1 & pids+=($!)
wait_for_log "$root/tx2.out" "tracing started" "${pids[-1]}" "transmitter 2"
NEXIGEN_CAN_TEST_COUNT=80 NEXIGEN_CAN_TEST_BATCH=80 NEXIGEN_CAN_TEST_PERIOD_US=1000 \
    "$sender_bin" --app-id CANSND2 --channel can0=can0 --embedded \
    >"$root/sender2.out" 2>&1
for pid in "${pids[@]}"; do kill -TERM "$pid" 2>/dev/null || true; done
for pid in "${pids[@]}"; do wait "$pid" 2>/dev/null || true; done

# Duplicate injection runs in its own bus so the reorder branch does not hide
# the duplicate echo branch.
pids=()
"$vbus_bin" --app-id VBUS3 --channel can0=can0 --embedded --seed 7 --inject-duplicate \
    >"$root/vbus3.out" 2>&1 & pids+=($!)
wait_for_log "$root/vbus3.out" "tracing started" "${pids[-1]}" "virtual bus 3"
"$tx_bin" --app-id CANTX3 --channel can0=can0 --backend virtual --embedded \
    >"$root/tx3.out" 2>&1 & pids+=($!)
wait_for_log "$root/tx3.out" "tracing started" "${pids[-1]}" "transmitter 3"
NEXIGEN_CAN_TEST_COUNT=50 NEXIGEN_CAN_TEST_PERIOD_US=1000 \
    "$sender_bin" --app-id CANSND3 --channel can0=can0 --embedded \
    >"$root/sender3.out" 2>&1
for pid in "${pids[@]}"; do kill -TERM "$pid" 2>/dev/null || true; done
for pid in "${pids[@]}"; do wait "$pid" 2>/dev/null || true; done

echo "can e2e: virtual batch ($data_count data frames) and heartbeat reached the monitor"
