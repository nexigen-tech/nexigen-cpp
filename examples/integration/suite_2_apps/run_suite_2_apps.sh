#!/usr/bin/env bash
# Build (when needed) and start the two-application integration demonstration:
# nexigen-exec runs a suite whose RootFG infrastructure launches nexigen-recd
# (telemetry recorder) and nexigen-sm (State Manager); the `demo` Function Group
# depends on RootFG:Run and hosts ex_receiver (first) and ex_generator.
#
# The manifest, State Manager manifest, and per-app settings are generated
# under a demo root so no machine-specific absolute paths are committed.
#
# Overridable via environment:
#   BUILD_DIR            build tree (default <repo>/build-com)
#   NEXIGEN_DEMO_ROOT    demo root (default /tmp/opencode/nexigen-suite-2-apps)
set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
repo_root="$(cd "${script_dir}/../../.." && pwd)"
build_dir="${BUILD_DIR:-${repo_root}/build-com}"
demo_root="${NEXIGEN_DEMO_ROOT:-/tmp/opencode/nexigen-suite-2-apps}"

find_bin() {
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

find_app() {
    local name="$1"
    local candidate
    for candidate in \
        "${build_dir}/examples/integration/suite_2_apps/${name}" \
        "${build_dir}/debug/examples/integration/suite_2_apps/${name}" \
        "${build_dir}/release/examples/integration/suite_2_apps/${name}"; do
        if [[ -x "${candidate}" ]]; then
            printf '%s\n' "${candidate}"
            return 0
        fi
    done
    return 1
}

collect_binaries() {
    generator_bin="$(find_app ex_generator || true)"
    receiver_bin="$(find_app ex_receiver || true)"
    recd_bin="$(find_bin nexigen-recd || true)"
    sm_bin="$(find_bin nexigen-sm || true)"
    trigger_helper="$(find_bin nexigen-sm-trigger-helper || true)"
    exec_bin="$(find_bin nexigen-exec || true)"
}

collect_binaries
if [[ -z "${generator_bin}" || -z "${receiver_bin}" || -z "${exec_bin}" ||
      -z "${recd_bin}" || -z "${sm_bin}" || -z "${trigger_helper}" ]]; then
    echo "run_suite_2_apps: building examples and tools in ${build_dir}" >&2
    cmake --build "${build_dir}" --target ex_generator ex_receiver nexigen-exec \
        nexigen-recd nexigen-sm nexigen-sm-trigger-helper -j 64
    collect_binaries
fi

for required in "${generator_bin}" "${receiver_bin}" "${recd_bin}" \
    "${sm_bin}" "${trigger_helper}" "${exec_bin}"; do
    if [[ -z "${required}" ]]; then
        echo "run_suite_2_apps: a required binary was not found under ${build_dir}" >&2
        exit 1
    fi
done

# Prepare the demo root: control files, artifacts, per-app local settings, and
# recorder session storage.
rm -rf -- "${demo_root}"
mkdir -p "${demo_root}/run" "${demo_root}/artifacts" "${demo_root}/config" \
    "${demo_root}/sessions"
cp -r "${script_dir}/config/." "${demo_root}/config/"

global_settings="${script_dir}/settings"
manifest="${demo_root}/suite.json"
sm_manifest="${demo_root}/sm.json"

# The stack runs the recorder plus multiple publishers on shared iceoryx2
# services; raise the project-local limits instead of touching host config.
stack_dir="${demo_root}/stack"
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
      "transition_max_time_ms": 2000,
      "preparation_timeout_ms": 200,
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

cat > "${manifest}" <<EOF
{
  "version": 1,
  "suite_id": "suite-2-apps",
  "run_id": "run-1",
  "run_dir": "${demo_root}/run",
  "settings_path": "${global_settings}",
  "artifacts_path": "${demo_root}/artifacts",
  "log_level": "debug",
  "execution_manager_control_thread": { "cpus": [2], "name": "em-ctrl" },
  "execution_manager_logger_thread": { "cpus": [3], "name": "em-log" },
  "background_cpu_affinity": [10],
  "resource_groups": [
    {
      "name": "demo-budget",
      "cpus": [8, 9, 10]
    }
  ],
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
        { "state": "Startup", "args": ["--session-root", "${demo_root}/sessions", "--run-id", "run-1", "--app-name", "recd"] },
        { "state": "Verify", "args": ["--session-root", "${demo_root}/sessions", "--run-id", "run-1", "--app-name", "recd"] },
        { "state": "Run", "args": ["--session-root", "${demo_root}/sessions", "--run-id", "run-1", "--app-name", "recd"] },
        { "state": "Shutdown", "args": ["--session-root", "${demo_root}/sessions", "--run-id", "run-1", "--app-name", "recd"] },
        { "state": "Restart", "args": ["--session-root", "${demo_root}/sessions", "--run-id", "run-1", "--app-name", "recd"] }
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
      "app": "receiver",
      "instance": "1",
      "app_id": "RECV",
      "command": "${receiver_bin}",
      "function_group": "demo",
      "type": "daemon",
      "reporting": false,
      "startup_configs": [
        {
          "state": "Running",
          "env": {"NEXIGEN_RUN_FOREVER": "1"}
        }
      ],
      "cpus": [8, 9, 10],
      "resource_group": "demo-budget",
      "impact_on_app_suite_operability": "not_impact"
    },
    {
      "app": "generator",
      "instance": "1",
      "app_id": "GENS",
      "command": "${generator_bin}",
      "function_group": "demo",
      "type": "daemon",
      "reporting": false,
      "startup_configs": [
        {
          "state": "Running",
          "env": {"NEXIGEN_RUN_FOREVER": "1"},
          "dependencies": [{ "process": "receiver", "state": "running" }]
        }
      ],
      "cpus": [6, 7, 10],
      "resource_group": "demo-budget",
      "impact_on_app_suite_operability": "not_impact"
    }
  ]
}
EOF

echo "run_suite_2_apps: manifest=${manifest}"
echo "run_suite_2_apps: sm_manifest=${sm_manifest}"
echo "run_suite_2_apps: starting suite 'suite-2-apps'"
"${exec_bin}" start --config "${manifest}"

sm_log="${demo_root}/artifacts/suite-2-apps/sm/1/attempt-0001/stdout.log"
for _ in $(seq 1 100); do
    grep -q "nexigen-sm: ready" "${sm_log}" 2>/dev/null && break
    sleep 0.1
done
if [[ -f "${sm_log}" ]] && grep -q "nexigen-sm: ready" "${sm_log}"; then
    "${trigger_helper}" demo Running sm Success >/dev/null || true
fi

echo
echo "run_suite_2_apps: observe with:"
echo "  ${exec_bin} status --config ${manifest}"
echo "  ${exec_bin} status --suite-dir ${demo_root}/run/.suite/suite-2-apps --json"
echo "run_suite_2_apps: recorder sessions at ${demo_root}/sessions"
echo "run_suite_2_apps: clean with: ${script_dir}/clean_suite_2_apps.sh"
