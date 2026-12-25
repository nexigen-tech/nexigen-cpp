#!/usr/bin/env bash
# nexigen-recd end-to-end smoke: frames, gaps, events, flags, rotation, retention.
set -u -o pipefail
recd="$1"
producer="$2"
exporter="$3"
root=""
root2=""
root3=""
root4=""
root5=""
root6=""
root7=""
cleanup() { rm -rf "$root" "$root2" "$root3" "$root4" "$root5" "$root6" "$root7"; }
trap cleanup EXIT

WAIT_TIMEOUT=10
POLL_INTERVAL=0.02

wait_for_session() { # root pid label
    local target_root="$1" pid="$2" label="$3"
    local deadline=$((SECONDS + WAIT_TIMEOUT))
    while (( SECONDS < deadline )); do
        if find "$target_root" -mindepth 1 -maxdepth 1 -type d -print -quit 2>/dev/null | grep -q .; then
            return 0
        fi
        if ! kill -0 "$pid" 2>/dev/null; then
            echo "recd smoke: $label exited before creating a session" >&2
            return 1
        fi
        sleep "$POLL_INTERVAL"
    done
    echo "recd smoke: $label did not create a session in ${WAIT_TIMEOUT}s" >&2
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
            echo "recd smoke: $label exited before opening $service" >&2
            return 1
        fi
        sleep "$POLL_INTERVAL"
    done
    echo "recd smoke: $label did not open $service in ${WAIT_TIMEOUT}s" >&2
    return 1
}

wait_for_log() { # file pattern pid label
    local file="$1" pattern="$2" pid="$3" label="$4"
    local deadline=$((SECONDS + WAIT_TIMEOUT))
    while (( SECONDS < deadline )); do
        if grep -qF "$pattern" "$file" 2>/dev/null; then
            return 0
        fi
        if ! kill -0 "$pid" 2>/dev/null; then
            echo "recd smoke: $label exited before becoming ready" >&2
            cat "$file" >&2 || true
            return 1
        fi
        sleep "$POLL_INTERVAL"
    done
    echo "recd smoke: $label did not become ready in ${WAIT_TIMEOUT}s" >&2
    return 1
}

wait_for_recd_ready() { # pid label
    wait_for_session "$root_scope" "$1" "$2" || return 1
    wait_for_service "$1" "Nexigen/Log/nexigen" "$2" || return 1
    wait_for_service "$1" "Nexigen/Metrics/nexigen" "$2" || return 1
    wait_for_service "$1" "Nexigen/Tracing/nexigen" "$2" || return 1
}

# 1. Frames + gap + two application codes.
root="$(mktemp -d)"
root_scope="$root"
"$recd" --session-root "$root" >/dev/null 2>&1 &
pid=$!
# @scenario recorder/telemetry-capture#empty run_id keeps the defaults
wait_for_recd_ready "$pid" "collector 1" || exit 1
"$producer" || exit 1
"$producer" || exit 1
kill -TERM "$pid" 2>/dev/null || true
wait "$pid" 2>/dev/null || true
session="$(find "$root" -mindepth 1 -maxdepth 1 -type d | head -1)"
[ -n "$session" ] || exit 1
# @scenario recorder/telemetry-capture#Two applications share one session
[ "$(find "$root" -mindepth 1 -maxdepth 1 -type d | wc -l)" -eq 1 ] || exit 1
# @scenario recorder/telemetry-capture#Session names its boot
grep -Eq '"boot_token": "[0-9a-f]{16}"' "$session/session.json" || exit 1
# @scenario recorder/telemetry-capture#SIGTERM closes the session
"$exporter" verify "$session" >"$root/verify.txt" || exit 1
grep -q "clean=true" "$root/verify.txt" || exit 1
"$exporter" list "$session" >"$root/listing.txt" || exit 1
# @scenario recorder/telemetry-capture#Each application gets its own channel
grep -q "name=log.TEST " "$root/listing.txt" || exit 1
grep -q "name=log.APP2 " "$root/listing.txt" || exit 1
# @scenario recorder/telemetry-capture#Restart does not fragment the dataset
[ "$(grep -c 'name=log\.TEST ' "$root/listing.txt")" -eq 1 ] || exit 1
grep -Eq 'name=log\.TEST .*records=([2-9]|[1-9][0-9]+)' "$root/listing.txt" || exit 1
# @scenario recorder/telemetry-capture#Zero delta writes no gap
grep -Eq 'name=log\.TEST .*gaps=0' "$root/listing.txt" || exit 1
# @scenario recorder/telemetry-capture#Three datasets are listable
for topic in log.TEST metric.TEST trace.TEST; do
    grep -Eq "name=${topic} .*records=[1-9].*bytes=[1-9].*event=\[[0-9]+, [1-9]" \
        "$root/listing.txt" || exit 1
