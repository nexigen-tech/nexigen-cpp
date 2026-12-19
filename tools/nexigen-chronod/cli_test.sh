#!/usr/bin/env bash
# nexigen-chronod argument/settings error contract (change
# raise-aggregate-coverage, task 2.3).
set -uo pipefail

BIN="${1:?usage: cli_test.sh <nexigen-chronod> [live-probe]}"
PROBE="${2:-}"
DIR="$(mktemp -d)"
trap 'rm -rf "$DIR"' EXIT

expect_exit() {
    local want="$1"
    shift
    timeout 10 "$BIN" "$@" >"$DIR/out" 2>&1
    local got=$?
    if [ "$got" -ne "$want" ]; then
        echo "expected exit $want, got $got: $BIN $*" >&2
        cat "$DIR/out" >&2
        exit 1
    fi
}

expect_exit 0 --help
expect_exit 2 --bogus
expect_exit 2 --settings
expect_exit 2 --segment
expect_exit 2 --history
expect_exit 1 --settings "$DIR/absent.json"

printf '{bad json' >"$DIR/bad.json"
expect_exit 1 --settings "$DIR/bad.json"

printf '{"segment_name":"bad","history_path":"relative","publish_interval_ms":0}' \
    >"$DIR/invalid.json"
expect_exit 1 --settings "$DIR/invalid.json"

# A regular file stands in for a PHC device: the clock opens and binds, and the
# generation still publishes (the cross-timestamp read fails later).
printf 'fake-phc' >"$DIR/fake-phc"
printf '{"segment_name":"/nexigen-chronod-cli-phc-file","history_path":"%s/phcf.jsonl","domains":[{"name":"phc0","uuid":"x","access":"%s/fake-phc","mode":"phc_cross_timestamp"}]}' \
    "$DIR" "$DIR" >"$DIR/phcfile.json"
expect_exit 0 --once --settings "$DIR/phcfile.json"

# A simulated register-pair domain binds its D1-D3 backend.
printf '{"segment_name":"/nexigen-chronod-cli-sim","history_path":"%s/sim.jsonl","domains":[{"name":"sim0","uuid":"y","access":"","mode":"register_pair","simulate":true}]}' \
    "$DIR" >"$DIR/sim.json"
expect_exit 0 --once --settings "$DIR/sim.json"

# A manual-pair domain has no vendor backend here and is reported, not fatal.
printf '{"segment_name":"/nexigen-chronod-cli-manual","history_path":"%s/manual.jsonl","domains":[{"name":"man0","uuid":"z","access":"","mode":"manual_pair"}]}' \
    "$DIR" >"$DIR/manual.json"
expect_exit 0 --once --settings "$DIR/manual.json"

# An unwritable history path and an uncreatable recording session are reported
# while the generation still publishes.
printf '{"segment_name":"/nexigen-chronod-cli-io","history_path":"/proc/nexigen-history.jsonl","record_session_path":"/proc/nexigen-chronod-session"}' \
    >"$DIR/io.json"
expect_exit 0 --once --settings "$DIR/io.json"

# A required main-thread specification that cannot be applied is fatal.
printf '{"segment_name":"/nexigen-chronod-cli-thread","history_path":"%s/thread.jsonl","main_thread":{"cpus":[999],"mode":"required"}}' \
    "$DIR" >"$DIR/thread.json"
expect_exit 1 --once --settings "$DIR/thread.json"

# A missing PHC device is reported and the generation still publishes degraded.
printf '{"segment_name":"/nexigen-chronod-cli-phc","history_path":"%s/phc.jsonl","domains":[{"name":"phc0","uuid":"x","access":"/dev/nexigen-nonexistent","mode":"phc"}]}' \
    "$DIR" >"$DIR/phc.json"
expect_exit 0 --once --settings "$DIR/phc.json" \
    --segment /nexigen-chronod-cli-override --history "$DIR/override.jsonl"

# A cross-timestamp PHC whose device cannot be opened is reported as unbounded.
printf '{"segment_name":"/nexigen-chronod-cli-phc-open","history_path":"%s/phc-open.jsonl","domains":[{"name":"phc0","uuid":"x","access":"/dev/nexigen-nonexistent","mode":"phc_cross_timestamp"}]}' \
    "$DIR" >"$DIR/phc-open.json"
expect_exit 0 --once --settings "$DIR/phc-open.json"
grep -q "cannot open /dev/nexigen-nonexistent" "$DIR/out"

if [ -n "$PROBE" ]; then
    timeout 10 "$PROBE" >"$DIR/out" 2>&1
    [ $? -eq 2 ] || { echo "probe without arguments must exit 2" >&2; exit 1; }
    timeout 10 "$PROBE" /nexigen-no-such-segment 0 >"$DIR/out" 2>&1
    [ $? -eq 2 ] || { echo "probe with zero timeout must exit 2" >&2; exit 1; }
    timeout 10 "$PROBE" /nexigen-no-such-segment 30 >"$DIR/out" 2>&1
    [ $? -eq 1 ] || { echo "probe on a missing segment must exit 1" >&2; exit 1; }
fi

echo "chronod cli checks passed"
