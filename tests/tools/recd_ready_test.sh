#!/usr/bin/env bash
# nexigen-recd readiness reporting contract (spec recorder/telemetry-capture):
# with --app-name, Running is reported only after session/streams/wait-set
# initialization; initialization failure reports nothing; without an app name
# readiness reporting is disabled.
set -u -o pipefail
recd="$1"
probe="$2"
DIR="$(mktemp -d)"
cleanup() { rm -rf "$DIR"; }
trap cleanup EXIT

wait_probe_ready() { # log pid
    local log="$1" pid="$2"
    for _ in $(seq 1 500); do
        grep -q "^ready$" "$log" 2>/dev/null && return 0
        if ! kill -0 "$pid" 2>/dev/null; then
            echo "recd readiness probe exited before listening" >&2
            cat "$log" >&2 2>/dev/null || true
            return 1
        fi
        sleep 0.02
    done
    echo "recd readiness probe did not become ready" >&2
    cat "$log" >&2 2>/dev/null || true
    return 1
}

wait_for_session() { # root pid label
    local root="$1" pid="$2" label="$3"
    for _ in $(seq 1 500); do
        if find "$root" -mindepth 1 -maxdepth 1 -type d -print -quit 2>/dev/null | grep -q .; then
            return 0
        fi
        if ! kill -0 "$pid" 2>/dev/null; then
            echo "$label exited before creating a session" >&2
            return 1
        fi
        sleep 0.02
    done
    echo "$label created no session" >&2
    return 1
}

# 1. Successful initialization reports Running after the session exists.
root1="$DIR/root-ok"
probe_log1="$DIR/probe-ok.log"
"$probe" "Nexigen/EM/State/recd-ok" 5000 --exit-on-event >"$probe_log1" 2>&1 &
probe_pid=$!
wait_probe_ready "$probe_log1" "$probe_pid" || exit 1
"$recd" --session-root "$root1" --app-name recd-ok >"$DIR/recd-ok.log" 2>&1 &
recd_pid=$!
wait_for_session "$root1" "$recd_pid" "successful collector" || {
    kill -KILL "$recd_pid" 2>/dev/null || true
    exit 1
}
wait "$probe_pid" || {
    echo "readiness probe failed on successful startup" >&2
    cat "$probe_log1" >&2
    kill -KILL "$recd_pid" 2>/dev/null || true
    exit 1
}
# @scenario recorder/telemetry-capture#Readiness follows complete initialization
if ! grep -q "^event 0$" "$probe_log1"; then
    echo "successful collector did not report Running after initialization" >&2
    cat "$probe_log1" >&2
    cat "$DIR/recd-ok.log" >&2
    kill -KILL "$recd_pid" 2>/dev/null || true
    exit 1
fi
if ! find "$root1" -mindepth 1 -maxdepth 1 -type d -print -quit 2>/dev/null | grep -q .; then
    echo "successful collector reported readiness without a session" >&2
    kill -KILL "$recd_pid" 2>/dev/null || true
    exit 1
fi
kill -TERM "$recd_pid" 2>/dev/null || true
wait "$recd_pid" 2>/dev/null || true
[ $? -eq 0 ] || true

# 2. Initialization failure after session creation reports no readiness.
root2="$DIR/root-fail"
probe_log2="$DIR/probe-fail.log"
long_service="$(python3 -c "print('N'*600)")"
"$probe" "Nexigen/EM/State/recd-fail" 800 >"$probe_log2" 2>&1 &
probe_pid=$!
wait_probe_ready "$probe_log2" "$probe_pid" || exit 1
"$recd" --session-root "$root2" --app-name recd-fail \
    --no-logs --no-metrics --no-traces --video-service "$long_service" \
    >"$DIR/recd-fail.log" 2>&1
recd_status=$?
wait "$probe_pid" || exit 1
# @scenario recorder/telemetry-capture#Readiness is not reported before streams are ready
# @scenario recorder/telemetry-capture#Initialization failure does not report readiness
if [ "$recd_status" -eq 0 ] || ! grep -q "cannot open video topics" "$DIR/recd-fail.log"; then
    echo "failing collector did not take the initialization failure path" >&2
    cat "$DIR/recd-fail.log" >&2
    exit 1
fi
if grep -q "^event " "$probe_log2"; then
    echo "collector reported readiness despite initialization failure" >&2
    cat "$probe_log2" >&2
    exit 1
fi

# 3. Without --app-name or NEXIGEN_APP_NAME no readiness event is sent.
root3="$DIR/root-noname"
probe_log3="$DIR/probe-noname.log"
"$probe" "Nexigen/EM/State/recd" 800 >"$probe_log3" 2>&1 &
probe_pid=$!
wait_probe_ready "$probe_log3" "$probe_pid" || exit 1
env -u NEXIGEN_APP_NAME "$recd" --session-root "$root3" >"$DIR/recd-noname.log" 2>&1 &
recd_pid=$!
wait_for_session "$root3" "$recd_pid" "unnamed collector" || {
    kill -KILL "$recd_pid" 2>/dev/null || true
    exit 1
}
kill -TERM "$recd_pid" 2>/dev/null || true
wait "$recd_pid" 2>/dev/null || true
wait "$probe_pid" || exit 1
# @scenario recorder/telemetry-capture#Missing application name disables reporting
if grep -q "^event " "$probe_log3"; then
    echo "collector without an application name sent a readiness event" >&2
    cat "$probe_log3" >&2
    exit 1
fi

echo "recd readiness checks passed"

# @scenario recorder/telemetry-capture#First Recording follows complete initialization