done
# @scenario recorder/telemetry-capture#Contiguous metric frames report nothing
# @scenario recorder/telemetry-capture#First sample after connect is not a gap
grep -Eq 'name=metric\.TEST .*gaps=0' "$root/listing.txt" || exit 1
# @scenario recorder/telemetry-capture#Extract needs only the session
copied_session="$session-copied"
cp -r "$session" "$copied_session"
"$exporter" extract "$copied_session" --dataset log.TEST --format jsonl \
    --output "$root/extract.jsonl" || exit 1
grep -q '"type":3' "$root/extract.jsonl" || exit 1

# @scenario recorder/telemetry-capture#Drop delta produces a gap at its position
"$exporter" extract "$session" --dataset log.DEST --format jsonl \
    --output "$root/drop.jsonl" || exit 1
python3 - "$root/drop.jsonl" <<'PY'
import json
import sys
lines = [json.loads(line) for line in open(sys.argv[1], encoding="utf-8") if line.strip()]
gaps = [(index, line) for index, line in enumerate(lines) if line.get("type") == 9]
assert gaps, lines
discontinuity = [(index, gap) for index, gap in gaps
                 if gap["payload"].get("reason") == 4]
assert discontinuity, lines
for index, gap in discontinuity:
    payload = gap["payload"]
    assert payload["lost_count"] == 2, payload
    assert index + 1 < len(lines) and lines[index + 1].get("type") == 3
    assert lines[index + 1]["payload"].get("dropped_counter") == 2
PY
[ $? -eq 0 ] || exit 1

# @scenario recorder/telemetry-capture#Transport gap produces a gap
"$exporter" extract "$session" --dataset metric.GAP3 --format jsonl \
    --output "$root/transport-gap.jsonl" || exit 1
python3 - "$root/transport-gap.jsonl" <<'PY'
import json
import sys
lines = [json.loads(line) for line in open(sys.argv[1], encoding="utf-8") if line.strip()]
gaps = [(index, line) for index, line in enumerate(lines) if line.get("type") == 9]
assert gaps, lines
for index, gap in gaps:
    payload = gap["payload"]
    assert payload["lost_count"] == 3 and payload["reason"] == 1, payload
    assert index + 1 < len(lines) and lines[index + 1].get("type") == 4
    assert lines[index + 1]["payload"].get("app_id") == "GAP3"
PY
[ $? -eq 0 ] || exit 1

# 2. --no-traces omits the trace dataset.
root2="$(mktemp -d)"
root_scope="$root2"
"$recd" --session-root "$root2" --no-traces >/dev/null 2>&1 &
pid2=$!
wait_for_recd_ready "$pid2" "collector 2" || exit 1
"$producer" || exit 1
kill -TERM "$pid2" 2>/dev/null || true
wait "$pid2" 2>/dev/null || true
session2="$(find "$root2" -mindepth 1 -maxdepth 1 -type d | head -1)"
[ -n "$session2" ] || exit 1
"$exporter" list "$session2" >"$root2/listing.txt" || exit 1
# @scenario recorder/telemetry-capture#Disabled stream produces no dataset
grep -q "schema=nexigen.log.LogFrame" "$root2/listing.txt" || exit 1
grep -q "schema=nexigen.metrics.MetricFrame" "$root2/listing.txt" || exit 1
if grep -q "schema=nexigen.tracing.SpanFrame" "$root2/listing.txt"; then
    exit 1
fi

# 3. Event stream recorded with a service-named channel.
root3="$(mktemp -d)"
root_scope="$root3"
"$producer" --hold >"$root3/producer.out" 2>&1 &
holder=$!
wait_for_log "$root3/producer.out" "ready" "$holder" "event producer"
"$recd" --session-root "$root3" --event-service Nexigen/Test/RecdEvent \
    --no-logs --no-metrics --no-traces >/dev/null 2>&1 &
