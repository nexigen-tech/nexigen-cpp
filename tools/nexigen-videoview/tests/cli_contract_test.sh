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
exit 0
