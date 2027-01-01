#!/usr/bin/env bash
# nexigen-metricsd frame ingestion and history (change raise-aggregate-coverage,
# task 5.2; change retire-prometheus-exposition): a frame burst fills the
# window, flushes history and the daemon stops cleanly.
set -uo pipefail

BIN="${1:?usage: frames_test.sh <nexigen-metricsd> <metricsd_frames_producer>}"
PRODUCER="${2:?usage: frames_test.sh <nexigen-metricsd> <metricsd_frames_producer>}"
DIR="$(mktemp -d)"
PID=""
cleanup() {
    if [ -n "$PID" ] && kill -0 "$PID" 2>/dev/null; then
        kill -KILL "$PID" 2>/dev/null || true
    fi
    rm -rf "$DIR"
}
trap cleanup EXIT

cat >"$DIR/config.json" <<CONFIG_EOF
{"service_name":"Nexigen/Test/MetricsdFrames","storage_directory":"$DIR/store","max_storage_mb":1,
 "batch_flush_interval_ms":50,"max_metrics":8}
CONFIG_EOF

"$BIN" --config "$DIR/config.json" >"$DIR/log" 2>&1 &
PID=$!
for _ in $(seq 1 100); do
    [ -f "$DIR/store/metrics_history.jsonl" ] && break
    sleep 0.1
done
if [ ! -f "$DIR/store/metrics_history.jsonl" ]; then
    echo "history file was not created" >&2
    cat "$DIR/log" >&2
    exit 1
fi

# A notification with no queued frame must be consumed so the wait set blocks
# again rather than spinning.
"$PRODUCER" Nexigen/Test/MetricsdFrames 1 --notify-only >"$DIR/notify.log" 2>&1
if [ $? -ne 0 ]; then
    echo "notification-only producer failed" >&2
    cat "$DIR/notify.log" >&2
    cat "$DIR/log" >&2
    exit 1
fi
cpu_ticks() {
    awk '{print $14 + $15}' "/proc/$1/stat"
}
sleep 0.1
CPU_BEFORE="$(cpu_ticks "$PID")"
sleep 0.5
CPU_AFTER="$(cpu_ticks "$PID")"
# @scenario metrics/metrics-daemon#Notification activation is consumed
if [ "$CPU_AFTER" != "$CPU_BEFORE" ] || ! kill -0 "$PID" 2>/dev/null; then
    echo "unconsumed notification spun the daemon: $CPU_BEFORE -> $CPU_AFTER" >&2
    cat "$DIR/log" >&2
    exit 1
fi

"$PRODUCER" Nexigen/Test/MetricsdFrames 40 >"$DIR/producer.log" 2>&1
if [ $? -ne 0 ]; then
    echo "frame producer failed" >&2
    cat "$DIR/producer.log" >&2
    cat "$DIR/log" >&2
    exit 1
fi
sleep 0.5

if ! grep -q "smoke_counter" "$DIR/store/metrics_history.jsonl"; then
    echo "history did not receive the produced metrics" >&2
    cat "$DIR/store/metrics_history.jsonl" >&2
    cat "$DIR/log" >&2
    exit 1
fi

kill -TERM "$PID"
wait "$PID" 2>/dev/null
STATUS=$?
PID=""
if [ "$STATUS" -ne 0 ]; then
    echo "daemon exited with $STATUS after SIGTERM" >&2
    cat "$DIR/log" >&2
    exit 1
fi

echo "metricsd frame checks passed"
