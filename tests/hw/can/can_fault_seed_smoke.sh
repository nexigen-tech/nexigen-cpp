#!/usr/bin/env bash
# Determinism smoke: the same seed produces the same injected fault sequence.
# Startup waits for each tool's log and for the first monitor record; shutdown
# waits for the fault stream to stop growing. No fixed startup/grace sleeps.
set -euo pipefail
vbus="$1"; rx="$2"; tx="$3"; mon="$4"; sender="$5"
root="$(mktemp -d /tmp/opencode/can-seed.XXXXXX)"
pids=()
cleanup() {
    for pid in "${pids[@]}"; do kill -TERM "$pid" 2>/dev/null || true; done
    wait 2>/dev/null || true
    rm -rf "$root"
}
trap cleanup EXIT

WAIT_TIMEOUT=10
POLL_INTERVAL=0.02
QUIESCENT_POLLS=75 # 1.5 s of unchanged monitor output before stopping

wait_for_log() { # file pattern pid label
    local file="$1" pattern="$2" pid="$3" label="$4"
    local deadline=$((SECONDS + WAIT_TIMEOUT))
    while (( SECONDS < deadline )); do
        if grep -qF "$pattern" "$file" 2>/dev/null; then
            return 0
        fi
        if ! kill -0 "$pid" 2>/dev/null; then
            echo "fault seed smoke: $label exited before becoming ready" >&2
            sed -n '1,40p' "$file" >&2 || true
            return 1
        fi
        sleep "$POLL_INTERVAL"
    done
    echo "fault seed smoke: $label did not become ready in ${WAIT_TIMEOUT}s" >&2
    return 1
}

wait_for_monitor_record() { # file marker pid label
    local file="$1" marker="$2" pid="$3" label="$4"
    local deadline=$((SECONDS + WAIT_TIMEOUT))
    while (( SECONDS < deadline )); do
        if grep -qF "$marker" "$file" 2>/dev/null; then
            return 0
        fi
        if ! kill -0 "$pid" 2>/dev/null; then
            echo "fault seed smoke: $label exited before the first record" >&2
            sed -n '1,40p' "$file" >&2 || true
            return 1
        fi
        sleep "$POLL_INTERVAL"
    done
    echo "fault seed smoke: $label produced no record in ${WAIT_TIMEOUT}s" >&2
    return 1
}

wait_for_fault_quiescence() { # file pid label
    local file="$1" pid="$2" label="$3"
    local deadline=$((SECONDS + WAIT_TIMEOUT)) last=-1 stable=0 count
    while (( SECONDS < deadline )); do
        if ! kill -0 "$pid" 2>/dev/null; then
            echo "fault seed smoke: $label exited before quiescence" >&2
            return 1
        fi
        count="$(grep -cE '"kind":"(Error|Overload)"' "$file" 2>/dev/null || true)"
        count="${count:-0}"
        # At least the minimum the test accepts must have arrived before a
        # stable count means the injected fault stream is drained. BusIdle
        # heartbeats keep the file growing, so only fault records are counted.
        if (( count < 4 )); then
            last=-1
            stable=0
            sleep "$POLL_INTERVAL"
            continue
        fi
        if (( count == last )); then
            stable=$((stable + 1))
            if (( stable >= QUIESCENT_POLLS )); then
                return 0
            fi
        else
            last="$count"
            stable=0
        fi
        sleep "$POLL_INTERVAL"
    done
    echo "fault seed smoke: $label fault records did not quiesce in ${WAIT_TIMEOUT}s" >&2
    return 1
}

run_once() {
    local out="$1"
    pids=()
    "$vbus" --app-id VBUS --channel can0=can0 --channel can1=can1 --embedded \
        --seed 42 --inject-errors --inject-overload --inject-warning \
        --inject-passive --inject-bus-off >"$out.vbus" 2>&1 & local vbus_pid=$!
    pids+=("$vbus_pid")
    wait_for_log "$out.vbus" "tracing started" "$vbus_pid" "virtual bus"
    "$rx" --app-id CANRX --channel can0=can0 --channel can1=can1 --backend virtual \
        --embedded >"$out.rx" 2>&1 & local rx_pid=$!
    pids+=("$rx_pid")
    wait_for_log "$out.rx" "tracing started" "$rx_pid" "receiver"
    "$tx" --app-id CANTX --channel can0=can0 --channel can1=can1 --backend virtual \
        --embedded >"$out.tx" 2>&1 & local tx_pid=$!
    pids+=("$tx_pid")
    wait_for_log "$out.tx" "tracing started" "$tx_pid" "transmitter"
    "$mon" --app-id CANMON --channel can0=can0 --channel can1=can1 --embedded --json \
        >"$out.mon" 2>&1 & local mon_pid=$!
    pids+=("$mon_pid")
    wait_for_log "$out.mon" "tracing started" "$mon_pid" "monitor"
    # A BusIdle record proves the virtual bus -> receiver -> monitor path is
    # subscribed before the sender starts. It also gives the transmitter time to
    # attach without a fixed startup delay.
    wait_for_monitor_record "$out.mon" '"kind":"BusIdle"' "$mon_pid" "monitor subscription"
    for pid in "${pids[@]}"; do
        if ! kill -0 "$pid" 2>/dev/null; then
            echo "fault seed smoke: process $pid exited before the sender ran" >&2
            return 1
        fi
    done
    "$sender" --app-id CANSND --channel can0=can0 --channel can1=can1 --embedded \
        >"$out.sender" 2>&1 || true
    # Wait until the injected fault stream stops growing instead of sleeping a
    # fixed grace period after the sender exits.
    wait_for_fault_quiescence "$out.mon" "$mon_pid" "monitor"
    for pid in "${pids[@]}"; do kill -TERM "$pid" 2>/dev/null || true; done
    for pid in "${pids[@]}"; do wait "$pid" 2>/dev/null || true; done
    python3 - "$out.mon" "$out.sequence" <<'PY'
import json, sys
with open(sys.argv[1], encoding="utf-8", errors="ignore") as src, open(sys.argv[2], "w") as dst:
    for line in src:
        try:
            record = json.loads(line)
        except json.JSONDecodeError:
            continue
        if record.get("kind") in ("Error", "Overload"):
            dst.write(f"{record.get('kind')}|{record.get('error_flags')}|{record.get('channel_id')}\n")
PY
}

run_once "$root/a"
run_once "$root/b"
if ! diff -u "$root/a.sequence" "$root/b.sequence"; then
    echo "fault seed smoke: sequences differ" >&2
    exit 1
fi
lines=$(wc -l < "$root/a.sequence")
if [[ "$lines" -lt 4 ]]; then
    echo "fault seed smoke: too few injected faults ($lines)" >&2
    exit 1
fi
echo "fault seed smoke: identical $lines fault records for seed 42"
