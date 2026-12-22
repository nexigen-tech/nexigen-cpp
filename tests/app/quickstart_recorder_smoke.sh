#!/usr/bin/env bash
# End-to-end quickstart recording smoke:
#   app -> iceoryx2 -> nexigen-recd -> session -> nexigen-export list.
set -euo pipefail
app_bin="$1"
sender_bin="$2"
recd_bin="$3"
export_bin="$4"
root="$(mktemp -d /tmp/opencode/quickstart-recorder.XXXXXX)"
cleanup() {
    [[ "${app_pid:-0}" -gt 0 ]] && kill "${app_pid}" 2>/dev/null || true
    [[ "${rec_pid:-0}" -gt 0 ]] && kill "${rec_pid}" 2>/dev/null || true
    rm -rf "${root}"
}
trap cleanup EXIT
app_pid=0
rec_pid=0

WAIT_TIMEOUT=10
POLL_INTERVAL=0.02

wait_for_process_service() { # pid service label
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
            echo "quickstart recorder: $label exited before opening $service" >&2
            return 1
        fi
        sleep "$POLL_INTERVAL"
    done
    echo "quickstart recorder: $label did not open $service in ${WAIT_TIMEOUT}s" >&2
    return 1
}

wait_for_session() { # root pid label
    local target_root="$1" pid="$2" label="$3"
    local deadline=$((SECONDS + WAIT_TIMEOUT))
    while (( SECONDS < deadline )); do
        if find "$target_root" -mindepth 1 -maxdepth 1 -type d -print -quit 2>/dev/null | grep -q .; then
            return 0
        fi
        if ! kill -0 "$pid" 2>/dev/null; then
            echo "quickstart recorder: $label exited before creating a session" >&2
            return 1
        fi
        sleep "$POLL_INTERVAL"
    done
    echo "quickstart recorder: $label did not create a session in ${WAIT_TIMEOUT}s" >&2
    return 1
}

"${app_bin}" --app-id QSTRT >"${root}/app.out" 2>&1 &
app_pid=$!
wait_for_process_service "$app_pid" "Nexigen/Example/Quickstart/In" "quickstart app"
wait_for_process_service "$app_pid" "Nexigen/Example/Quickstart/Out" "quickstart app"
"${recd_bin}" --session-root "${root}/session" \
    --service-metrics Nexigen/Metrics/nexigen \
    --service-traces Nexigen/Tracing/nexigen \
    --event-service Nexigen/Example/Quickstart/In \
    --event-service Nexigen/Example/Quickstart/Out >"${root}/recd.out" 2>&1 &
rec_pid=$!
wait_for_session "${root}/session" "$rec_pid" "collector"
wait_for_process_service "$rec_pid" "Nexigen/Example/Quickstart/Out" "collector"
# @scenario recorder/telemetry-capture#Custom service names are honoured
wait_for_process_service "$rec_pid" "Nexigen/Metrics/nexigen" "collector"
wait_for_process_service "$rec_pid" "Nexigen/Tracing/nexigen" "collector"
"${sender_bin}"
kill -TERM "${app_pid}" 2>/dev/null || true
wait "${app_pid}" 2>/dev/null || true
app_pid=0
kill -TERM "${rec_pid}" 2>/dev/null || true
wait "${rec_pid}" 2>/dev/null || true
rec_pid=0

session="$(find "${root}/session" -name session.json -printf '%h\n' | head -1)"
if [[ -z "${session}" ]]; then
    echo "quickstart recorder: no session written" >&2
    exit 1
fi
listing="$("${export_bin}" list "${session}")"
for topic in log.QSTRT metric.QSTRT trace.QSTRT event.QSND event.QSTRT; do
    if ! grep -q "name=${topic}" <<<"${listing}"; then
        echo "quickstart recorder: missing ${topic}" >&2
        echo "${listing}" >&2
        exit 1
    fi
done
if grep -q 'records=0' <<<"${listing}"; then
    echo "quickstart recorder: a channel is empty" >&2
    echo "${listing}" >&2
    exit 1
fi
echo "quickstart recorder: log/metric/trace/event channels recorded under QSTRT/QSND"
