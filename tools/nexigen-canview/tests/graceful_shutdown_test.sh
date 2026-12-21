#!/usr/bin/env bash
set -u
bin="$1"
config="$2"
fixture="$3"
# @scenario hw/can/viewer#SIGTERM
xvfb-run -a bash -c '"$1" --config "$2" --channel sigterm:1 >/dev/null 2>&1 & pid=$!; sleep 2; kill -TERM "$pid"; wait "$pid"; status=$?; [ "$status" -eq 0 ]' _ "$bin" "$config"
