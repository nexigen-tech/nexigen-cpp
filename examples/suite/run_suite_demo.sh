#!/usr/bin/env bash
# Build (when needed) and start the multi-application suite demonstration via
# nexigen-exec. The manifest is generated under the demo root so no
# machine-specific absolute paths are committed (design D6 of add-suite-demo).
#
# Overridable via environment:
#   BUILD_DIR                         build tree (default <repo>/build)
#   NEXIGEN_DEMO_ROOT                 demo root (default /tmp/opencode/nexigen-suite-demo)
#   NEXIGEN_DEMO_EXIT_AFTER_S         degrade crash interval (default 60)
#   NEXIGEN_DEMO_ABORT_AFTER_S        failure crash interval (default 300)
#   NEXIGEN_DEMO_RESTART_ATTEMPTS     degrade per-app retries (default 3)
#   NEXIGEN_DEMO_RESTART_DELAY_S      degrade retry delay (default 2)
#   NEXIGEN_DEMO_SUITE_RESTART_ATTEMPTS  whole-suite budget (default 1)
#   NEXIGEN_DEMO_SUITE_RESTART_DELAY_S   whole-suite restart delay (default 5)
set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
repo_root="$(cd "${script_dir}/../.." && pwd)"
build_dir="${BUILD_DIR:-${repo_root}/build-com}"
demo_root="${NEXIGEN_DEMO_ROOT:-/tmp/opencode/nexigen-suite-demo}"

suite_id="suite-demo"

degrade_exit_s="${NEXIGEN_DEMO_EXIT_AFTER_S:-60}"
failure_abort_s="${NEXIGEN_DEMO_ABORT_AFTER_S:-300}"
restart_attempts="${NEXIGEN_DEMO_RESTART_ATTEMPTS:-3}"
restart_delay_s="${NEXIGEN_DEMO_RESTART_DELAY_S:-2}"
suite_restart_attempts="${NEXIGEN_DEMO_SUITE_RESTART_ATTEMPTS:-1}"
suite_restart_delay_s="${NEXIGEN_DEMO_SUITE_RESTART_DELAY_S:-5}"

find_app() {
    local candidate
    for candidate in \
        "${build_dir}/examples/suite/ex_suite_app" \
        "${build_dir}/debug/examples/suite/ex_suite_app" \
        "${build_dir}/release/examples/suite/ex_suite_app"; do
        if [[ -x "${candidate}" ]]; then
            printf '%s\n' "${candidate}"
            return 0
        fi
    done
    return 1
}

find_runner() {
    local candidate
    for candidate in \
        "${build_dir}/tools/nexigen-exec" \
        "${build_dir}/debug/tools/nexigen-exec" \
        "${build_dir}/release/tools/nexigen-exec"; do
        if [[ -x "${candidate}" ]]; then
            printf '%s\n' "${candidate}"
            return 0
        fi
    done
    return 1
}

find_tool() {
    local name="$1"
    local candidate
    for candidate in \
        "${build_dir}/tools/${name}" \
        "${build_dir}/debug/tools/${name}" \
        "${build_dir}/release/tools/${name}"; do
        if [[ -x "${candidate}" ]]; then
            printf '%s\n' "${candidate}"
            return 0
        fi
    done
    return 1
}

app_binary="$(find_app || true)"
execution_manager_binary="$(find_tool nexigen-exec || true)"
recd_binary="$(find_tool nexigen-recd || true)"
sm_binary="$(find_tool nexigen-sm || true)"
trigger_helper="$(find_tool nexigen-sm-trigger-helper || true)"

