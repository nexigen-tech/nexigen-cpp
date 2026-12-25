#!/usr/bin/env bash
set -euo pipefail
binary="$1"
# @scenario tools/nexigen-observe#Observed files remain untouched
# @scenario tools/nexigen-observe#Only the configured log directory is written
# @scenario tools/nexigen-observe#Custom directory is created and used
# @scenario tools/nexigen-observe#Startup errors use stderr and stdout stays clean
# @scenario tools/nexigen-observe#Offline mode creates no COM node or attachment
# @scenario observe/web-ui#UI loads without external network access
# @scenario observe/http-api#Core read endpoints are available

fail() {
    echo "observe_readonly_test: $*" >&2
    exit 1
}

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/run/sessions/sess1" "$tmp/monitored-session"
printf '%s\n' '{"suite_id":"suite1","run_id":"run1","apps":[{"name":"app1"}]}' >"$tmp/run/suite.json"
printf '%s\n' '{"level":"info","msg":"durable record"}' >"$tmp/run/execution_manager.jsonl"
printf '%s\n' '{"session_id":"sess1"}' >"$tmp/run/sessions/sess1/session.json"
printf '%s\n' '{"session_id":"sess1"}' >"$tmp/monitored-session/session.json"
printf '%s\n' 'audit line' >"$tmp/run/sm-audit.log"

checksums_before="$(find "$tmp/run" "$tmp/monitored-session" -type f -print0 | sort -z | xargs -0 sha256sum)"
mtimes_before="$(find "$tmp/run" "$tmp/monitored-session" -type f -printf '%p %T@ %s\n' | sort)"

port="$(python3 - <<'PY'
import socket
s = socket.socket()
s.bind(("127.0.0.1", 0))
print(s.getsockname()[1])
s.close()
PY
)"
logdir="$tmp/observe-logs"
"$binary" --offline --listen "127.0.0.1:$port" --run-dir "$tmp/run" \
    --session "$tmp/monitored-session" --log-dir "$logdir" --log-max-files 2 \
    >"$tmp/stdout" 2>"$tmp/stderr" &
pid=$!
cleanup() {
    if kill -0 "$pid" 2>/dev/null; then
        kill -TERM "$pid" 2>/dev/null || true
        wait "$pid" 2>/dev/null || true
    fi
}
trap 'cleanup; rm -rf "$tmp"' EXIT
ready=0
for _ in $(seq 1 100); do
    if python3 - "$port" <<'PY'
import sys, urllib.request
try:
    with urllib.request.urlopen(f"http://127.0.0.1:{sys.argv[1]}/healthz", timeout=0.5) as r:
        sys.exit(0 if r.status == 200 else 1)
except Exception:
    sys.exit(1)
PY
    then
        ready=1
        break
    fi
    sleep 0.1
done
[ "$ready" = 1 ] || fail "offline server did not become ready"
python3 - "$port" <<'PY'
import http.client, sys
port = int(sys.argv[1])

def request(method, path, body=None, headers=None):
    conn = http.client.HTTPConnection("127.0.0.1", port, timeout=3)
    conn.request(method, path, body=body, headers=headers or {})
    response = conn.getresponse()
    data = response.read()
    status = response.status
    conn.close()
    return status, response.getheader("Content-Type"), data

for path in ["/", "/api/v1/overview", "/api/v1/host/interrupts", "/api/v1/suites",
             "/api/v1/sessions", "/api/v1/observe/logs", "/app.js", "/style.css"]:
    status, _, data = request("GET", path)
    assert status == 200, (path, status)
    assert data, path
status, _, data = request("GET", "/metrics")
assert status == 404 and b"# HELP" not in data
status, _, _ = request("POST", "/api/v1/overview", body=b"{}")
assert status == 405
status, _, data = request("GET", "/index.html")
assert status == 200 and b"Content-Security-Policy" not in data
PY
kill -TERM "$pid"
wait "$pid"
trap 'rm -rf "$tmp"' EXIT
[ ! -s "$tmp/stdout" ] || { cat "$tmp/stdout" >&2; fail "stdout not clean in server mode"; }
[ ! -s "$tmp/stderr" ] || { cat "$tmp/stderr" >&2; fail "stderr not clean in server mode"; }
[ -d "$logdir" ] || fail "configured log directory not created"
[ -f "$logdir/observe.jsonl" ] || fail "observe.jsonl not created in log directory"
grep -q 'OBS-BOOT' "$logdir/observe.jsonl" || fail "OBS-BOOT lifecycle records missing from own log"
checksums_after="$(find "$tmp/run" "$tmp/monitored-session" -type f -print0 | sort -z | xargs -0 sha256sum)"
mtimes_after="$(find "$tmp/run" "$tmp/monitored-session" -type f -printf '%p %T@ %s\n' | sort)"
[ "$checksums_before" = "$checksums_after" ] || fail "monitored paths were modified"
[ "$mtimes_before" = "$mtimes_after" ] || fail "monitored path metadata changed"

# Unsafe log directory overlapping run dir fails before creating logs.
if "$binary" --offline --listen "127.0.0.1:$port" --run-dir "$tmp/run" \
        --log-dir "$tmp/run/observe-logs" >"$tmp/unsafe-out" 2>"$tmp/unsafe-err"; then
    fail "unsafe log directory accepted"
fi
grep -q 'OBS-BOOT' "$tmp/unsafe-err" || fail "unsafe log directory diagnostic missing"
[ ! -e "$tmp/run/observe-logs" ] || fail "unsafe log directory created"
[ ! -s "$tmp/unsafe-out" ] || fail "unsafe startup wrote stdout"
echo "observe_readonly_test: ok"
