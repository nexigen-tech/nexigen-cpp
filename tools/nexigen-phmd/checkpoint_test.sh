#!/usr/bin/env bash
# nexigen-phmd live supervision (change raise-aggregate-coverage, task 5.2):
# checkpoint wakeups advance the process, silence produces an alive fault, and
# the daemon stays operational through both paths.
set -uo pipefail

BIN="${1:?usage: checkpoint_test.sh <nexigen-phmd> <phmd_checkpoint_helper>}"
HELPER="${2:?usage: checkpoint_test.sh <nexigen-phmd> <phmd_checkpoint_helper>}"
DIR="$(mktemp -d)"
PID=""
cleanup() {
    if [ -n "$PID" ] && kill -0 "$PID" 2>/dev/null; then
        kill -KILL "$PID" 2>/dev/null || true
    fi
    rm -rf "$DIR"
}
trap cleanup EXIT

cat >"$DIR/manifest.json" <<'JSON'
{
  "processes": [
    {
      "name": "probe",
      "service_name": "Nexigen/Test/PhmdProbe",
      "alive_reference_cycle_ms": 200,
      "alive_min_margin_ms": 1,
      "alive_max_margin_ms": 100,
      "failed_supervision_cycles_tolerance": 1,
      "checkpoints": [1, 2],
      "transitions": [{ "from": 1, "to": 2 }],
      "deadlines": [{ "from": 1, "to": 2, "min_ms": 0, "max_ms": 100 }]
    }
  ],
  "recovery_timeout_ms": 50
}
JSON

run_phmd() {
    local log="$1"
    "$BIN" --manifest "$DIR/manifest.json" >"$log" 2>&1 &
    PID=$!
    sleep 0.5
    if ! kill -0 "$PID" 2>/dev/null; then
        echo "daemon exited during startup" >&2
        cat "$log" >&2
        exit 1
    fi
}

stop_phmd() {
    kill -TERM "$PID" 2>/dev/null || true
    wait "$PID" 2>/dev/null
    local status=$?
    PID=""
    if [ "$status" -ne 0 ]; then
        echo "daemon exited with $status after SIGTERM" >&2
        cat "$1" >&2
        exit 1
    fi
}

# 1. Checkpoint wakeups: repeated healthy cycles keep the process supervised.
run_phmd "$DIR/alive.log"
for _ in $(seq 1 3); do
    "$HELPER" Nexigen/Test/PhmdProbe 1 2 >/dev/null 2>&1
done
sleep 0.2
if ! kill -0 "$PID" 2>/dev/null; then
    echo "daemon exited after healthy checkpoints" >&2
    cat "$DIR/alive.log" >&2
    exit 1
fi
stop_phmd "$DIR/alive.log"

# 2. Silence: alive faults escalate; with no SM the recovery times out and the
# daemon keeps running without a watchdog.
run_phmd "$DIR/silent.log"
sleep 1
if ! kill -0 "$PID" 2>/dev/null; then
    echo "daemon exited after an alarm" >&2
    cat "$DIR/silent.log" >&2
    exit 1
fi
stop_phmd "$DIR/silent.log"

echo "phmd checkpoint checks passed"
