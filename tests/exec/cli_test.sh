#!/usr/bin/env bash
# nexigen-exec CLI smoke test: suite start, status (text + JSON), stop.
set -euo pipefail

BIN="${1:?usage: cli_test.sh <nexigen-exec>}"
BIN="$(realpath "$BIN")"
TEST_TMP="${NEXIGEN_TEST_TMPDIR:-/tmp/opencode}"
mkdir -p "$TEST_TMP"
ROOT="$(mktemp -d "$TEST_TMP/nexigen_cli_XXXXXX")"
ART="$(mktemp -d "$TEST_TMP/nexigen_cli_art_XXXXXX")"
MANIFEST="$ROOT/manifest.json"

cleanup() {
    "$BIN" stop --config "$MANIFEST" --grace 1 >/dev/null 2>&1 || true
    rm -rf "$ROOT" "$ART"
}
trap cleanup EXIT

cat > "$MANIFEST" <<EOF
{
  "version": 1,
  "suite_id": "cli",
  "run_id": "run-cli",
  "run_dir": "$ROOT",
  "artifacts_path": "$ART",
  "log_level": "info",
  "suite_restart_attempts": 0,
  "suite_restart_delay_s": 0,
  "function_groups": [
    {"name":"RootFG","states":["Off","Startup","Verify","Run","Shutdown","Restart"],"initial_state":"Startup"}
  ],
  "apps": [
    {
      "app": "cli_app",
      "instance": "1",
      "command": "/bin/sh",
      "function_group": "RootFG",
      "startup_configs": [
        {
          "state": "Startup",
          "args": ["-c", "echo cli-out; exec sleep 60"],
          "restart_attempts": 0,
          "restart_delay_s": 0
        }
      ],
      "impact_on_app_suite_operability": "not_impact"
    }
  ,{"app":"cli_recd","instance":"1","command":"/bin/true","type":"oneshot","reporting":false,"function_group":"RootFG","startup_configs":[{"state":"Startup","args":[],"restart_attempts":0,"restart_delay_s":0}],"impact_on_app_suite_operability":"not_impact"}]
,"recorder":{"process":"cli_recd"}}
EOF

"$BIN" start --config "$MANIFEST" | grep -q "started:"
EXECUTION_MANAGER_LOG="$ART/cli/execution_manager.jsonl"
for _ in {1..250}; do
    [ -f "$EXECUTION_MANAGER_LOG" ] && grep -q "event=suite_started" "$EXECUTION_MANAGER_LOG" && break
    sleep 0.02
done
grep -q "event=command" "$EXECUTION_MANAGER_LOG"
# @scenario exec/logging#Valid manifest selects the suite artifact directory
test -f "$EXECUTION_MANAGER_LOG"
# @scenario exec/logging#Successful suite start is recorded
grep -Fq "event=command command=start mode=suite target=$ROOT/.suite/cli result=ok" "$EXECUTION_MANAGER_LOG"
grep -q "event=suite_started" "$EXECUTION_MANAGER_LOG"
# A working-directory fallback for diagnostics when cwd was removed.
EXPECT_DELETED="$ROOT/deleted-cwd"
mkdir -p "$EXPECT_DELETED"
set +e
(cd "$EXPECT_DELETED" && rmdir "$EXPECT_DELETED" && "$BIN" start \
    --run-id cli-deleted --app del-app --instance 1 \
    --instance-dir "$ROOT/deleted-instance" -- /nonexistent/del-binary) \
    >"$ROOT/deleted.out" 2>&1
DELETED_STATUS=$?
set -e
if [ "$DELETED_STATUS" -eq 0 ]; then
    echo "deleted-cwd start unexpectedly succeeded" >&2
    exit 1
fi
"$BIN" --help | grep -q -- "--config"
"$BIN" status --config "$MANIFEST" | grep -q "suite: running"
"$BIN" status --config "$MANIFEST" --json | grep -q '"state": "running"'
# @scenario exec/logging#Stop and status are recorded
grep -Fq "event=command command=status mode=suite target=$ROOT/.suite/cli result=ok detail=state=running" "$EXECUTION_MANAGER_LOG"
CONFIG_STATUS="$("$BIN" status --config "$MANIFEST")"
JSON_STATUS="$("$BIN" status --config "$MANIFEST" --json)"
# @scenario exec/app-suite#JSON output matches text output
grep -Fq "cli_app/1: running attempt=1 artifact=$ART/cli/cli_app/1/attempt-0001" <<<"$CONFIG_STATUS"
grep -Fq '"app": "cli_app"' <<<"$JSON_STATUS"
grep -Fq '"attempt": 1' <<<"$JSON_STATUS"
grep -Fq '"artifact_dir": "'"$ART"'/cli/cli_app/1/attempt-0001"' <<<"$JSON_STATUS"
DIR_STATUS="$("$BIN" status --suite-dir "$ROOT/.suite/cli")"
# @scenario exec/app-suite#Status is independent of the query route
[ "$CONFIG_STATUS" = "$DIR_STATUS" ]
# A read-only suite directory rejects the stop request cleanly.
chmod 0500 "$ROOT/.suite/cli"
set +e
"$BIN" stop --suite-dir "$ROOT/.suite/cli" >"$ROOT/readonly-stop.out" 2>&1
READONLY_STATUS=$?
set -e
chmod 0700 "$ROOT/.suite/cli"
if [ "$READONLY_STATUS" -ne 1 ] || ! grep -q "suite stop failed" "$ROOT/readonly-stop.out"; then
    echo "read-only suite stop did not fail as expected" >&2
    cat "$ROOT/readonly-stop.out" >&2
    exit 1
fi
# An unwritable logging target falls back from a non-writable cwd and warns.
BAD_ART_MANIFEST="$ROOT/bad-art.json"
sed -e 's/"suite_id": "cli"/"suite_id": "badart"/' \
    -e 's/"run_id": "run-cli"/"run_id": "run-badart"/' \
    -e "s|\"artifacts_path\": \"$ART\"|\"artifacts_path\": \"/proc/nexigen-cli-art\"|" \
    -e 's|exec sleep 60|/bin/true|' "$MANIFEST" > "$BAD_ART_MANIFEST"
