#!/usr/bin/env bash
# nexigen-recd run-scoped schema capture: a producer announces a payload schema
# on Nexigen/<run_id>/Schema and the run-scoped recorder embeds it in the session.
set -u -o pipefail
recd="$1"
producer="$2"
exporter="$3"
run_id="schema-run"
root=""
cleanup() { rm -rf "$root"; }
trap cleanup EXIT

root="$(mktemp -d)"
NEXIGEN_RUN_ID="$run_id" "$producer" >/dev/null 2>&1 &
ppid=$!
sleep 0.3
"$recd" --session-root "$root" --run-id "$run_id" --events \
    --no-logs --no-metrics --no-traces >/dev/null 2>&1 &
rpid=$!
sleep 1.0
kill -TERM "$rpid" 2>/dev/null || true
wait "$rpid" 2>/dev/null || true
wait "$ppid" 2>/dev/null || true
session="$(find "$root" -mindepth 1 -maxdepth 1 -type d | head -1)"
[ -n "$session" ] || exit 1
"$exporter" inspect "$session" >"$root/inspect.txt" || exit 1
grep -q "name=nexigen.hw.can.CanMessageBatch" "$root/inspect.txt" || exit 1
grep -q "name=nexigen.synchro.SyncPayload" "$root/inspect.txt" || exit 1
exit 0
