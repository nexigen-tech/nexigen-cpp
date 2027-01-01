#!/usr/bin/env bash
# Heartbeat smoke: an idle virtual bus produces growing BusIdle durations.
set -euo pipefail
vbus_bin="$1"
rx_bin="$2"
mon_bin="$3"
root="$(mktemp -d /tmp/opencode/can-heartbeat.XXXXXX)"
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
            echo "heartbeat smoke: $label exited before becoming ready" >&2
            cat "$file" >&2 || true
            return 1
        fi
        sleep "$POLL_INTERVAL"
    done
    echo "heartbeat smoke: $label did not become ready in ${WAIT_TIMEOUT}s" >&2
    return 1
}

wait_for_heartbeats() { # file pid
    local file="$1" pid="$2"
    local deadline=$((SECONDS + WAIT_TIMEOUT))
    while (( SECONDS < deadline )); do
        if python3 - "$file" <<'PY'
import json, sys
values = []
for line in open(sys.argv[1], encoding="utf-8", errors="ignore"):
    try:
        record = json.loads(line)
    except json.JSONDecodeError:
        continue
    if record.get("kind") == "BusIdle":
        values.append(int(record.get("idle_duration_ns", 0)))
if len(values) >= 2 and all(b > a for a, b in zip(values, values[1:])):
    sys.exit(0)
sys.exit(1)
PY
        then
            return 0
        fi
        if ! kill -0 "$pid" 2>/dev/null; then
            echo "heartbeat smoke: monitor exited before recording growing heartbeats" >&2
            return 1
        fi
        sleep "$POLL_INTERVAL"
    done
    echo "heartbeat smoke: no growing BusIdle records in ${WAIT_TIMEOUT}s" >&2
    return 1
}

"$vbus_bin" --app-id VBUS --channel can0=can0 --embedded >"$root/vbus.out" 2>&1 & pids+=($!)
wait_for_log "$root/vbus.out" "tracing started" "${pids[-1]}" "virtual bus"
"$rx_bin" --app-id CANRX --channel can0=can0 --backend virtual --embedded >"$root/rx.out" 2>&1 & pids+=($!)
wait_for_log "$root/rx.out" "tracing started" "${pids[-1]}" "receiver"
"$mon_bin" --app-id CANMON --channel can0=can0 --embedded --json >"$root/mon.out" 2>&1 & mon_pid=$!; pids+=($mon_pid)
wait_for_log "$root/mon.out" "tracing started" "$mon_pid" "monitor"
# @scenario hw/can/bus#Idle bus produces a heartbeat
# @scenario hw/can/virtual-bus#Idle channel produces heartbeats
wait_for_heartbeats "$root/mon.out" "$mon_pid"
for pid in "${pids[@]}"; do kill -TERM "$pid" 2>/dev/null || true; done
for pid in "${pids[@]}"; do wait "$pid" 2>/dev/null || true; done
python3 - "$root/mon.out" <<'PY'
import json, sys
values = []
for line in open(sys.argv[1], encoding="utf-8", errors="ignore"):
    try:
        record = json.loads(line)
    except json.JSONDecodeError:
        continue
    if record.get("kind") == "BusIdle":
        values.append(int(record.get("idle_duration_ns", 0)))
if len(values) < 2:
    print(f"heartbeat smoke: expected >=2 BusIdle, got {len(values)}", file=sys.stderr)
    sys.exit(1)
# @scenario hw/can/virtual-bus#Heartbeat duration grows
if any(b <= a for a, b in zip(values, values[1:])):
    print(f"heartbeat smoke: idle durations not growing: {values}", file=sys.stderr)
    sys.exit(1)
print(f"heartbeat smoke: {len(values)} BusIdle with growing durations")
PY