set +e
(cd /proc && "$BIN" start --config "$BAD_ART_MANIFEST") >"$ROOT/badart.out" 2>&1
BADART_STATUS=$?
set -e
# @scenario exec/logging#Both locations fail without changing outcome
if [ "$BADART_STATUS" -ne 0 ]; then
    echo "start with fallback logging unexpectedly failed" >&2
    cat "$ROOT/badart.out" >&2
    exit 1
fi
grep -q "event=logging_unavailable" "$ROOT/badart.out"
(cd /proc && "$BIN" stop --config "$BAD_ART_MANIFEST" --grace 1 >/dev/null 2>&1) || true
"$BIN" stop --config "$MANIFEST" --grace 2 | grep -q "stopped:"
grep -q "event=suite_stopped" "$EXECUTION_MANAGER_LOG"
grep -Fq "event=command command=stop mode=suite target=$ROOT/.suite/cli result=ok" "$EXECUTION_MANAGER_LOG"
"$BIN" status --config "$MANIFEST" | grep -q "suite: stopped"
"$BIN" stop --config "$MANIFEST" --grace 0 | grep -q "stopped:"

# Another process can inspect and stop a suite using only its suite directory.
PROCDIR_ROOT="$ROOT/procdir-run"
mkdir -p "$PROCDIR_ROOT"
PROCDIR_MANIFEST="$ROOT/procdir-manifest.json"
cat >"$PROCDIR_MANIFEST" <<EOF
{"version":1,"suite_id":"procdir","run_id":"r","run_dir":"$PROCDIR_ROOT",
 "artifacts_path":"$ART","log_level":"info","suite_restart_attempts":0,
 "suite_restart_delay_s":0,
 "function_groups":[{"name":"RootFG","states":["Off","Startup","Verify","Run","Shutdown","Restart"],"initial_state":"Startup"}],
 "apps":[{"app":"proc_app","instance":"1","command":"/bin/sh","function_group":"RootFG",
          "startup_configs":[{"state":"Startup","args":["-c","exec sleep 60"],
                              "restart_attempts":0,"restart_delay_s":0}],
          "impact_on_app_suite_operability":"not_impact"},{"app":"cli_recd","instance":"1","command":"/bin/true","type":"oneshot","reporting":false,"function_group":"RootFG","startup_configs":[{"state":"Startup","args":[],"restart_attempts":0,"restart_delay_s":0}],"impact_on_app_suite_operability":"not_impact"}],"recorder":{"process":"cli_recd"}}
EOF
"$BIN" start --config "$PROCDIR_MANIFEST" | grep -q "started:"
PROCDIR_SUITE="$PROCDIR_ROOT/.suite/procdir"
# @scenario exec/app-suite#Another process can operate from the suite directory
"$BIN" status --suite-dir "$PROCDIR_SUITE" | grep -q "suite: running"
"$BIN" stop --suite-dir "$PROCDIR_SUITE" --grace 1 | grep -q "stopped:"
"$BIN" status --suite-dir "$PROCDIR_SUITE" | grep -q "suite: stopped"
PROCDIR_LOG="$ART/procdir/execution_manager.jsonl"
# @scenario exec/logging#Suite directory selects the recorded artifact path
grep -Fq "event=command command=status mode=suite target=$PROCDIR_SUITE result=ok detail=state=running" "$PROCDIR_LOG"
grep -Fq "event=command command=stop mode=suite target=$PROCDIR_SUITE result=ok" "$PROCDIR_LOG"

# An invalid manifest still logs through the working-directory fallback.
mkdir -p "$ROOT/fallback_cwd"
printf '{bad json' > "$ROOT/bad.json"
if (cd "$ROOT/fallback_cwd" && "$BIN" start --config "$ROOT/bad.json"); then
    echo "invalid manifest unexpectedly succeeded" >&2
    exit 1
fi
# @scenario exec/logging#Missing manifest uses the working-directory fallback
grep -q "event=command" "$ROOT/fallback_cwd/.nexigen-exec/execution_manager.jsonl"

# Failed exec is reported visibly (change fix-p0-critical-defects): the CLI
# exits nonzero printing `start failed` on stderr, and no resource.json /
# exit.json is published for the failed start (spec execution_manager/process-supervision
# "A failed exec fails the start visibly").
FAIL_DIR="$ROOT/failedstart"
# @scenario exec/process-supervision#Nonexistent binary fails visibly without resource.json
if "$BIN" start --run-id run-fail --app fail_app --instance 1 \
        --run-dir "$FAIL_DIR" -- /nonexistent/nexigen/definitely-missing \
        >"$ROOT/fail.out" 2>"$ROOT/fail.err"; then
    echo "start of a missing binary unexpectedly succeeded" >&2
    exit 1
fi
# @scenario exec/process-supervision#Redirected streams do not hide the failure
grep -q "start failed" "$ROOT/fail.err"
if [ -f "$FAIL_DIR/fail_app/1/stderr.log" ] && \
        grep -q "start failed" "$FAIL_DIR/fail_app/1/stderr.log"; then
    echo "start failure diagnostic came from the redirected child stream" >&2
    exit 1
fi
[ ! -e "$FAIL_DIR/fail_app/1/resource.json" ]
[ ! -e "$FAIL_DIR/fail_app/1/exit.json" ]

