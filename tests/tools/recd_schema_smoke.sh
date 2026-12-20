#!/usr/bin/env bash
# nexigen-recd run-scoped schema capture: a producer announces payload schemas
# on Nexigen/<run_id>/Schema and publishes a matching event on
# Nexigen/<run_id>/Events; the recorder embeds the schemas and decodes the event.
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
    --no-logs --no-metrics --no-traces >/dev/null 2>"$root/recd.err" &
rpid=$!
sleep 1.6
kill -TERM "$rpid" 2>/dev/null || true
wait "$rpid" 2>/dev/null || true
wait "$ppid" 2>/dev/null || true
session="$(find "$root" -mindepth 1 -maxdepth 1 -type d | head -1)"
[ -n "$session" ] || exit 1

# @scenario com/publish-subscribe#the recorder captures the announced schema
"$exporter" inspect "$session" >"$root/inspect.txt" || exit 1
grep -q "name=nexigen.hw.can.CanMessageBatch" "$root/inspect.txt" || exit 1
grep -q "name=nexigen.synchro.SyncPayload" "$root/inspect.txt" || exit 1

"$exporter" list "$session" >"$root/list.txt" || exit 1
grep -Eq "name=event\.nexigen\.hw\.can\.CanMessageBatch.*records=[1-9]" "$root/list.txt" || exit 1

# @scenario com/publish-subscribe#an event associates with its announced schema
"$exporter" extract "$session" --dataset "event.nexigen.hw.can.CanMessageBatch" \
    --format jsonl --output "$root/event.jsonl" || exit 1
grep -q '"payload":{' "$root/event.jsonl" || exit 1
grep -q '"first_sequence":1' "$root/event.jsonl" || exit 1
grep -q '"channel_id":1' "$root/event.jsonl" || exit 1
grep -q '"count":1' "$root/event.jsonl" || exit 1
if grep -Eq '"payload_hex"|"decode_error"' "$root/event.jsonl"; then
    exit 1
fi
if grep -q "no announced schema for payload type" "$root/recd.err"; then
    exit 1
fi
exit 0
