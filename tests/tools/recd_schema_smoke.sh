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
            echo "recd schema smoke: $label exited before becoming ready" >&2
            cat "$file" >&2 || true
            return 1
        fi
        sleep "$POLL_INTERVAL"
    done
    echo "recd schema smoke: $label did not become ready in ${WAIT_TIMEOUT}s" >&2
    return 1
}

wait_for_service() { # pid service label
    local pid="$1" service="$2" label="$3"
    local deadline=$((SECONDS + WAIT_TIMEOUT))
    while (( SECONDS < deadline )); do
        local link target
        for link in /proc/"$pid"/fd/*; do
            target="$(readlink "$link" 2>/dev/null || true)"
            case "$target" in
                *.service)
                    if grep -qF "service_name = \"$service\"" "$target" 2>/dev/null; then
                        return 0
                    fi
                    ;;
            esac
        done
        if ! kill -0 "$pid" 2>/dev/null; then
            echo "recd schema smoke: $label exited before opening $service" >&2
            return 1
        fi
        sleep "$POLL_INTERVAL"
    done
    echo "recd schema smoke: $label did not open $service in ${WAIT_TIMEOUT}s" >&2
    return 1
}

root="$(mktemp -d)"
NEXIGEN_RUN_ID="$run_id" "$producer" >"$root/producer.out" 2>&1 &
ppid=$!
wait_for_log "$root/producer.out" "ready" "$ppid" "schema producer"
"$recd" --session-root "$root" --run-id "$run_id" --events \
    --no-logs --no-metrics --no-traces >/dev/null 2>"$root/recd.err" &
rpid=$!
wait_for_service "$rpid" "Nexigen/$run_id/Schema" "recorder"
wait "$ppid" 2>/dev/null || true
kill -TERM "$rpid" 2>/dev/null || true
wait "$rpid" 2>/dev/null || true
session="$(find "$root" -mindepth 1 -maxdepth 1 -type d | head -1)"
[ -n "$session" ] || exit 1

# @scenario com/publish-subscribe#the recorder captures the announced schema
# @scenario recorder/telemetry-capture#schema arrives before the first record
"$exporter" inspect "$session" >"$root/inspect.txt" || exit 1
grep -q "name=nexigen.hw.can.CanMessageBatch" "$root/inspect.txt" || exit 1
grep -q "name=nexigen.synchro.SyncPayload" "$root/inspect.txt" || exit 1

"$exporter" list "$session" >"$root/list.txt" || exit 1
# @scenario recorder/telemetry-capture#Channel names the payload type
grep -Eq "name=event\.nexigen\.hw\.can\.CanMessageBatch.*records=[1-9]" "$root/list.txt" || exit 1
# @scenario recorder/telemetry-capture#every dataset is schema-decodable
grep -Eq 'name=event\.nexigen\.hw\.can\.CanMessageBatch .*schema=nexigen\.hw\.can\.CanMessageBatch' "$root/list.txt" || exit 1
if grep 'name=event\.' "$root/list.txt" | grep -vq 'schema=nexigen\.'; then
    exit 1
fi

# @scenario com/publish-subscribe#an event associates with its announced schema
# @scenario recorder/telemetry-capture#payloads decode into fields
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