# ARXML manifest source (change p3-arxml-manifest-accessor): the same CLI
# accepts the documented execution-manifest profile.
ARXML_ROOT="$(mktemp -d "$TEST_TMP/nexigen_cli_arxml_XXXXXX")"
ARXML_ART="$(mktemp -d "$TEST_TMP/nexigen_cli_arxml_art_XXXXXX")"
ARXML_MANIFEST="$ARXML_ROOT/manifest.arxml"
ARXML_MACHINE="$ARXML_ROOT/machine.arxml"
cat > "$ARXML_MANIFEST" <<EOF
<?xml version="1.0"?>
<SUITE-MANIFEST>
  <VERSION>1</VERSION>
  <SUITE-ID>cli-arxml</SUITE-ID>
  <RUN-ID>run-cli-arxml</RUN-ID>
  <RUN-DIR>$ARXML_ROOT</RUN-DIR>
  <ARTIFACTS-PATH>$ARXML_ART</ARTIFACTS-PATH>
  <FUNCTION-GROUPS>
    <FUNCTION-GROUP>
      <NAME>RootFG</NAME>
      <STATES><STATE>Off</STATE><STATE>Startup</STATE><STATE>Verify</STATE><STATE>Run</STATE><STATE>Shutdown</STATE><STATE>Restart</STATE></STATES>
      <INITIAL-STATE>Startup</INITIAL-STATE>
    </FUNCTION-GROUP>
  </FUNCTION-GROUPS>
  <APPLICATIONS>
    <APPLICATION>
      <APP>arxml_app</APP>
      <INSTANCE>1</INSTANCE>
      <COMMAND>/bin/sh</COMMAND>
      <FUNCTION-GROUP>RootFG</FUNCTION-GROUP>
      <IMPACT-ON-APP-SUITE-OPERABILITY>not_impact</IMPACT-ON-APP-SUITE-OPERABILITY>
      <STARTUP-CONFIGS>
        <STARTUP-CONFIG>
          <STATE>Startup</STATE>
          <ARGS><ARG>-c</ARG><ARG>exec sleep 60</ARG></ARGS>
        </STARTUP-CONFIG>
      </STARTUP-CONFIGS>
    </APPLICATION>
    <APPLICATION>
      <APP>cli_recd</APP>
      <INSTANCE>1</INSTANCE>
      <COMMAND>/bin/true</COMMAND>
      <FUNCTION-GROUP>RootFG</FUNCTION-GROUP>
      <IMPACT-ON-APP-SUITE-OPERABILITY>not_impact</IMPACT-ON-APP-SUITE-OPERABILITY>
      <REPORTING>false</REPORTING>
      <TYPE>oneshot</TYPE>
      <STARTUP-CONFIGS>
        <STARTUP-CONFIG>
          <STATE>Startup</STATE>
        </STARTUP-CONFIG>
      </STARTUP-CONFIGS>
    </APPLICATION>
  </APPLICATIONS>
  <RECORDER><PROCESS>cli_recd</PROCESS></RECORDER>
</SUITE-MANIFEST>
EOF
cat > "$ARXML_MACHINE" <<EOF
<?xml version="1.0"?>
<MACHINE-MANIFEST>
  <MACHINES>
    <MACHINE>
      <NAME>Host</NAME>
      <FUNCTION-GROUPS>
        <FUNCTION-GROUP>
          <NAME>RootFG</NAME>
          <ID>FG_Cli</ID>
          <STATES><STATE>Off</STATE><STATE>Startup</STATE><STATE>Verify</STATE><STATE>Run</STATE><STATE>Shutdown</STATE><STATE>Restart</STATE></STATES>
        </FUNCTION-GROUP>
      </FUNCTION-GROUPS>
      <PROCESSES>
        <PROCESS>
          <NAME>arxml_app</NAME>
          <EXECUTABLE>/bin/sh</EXECUTABLE>
          <FUNCTION-GROUP-REF>/Host/FunctionGroups/FG_Cli</FUNCTION-GROUP-REF>
        </PROCESS>
        <PROCESS>
          <NAME>cli_recd</NAME>
          <EXECUTABLE>/bin/true</EXECUTABLE>
          <FUNCTION-GROUP-REF>/Host/FunctionGroups/FG_Cli</FUNCTION-GROUP-REF>
        </PROCESS>
      </PROCESSES>
    </MACHINE>
  </MACHINES>
</MACHINE-MANIFEST>
EOF
# @scenario exec/app-suite#Matching machine starts
# @scenario exec/manifest-accessor#CLI accepts either format
"$BIN" start --config "$ARXML_MANIFEST" --machine "$ARXML_MACHINE" | grep -q "started:"
"$BIN" status --config "$ARXML_MANIFEST" | grep -q "suite: running"
[ -d "$ARXML_ART/cli-arxml/arxml_app/1/attempt-0001" ]
"$BIN" stop --config "$ARXML_MANIFEST" --grace 1 | grep -q "stopped:"

# --- argument and manifest error contract (change raise-aggregate-coverage) ---
expect_exit() {
    local want="$1"
    shift
    set +e
    "$BIN" "$@" >/dev/null 2>&1
    local got=$?
    set -e
    if [ "$got" -ne "$want" ]; then
        echo "expected exit $want, got $got: nexigen-exec $*" >&2
        exit 1
    fi
}

expect_exit 2 start
expect_exit 2 start --config "$MANIFEST" -- /bin/true
expect_exit 2 start --unknown
expect_exit 2 start --timeout
expect_exit 2 start --config
expect_exit 2 start --manifest-sha256
expect_exit 2 start --machine
expect_exit 2 start --log-level
expect_exit 2 stop
expect_exit 2
expect_exit 2 start --timeout
expect_exit 2 start --config
expect_exit 2 start --manifest-sha256
expect_exit 2 start --machine
expect_exit 2 start --log-level
expect_exit 2 stop
expect_exit 2 not-a-number -- /bin/true
expect_exit 2 start --timeout
expect_exit 2 start --config
expect_exit 2 start --manifest-sha256
expect_exit 2 start --machine
expect_exit 2 start --log-level
expect_exit 2 stop
expect_exit 2 999999999999999999999999 -- /bin/true
expect_exit 2 start --timeout 999999999999999999999999 -- /bin/true
expect_exit 2 start --run-id
expect_exit 2 start --app
expect_exit 2 start --instance
expect_exit 2 start --run-dir
expect_exit 2 start --instance-dir
expect_exit 2 start --manifest-sha256
expect_exit 2 stop
expect_exit 2 stop --grace
expect_exit 2 stop --grace ""
expect_exit 2 stop --grace not-a-number
expect_exit 2 stop --config "$MANIFEST" --suite-dir "$ROOT/.suite/cli"
expect_exit 2 stop --unknown "$ROOT"
expect_exit 2 status
expect_exit 2 status --json
expect_exit 2 status --config "$MANIFEST" --suite-dir "$ROOT/.suite/cli"
expect_exit 2 status --config
expect_exit 2 status --suite-dir
expect_exit 2 status --unknown "$ROOT"
expect_exit 1 start --app Derived --instance 1 -- /bin/true
expect_exit 1 start --config "$ROOT/absent-manifest.json"
expect_exit 1 start --config "$MANIFEST" --machine "$ROOT/absent-machine.json"
expect_exit 1 stop "$ROOT/absent-instance"
expect_exit 0 status "$ROOT/absent-instance"
expect_exit 1 stop --suite-dir "$ROOT/absent-suite"
expect_exit 0 status --suite-dir "$ROOT/absent-suite"

