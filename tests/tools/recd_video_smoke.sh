#!/usr/bin/env bash
# nexigen-recd video smoke: a producer announces the com video-frame schema and
# its named stream configuration, then publishes frames on
# `Nexigen/<run_id>/Video/<name>`; the recorder writes them into `.nxvid` and the
# exporter sees a named Video dataset.
set -u -o pipefail
recd="$1"
producer="$2"
exporter="$3"
run_id="video-run"
root=""
cleanup() { rm -rf "$root"; }
trap cleanup EXIT

root="$(mktemp -d)"
"$recd" --help | grep -q -- "--video" || exit 1
"$recd" --help | grep -q -- "--video-service" || exit 1
"$recd" --help | grep -q -- "--video-raw-service" || exit 1
"$recd" --session-root "$root" --run-id "$run_id" \
    --video --video-max-bytes 1048576 \
    --no-logs --no-metrics --no-traces >/dev/null 2>"$root/recd.err" &
rpid=$!
sleep 0.4
NEXIGEN_RUN_ID="$run_id" "$producer" || exit 1
sleep 0.6
kill -TERM "$rpid" 2>/dev/null || true
wait "$rpid" 2>/dev/null || true
session="$(find "$root" -mindepth 1 -maxdepth 1 -type d | head -1)"
[ -n "$session" ] || exit 1

"$exporter" verify "$session" | grep -q "clean=true" || exit 1
"$exporter" list "$session" >"$root/list.txt" || exit 1
grep -Eq "kind=Video.*name=Nexigen/$run_id/Video/cam0.*codec=H265.*records=[1-9]" "$root/list.txt" \
    || exit 1
"$exporter" list "$session" --json >"$root/list.json" || exit 1
grep -q '"extradata_size": 4' "$root/list.json" || exit 1
"$exporter" inspect "$session" >"$root/inspect.txt" || exit 1
grep -q "name=nexigen.recorder.VideoFrame" "$root/inspect.txt" || exit 1
dataset_id="$(sed -n 's/.*id=\([0-9][0-9]*\) kind=Video.*/\1/p' "$root/list.txt" | head -1)"
[ -n "$dataset_id" ] || exit 1
"$exporter" video "$session" --dataset "$dataset_id" --output "$root/video.h265" || exit 1
[ -s "$root/video.h265" ] || exit 1
size="$(stat -c%s "$root/video.h265")"
[ $((size % 1024)) -eq 0 ] || exit 1
if grep -q "cannot open video topics" "$root/recd.err"; then
    exit 1
fi
exit 0
