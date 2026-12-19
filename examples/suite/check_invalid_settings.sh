#!/usr/bin/env bash
# Smoke assertion for ex_suite_app's visible initialization failure
# (spec examples/suite-demo, scenario "Failure to initialize is visible").
set -euo pipefail

bin="${1:?usage: check_invalid_settings.sh <ex_suite_app>}"
tmp="$(mktemp -d "${TMPDIR:-/tmp}/ex_suite_app_invalid_XXXXXX")"
trap 'rm -rf "$tmp"' EXIT

# Malformed logging settings make load_app_settings fail before the workload.
printf '{' > "$tmp/logging.json"
out="$tmp/output.txt"

set +e
"$bin" --settings "$tmp" >"$out" 2>&1
rc=$?
set -e

if [ "$rc" -eq 0 ]; then
    echo "ex_suite_app invalid settings unexpectedly succeeded" >&2
    cat "$out" >&2
    exit 1
fi
if ! grep -q "ex_suite_app:" "$out"; then
    echo "ex_suite_app did not report the initialization error" >&2
    cat "$out" >&2
    exit 1
fi
if ! grep -q "logging:" "$out"; then
    echo "ex_suite_app did not report the malformed logging settings" >&2
    cat "$out" >&2
    exit 1
fi

echo "ex_suite_app invalid settings fail visibly (rc=$rc)"