# Help/unknown/arity for every subcommand.
expect_exit 0 start --help
expect_exit 0 stop --help
expect_exit 0 status --help
expect_exit 2 stop --bogus "$ROOT"
expect_exit 2 status --bogus "$ROOT"
expect_exit 2 stop "$ROOT" extra
expect_exit 2 status "$ROOT" extra
expect_exit 2 bogus

# A positional command without the `--` separator is accepted.
POSITIONAL_INSTANCE="$ROOT/instance-positional/1"
"$BIN" start --run-id cli-positional --app pos-app --instance 1 \
    --instance-dir "$POSITIONAL_INSTANCE" /bin/true >/dev/null
"$BIN" stop "$POSITIONAL_INSTANCE" --grace 1 >/dev/null

# A machine that does not match the suite is rejected before start.
expect_exit 1 start --config "$MANIFEST" --machine "$ARXML_MACHINE"
MISMATCH_ROOT="$ROOT/mismatch-run"
MISMATCH_MANIFEST="$ROOT/mismatch-manifest.json"
cat >"$MISMATCH_MANIFEST" <<EOF
{"version":1,"suite_id":"mismatch","run_id":"r","run_dir":"$MISMATCH_ROOT",
 "artifacts_path":"$ART","log_level":"info","suite_restart_attempts":0,
 "suite_restart_delay_s":0,
 "function_groups":[{"name":"RootFG","states":["Off","Startup","Verify","Run","Shutdown","Restart"],"initial_state":"Startup"}],
 "apps":[{"app":"mismatch_app","instance":"1","command":"/bin/true","function_group":"RootFG",
          "startup_configs":[{"state":"Startup","args":[],"restart_attempts":0,
                              "restart_delay_s":0}],
          "impact_on_app_suite_operability":"not_impact"},{"app":"cli_recd","instance":"1","command":"/bin/true","type":"oneshot","reporting":false,"function_group":"RootFG","startup_configs":[{"state":"Startup","args":[],"restart_attempts":0,"restart_delay_s":0}],"impact_on_app_suite_operability":"not_impact"}],"recorder":{"process":"cli_recd"}}
EOF
# @scenario exec/app-suite#Mismatch refuses startup
if "$BIN" start --config "$MISMATCH_MANIFEST" --machine "$ARXML_MACHINE" \
        >"$ROOT/mismatch.out" 2>&1; then
    echo "mismatched machine unexpectedly started" >&2
    exit 1
fi
[ ! -e "$MISMATCH_ROOT/.suite" ]
expect_exit 1 stop --config "$ROOT/absent-manifest.json"
expect_exit 1 status --config "$ROOT/absent-manifest.json"

# Single-instance lifecycle with an explicit instance directory.
INSTANCE_DIR="$ROOT/instance-app/1"
"$BIN" start --run-id cli-run --app instance-app --instance 1 \
    --instance-dir "$INSTANCE_DIR" -- /bin/sh -c "exec sleep 30" >/dev/null
"$BIN" status "$INSTANCE_DIR" | grep -q "running"
"$BIN" stop "$INSTANCE_DIR" --grace 1 >/dev/null
"$BIN" status "$INSTANCE_DIR" | grep -q "stopped"

SINGLE_CWD="$ROOT/single-cwd"
mkdir -p "$SINGLE_CWD"

# A standalone single-instance start needs no manifest or run scope.
STANDALONE_INSTANCE="$ROOT/standalone-instance/1"
(cd "$SINGLE_CWD" && env -u NEXIGEN_RUN_ID "$BIN" start --app standalone-app --instance 1 \
    --instance-dir "$STANDALONE_INSTANCE" -- /bin/sh -c \
    'test -z "${NEXIGEN_RUN_ID-}" || exit 1; exec sleep 30' >/dev/null)
# @scenario exec/app-suite#Standalone single-instance command keeps explicit names
"$BIN" status "$STANDALONE_INSTANCE" | grep -q "running"
"$BIN" stop "$STANDALONE_INSTANCE" --grace 1 >/dev/null
rm -rf "$STANDALONE_INSTANCE"

# A single-instance start records its outcome in the working-directory fallback.
SINGLE_INSTANCE="$ROOT/single-instance/1"
(cd "$SINGLE_CWD" && "$BIN" start --run-id cli-single --app single-app --instance 1 \
    --instance-dir "$SINGLE_INSTANCE" -- /bin/sh -c "exec sleep 30" >/dev/null)
# @scenario exec/logging#Successful single-instance start is recorded
grep -Fq "event=command command=start mode=single target=$SINGLE_INSTANCE result=ok" "$SINGLE_CWD/.nexigen-exec/execution_manager.jsonl"
(cd "$SINGLE_CWD" && "$BIN" stop "$SINGLE_INSTANCE" --grace 1 >/dev/null)

# A failing command records the error and its reason in the fallback log.
FAIL_CWD="$ROOT/fail-cwd"
mkdir -p "$FAIL_CWD"
set +e
(cd "$FAIL_CWD" && "$BIN" start --config "$ROOT/absent-manifest.json") >"$ROOT/cmd-fail.out" 2>&1
CMD_FAIL_CODE=$?
set -e
[ "$CMD_FAIL_CODE" -eq 1 ]
# @scenario exec/logging#Command failure is recorded
grep -Fq "event=command command=start mode=suite target=$ROOT/absent-manifest.json result=error detail=InvalidArgument" "$FAIL_CWD/.nexigen-exec/execution_manager.jsonl"

