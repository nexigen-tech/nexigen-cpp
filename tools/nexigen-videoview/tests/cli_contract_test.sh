#!/usr/bin/env bash
# nexigen-videoview CLI contract: --help, --version, and unknown flags are
# stable, byte-for-byte outputs (change video-streams).
set -u -o pipefail
viewer="$1"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

cat >"$tmp/help.expected" <<'EOF'
usage: nexigen-videoview [--config FILE] [--session DIR] [--stream NAME]
                        [--ui-smoke] [--ui-views] [--ui-focus] [--ui-splash]
                        [--ui-actions] [--version] [--help]

  --config FILE   load and persist settings from FILE
  --session DIR   open a recorded session for Replay mode
  --stream NAME   select a stream by name
  --ui-smoke      render one frame and exit
  --version       print the version and exit
  --help          print this help and exit
EOF

"$viewer" --help >"$tmp/help.actual" 2>&1 || exit 1
diff -u "$tmp/help.expected" "$tmp/help.actual" || exit 1

printf 'nexigen-videoview 1.0.0\n' >"$tmp/version.expected"
"$viewer" --version >"$tmp/version.actual" 2>&1 || exit 1
diff -u "$tmp/version.expected" "$tmp/version.actual" || exit 1

"$viewer" --no-such-option >"$tmp/invalid.out" 2>"$tmp/invalid.err"
status=$?
[ "$status" -eq 2 ] || exit 1
diff -u "$tmp/help.expected" "$tmp/invalid.err" || exit 1
[ -s "$tmp/invalid.out" ] && exit 1

gui_built=0
if command -v ldd >/dev/null 2>&1 && ldd "$viewer" 2>/dev/null | grep -Eq 'libOpenGL|libGL\.'; then
    gui_built=1
fi

# A valid configuration reaches the GUI boundary: a GUI-less binary reports
# the missing layer, while a GUI build would open a window.
if [ "$gui_built" -eq 0 ]; then
    printf '{broken json\n' >"$tmp/corrupt.json"
    "$viewer" --config "$tmp/corrupt.json" >"$tmp/corrupt.out" 2>"$tmp/corrupt.err"
    status=$?
    [ "$status" -eq 1 ] || exit 1
    grep -q "ignoring corrupt configuration" "$tmp/corrupt.err" || exit 1
    grep -q "GUI support is not built" "$tmp/corrupt.err" || exit 1
fi

printf '{"max_streams":0}\n' >"$tmp/invalid.json"
"$viewer" --config "$tmp/invalid.json" >"$tmp/config.out" 2>"$tmp/config.err"
status=$?
[ "$status" -eq 1 ] || exit 1
grep -q "invalid configuration" "$tmp/config.err" || exit 1

"$viewer" --session "$tmp/missing-session" >"$tmp/session.out" 2>"$tmp/session.err"
status=$?
[ "$status" -eq 1 ] || exit 1
grep -q "cannot open session" "$tmp/session.err" || exit 1

if [ "$gui_built" -eq 0 ]; then
    "$viewer" --stream front >"$tmp/live.out" 2>"$tmp/live.err"
    status=$?
    [ "$status" -eq 1 ] || exit 1
    grep -q "GUI support is not built" "$tmp/live.err" || exit 1
fi
exit 0
