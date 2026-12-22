#!/usr/bin/env bash
# Launch the nexigen-exec suite demo from a self-contained deployment layout:
#
#   <root>/bin/nexigen-exec            # all executables in one directory
#   <root>/bin/ex_suite_app
#   <root>/global_settings/           # logging.json metrics.json tracing.json chrono.json
#   <root>/local_settings/<app>/      # per-app local overrides (e.g. degrade/metrics.json)
#   <root>/output/                    # generated logs/metrics/traces + control files
#   <root>/suite.json                 # generated manifest (local_settings resolves here)
#
# The script locates the two executables, generates the manifest, clears the
# output directory, and starts the suite. Global/local settings are read in
# place (missing files fall back to built-in defaults, per the execution_manager).
#
# Overridable via environment (defaults shown):
#   NEXIGEN_DEMO_ROOT                  deployment root (default: current directory)
#   NEXIGEN_DEMO_BIN                   executables directory (default: <root>/bin)
#   NEXIGEN_DEMO_GLOBAL_SETTINGS       global settings (default: <root>/global_settings)
#   NEXIGEN_DEMO_LOCAL_SETTINGS        local settings (default: <root>/local_settings)
#   NEXIGEN_DEMO_OUTPUT                output root (default: <root>/output)
#   NEXIGEN_DEMO_EXIT_AFTER_S          degrade crash interval (default 60)
#   NEXIGEN_DEMO_ABORT_AFTER_S         failure crash interval (default 300)
#   NEXIGEN_DEMO_RESTART_ATTEMPTS      degrade per-app retries (default 3)
#   NEXIGEN_DEMO_RESTART_DELAY_S       degrade retry delay (default 2)
#   NEXIGEN_DEMO_SUITE_RESTART_ATTEMPTS  whole-suite budget (default 1)
#   NEXIGEN_DEMO_SUITE_RESTART_DELAY_S   whole-suite restart delay (default 5)
set -euo pipefail

root_dir="$(cd "${NEXIGEN_DEMO_ROOT:-.}" && pwd)"
bin_dir="${NEXIGEN_DEMO_BIN:-${root_dir}/bin}"
global_settings="${NEXIGEN_DEMO_GLOBAL_SETTINGS:-${root_dir}/global_settings}"
local_settings="${NEXIGEN_DEMO_LOCAL_SETTINGS:-${root_dir}/local_settings}"
output_dir="${NEXIGEN_DEMO_OUTPUT:-${root_dir}/output}"

suite_id="suite-demo"

degrade_exit_s="${NEXIGEN_DEMO_EXIT_AFTER_S:-60}"
failure_abort_s="${NEXIGEN_DEMO_ABORT_AFTER_S:-300}"
restart_attempts="${NEXIGEN_DEMO_RESTART_ATTEMPTS:-3}"
restart_delay_s="${NEXIGEN_DEMO_RESTART_DELAY_S:-2}"
suite_restart_attempts="${NEXIGEN_DEMO_SUITE_RESTART_ATTEMPTS:-1}"
suite_restart_delay_s="${NEXIGEN_DEMO_SUITE_RESTART_DELAY_S:-5}"

# --- locate the two executables in the single bin directory ---
execution_manager_bin="${bin_dir}/nexigen-exec"
app_bin="${bin_dir}/ex_suite_app"
recd_bin="${NEXIGEN_DEMO_RECD:-${bin_dir}/nexigen-recd}"
sm_bin="${NEXIGEN_DEMO_SM:-${bin_dir}/nexigen-sm}"
trigger_helper="${bin_dir}/nexigen-sm-trigger-helper"
for exe in "${execution_manager_bin}" "${app_bin}" "${recd_bin}" "${sm_bin}"; do
    if [[ ! -x "${exe}" ]]; then
        echo "run_suite_demo_deployed: executable not found: ${exe}" >&2
        echo "run_suite_demo_deployed: place nexigen-exec, ex_suite_app, nexigen-recd and nexigen-sm in ${bin_dir}" >&2
        exit 1
    fi
done

run_dir="${output_dir}/run"
artifacts_path="${output_dir}/artifacts"
manifest="${root_dir}/suite.json"
sm_manifest="${root_dir}/sm.json"
session_root="${output_dir}/sessions"

# --- fresh output tree ---
rm -rf -- "${output_dir}"
mkdir -p "${run_dir}" "${artifacts_path}" "${session_root}"

stack_dir="${output_dir}/stack"
mkdir -p "${stack_dir}/config"
cat > "${stack_dir}/config/iceoryx2.toml" <<'TOML'
[defaults.publish-subscribe]
max-publishers = 16
max-subscribers = 32
max-nodes = 64
TOML
cd "${stack_dir}"

cat > "${sm_manifest}" <<EOF
{
  "function_groups": [
    {
      "name": "demo",
      "states": ["Off", "Running"],
      "allowed_transitions": [
        {"from": "Off", "to": "Running"},
        {"from": "Running", "to": "Off"}
      ],
      "start_requires": [{"group": "RootFG", "state": "Run"}],
      "transition_max_time_ms": 1000,
      "preparation_timeout_ms": 500,
      "application_group": true
    }
  ],
  "requester_priorities": [
    {"requester_id": "sm", "priority": 10}
  ],
  "metrics_flush_interval_ms": 200,
  "startup_timeout_ms": 5000,
  "bg_thread": {"cpus": [3], "name": "sm-bg"},
  "audit_thread": {"cpus": [3], "name": "sm-audit"}
}
EOF

