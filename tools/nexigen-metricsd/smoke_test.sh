#!/usr/bin/env bash
# nexigen-metricsd lifecycle smoke test (change add-metrics-daemon; change
# retire-prometheus-exposition): starts the daemon, verifies it creates its
# history file, then checks that a SIGTERM stops it cleanly (exit 0).
set -euo pipefail

BIN="${1:?usage: smoke_test.sh <nexigen-metricsd>}"
DIR="$(mktemp -d)"
trap 'rm -rf "$DIR"' EXIT

CFG="$DIR/config.json"
cat > "$CFG" <<EOF
{"service_name":"Nexigen/Test/MetricsdSmoke","storage_directory":"$DIR/store","max_storage_mb":1,
 "batch_flush_interval_ms":100,"max_metrics":16}
EOF

"$BIN" --config "$CFG" >"$DIR/log" 2>&1 &
PID=$!

# Let startup finish (subscriber/history open).
for _ in $(seq 1 50); do
    [ -f "$DIR/store/metrics_history.jsonl" ] && break
    sleep 0.1
done
if [ ! -f "$DIR/store/metrics_history.jsonl" ]; then
    echo "daemon did not create its history file:" >&2
    cat "$DIR/log" >&2
    kill -9 "$PID" 2>/dev/null || true
    exit 1
fi
if ! kill -0 "$PID" 2>/dev/null; then
    echo "daemon exited early:" >&2
    cat "$DIR/log" >&2
    exit 1
fi
# @scenario metrics/metrics-daemon#Valid config starts the daemon
test -f "$DIR/store/metrics_history.jsonl"

# An idle daemon blocks in the wait set and must not burn scheduler ticks.
cpu_ticks() {
    awk '{print $14 + $15}' "/proc/$1/stat"
}
CPU_BEFORE="$(cpu_ticks "$PID")"
sleep 0.5
CPU_AFTER="$(cpu_ticks "$PID")"
# @scenario metrics/metrics-daemon#Idle daemon costs zero CPU
if [ "$CPU_AFTER" != "$CPU_BEFORE" ]; then
    echo "idle daemon consumed CPU ticks: $CPU_BEFORE -> $CPU_AFTER" >&2
    cat "$DIR/log" >&2
    kill -9 "$PID" 2>/dev/null || true
    exit 1
fi

kill -TERM "$PID"
for _ in $(seq 1 50); do
    if ! kill -0 "$PID" 2>/dev/null; then
        break
    fi
    sleep 0.1
done

if kill -0 "$PID" 2>/dev/null; then
    echo "daemon did not stop on SIGTERM" >&2
    kill -9 "$PID"
    exit 1
fi

wait "$PID"
test -f "$DIR/store/metrics_history.jsonl"
echo "metricsd smoke: ok"
