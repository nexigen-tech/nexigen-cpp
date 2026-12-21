#!/usr/bin/env bash
set -u
bin="$1"
config="$2"
fixture="$3"
"$bin" --help >/dev/null 2>&1 || exit 1
help_output="$("$bin" --help 2>/dev/null)"
help_status=$?
# @scenario hw/can/viewer#Help
[ "$help_status" -eq 0 ] || exit 1
case "$help_output" in *"Usage:"*) ;; *) exit 1 ;; esac

"$bin" --nope >/dev/null 2>&1
[ $? -eq 2 ] || exit 1
invalid_error="$("$bin" --nope 2>&1 >/dev/null)"
invalid_status=$?
# @scenario hw/can/viewer#Invalid argument
[ "$invalid_status" -eq 2 ] || exit 1
case "$invalid_error" in *"Usage:"*) ;; *) exit 1 ;; esac
"$bin" --memory-mb 8 >/dev/null 2>&1
[ $? -eq 2 ] || exit 1

empty_config="${config}.empty"
mkdir -p "$(dirname "$config")"
printf '{}' > "$empty_config"
"$bin" --config "$empty_config" --headless >/dev/null 2>&1
empty_status=$?
rm -f "$empty_config"
# @scenario hw/can/viewer#Empty configuration
[ "$empty_status" -eq 2 ] || exit 1
"$bin" --config "$config" --headless >/dev/null 2>&1
[ $? -eq 2 ] || exit 1
"$bin" --config "$config" --headless --offline /nonexistent/session.jsonl >/dev/null 2>&1
[ $? -eq 1 ] || exit 1
"$bin" --config "$config" --headless --offline "$fixture" --max-records 2 >/dev/null 2>&1
[ $? -eq 0 ] || exit 1
exit 0