pid3=$!
wait_for_session "$root3" "$pid3" "collector 3" || exit 1
wait "$holder" || exit 1
kill -TERM "$pid3" 2>/dev/null || true
wait "$pid3" 2>/dev/null || true
session3="$(find "$root3" -mindepth 1 -maxdepth 1 -type d | head -1)"
[ -n "$session3" ] || exit 1
# @scenario recorder/telemetry-capture#Channel names the application
"$exporter" list "$session3" | grep -q "event.APP3" || exit 1

# 4. Missing event service keeps the collector alive.
root4="$(mktemp -d)"
"$recd" --session-root "$root4" --event-service Nexigen/Test/NoSuchEvent \
    --no-logs --no-metrics --no-traces >"$root4/recd.out" 2>&1 &
pid4=$!
# @scenario recorder/telemetry-capture#Unknown event service is skipped
wait_for_log "$root4/recd.out" "not available" "$pid4" "collector 4"
kill -TERM "$pid4" 2>/dev/null || true
wait "$pid4" 2>/dev/null || true
session4="$(find "$root4" -mindepth 1 -maxdepth 1 -type d | head -1)"
[ -n "$session4" ] || exit 1
"$exporter" verify "$session4" | grep -q "clean=true" || exit 1

# 5. Forced size rotation produces multiple segments.
root5="$(mktemp -d)"
root_scope="$root5"
"$recd" --session-root "$root5" --max-bytes 1 >/dev/null 2>&1 &
pid5=$!
wait_for_recd_ready "$pid5" "collector 5" || exit 1
"$producer" || exit 1
kill -TERM "$pid5" 2>/dev/null || true
wait "$pid5" 2>/dev/null || true
session5="$(find "$root5" -mindepth 1 -maxdepth 1 -type d | head -1)"
[ -n "$session5" ] || exit 1
"$exporter" list "$session5" | grep -Eq "segments=[2-9]" || exit 1

# 6. Retention deletes closed segments and still closes cleanly.
root6="$(mktemp -d)"
root_scope="$root6"
"$recd" --session-root "$root6" --max-bytes 1 --retention-bytes 1 >/dev/null 2>&1 &
pid6=$!
wait_for_recd_ready "$pid6" "collector 6" || exit 1
"$producer" || exit 1
kill -TERM "$pid6" 2>/dev/null || true
wait "$pid6" 2>/dev/null || true
session6="$(find "$root6" -mindepth 1 -maxdepth 1 -type d | head -1)"
[ -n "$session6" ] || exit 1
"$exporter" verify "$session6" | grep -q "clean=true" || exit 1
[ "$(find "$session6" -maxdepth 1 -name '*.nxrec' | wc -l)" -eq 1 ] || exit 1

# 7. SIGKILL leaves the session unclosed and verification fails.
root7="$(mktemp -d)"
root_scope="$root7"
"$recd" --session-root "$root7" >/dev/null 2>&1 &
pid7=$!
wait_for_session "$root7" "$pid7" "collector 7" || exit 1
session7="$(find "$root7" -mindepth 1 -maxdepth 1 -type d | head -1)"
[ -n "$session7" ] || exit 1
manifest_deadline=$((SECONDS + WAIT_TIMEOUT))
while (( SECONDS < manifest_deadline )) && [ ! -f "$session7/session.json" ]; do
    sleep "$POLL_INTERVAL"
done
[ -f "$session7/session.json" ] || exit 1
kill -KILL "$pid7" 2>/dev/null || true
wait "$pid7" 2>/dev/null || true
# @scenario recorder/telemetry-capture#Crash is visible
python3 - "$session7/session.json" <<'PY'
import json
import sys
manifest = json.load(open(sys.argv[1], encoding="utf-8"))
assert manifest.get("clean_close") is False, manifest.get("clean_close")
PY
[ $? -eq 0 ] || exit 1
"$exporter" inspect "$session7" >"$root7/inspect.txt" || exit 1
grep -q "clean=false" "$root7/inspect.txt" || exit 1
grep -q "closed=false" "$root7/inspect.txt" || exit 1
"$exporter" verify "$session7" >"$root7/verify.txt" || exit 1
grep -q "clean=false" "$root7/verify.txt" || exit 1
exit 0

# @scenario recorder/telemetry-capture#Crash remains visible without the self-log
