#!/usr/bin/env bash
set -euo pipefail
binary="$1"
source_root="$2"
# @scenario tools/nexigen-observe#No publish or control handles are created
# @scenario tools/nexigen-observe#Forbidden direct channels are not opened
# @scenario tools/nexigen-observe#Allowed subscriptions are the only live channels
# @scenario observe/host-hardware#Only read-only opens occur
# @scenario observe/host-hardware#L3 has no v1 surface
# @scenario observe/host-hardware#L1 needs no elevated privileges
# @scenario observe/host-hardware#No /proc/irq write occurs
# @scenario observe/live-data#Observer never publishes metrics
# @scenario tools/nexigen-observe#Observer does not spawn or elevate a probe or bridge
# @scenario tools/nexigen-observe#Time base is read without writing

fail() {
    echo "observe_guard_test: $*" >&2
    exit 1
}

# No publisher/notifier/control handle creation in observer sources.
for dir in src/live src/http src/host src/log; do
    if grep -RInE '\bPublisher\b|EventNotifier|TriggerIn|Server<|Client<|com::Client|com::Server' \
            "$source_root/tools/nexigen-observe/$dir" >/dev/null 2>&1; then
        fail "publisher/control handle symbol in $dir"
    fi
done

# Forbidden direct subscription channels are never named in live code.
for pattern in 'EM/State/' 'SM/State/' 'PHM/.*/health' 'readiness' 'checkpoint/' '/recovery'; do
    if grep -RIE "$pattern" "$source_root/tools/nexigen-observe/src/live/live_collector.cpp" >/dev/null 2>&1; then
        fail "forbidden direct channel pattern $pattern in live_collector"
    fi
done

# Host/live/http paths use read-only opens. Snapshot output is the explicit exception.
for dir in src/host src/http; do
    if grep -RInE 'O_WRONLY|O_RDWR|O_CREAT|std::ofstream|create_directories|::unlink|std::filesystem::remove' \
            "$source_root/tools/nexigen-observe/$dir" >/dev/null 2>&1; then
        fail "write call in $dir"
    fi
done
if grep -RInE 'O_WRONLY|O_RDWR|O_CREAT|std::ofstream|create_directories|::unlink|std::filesystem::remove' \
        "$source_root/tools/nexigen-observe/src/live" \
    | grep -v 'snapshot_builder.cpp' >/dev/null 2>&1; then
    fail "write call in src/live outside explicit snapshot output"
fi
if grep -RInE 'O_WRONLY|O_RDWR|O_CREAT|std::ofstream|create_directories|::unlink|std::filesystem::remove' \
        "$source_root/tools/nexigen-observe/src/model" >/dev/null 2>&1; then
    fail "write call in src/model"
fi

# No process spawn, privilege elevation, or time-base writing in observer sources.
if grep -RInE '\b(execve|execvp|execl|posix_spawn|vfork|system[[:space:]]*\(|popen|setuid|seteuid|setgid|setegid|capset|cap_set_proc)\b|\bfork[[:space:]]*\(' \
        "$source_root/tools/nexigen-observe/src" "$source_root/tools/nexigen-observe/main.cpp" >/dev/null 2>&1; then
    fail "spawn/elevation call appears in observe sources"
fi
if grep -RInE 'PROT_WRITE|TimeBaseWriter|TimeBaseBlock[[:space:]]*\*.*=' \
        "$source_root/tools/nexigen-observe/src/live" >/dev/null 2>&1; then
    fail "time-base write or writable mapping appears in live sources"
fi
if ! grep -q 'TimeBaseReader' "$source_root/tools/nexigen-observe/src/live/live_collector.cpp"; then
    fail "time-base reader missing from live collector"
fi

# No probe protocol linkage and no hub linkage.
if grep -nE 'nexigen_probe_protocol|nexigen_probe\b|nexigen_hub' \
        "$source_root/tools/nexigen-observe/CMakeLists.txt" >/dev/null 2>&1; then
    fail "forbidden probe/hub linkage in observe CMakeLists"
fi
if grep -RInE 'nexigen_probe_protocol|probe/protocol|nexigen_hub' \
        "$source_root/tools/nexigen-observe/src" \
        "$source_root/tools/nexigen-observe/include" >/dev/null 2>&1; then
    fail "forbidden probe/hub reference in observe sources"
fi

# L3 routes are absent; /metrics is not registered.
if grep -RInE 'redfish|ipmi|dcgm|prometheus|openmetrics|# HELP' \
        "$source_root/tools/nexigen-observe/src/http/http_server.cpp" \
        "$source_root/tools/nexigen-observe/src/http/observe_http_router.cpp" >/dev/null 2>&1; then
    fail "L3 or metrics scrape export appears in router"
fi

# Offline mode must not construct LiveCollector or COM node.
if ! grep -n 'make_unique<LiveCollector>' "$source_root/tools/nexigen-observe/main.cpp" >/dev/null 2>&1; then
    fail "live collector construction missing"
fi
if ! python3 -c 'import sys; t=open(sys.argv[1]).read(); i=t.find("make_unique<LiveCollector>"); sys.exit(0 if i>=0 and t.rfind("if (live)",0,i)>=0 else 1)' "$source_root/tools/nexigen-observe/main.cpp"; then
    fail "LiveCollector constructed outside live guard"
fi

# Snapshot JSON output path inside monitored run directory is refused.
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/run" "$tmp/session"
printf '%s\n' '{"suite_id":"s1","run_id":"r1","apps":[{"name":"a1"}]}' >"$tmp/run/suite.json"
printf '%s\n' '{"session_id":"s1"}' >"$tmp/session/session.json"
if "$binary" --snapshot-json --offline --run-dir "$tmp/run" --session "$tmp/session" \
        --snapshot-out "$tmp/run/out.json" >/dev/null 2>"$tmp/err"; then
    fail "snapshot output inside run dir was accepted"
fi
[ ! -e "$tmp/run/out.json" ] || fail "partial snapshot file created in run dir"
grep -q 'OBS-BOOT' "$tmp/err" || fail "snapshot failure did not emit OBS-BOOT"
if "$binary" --snapshot-json --offline --run-dir "$tmp/run" --session "$tmp/session" \
        >"$tmp/snapshot.json" 2>"$tmp/err2"; then
    python3 - "$tmp/snapshot.json" <<'PY'
import json, sys
with open(sys.argv[1], encoding="utf-8") as fh:
    data = json.load(fh)
assert data["schema_version"] == "observe.v1"
assert data["mode"] == "offline"
assert isinstance(data["host"], dict)
assert isinstance(data["suites"], list)
assert isinstance(data["apps"], list)
assert isinstance(data["sessions"], list)
PY
else
    fail "offline snapshot failed"
fi
[ ! -s "$tmp/err2" ] || fail "snapshot wrote diagnostics on success"

# Binary must not link probe protocol or hub libraries.
if command -v nm >/dev/null 2>&1; then
    if nm -C "$binary" 2>/dev/null | grep -E 'nexigen::tools::probe|probe_protocol|nexigen::hub' | head -1 | grep -q .; then
        fail "binary links probe protocol or hub symbol"
    fi
fi
echo "observe_guard_test: ok"