# Unreadable suite metadata falls back to the working directory for logging.
MISSING_SUITE="$ROOT/unreadable-suite"
mkdir -p "$MISSING_SUITE"
MISSING_CWD="$ROOT/missing-suite-cwd"
mkdir -p "$MISSING_CWD"
set +e
(cd "$MISSING_CWD" && "$BIN" stop --suite-dir "$MISSING_SUITE") >"$ROOT/missing-suite.out" 2>&1
MISSING_SUITE_CODE=$?
set -e
[ "$MISSING_SUITE_CODE" -eq 1 ]
# @scenario exec/logging#Unreadable suite metadata uses the fallback
grep -Fq "event=command command=stop mode=suite target=$MISSING_SUITE result=error detail=suite metadata unreadable" "$MISSING_CWD/.nexigen-exec/execution_manager.jsonl"

# A suite whose application cannot be launched reports the app failure while
# the suite stays running (impact=not_impact).
FAIL_MANIFEST="$ROOT/fail-manifest.json"
cat >"$FAIL_MANIFEST" <<EOF
{
  "version": 1,
  "suite_id": "fail",
  "run_id": "run-fail",
  "run_dir": "$ROOT",
  "artifacts_path": "$ART",
  "log_level": "info",
  "suite_restart_attempts": 0,
  "suite_restart_delay_s": 0,
  "function_groups": [
    {"name":"RootFG","states":["Off","Startup","Verify","Run","Shutdown","Restart"],"initial_state":"Startup"}
  ],
  "apps": [
    {
      "app": "bad_app",
      "instance": "1",
      "command": "/nonexistent/nexigen/cli-app",
      "function_group": "RootFG",
      "startup_configs": [
        { "state": "Startup", "args": [], "restart_attempts": 0, "restart_delay_s": 0 }
      ],
      "impact_on_app_suite_operability": "not_impact"
    }
  ,{"app":"cli_recd","instance":"1","command":"/bin/true","type":"oneshot","reporting":false,"function_group":"RootFG","startup_configs":[{"state":"Startup","args":[],"restart_attempts":0,"restart_delay_s":0}],"impact_on_app_suite_operability":"not_impact"}]
,"recorder":{"process":"cli_recd"}}
EOF
# @scenario exec/app-suite#A per-application launch failure does not fail start
"$BIN" start --config "$FAIL_MANIFEST" | grep -q "started:"
if ! "$BIN" status --config "$FAIL_MANIFEST" | grep -q "bad_app/1: failed"; then
    echo "failed application was not reported by status" >&2
    "$BIN" status --config "$FAIL_MANIFEST" >&2
    exit 1
fi
"$BIN" stop --config "$FAIL_MANIFEST" --grace 1 | grep -q "stopped:"

# Restart retries, dependency failures and whole-suite failure impact.
RESTART_MANIFEST="$ROOT/restart-manifest.json"
cat >"$RESTART_MANIFEST" <<EOF
{"version":1,"suite_id":"restart","run_id":"r","run_dir":"$ROOT",
 "artifacts_path":"$ART","log_level":"info","suite_restart_attempts":0,
 "suite_restart_delay_s":0,
 "function_groups":[{"name":"RootFG","states":["Off","Startup","Verify","Run","Shutdown","Restart"],"initial_state":"Startup"}],
 "apps":[{"app":"r_app","instance":"1","command":"/bin/false","function_group":"RootFG",
          "startup_configs":[{"state":"Startup","args":[],"restart_attempts":1,
                              "restart_delay_s":0}],
          "impact_on_app_suite_operability":"not_impact"},{"app":"cli_recd","instance":"1","command":"/bin/true","type":"oneshot","reporting":false,"function_group":"RootFG","startup_configs":[{"state":"Startup","args":[],"restart_attempts":0,"restart_delay_s":0}],"impact_on_app_suite_operability":"not_impact"}],"recorder":{"process":"cli_recd"}}
EOF
"$BIN" start --config "$RESTART_MANIFEST" | grep -q "started:"
for _ in {1..250}; do
    "$BIN" status --config "$RESTART_MANIFEST" | grep -q "failed attempt=2" && break
    sleep 0.02
done
"$BIN" status --config "$RESTART_MANIFEST" | grep -q "failed attempt=2"
"$BIN" stop --config "$RESTART_MANIFEST" --grace 1 >/dev/null

DEPENDENCY_MANIFEST="$ROOT/dependency-manifest.json"
cat >"$DEPENDENCY_MANIFEST" <<EOF
{"version":1,"suite_id":"dep","run_id":"r","run_dir":"$ROOT",
 "artifacts_path":"$ART","log_level":"info","suite_restart_attempts":0,
 "suite_restart_delay_s":0,
 "function_groups":[{"name":"RootFG","states":["Off","Startup","Verify","Run","Shutdown","Restart"],"initial_state":"Startup"}],
 "apps":[
  {"app":"dep_a","instance":"1","command":"/bin/false","function_group":"RootFG",
   "startup_configs":[{"state":"Startup","args":[],"restart_attempts":0,
                       "restart_delay_s":0}],
   "impact_on_app_suite_operability":"not_impact"},
  {"app":"dep_b","instance":"1","command":"/bin/true","function_group":"RootFG",
   "startup_configs":[{"state":"Startup","args":[],"restart_attempts":0,
                       "restart_delay_s":0,
                       "dependencies":[{"process":"dep_a","state":"Terminated"}]}],
   "impact_on_app_suite_operability":"not_impact"},{"app":"cli_recd","instance":"1","command":"/bin/true","type":"oneshot","reporting":false,"function_group":"RootFG","startup_configs":[{"state":"Startup","args":[],"restart_attempts":0,"restart_delay_s":0}],"impact_on_app_suite_operability":"not_impact"}],"recorder":{"process":"cli_recd"}}
EOF
"$BIN" start --config "$DEPENDENCY_MANIFEST" | grep -q "started:"
for _ in {1..250}; do
    "$BIN" status --config "$DEPENDENCY_MANIFEST" | grep -q "dep_a/1: failed" && break
    sleep 0.02
done
"$BIN" status --config "$DEPENDENCY_MANIFEST" | grep -q "dep_a/1: failed"
"$BIN" stop --config "$DEPENDENCY_MANIFEST" --grace 1 >/dev/null

