#!/usr/bin/env bash
# Determinism smoke: the same seed produces the same injected fault sequence.
#
# Active-window contract: after virtual bus, receiver, transmitter and monitor
# report "tracing started" and the monitor publishes its first BusIdle record
# (proving the receive path is subscribed), the sender publishes its fixed
# request stream. Each sender message is looped back by the virtual bus with
# the five injected faults in deterministic order; after the sender exits the
# script waits until the monitor's Error/Overload count is stable for 1.5 s,
# then stops all participants and compares the two runs strictly.
#
# Monitor JSON lines are flushed atomically by canmon and stderr diagnostics
# are kept separate, so logs/sanitizer reports can never interleave into a JSON
# record or stay unflushed at teardown. Raw artifacts are retained under
# /tmp/opencode/can-seed-fail.* on failure (or when NEXIGEN_CAN_SEED_KEEP=1).
# No fixed startup/grace sleeps are used.
set -euo pipefail
vbus="$1"; rx="$2"; tx="$3"; mon="$4"; sender="$5"
root="$(mktemp -d /tmp/opencode/can-seed.XXXXXX)"
pids=()
cleanup() {
    local rc=$?
    for pid in "${pids[@]}"; do kill -TERM "$pid" 2>/dev/null || true; done
    wait 2>/dev/null || true
    if (( rc != 0 )) || [[ "${NEXIGEN_CAN_SEED_KEEP:-0}" == "1" ]]; then
        local keep
        keep="$(mktemp -d "/tmp/opencode/can-seed-fail.XXXXXX")"
        cp -a "$root"/. "$keep"/ 2>/dev/null || true
        echo "fault seed smoke: artifacts kept in $keep" >&2
    fi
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
        --inject-passive --inject-bus-off >"$out.vbus" 2>"$out.vbus.err" &
    local vbus_pid=$!
    pids+=("$vbus_pid")
    wait_for_log "$out.vbus" "tracing started" "$vbus_pid" "virtual bus"
    "$rx" --app-id CANRX --channel can0=can0 --channel can1=can1 --backend virtual \
        --embedded >"$out.rx" 2>"$out.rx.err" & local rx_pid=$!
    pids+=("$rx_pid")
    wait_for_log "$out.rx" "tracing started" "$rx_pid" "receiver"
    "$tx" --app-id CANTX --channel can0=can0 --channel can1=can1 --backend virtual \
        --embedded >"$out.tx" 2>"$out.tx.err" & local tx_pid=$!
    pids+=("$tx_pid")
    wait_for_log "$out.tx" "tracing started" "$tx_pid" "transmitter"
    "$mon" --app-id CANMON --channel can0=can0 --channel can1=can1 --embedded --json \
        >"$out.mon" 2>"$out.mon.err" & local mon_pid=$!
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
        >"$out.sender" 2>"$out.sender.err" || true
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
# @scenario hw/can/virtual-bus#Seed reproducibility
if ! diff -u "$root/a.sequence" "$root/b.sequence"; then
    echo "fault seed smoke: sequences differ" >&2
    exit 1
fi
# @scenario hw/can/virtual-bus#Error frame injection
python3 - "$root/a.sequence" "${NEXIGEN_CAN_TEST_COUNT:-10}" <<'PY'
import sys
path = sys.argv[1]
count = int(sys.argv[2])
pattern = ["Error|1", "Overload|0", "Error|32", "Error|128", "Error|64"]
lines = open(path, encoding="utf-8").read().splitlines()
expected = pattern * count
for channel in ("1", "2"):
    got = [line.rsplit("|", 1)[0] for line in lines if line.endswith(f"|{channel}")]
    if got != expected:
        print(
            f"fault seed smoke: channel {channel} sequence mismatch "
            f"(got {len(got)} records, expected {len(expected)})",
            file=sys.stderr,
        )
        sys.exit(1)
PY
lines=$(wc -l < "$root/a.sequence")
expected_lines=$(( ${NEXIGEN_CAN_TEST_COUNT:-10} * 10 ))
if [[ "$lines" -ne "$expected_lines" ]]; then
    echo "fault seed smoke: unexpected injected fault count ($lines != $expected_lines)" >&2
    exit 1
fi
# @scenario hw/can/virtual-bus#Bus-off injection
if ! grep -qF 'Error|32|' "$root/a.sequence"; then
    echo "fault seed smoke: bus-off Error frame (Error|32) missing" >&2
    exit 1
fi
echo "fault seed smoke: identical $lines fault records for seed 42"
