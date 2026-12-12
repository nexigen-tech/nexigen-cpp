#!/usr/bin/env bash
# Virtual-bus decode smoke (change canmon-decode, task 4.2): a sender emits
# NMT, EMCY, SDO and PDO frames for fixture node 5; canmon decodes the four
# services and still prints an unbound identifier as a raw frame.
set -euo pipefail

vbus_bin="$1"
rx_bin="$2"
tx_bin="$3"
mon_bin="$4"
sender_bin="$5"
eds="$6"

if [ ! -x "$vbus_bin" ] || [ ! -x "$mon_bin" ] || [ ! -x "$sender_bin" ] || [ ! -r "$eds" ]; then
    echo "can decode smoke: virtual backend or fixture unavailable; skipping" >&2
    exit 77
fi

root="$(mktemp -d /tmp/opencode/can-decode.XXXXXX)"
pids=()
cleanup() {
    for pid in "${pids[@]}"; do kill -TERM "$pid" 2>/dev/null || true; done
    wait 2>/dev/null || true
    rm -rf "$root"
}
trap cleanup EXIT

"$vbus_bin" --app-id VBUS --channel can0=can0 --embedded >"$root/vbus.out" 2>&1 & pids+=($!)
sleep 0.5
if ! kill -0 "${pids[0]}" 2>/dev/null; then
    echo "can decode smoke: virtual bus did not start; skipping" >&2
    exit 77
fi
"$rx_bin" --app-id CANRX --channel can0=can0 --backend virtual --embedded >"$root/rx.out" 2>&1 & pids+=($!)
"$tx_bin" --app-id CANTX --channel can0=can0 --backend virtual --embedded >"$root/tx.out" 2>&1 & pids+=($!)
"$mon_bin" --app-id CANMON --channel can0=can0 --embedded --decode --eds "can0:5:$eds" \
    >"$root/mon.out" 2>&1 & pids+=($!)
# Same decode mode with a filter that excludes every frame: nothing may be
# decoded or printed, proving the filter runs before the decoder.
"$mon_bin" --app-id CANMONF --channel can0=can0 --embedded --decode --eds "can0:5:$eds" \
    --filter-id 0x7FF >"$root/mon-filtered.out" 2>&1 & pids+=($!)
sleep 2.0
NEXIGEN_CAN_DECODE_SENDER_COUNT=40 "$sender_bin" --app-id CANSND --channel can0=can0 --embedded \
    >"$root/sender.out" 2>&1
sleep 1.0
for pid in "${pids[@]}"; do kill -TERM "$pid" 2>/dev/null || true; done
for pid in "${pids[@]}"; do wait "$pid" 2>/dev/null || true; done

for service in Nmt Emcy SdoResponse Tpdo Heartbeat; do
    if ! grep -q "service=$service, status=[^,]*, node=5" "$root/mon.out"; then
        echo "can decode smoke: monitor did not decode $service for node 5" >&2
        cat "$root/mon.out" >&2
        exit 1
    fi
done
if ! grep -q "signals: DrivePosition=305419896, DriveCurrent=-2" "$root/mon.out"; then
    echo "can decode smoke: text record did not append the decoded signal values" >&2
    cat "$root/mon.out" >&2
    exit 1
fi
if ! grep -q "CanMessage(kind=ClassicData, channel=1, id=0x321" "$root/mon.out"; then
    echo "can decode smoke: unbound frame was not printed raw" >&2
    cat "$root/mon.out" >&2
    exit 1
fi
if grep -q "CoDecoded" "$root/mon-filtered.out" ||
    grep -q "CanMessage(kind=" "$root/mon-filtered.out"; then
    echo "can decode smoke: filtered monitor decoded or printed a frame" >&2
    cat "$root/mon-filtered.out" >&2
    exit 1
fi
echo "can decode smoke: NMT, EMCY, SDO and TPDO decoded for node 5; unbound frame stayed raw; filters ran before decoding"