FAILURE_MANIFEST="$ROOT/failure-manifest.json"
cat >"$FAILURE_MANIFEST" <<EOF
{"version":1,"suite_id":"fail2","run_id":"r","run_dir":"$ROOT",
 "artifacts_path":"$ART","log_level":"info","suite_restart_attempts":1,
 "suite_restart_delay_s":0,
 "function_groups":[{"name":"RootFG","states":["Off","Startup","Verify","Run","Shutdown","Restart"],"initial_state":"Startup"}],
 "apps":[{"app":"f_app","instance":"1","command":"/bin/false","function_group":"RootFG",
          "startup_configs":[{"state":"Startup","args":[],"restart_attempts":0,
                              "restart_delay_s":0}],
          "impact_on_app_suite_operability":"failure"},{"app":"cli_recd","instance":"1","command":"/bin/true","type":"oneshot","reporting":false,"function_group":"RootFG","startup_configs":[{"state":"Startup","args":[],"restart_attempts":0,"restart_delay_s":0}],"impact_on_app_suite_operability":"not_impact"}],"recorder":{"process":"cli_recd"}}
EOF
"$BIN" start --config "$FAILURE_MANIFEST" | grep -q "started:"
for _ in {1..250}; do
    "$BIN" status --config "$FAILURE_MANIFEST" | grep -q "suite: failed" && break
    sleep 0.02
done
"$BIN" status --config "$FAILURE_MANIFEST" | grep -q "suite: failed"
"$BIN" stop --config "$FAILURE_MANIFEST" --grace 1 >/dev/null

# Idle-timeout supervision: the detached supervisor force-stops a long-running
# child once the configured timeout elapses and records the attribution.
TIMEOUT_INSTANCE="$ROOT/instance-timeout/1"
"$BIN" start --run-id cli-timeout --app timeout-app --instance 1 \
    --instance-dir "$TIMEOUT_INSTANCE" --timeout 1 -- /bin/sh -c "exec sleep 30" >/dev/null
for _ in {1..500}; do
    [ -f "$TIMEOUT_INSTANCE/exit.json" ] && break
    sleep 0.02
done
grep -q '"execution_manager"' "$TIMEOUT_INSTANCE/exit.json"
"$BIN" status "$TIMEOUT_INSTANCE" | grep -q "stopped"

# A child that exits before its deadline exercises the polling completion
# branch; a child that ignores SIGTERM exercises the forced-kill fallback.
FAST_INSTANCE="$ROOT/instance-fast/1"
"$BIN" start --run-id cli-fast --app fast-app --instance 1 \
    --instance-dir "$FAST_INSTANCE" --timeout 5 -- /bin/sh -c "exit 0" >/dev/null
for _ in {1..500}; do
    [ -f "$FAST_INSTANCE/exit.json" ] && break
    sleep 0.02
done
"$BIN" status "$FAST_INSTANCE" | grep -q "exited"
# @scenario exec/process-supervision#Child exits before deadline
grep -q '"exit_code": 0' "$FAST_INSTANCE/exit.json"
grep -q '"signal": null' "$FAST_INSTANCE/exit.json"
grep -q '"terminated_by": "self"' "$FAST_INSTANCE/exit.json"

STUBBORN_INSTANCE="$ROOT/instance-stubborn/1"
"$BIN" start --run-id cli-stubborn --app stubborn-app --instance 1 \
    --instance-dir "$STUBBORN_INSTANCE" --timeout 1 -- /bin/sh -c "trap '' TERM; sleep 30" >/dev/null
for _ in {1..750}; do
    [ -f "$STUBBORN_INSTANCE/exit.json" ] && break
    sleep 0.02
done
grep -q '"execution_manager"' "$STUBBORN_INSTANCE/exit.json"
"$BIN" status "$STUBBORN_INSTANCE" | grep -q "stopped"

# A daemon that terminates on a signal and a oneshot that exits cleanly take
# the two abnormal/normal exit-classification branches.
SIGNAL_MANIFEST="$ROOT/signal-manifest.json"
cat >"$SIGNAL_MANIFEST" <<EOF
{"version":1,"suite_id":"signal","run_id":"r","run_dir":"$ROOT",
 "artifacts_path":"$ART","log_level":"info","suite_restart_attempts":0,
 "suite_restart_delay_s":0,
 "function_groups":[{"name":"RootFG","states":["Off","Startup","Verify","Run","Shutdown","Restart"],"initial_state":"Startup"}],
 "apps":[{"app":"sig_app","instance":"1","command":"/bin/sh","function_group":"RootFG",
          "reporting":false,
          "startup_configs":[{"state":"Startup","args":["-c","kill -TERM \$\$"],
                              "restart_attempts":0,"restart_delay_s":0}],
          "impact_on_app_suite_operability":"not_impact"},{"app":"cli_recd","instance":"1","command":"/bin/true","type":"oneshot","reporting":false,"function_group":"RootFG","startup_configs":[{"state":"Startup","args":[],"restart_attempts":0,"restart_delay_s":0}],"impact_on_app_suite_operability":"not_impact"}],"recorder":{"process":"cli_recd"}}
EOF
"$BIN" start --config "$SIGNAL_MANIFEST" | grep -q "started:"
for _ in {1..250}; do
    "$BIN" status --config "$SIGNAL_MANIFEST" | grep -q "sig_app/1: failed" && break
    sleep 0.02
done
"$BIN" status --config "$SIGNAL_MANIFEST" | grep -q "sig_app/1: failed"
"$BIN" stop --config "$SIGNAL_MANIFEST" --grace 1 >/dev/null