# --- generate the manifest (settings_path is relative to suite.json) ---
cat > "${manifest}" <<EOF
{
  "version": 1,
  "suite_id": "${suite_id}",
  "run_id": "run-demo",
  "run_dir": "${run_dir}",
  "settings_path": "${global_settings}",
  "artifacts_path": "${artifacts_path}",
  "log_level": "info",
  "suite_restart_attempts": ${suite_restart_attempts},
  "suite_restart_delay_s": ${suite_restart_delay_s},
  "function_groups": [
    { "name": "RootFG", "states": ["Off", "Startup", "Verify", "Run", "Shutdown", "Restart"], "initial_state": "Startup" },
    { "name": "demo", "states": ["Off", "Running"], "initial_state": "Off" }
  ],
  "apps": [
    {
      "app": "recd",
      "instance": "1",
      "command": "${recd_bin}",
      "function_group": "RootFG",
      "type": "daemon",
      "startup_configs": [
        { "state": "Startup", "args": ["--session-root", "${session_root}", "--run-id", "run-demo", "--app-name", "recd"] },
        { "state": "Verify", "args": ["--session-root", "${session_root}", "--run-id", "run-demo", "--app-name", "recd"] },
        { "state": "Run", "args": ["--session-root", "${session_root}", "--run-id", "run-demo", "--app-name", "recd"] },
        { "state": "Shutdown", "args": ["--session-root", "${session_root}", "--run-id", "run-demo", "--app-name", "recd"] },
        { "state": "Restart", "args": ["--session-root", "${session_root}", "--run-id", "run-demo", "--app-name", "recd"] }
      ],
      "impact_on_app_suite_operability": "failure"
    },
    {
      "app": "sm",
      "instance": "1",
      "command": "${sm_bin}",
      "function_group": "RootFG",
      "type": "daemon",
      "startup_configs": [
        { "state": "Startup", "args": ["--config", "${sm_manifest}", "--app-name", "sm"], "dependencies": [{ "process": "recd", "state": "running" }] },
        { "state": "Verify", "args": ["--config", "${sm_manifest}", "--app-name", "sm"], "dependencies": [{ "process": "recd", "state": "running" }] },
        { "state": "Run", "args": ["--config", "${sm_manifest}", "--app-name", "sm"], "dependencies": [{ "process": "recd", "state": "running" }] },
        { "state": "Shutdown", "args": ["--config", "${sm_manifest}", "--app-name", "sm"], "dependencies": [{ "process": "recd", "state": "running" }] },
        { "state": "Restart", "args": ["--config", "${sm_manifest}", "--app-name", "sm"], "dependencies": [{ "process": "recd", "state": "running" }] }
      ],
      "impact_on_app_suite_operability": "failure"
    },
    {
      "app": "worker",
      "instance": "1",
      "command": "${app_bin}",
      "function_group": "demo",
      "reporting": false,
      "startup_configs": [
        {
          "state": "Running",
          "env": {"NEXIGEN_DEMO_ROLE": "worker", "NEXIGEN_DEMO_RUN_FOREVER": "1"}
        }
      ],
      "impact_on_app_suite_operability": "not_impact"
    },
    {
      "app": "degrade",
      "instance": "1",
      "command": "${app_bin}",
      "function_group": "demo",
      "reporting": false,
      "startup_configs": [
        {
          "state": "Running",
          "env": {"NEXIGEN_DEMO_ROLE": "degrade", "NEXIGEN_DEMO_EXIT_AFTER_S": "${degrade_exit_s}"},
          "restart_attempts": ${restart_attempts},
          "restart_delay_s": ${restart_delay_s}
        }
      ],
      "impact_on_app_suite_operability": "degrade"
    },
    {
      "app": "failure",
      "instance": "1",
      "command": "${app_bin}",
      "function_group": "demo",
      "reporting": false,
      "startup_configs": [
        {
          "state": "Running",
          "env": {"NEXIGEN_DEMO_ROLE": "failure", "NEXIGEN_DEMO_ABORT_AFTER_S": "${failure_abort_s}"}
        }
      ],
      "impact_on_app_suite_operability": "failure"
    }
  ]
}
EOF

echo "run_suite_demo_deployed: manifest=${manifest}"
echo "run_suite_demo_deployed: bin=${bin_dir} global=${global_settings} local=${local_settings}"
echo "run_suite_demo_deployed: starting suite '${suite_id}' (degrade_exit=${degrade_exit_s}s, failure_abort=${failure_abort_s}s)"
"${execution_manager_bin}" start --config "${manifest}"

sm_log="${artifacts_path}/${suite_id}/sm/1/attempt-0001/stdout.log"
for _ in $(seq 1 100); do
    grep -q "nexigen-sm: ready" "${sm_log}" 2>/dev/null && break
    sleep 0.1
done
if [[ -x "${trigger_helper}" && -f "${sm_log}" ]] && grep -q "nexigen-sm: ready" "${sm_log}"; then
    "${trigger_helper}" demo Running sm Success >/dev/null || true
fi

echo
echo "run_suite_demo_deployed: observe with:"
echo "  ${execution_manager_bin} status --config ${manifest}"
echo "  ${execution_manager_bin} status --suite-dir ${run_dir}/.suite/${suite_id} --json"
echo "run_suite_demo_deployed: stop with:"
echo "  ${execution_manager_bin} stop --config ${manifest}"
echo "run_suite_demo_deployed: clean with:"
echo "  rm -rf ${output_dir} ${manifest}"
