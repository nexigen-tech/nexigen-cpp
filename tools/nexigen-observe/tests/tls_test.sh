#!/usr/bin/env bash
set -euo pipefail
binary="$1"
# @scenario tools/nexigen-observe#TLS is opt-in and strict
# @scenario observe/http-api#TLS prevents plaintext serving
# @scenario observe/http-api#Invalid TLS files fail startup

fail() {
    echo "observe_tls_test: $*" >&2
    exit 1
}

if ! command -v openssl >/dev/null 2>&1; then
    echo "observe_tls_test: openssl CLI unavailable; skipping live TLS handshake"
    exit 0
fi

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/run" "$tmp/session"
printf '%s\n' '{"suite_id":"s1","run_id":"r1","apps":[]}' >"$tmp/run/suite.json"
printf '%s\n' '{}' >"$tmp/session/session.json"
openssl req -x509 -newkey rsa:2048 -nodes -keyout "$tmp/key.pem" -out "$tmp/cert.pem" \
    -days 1 -subj "/CN=localhost" >/dev/null 2>&1
openssl req -x509 -newkey rsa:2048 -nodes -keyout "$tmp/other-key.pem" -out "$tmp/other-cert.pem" \
    -days 1 -subj "/CN=other" >/dev/null 2>&1
port="$(python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1]); s.close()')"

# Invalid or mismatched TLS files fail before binding.
if "$binary" --offline --listen "127.0.0.1:$port" --tls-cert "$tmp/cert.pem" \
        --tls-key "$tmp/other-key.pem" --log-dir "$tmp/logs-bad" \
        >"$tmp/bad-out" 2>"$tmp/bad-err"; then
    fail "mismatched TLS pair accepted"
fi
grep -q 'OBS-BOOT' "$tmp/bad-err" || fail "invalid TLS startup diagnostic missing"
[ ! -s "$tmp/bad-out" ] || fail "invalid TLS startup wrote stdout"
if "$binary" --offline --listen "127.0.0.1:$port" --tls-cert "$tmp/absent.pem" \
        --tls-key "$tmp/key.pem" --log-dir "$tmp/logs-bad2" \
        >/dev/null 2>"$tmp/bad2-err"; then
    fail "missing TLS certificate accepted"
fi

"$binary" --offline --listen "127.0.0.1:$port" --tls-cert "$tmp/cert.pem" \
    --tls-key "$tmp/key.pem" --run-dir "$tmp/run" --session "$tmp/session" \
    --log-dir "$tmp/logs" >"$tmp/out" 2>"$tmp/err" &
pid=$!
cleanup() {
    if kill -0 "$pid" 2>/dev/null; then
        kill -TERM "$pid" 2>/dev/null || true
        wait "$pid" 2>/dev/null || true
    fi
}
trap 'cleanup; rm -rf "$tmp"' EXIT

result="$(python3 - "$port" "$pid" "$tmp/err" <<'PY'
import socket, ssl, sys, time
port = int(sys.argv[1])
pid_file = sys.argv[2]
err_file = sys.argv[3]
context = ssl._create_unverified_context()
deadline = time.time() + 8
last = ""
while time.time() < deadline:
    try:
        with socket.create_connection(("127.0.0.1", port), timeout=0.5) as raw:
            with context.wrap_socket(raw, server_hostname="localhost") as tls:
                tls.sendall(b"GET /healthz HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n")
                data = tls.recv(4096)
                if b"200 OK" in data and b"observe.v1" in data:
                    print("TLS_OK")
                    sys.exit(0)
    except Exception as exc:
        last = str(exc)
    time.sleep(0.1)
print("TLS_FAIL")
sys.exit(2)
PY
)" || {
    if grep -q 'TLS requested but OpenSSL 3 support is unavailable' "$tmp/err"; then
        echo "observe_tls_test: HTTP-only build rejects TLS flags clearly"
        exit 0
    fi
    cat "$tmp/err" >&2 || true
    fail "TLS health check failed"
}
[ "$result" = "TLS_OK" ] || fail "TLS health check result $result"

# Plaintext HTTP on the TLS listener must not be served.
python3 - "$port" <<'PY' || fail "plaintext request was served on TLS listener"
import socket, sys
port = int(sys.argv[1])
with socket.create_connection(("127.0.0.1", port), timeout=1) as s:
    s.sendall(b"GET /healthz HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n")
    try:
        data = s.recv(4096)
    except Exception:
        sys.exit(0)
    if b"200 OK" in data and b"HTTP/1.1" in data:
        sys.exit(1)
    sys.exit(0)
PY
kill -TERM "$pid"
wait "$pid"
trap 'rm -rf "$tmp"' EXIT
echo "observe_tls_test: ok"