ONESHOT_MANIFEST="$ROOT/oneshot-manifest.json"
cat >"$ONESHOT_MANIFEST" <<EOF
{"version":1,"suite_id":"oneshot","run_id":"r","run_dir":"$ROOT",
 "artifacts_path":"$ART","log_level":"info","suite_restart_attempts":0,
 "suite_restart_delay_s":0,
 "function_groups":[{"name":"RootFG","states":["Off","Startup","Verify","Run","Shutdown","Restart"],"initial_state":"Startup"}],
 "apps":[{"app":"one_app","instance":"1","command":"/bin/true","type":"oneshot",
          "reporting":false,"function_group":"RootFG",
          "startup_configs":[{"state":"Startup","args":[],"restart_attempts":0,
                              "restart_delay_s":0}],
          "impact_on_app_suite_operability":"not_impact"},{"app":"cli_recd","instance":"1","command":"/bin/true","type":"oneshot","reporting":false,"function_group":"RootFG","startup_configs":[{"state":"Startup","args":[],"restart_attempts":0,"restart_delay_s":0}],"impact_on_app_suite_operability":"not_impact"}],"recorder":{"process":"cli_recd"}}
EOF
"$BIN" start --config "$ONESHOT_MANIFEST" | grep -q "started:"
for _ in {1..250}; do
    "$BIN" status --config "$ONESHOT_MANIFEST" | grep -q "one_app/1: exited" && break
    sleep 0.02
done
"$BIN" status --config "$ONESHOT_MANIFEST" | grep -q "one_app/1: exited"
"$BIN" stop --config "$ONESHOT_MANIFEST" --grace 1 >/dev/null

# The supervisor refuses to run when its control thread spec cannot be applied
# (Required + offline CPU) or when a declared settings digest does not match.
CTRL_MANIFEST="$ROOT/control-thread-manifest.json"
cat >"$CTRL_MANIFEST" <<EOF
{"version":1,"suite_id":"ctrl","run_id":"r","run_dir":"$ROOT",
 "artifacts_path":"$ART","log_level":"info",
 "execution_manager_control_thread":{"name":"em","cpus":[1000],"mode":"required"},
 "function_groups":[{"name":"RootFG","states":["Off","Startup","Verify","Run","Shutdown","Restart"],"initial_state":"Startup"}],
 "apps":[{"app":"ctrl_app","instance":"1","command":"/bin/true","type":"oneshot",
          "reporting":false,"function_group":"RootFG",
          "startup_configs":[{"state":"Startup","args":[],"restart_attempts":0,
                              "restart_delay_s":0}],
          "impact_on_app_suite_operability":"not_impact"},{"app":"cli_recd","instance":"1","command":"/bin/true","type":"oneshot","reporting":false,"function_group":"RootFG","startup_configs":[{"state":"Startup","args":[],"restart_attempts":0,"restart_delay_s":0}],"impact_on_app_suite_operability":"not_impact"}],"recorder":{"process":"cli_recd"}}
EOF
set +e
"$BIN" start --config "$CTRL_MANIFEST" >"$ROOT/ctrl.out" 2>&1
CTRL_CODE=$?
set -e
[ "$CTRL_CODE" -ne 0 ]

DIGEST_SOURCE="$ROOT/digest-source.json"
printf '{}' >"$DIGEST_SOURCE"
DIGEST_MANIFEST="$ROOT/digest-manifest.json"
cat >"$DIGEST_MANIFEST" <<EOF
{"version":1,"suite_id":"digest","run_id":"r","run_dir":"$ROOT",
 "artifacts_path":"$ART","log_level":"info",
 "settings_digests":[{"path":"$DIGEST_SOURCE","sha256":"$(printf '0%.0s' {1..64})"}],
 "function_groups":[{"name":"RootFG","states":["Off","Startup","Verify","Run","Shutdown","Restart"],"initial_state":"Startup"}],
 "apps":[{"app":"digest_app","instance":"1","command":"/bin/true","type":"oneshot",
          "reporting":false,"function_group":"RootFG",
          "startup_configs":[{"state":"Startup","args":[],"restart_attempts":0,
                              "restart_delay_s":0}],
          "impact_on_app_suite_operability":"not_impact"},{"app":"cli_recd","instance":"1","command":"/bin/true","type":"oneshot","reporting":false,"function_group":"RootFG","startup_configs":[{"state":"Startup","args":[],"restart_attempts":0,"restart_delay_s":0}],"impact_on_app_suite_operability":"not_impact"}],"recorder":{"process":"cli_recd"}}
EOF
set +e
"$BIN" start --config "$DIGEST_MANIFEST" >"$ROOT/digest.out" 2>&1
DIGEST_CODE=$?
set -e
[ "$DIGEST_CODE" -ne 0 ]
grep -q "suite start failed" "$ROOT/digest.out"

# Missing values for every value option.
expect_exit 2 start --timeout 999999999999999999999999 -- /bin/true
expect_exit 2 start --run-id
expect_exit 2 start --app
expect_exit 2 start --instance
expect_exit 2 start --run-dir
expect_exit 2 start --instance-dir
expect_exit 2 start --timeout
expect_exit 2 start --config
expect_exit 2 start --manifest-sha256
expect_exit 2 start --machine
expect_exit 2 start --log-level
expect_exit 2 stop
expect_exit 2
expect_exit 2 stop --grace
expect_exit 2 stop --config
expect_exit 2 stop --suite-dir
expect_exit 2 status --config
expect_exit 2 status --suite-dir

# Suite options conflict with each other and with an instance directory.
expect_exit 2 start --config "$MANIFEST" --suite-dir "$ROOT"
expect_exit 2 stop --config "$MANIFEST" --suite-dir "$ROOT"
expect_exit 2 stop --config "$MANIFEST" "$ROOT/conflict"
expect_exit 2 bogus

# A positional command without the `--` separator is accepted.
POSITIONAL_INSTANCE="$ROOT/instance-positional/1"
"$BIN" start --run-id cli-positional --app pos-app --instance 1 \
    --instance-dir "$POSITIONAL_INSTANCE" /bin/true >/dev/null
"$BIN" stop "$POSITIONAL_INSTANCE" --grace 1 >/dev/null

# An unreadable suite target fails the stop/status commands.
expect_exit 1 stop --suite-dir "$ROOT/no-such-suite"
expect_exit 0 status --suite-dir "$ROOT/no-such-suite"
expect_exit 1 status ""

