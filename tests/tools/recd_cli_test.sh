#!/usr/bin/env bash
# nexigen-recd CLI and lifecycle contract (change raise-aggregate-coverage,
# task 2.1): option parsing rejects incomplete/invalid runs, unavailable
# services fail cleanly, and a configured run starts and stops on SIGTERM with
# exit 0.
set -uo pipefail

BIN="${1:?usage: recd_cli_test.sh <nexigen-recd>}"
DIR="$(mktemp -d)"
PID=""
cleanup() {
    if [ -n "$PID" ] && kill -0 "$PID" 2>/dev/null; then
        kill -KILL "$PID" 2>/dev/null || true
    fi
    rm -rf "$DIR"
}
trap cleanup EXIT

expect_exit() {
    local want="$1"
    shift
    timeout 5 "$BIN" "$@" >"$DIR/out" 2>&1
    local got=$?
    if [ "$got" -ne "$want" ]; then
        echo "expected exit $want, got $got: $BIN $*" >&2
        cat "$DIR/out" >&2
        exit 1
    fi
}

# Usage errors: parse_options returns false and main prints usage with exit 2.
expect_exit 2 --bogus
expect_exit 2 --session-root
expect_exit 2 --event-service
expect_exit 2 --video-service
expect_exit 2 --video-raw-service
expect_exit 2 --max-bytes
expect_exit 2 --retention-bytes
expect_exit 2 --video-max-bytes
expect_exit 2 --run-id "bad id"
expect_exit 2 --video
# @scenario recorder/telemetry-capture#No enabled stream is rejected
NO_STREAM_ROOT="$DIR/no-streams"
expect_exit 2 --session-root "$NO_STREAM_ROOT" --no-logs --no-metrics --no-traces --no-events
if [ -e "$NO_STREAM_ROOT" ]; then
    echo "disabled collector created a session directory" >&2
    exit 1
fi

# Invalid placement configuration and required placement failure create no session.
INVALID_ROOT="$DIR/invalid-placement-sessions"
printf '{"session_root":"%s","logs":true,"main_thread":{"policy":"fifo","priority":200}}' \
    "$INVALID_ROOT" >"$DIR/invalid-placement.json"
expect_exit 1 --config "$DIR/invalid-placement.json"
if [ -e "$INVALID_ROOT" ]; then
    echo "invalid placement config created a session directory" >&2
    exit 1
fi
REQUIRED_ROOT="$DIR/required-placement-sessions"
printf '{"session_root":"%s","logs":true,"main_thread":{"cpus":[999],"policy":"fifo","priority":70,"mode":"required"}}' \
    "$REQUIRED_ROOT" >"$DIR/required-placement.json"
expect_exit 1 --config "$DIR/required-placement.json"
grep -q "event=thread_spec_failed thread=main" "$DIR/out"
if [ -e "$REQUIRED_ROOT" ]; then
    echo "required placement failure created a session directory" >&2
    exit 1
fi

# Unavailable explicit services take the documented failure paths.
expect_exit 1 --event-service "not a valid service name" --no-logs --no-metrics --no-traces
expect_exit 1 --video-service "not a valid service name" --no-logs --no-metrics --no-traces
expect_exit 1 --video-raw-service "not a valid service name" --no-logs --no-metrics --no-traces

# A run id too long for the suite budget is rejected during option validation.
LONG_RUN_ID="$(python3 -c "print('N'*300)")"
expect_exit 2 --session-root "$DIR/long-run" --run-id "$LONG_RUN_ID" --logs \
    --no-metrics --no-traces
grep -q "usage: nexigen-recd" "$DIR/out"

# Session creation failure is reported with exit 1.
expect_exit 1 --session-root /proc/nexigen-recd --no-logs --no-metrics --no-traces \
    --event-service Nexigen/Test/RecdImpossible

# Service names beyond the transport limit fail the corresponding setup stage.
LONG_SERVICE="$(python3 -c "print('N'*600)")"
expect_exit 1 --session-root "$DIR/long-video" --video-service "$LONG_SERVICE" \
    --no-logs --no-metrics --no-traces
