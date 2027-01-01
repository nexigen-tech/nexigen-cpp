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

wait_for_monitor_count() { # monitor-file pattern want pid label
    local mon_file="$1" pattern="$2" want="$3" pid="$4" label="$5"
    local deadline=$((SECONDS + WAIT_TIMEOUT)) count=0
    while (( SECONDS < deadline )); do
        count="$(grep -cF "$pattern" "$mon_file" 2>/dev/null || true)"
        count="${count:-0}"
        if (( count >= want )); then
            return 0
        fi
        if ! kill -0 "$pid" 2>/dev/null; then
            echo "can e2e: $label exited before $want '$pattern' records" >&2
            cat "$mon_file" >&2 || true
            return 1
        fi
        sleep "$POLL_INTERVAL"
    done
    echo "can e2e: $label did not reach $want '$pattern' records in ${WAIT_TIMEOUT}s" >&2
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

args=(--app-id VBUS --app-name VbusApp --channel can0=can0 --channel can1=can1 --embedded --seed 42 --inject-errors --inject-overload --inject-warning --inject-passive --inject-bus-off --inject-duplicate --inject-reorder --inject-burst --inject-drop --latency-ns 1000 --jitter-ns 500)
"$vbus_bin" "${args[@]}" >"$root/vbus.out" 2>&1 & pids+=($!)
# @scenario hw/can/virtual-bus#No hardware is touched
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
# @scenario hw/can/virtual-bus#Sender runs unchanged
wait_for_sender_output "$root/mon.out" "$mon_pid" "$root/mon-txt.out" "$txt_pid"
for pid in "${pids[@]}"; do kill -TERM "$pid" 2>/dev/null || true; done
for pid in "${pids[@]}"; do wait "$pid" 2>/dev/null || true; done
# @scenario hw/can/virtual-bus#Receiver runs unchanged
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
# @scenario hw/can/virtual-bus#Application-side model is unchanged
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
# @scenario hw/can/virtual-bus#Transmitted frame is looped back
if ! python3 - "$root/mon.out" <<'PY'
import json, sys
for line in open(sys.argv[1], encoding="utf-8", errors="ignore"):
    try:
        record = json.loads(line)
    except json.JSONDecodeError:
        continue
    if (record.get("kind") == "ClassicData"
            and record.get("origin") == "LocalTransmit"
            and 0x100 <= int(record.get("can_id", 0)) <= 0x107
            and int(record.get("dlc", 0)) == 8
            and int(record.get("hardware_timestamp_ns", 0)) > 0
            and len(record.get("data", [])) >= 8):
        sys.exit(0)
sys.exit(1)
PY
then
    echo "can e2e: no looped LocalTransmit ClassicData frame with preserved fields" >&2
    cat "$root/mon.out" >&2
    exit 1
fi
# @scenario hw/can/virtual-bus#Two virtual channels
if ! grep -q '"channel_id":1' "$root/mon.out" ||
    ! grep -q '"channel_id":2' "$root/mon.out"; then
    echo "can e2e: monitor did not observe both virtual channels" >&2
    cat "$root/mon.out" >&2
    exit 1
fi

# External traffic phase: --external injects periodic ExternalDevice frames.
pids=()
"$vbus_bin" --app-id VBUS_EXT --channel can0=can0 --embedded --seed 9 --external \
    >"$root/vbus_ext.out" 2>&1 & pids+=($!)
wait_for_log "$root/vbus_ext.out" "tracing started" "${pids[-1]}" "virtual bus external"
"$rx_bin" --app-id CANRX_EXT --channel can0=can0 --backend virtual --embedded \
    >"$root/rx_ext.out" 2>&1 & pids+=($!)
wait_for_log "$root/rx_ext.out" "tracing started" "${pids[-1]}" "receiver external"
"$mon_bin" --app-id CANMON_EXT --channel can0=can0 --embedded --json \
    >"$root/mon_ext.out" 2>&1 & mon_ext_pid=$!; pids+=($mon_ext_pid)
wait_for_log "$root/mon_ext.out" "tracing started" "$mon_ext_pid" "monitor external"
wait_for_monitor_count "$root/mon_ext.out" \
    '"kind":"ClassicData","origin":"ExternalDevice"' 3 "$mon_ext_pid" "periodic external frames"
for pid in "${pids[@]}"; do kill -TERM "$pid" 2>/dev/null || true; done
for pid in "${pids[@]}"; do wait "$pid" 2>/dev/null || true; done
# @scenario hw/can/virtual-bus#Injected external frame is distinguishable
if ! python3 - "$root/mon_ext.out" <<'PY'
import json, sys

frames = []
for line in open(sys.argv[1], encoding="utf-8", errors="ignore"):
    try:
        record = json.loads(line)
    except json.JSONDecodeError:
        continue
    data = record.get("data", [])
    if (record.get("kind") == "ClassicData"
            and record.get("origin") == "ExternalDevice"
            and int(record.get("can_id", 0)) == 0x200
            and int(record.get("dlc", 0)) == 2
            and isinstance(data, list)
            and len(data) >= 2 and data[0] == 0xE0 and data[1] == 0x01):
        frames.append(record)
if len(frames) < 3:
    print(f"can e2e: expected >=3 periodic ExternalDevice frames, got {len(frames)}",
          file=sys.stderr)
    sys.exit(1)
timestamps = [int(record.get("hardware_timestamp_ns", 0)) for record in frames]
if any(timestamps[i] >= timestamps[i + 1] for i in range(len(timestamps) - 1)):
    print(f"can e2e: periodic external timestamps not increasing: {timestamps}", file=sys.stderr)
    sys.exit(1)
if any(timestamps[i + 1] - timestamps[i] < 400_000_000
       for i in range(len(timestamps) - 1)):
    print(f"can e2e: periodic external frames are not periodic: {timestamps}", file=sys.stderr)
    sys.exit(1)
PY
then
    echo "can e2e: periodic ExternalDevice frames from --external missing" >&2
    cat "$root/mon_ext.out" >&2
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

# Traffic phase: loopback frames keep the channel active across several
# heartbeat intervals, so no BusIdle heartbeat is emitted while traffic flows.
pids=()
"$vbus_bin" --app-id VBUS_TRAF --channel can0=can0 --embedded --seed 5 \
    >"$root/vbus_traf.out" 2>&1 & pids+=($!)
wait_for_log "$root/vbus_traf.out" "tracing started" "${pids[-1]}" "virtual bus traffic"
"$rx_bin" --app-id CANRX_TRAF --channel can0=can0 --backend virtual --embedded \
    >"$root/rx_traf.out" 2>&1 & pids+=($!)
wait_for_log "$root/rx_traf.out" "tracing started" "${pids[-1]}" "receiver traffic"
"$tx_bin" --app-id CANTX_TRAF --channel can0=can0 --backend virtual --embedded \
    >"$root/tx_traf.out" 2>&1 & pids+=($!)
wait_for_log "$root/tx_traf.out" "tracing started" "${pids[-1]}" "transmitter traffic"
"$mon_bin" --app-id CANMON_TRAF --channel can0=can0 --embedded --json \
    >"$root/mon_traf.out" 2>&1 & mon_traf_pid=$!; pids+=($mon_traf_pid)
wait_for_log "$root/mon_traf.out" "tracing started" "$mon_traf_pid" "monitor traffic"
NEXIGEN_CAN_TEST_COUNT=5 NEXIGEN_CAN_TEST_BATCH=1 NEXIGEN_CAN_TEST_PERIOD_US=350000 \
    "$sender_bin" --app-id CANSND_TRAF --channel can0=can0 --embedded \
    >"$root/sender_traf.out" 2>&1
wait_for_monitor_count "$root/mon_traf.out" '"kind":"ClassicData"' 5 "$mon_traf_pid" "traffic data"
for pid in "${pids[@]}"; do kill -TERM "$pid" 2>/dev/null || true; done
for pid in "${pids[@]}"; do wait "$pid" 2>/dev/null || true; done
# @scenario hw/can/virtual-bus#Traffic suppresses heartbeats
if ! python3 - "$root/mon_traf.out" <<'PY'
import json, sys

records = []
for line in open(sys.argv[1], encoding="utf-8", errors="ignore"):
    try:
        records.append(json.loads(line))
    except json.JSONDecodeError:
        continue

first = next((index for index, record in enumerate(records)
              if record.get("kind") == "ClassicData"
              and record.get("origin") == "LocalTransmit"), None)
if first is None:
    print("can e2e: traffic phase saw no looped ClassicData frame", file=sys.stderr)
    sys.exit(1)
looped = [record for record in records[first:]
          if record.get("kind") == "ClassicData"
          and record.get("origin") == "LocalTransmit"]
if len(looped) < 5:
    print(f"can e2e: traffic phase expected 5 looped frames, got {len(looped)}", file=sys.stderr)
    sys.exit(1)
idle_after = [record for record in records[first:]
              if record.get("kind") == "BusIdle"]
if idle_after:
    print("can e2e: BusIdle emitted while loopback traffic was flowing", file=sys.stderr)
    sys.exit(1)
timestamps = [int(record.get("hardware_timestamp_ns", 0)) for record in looped]
if timestamps[-1] - timestamps[0] < 1_200_000_000:
    print(f"can e2e: traffic phase span too short: {timestamps}", file=sys.stderr)
    sys.exit(1)
PY
then
    echo "can e2e: traffic did not suppress heartbeats" >&2
    cat "$root/mon_traf.out" >&2
    exit 1
fi

# Batch loopback with error injection: per-message faults, preserved fields,
# order, timestamps and sequences.
pids=()
"$vbus_bin" --app-id VBUS_BATCH --channel can0=can0 --embedded --seed 7 --inject-errors \
    >"$root/vbus_batch.out" 2>&1 & pids+=($!)
wait_for_log "$root/vbus_batch.out" "tracing started" "${pids[-1]}" "virtual bus batch"
"$rx_bin" --app-id CANRX_BATCH --channel can0=can0 --backend virtual --embedded \
    >"$root/rx_batch.out" 2>&1 & pids+=($!)
wait_for_log "$root/rx_batch.out" "tracing started" "${pids[-1]}" "receiver batch"
"$tx_bin" --app-id CANTX_BATCH --channel can0=can0 --backend virtual --embedded \
    >"$root/tx_batch.out" 2>&1 & pids+=($!)
wait_for_log "$root/tx_batch.out" "tracing started" "${pids[-1]}" "transmitter batch"
"$mon_bin" --app-id CANMON_BATCH --channel can0=can0 --embedded --json \
    >"$root/mon_batch.out" 2>&1 & mon_batch_pid=$!; pids+=($mon_batch_pid)
wait_for_log "$root/mon_batch.out" "tracing started" "$mon_batch_pid" "monitor batch"
NEXIGEN_CAN_TEST_COUNT=5 NEXIGEN_CAN_TEST_BATCH=5 NEXIGEN_CAN_TEST_PERIOD_US=1000 \
    "$sender_bin" --app-id CANSND_BATCH --channel can0=can0 --embedded \
    >"$root/sender_batch.out" 2>&1
wait_for_monitor_count "$root/mon_batch.out" '"kind":"ClassicData"' 5 "$mon_batch_pid" "batch data"
wait_for_monitor_count "$root/mon_batch.out" '"kind":"Error"' 5 "$mon_batch_pid" "batch faults"
for pid in "${pids[@]}"; do kill -TERM "$pid" 2>/dev/null || true; done
for pid in "${pids[@]}"; do wait "$pid" 2>/dev/null || true; done
python3 - "$root/mon_batch.out" <<'PY'
import json, sys

data = []
errors = []
for line in open(sys.argv[1], encoding="utf-8", errors="ignore"):
    try:
        record = json.loads(line)
    except json.JSONDecodeError:
        continue
    if record.get("kind") == "ClassicData" and record.get("origin") == "LocalTransmit":
        data.append(record)
    if record.get("kind") == "Error" and record.get("origin") == "LocalTransmit":
        errors.append(record)

# @scenario hw/can/virtual-bus#Batch loopback preserves messages
if len(data) != 5:
    print(f"can e2e: batch loopback expected 5 data frames, got {len(data)}", file=sys.stderr)
    sys.exit(1)
for index, record in enumerate(data):
    expected_id = 0x100 + index
    expected_first = 0xAA + index
    payload = record.get("data", [])
    if (int(record.get("can_id", 0)) != expected_id
            or int(record.get("dlc", 0)) != 8
            or len(payload) < 8
            or payload[0] != expected_first
            or record.get("origin") != "LocalTransmit"
            or record.get("channel_id") != 1):
        print(f"can e2e: batch frame {index} fields not preserved: {record}", file=sys.stderr)
        sys.exit(1)
# @scenario hw/can/virtual-bus#Faults apply per message
if len(errors) != 5:
    print(f"can e2e: per-message error injection expected 5 errors, got {len(errors)}", file=sys.stderr)
    sys.exit(1)
# @scenario hw/can/virtual-bus#Clock and sequencing stay per message
timestamps = [int(record.get("hardware_timestamp_ns", 0)) for record in data]
sequences = [int(record.get("hardware_sequence", 0)) for record in data]
if (any(value <= 0 for value in timestamps)
        or any(timestamps[i] >= timestamps[i + 1] for i in range(len(timestamps) - 1))
        or any(sequences[i] >= sequences[i + 1] for i in range(len(sequences) - 1))
        or len(set(timestamps)) != len(timestamps)):
    print(f"can e2e: per-message clocks/sequences not distinct: {timestamps} {sequences}", file=sys.stderr)
    sys.exit(1)
PY

# Seeded duplicate and drop phases: one channel, one batch of 30 frames.
run_seeded_fault_phase() { # name app-tag flag relation(want label)
    local name="$1" app_tag="$2" flag="$3" relation="$4"
    local dir="$root/$name"
    pids=()
    "$vbus_bin" --app-id "VBUS_$app_tag" --channel can0=can0 --embedded --seed 7 "$flag" \
        >"$dir.vbus" 2>&1 & pids+=($!)
    wait_for_log "$dir.vbus" "tracing started" "${pids[-1]}" "virtual bus $name"
    "$rx_bin" --app-id "CANRX_$app_tag" --channel can0=can0 --backend virtual --embedded \
        >"$dir.rx" 2>&1 & pids+=($!)
    wait_for_log "$dir.rx" "tracing started" "${pids[-1]}" "receiver $name"
    "$tx_bin" --app-id "CANTX_$app_tag" --channel can0=can0 --backend virtual --embedded \
        >"$dir.tx" 2>&1 & pids+=($!)
    wait_for_log "$dir.tx" "tracing started" "${pids[-1]}" "transmitter $name"
    "$mon_bin" --app-id "CANMON_$app_tag" --channel can0=can0 --embedded --json \
        >"$dir.mon" 2>&1 & local mon_pid=$!; pids+=($mon_pid)
    wait_for_log "$dir.mon" "tracing started" "$mon_pid" "monitor $name"
    NEXIGEN_CAN_TEST_COUNT=30 NEXIGEN_CAN_TEST_BATCH=30 NEXIGEN_CAN_TEST_PERIOD_US=1000 \
        "$sender_bin" --app-id "CANSND_$app_tag" --channel can0=can0 --embedded \
        >"$dir.sender" 2>&1
    wait_for_monitor_count "$dir.mon" '"kind":"ClassicData"' 1 "$mon_pid" "$name data"
    sleep 0.2
    for pid in "${pids[@]}"; do kill -TERM "$pid" 2>/dev/null || true; done
    for pid in "${pids[@]}"; do wait "$pid" 2>/dev/null || true; done
    local count
    count="$(grep -cF '"kind":"ClassicData"' "$dir.mon" 2>/dev/null || true)"
    count="${count:-0}"
    if [[ "$relation" == "more" ]] && (( count <= 30 )); then
        echo "can e2e: $name expected more than 30 frames, got $count" >&2
        cat "$dir.mon" >&2
        exit 1
    fi
    if [[ "$relation" == "fewer" ]] && (( count >= 30 || count == 0 )); then
        echo "can e2e: $name expected fewer than 30 nonzero frames, got $count" >&2
        cat "$dir.mon" >&2
        exit 1
    fi
}
# @scenario hw/can/virtual-bus#Drop and duplicate faults
run_seeded_fault_phase duplicate_phase DUP --inject-duplicate more
run_seeded_fault_phase drop_phase DROP --inject-drop fewer

# Latency phase: a single looped frame takes at least the configured delay.
pids=()
"$vbus_bin" --app-id VBUS_LAT --channel can0=can0 --embedded --seed 11 \
    --latency-ns 400000000 --jitter-ns 0 >"$root/vbus_lat.out" 2>&1 & pids+=($!)
wait_for_log "$root/vbus_lat.out" "tracing started" "${pids[-1]}" "virtual bus latency"
"$rx_bin" --app-id CANRX_LAT --channel can0=can0 --backend virtual --embedded \
    >"$root/rx_lat.out" 2>&1 & pids+=($!)
wait_for_log "$root/rx_lat.out" "tracing started" "${pids[-1]}" "receiver latency"
"$tx_bin" --app-id CANTX_LAT --channel can0=can0 --backend virtual --embedded \
    >"$root/tx_lat.out" 2>&1 & pids+=($!)
wait_for_log "$root/tx_lat.out" "tracing started" "${pids[-1]}" "transmitter latency"
"$mon_bin" --app-id CANMON_LAT --channel can0=can0 --embedded --json \
    >"$root/mon_lat.out" 2>&1 & mon_lat_pid=$!; pids+=($mon_lat_pid)
wait_for_log "$root/mon_lat.out" "tracing started" "$mon_lat_pid" "monitor latency"
lat_start="$(date +%s%N)"
NEXIGEN_CAN_TEST_COUNT=1 NEXIGEN_CAN_TEST_BATCH=1 NEXIGEN_CAN_TEST_PERIOD_US=0 \
    "$sender_bin" --app-id CANSND_LAT --channel can0=can0 --embedded \
    >"$root/sender_lat.out" 2>&1 &
sender_lat_pid=$!
wait_for_monitor_count "$root/mon_lat.out" '"kind":"ClassicData"' 1 "$mon_lat_pid" "latency frame"
wait "$sender_lat_pid"
lat_end="$(date +%s%N)"
lat_ms=$(( (lat_end - lat_start) / 1000000 ))
# @scenario hw/can/virtual-bus#Latency is configurable
if (( lat_ms < 300 )); then
    echo "can e2e: configured 400 ms latency was not reflected (got ${lat_ms} ms)" >&2
    cat "$root/mon_lat.out" >&2
    exit 1
fi
for pid in "${pids[@]}"; do kill -TERM "$pid" 2>/dev/null || true; done
for pid in "${pids[@]}"; do wait "$pid" 2>/dev/null || true; done

echo "can e2e: virtual batch ($data_count data frames) and heartbeat reached the monitor"