# Invalid logging settings fall back to defaults with a warning, for both the
# manifest path and the suite-directory path.
mkdir -p "$ROOT/badsettings"
printf '{bad json' >"$ROOT/badsettings/logging.json"
BAD_SETTINGS_MANIFEST="$ROOT/bad-settings-manifest.json"
cat >"$BAD_SETTINGS_MANIFEST" <<EOF
{"version":1,"suite_id":"badset","run_id":"r","run_dir":"$ROOT",
 "artifacts_path":"$ART","settings_path":"$ROOT/badsettings","log_level":"info",
 "suite_restart_attempts":0,"suite_restart_delay_s":0,
 "function_groups":[{"name":"RootFG","states":["Off","Startup","Verify","Run","Shutdown","Restart"],"initial_state":"Startup"}],
 "apps":[{"app":"set_app","instance":"1","command":"/bin/true","type":"oneshot",
          "reporting":false,"function_group":"RootFG",
          "startup_configs":[{"state":"Startup","args":[],"restart_attempts":0,
                              "restart_delay_s":0}],
          "impact_on_app_suite_operability":"not_impact"},{"app":"cli_recd","instance":"1","command":"/bin/true","type":"oneshot","reporting":false,"function_group":"RootFG","startup_configs":[{"state":"Startup","args":[],"restart_attempts":0,"restart_delay_s":0}],"impact_on_app_suite_operability":"not_impact"}],"recorder":{"process":"cli_recd"}}
EOF
"$BIN" start --config "$BAD_SETTINGS_MANIFEST" >"$ROOT/badset.out" 2>&1
grep -q "started:" "$ROOT/badset.out"
"$BIN" stop --config "$BAD_SETTINGS_MANIFEST" --grace 1 >/dev/null

BAD_SUITE="$ROOT/bad-suite"
mkdir -p "$BAD_SUITE"
cat >"$BAD_SUITE/suite.json" <<EOF
{"suite_id":"badset","run_id":"r","run_dir":"$ROOT","artifacts_path":"$ART",
 "settings_path":"$ROOT/badsettings"}
EOF
expect_exit 0 stop --suite-dir "$BAD_SUITE"

# Invalid settings values next to a valid level are non-fatal; the valid level
# applies while the warning is emitted and the suite continues.
MIXED_SETTINGS="$ROOT/mixed-settings"
mkdir -p "$MIXED_SETTINGS"
printf '{"initial_log_level":"error","max_file_size_bytes":"oops"}\n' > "$MIXED_SETTINGS/logging.json"
MIXED_MANIFEST="$ROOT/mixed-manifest.json"
cat >"$MIXED_MANIFEST" <<EOF
{"version":1,"suite_id":"mixlog","run_id":"r","run_dir":"$ROOT",
 "artifacts_path":"$ART","settings_path":"$MIXED_SETTINGS",
 "suite_restart_attempts":0,"suite_restart_delay_s":0,
 "function_groups":[{"name":"RootFG","states":["Off","Startup","Verify","Run","Shutdown","Restart"],"initial_state":"Startup"}],
 "apps":[{"app":"mix_app","instance":"1","command":"/bin/true","type":"oneshot",
          "reporting":false,"function_group":"RootFG",
          "startup_configs":[{"state":"Startup","args":[],"restart_attempts":0,
                              "restart_delay_s":0}],
          "impact_on_app_suite_operability":"not_impact"},{"app":"cli_recd","instance":"1","command":"/bin/true","type":"oneshot","reporting":false,"function_group":"RootFG","startup_configs":[{"state":"Startup","args":[],"restart_attempts":0,"restart_delay_s":0}],"impact_on_app_suite_operability":"not_impact"}],"recorder":{"process":"cli_recd"}}
EOF
"$BIN" start --config "$MIXED_MANIFEST" >"$ROOT/mixed.out" 2>&1
grep -q "started:" "$ROOT/mixed.out"
grep -q "event=logging_settings_invalid" "$ROOT/mixed.out"
MIXED_LOG="$ART/mixlog/execution_manager.jsonl"
test -f "$MIXED_LOG"
# @scenario exec/logging#Invalid settings file is non-fatal
if grep -q "event=suite_started" "$MIXED_LOG"; then
    echo "error-level execution_manager log unexpectedly contains suite_started" >&2
    exit 1
fi
"$BIN" stop --config "$MIXED_MANIFEST" --grace 1 >/dev/null

# The suite directory log level comes from the recorded settings path.
ERR_LEVEL_SETTINGS="$ROOT/err-settings"
mkdir -p "$ERR_LEVEL_SETTINGS"
printf '{"initial_log_level":"error"}\n' > "$ERR_LEVEL_SETTINGS/logging.json"
ERR_SUITE="$ROOT/err-suite"
mkdir -p "$ERR_SUITE"
cat >"$ERR_SUITE/suite.json" <<EOF
{"suite_id":"errsuite","run_id":"r","run_dir":"$ROOT","artifacts_path":"$ART",
 "settings_path":"$ERR_LEVEL_SETTINGS"}
EOF
"$BIN" status --suite-dir "$ERR_SUITE" >/dev/null
ERR_LOG="$ART/errsuite/execution_manager.jsonl"
test -f "$ERR_LOG"
# @scenario exec/logging#Suite directory uses recorded settings
if grep -q "event=command" "$ERR_LOG"; then
    echo "error-level execution_manager log unexpectedly contains an info command record" >&2
    exit 1
fi

rm -rf "$ARXML_ROOT" "$ARXML_ART"

# The execution-manager supervision TU stays within the project complexity ceiling.
# @scenario exec/process-supervision#Post-refactor lizard report
if command -v lizard >/dev/null 2>&1; then
    COMPLEXITY_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
    python3 "$COMPLEXITY_ROOT/cmake/check_complexity.py" --threshold 15 \
        "$COMPLEXITY_ROOT/src/exec/control/execution_manager.cpp"
fi

# The decomposed app-suite source stays within the project complexity ceiling.
# @scenario exec/app-suite#Post-refactor lizard report
if command -v lizard >/dev/null 2>&1; then
    APP_SUITE_COMPLEXITY_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
    python3 "$APP_SUITE_COMPLEXITY_ROOT/cmake/check_complexity.py" --threshold 15 \
        "$APP_SUITE_COMPLEXITY_ROOT/src/exec/suite"
fi

echo "cli checks passed"