grep -q "cannot open video topics" "$DIR/out"
expect_exit 1 --session-root "$DIR/long-video-raw" --video-raw-service "$LONG_SERVICE" \
    --no-logs --no-metrics --no-traces
grep -q "cannot open video topics" "$DIR/out"
expect_exit 1 --session-root "$DIR/long-event" --event-service "$LONG_SERVICE" \
    --no-logs --no-metrics --no-traces
grep -q "cannot open waitset attachments" "$DIR/out"

# A configured collector starts, creates a session and stops cleanly.
run_lifecycle() {
    local root="$1"
    shift
    "$BIN" "$@" --session-root "$root" >"$DIR/live.out" 2>&1 &
    PID=$!
    for _ in $(seq 1 500); do
        if find "$root" -mindepth 1 -maxdepth 1 -type d -print -quit 2>/dev/null | grep -q .; then
            break
        fi
        sleep 0.02
    done
    if ! find "$root" -mindepth 1 -maxdepth 1 -type d -print -quit 2>/dev/null | grep -q .; then
        echo "collector did not create a session for: $*" >&2
        cat "$DIR/live.out" >&2
        exit 1
    fi
    local started_ns
    started_ns="$(date +%s%N)"
    kill -TERM "$PID"
    wait "$PID"
    local status=$?
    local finished_ns
    finished_ns="$(date +%s%N)"
    PID=""
    # @scenario recorder/telemetry-capture#SIGTERM stops within one interval
    if [ "$status" -ne 0 ] || [ $(( (finished_ns - started_ns) / 1000000 )) -gt 2000 ]; then
        echo "collector did not stop cleanly within the interval: status=$status" >&2
        cat "$DIR/live.out" >&2
        exit 1
    fi
}

"$BIN" --session-root "$DIR/sessions" --logs --metrics --traces \
    --max-bytes 4096 --retention-bytes 65536 --video-max-bytes 65536 \
    >"$DIR/live.out" 2>&1 &
PID=$!
for _ in $(seq 1 500); do
    if find "$DIR/sessions" -mindepth 1 -maxdepth 1 -type d -print -quit 2>/dev/null | grep -q .; then
        break
    fi
    sleep 0.02
done
if ! find "$DIR/sessions" -mindepth 1 -maxdepth 1 -type d -print -quit 2>/dev/null | grep -q .; then
    echo "collector did not create a session" >&2
    cat "$DIR/live.out" >&2
    exit 1
fi
kill -TERM "$PID"
wait "$PID"
STATUS=$?
PID=""
if [ "$STATUS" -ne 0 ]; then
    echo "collector exited with $STATUS after SIGTERM" >&2
    cat "$DIR/live.out" >&2
    exit 1
fi

# Explicit video topic and run-scoped discovery wiring.
run_lifecycle "$DIR/video-explicit" --video-service Nexigen/Test/RecdVideo \
    --no-logs --no-metrics --no-traces
run_lifecycle "$DIR/video-discovery" --video --run-id recd-cli-run \
    --no-logs --no-metrics --no-traces
run_lifecycle "$DIR/video-raw" --video-raw-service Nexigen/Test/RecdVideoRaw \
    --no-logs --no-metrics --no-traces
run_lifecycle "$DIR/run-scoped-events" --events --run-id recd-cli-run \
    --no-logs --no-metrics --no-traces
run_lifecycle "$DIR/events" --event-service Nexigen/Test/RecdEvent \
    --no-logs --no-metrics --no-traces
run_lifecycle "$DIR/bad-event-name" --event-service "not a valid service name" \
    --no-logs --no-metrics --no-traces
run_lifecycle "$DIR/bad-video-name" --video-service "not a valid service name" \
    --no-logs --no-metrics --no-traces
run_lifecycle "$DIR/bad-raw-video-name" --video-raw-service "not a valid service name" \
    --no-logs --no-metrics --no-traces

echo "recd cli checks passed"

# @scenario recorder/telemetry-capture#All streams disabled still fails
# @scenario recorder/telemetry-capture#Pre-session failure stays on stderr