if [[ -z "${app_binary}" || -z "${execution_manager_binary}" || -z "${recd_binary}" ||
      -z "${sm_binary}" || -z "${trigger_helper}" ]]; then
    echo "run_suite_demo: building ex_suite_app, nexigen-exec, nexigen-recd, nexigen-sm and the trigger helper in ${build_dir}" >&2
    if ! cmake --build "${build_dir}" --target ex_suite_app nexigen-exec nexigen-recd \
        nexigen-sm nexigen-sm-trigger-helper; then
        echo "run_suite_demo: build failed" >&2
        exit 1
    fi
    app_binary="$(find_app || true)"
    execution_manager_binary="$(find_tool nexigen-exec || true)"
    recd_binary="$(find_tool nexigen-recd || true)"
    sm_binary="$(find_tool nexigen-sm || true)"
    trigger_helper="$(find_tool nexigen-sm-trigger-helper || true)"
fi

for required in "${app_binary}" "${execution_manager_binary}" "${recd_binary}" \
    "${sm_binary}" "${trigger_helper}"; do
    if [[ -z "${required}" ]]; then
        echo "run_suite_demo: a required binary was not found under ${build_dir}" >&2
        exit 1
    fi
done

# Prepare the demo root: control files, artifacts, and the per-app local
# settings (settings_path resolves relative to the manifest, which lives
# in the demo root).
rm -rf -- "${demo_root}"
mkdir -p "${demo_root}/run" "${demo_root}/artifacts" "${demo_root}/config"
cp -r "${script_dir}/config/." "${demo_root}/config/"

global_settings="${repo_root}/examples/suite/settings"
run_dir="${demo_root}/run"
artifacts_path="${demo_root}/artifacts"
manifest="${demo_root}/suite.json"
sm_manifest="${demo_root}/sm.json"
session_root="${demo_root}/sessions"
mkdir -p "${session_root}"

# The stack runs several applications plus the recorder on one iceoryx2
# service; raise the project-local limits instead of touching host config.
stack_dir="${demo_root}/stack"
mkdir -p "${stack_dir}/config"
cat > "${stack_dir}/config/iceoryx2.toml" <<'TOML'
[defaults.publish-subscribe]
max-publishers = 16
max-subscribers = 32
max-nodes = 64
TOML
cd "${stack_dir}"

# State Manager manifest: the application group depends on RootFG reaching Run
# (start_requires) and is driven through the SM TriggerIn channel.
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

# ExecutionManager manifest: RootFG declares the recorder and State Manager as
# ordinary infrastructure apps with same-group dependencies. Application
# processes belong to the `demo` group and wait for RootFG:Run.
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
      "command": "${recd_binary}",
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
      "command": "${sm_binary}",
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
      "command": "${app_binary}",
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
      "command": "${app_binary}",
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
      "command": "${app_binary}",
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

echo "run_suite_demo: manifest=${manifest}"
echo "run_suite_demo: sm_manifest=${sm_manifest}"
echo "run_suite_demo: starting suite '${suite_id}' (degrade_exit=${degrade_exit_s}s, failure_abort=${failure_abort_s}s)"
"${execution_manager_binary}" start --config "${manifest}"

# Wait until the State Manager reports ready, then request the application
# group through SM so the RootFG:Run start guard is exercised end to end.
sm_log="${artifacts_path}/${suite_id}/sm/1/attempt-0001/stdout.log"
for _ in $(seq 1 100); do
    grep -q "nexigen-sm: ready" "${sm_log}" 2>/dev/null && break
    sleep 0.1
done
if [[ -f "${sm_log}" ]] && grep -q "nexigen-sm: ready" "${sm_log}"; then
    "${trigger_helper}" demo Running sm Success >/dev/null || true
fi

echo
echo "run_suite_demo: observe with:"
echo "  ${execution_manager_binary} status --config ${manifest}"
echo "  ${execution_manager_binary} status --suite-dir ${run_dir}/.suite/${suite_id} --json"
echo "run_suite_demo: stop with:"
echo "  ${execution_manager_binary} stop --config ${manifest}"
echo "run_suite_demo: clean with:"
echo "  ${repo_root}/examples/suite/clean_suite_demo.sh"
