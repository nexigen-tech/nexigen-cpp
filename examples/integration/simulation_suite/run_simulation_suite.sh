#!/usr/bin/env bash
# Build (when needed) and start the full-stack simulation suite demonstration:
# nexigen-exec owns the complete platform. RootFG infrastructure starts the
# recorder (nexigen-recd), State Manager (nexigen-sm), and Platform Health
# Management (nexigen-phmd) as ordinary manifest apps with same-group
# dependencies; the Simulation Function Group starts after RootFG reaches Run
# and hosts the three example applications.
#
# The suite manifest, State Manager manifest, health manifest, and session root
# are generated under a demo root so no machine-specific absolute paths are
# committed.
#
# Overridable via environment:
#   BUILD_DIR                 build tree (default <repo>/build-com)
#   NEXIGEN_SIM_DEMO_ROOT     demo root (default /tmp/opencode/nexigen-simulation-suite)
#   NEXIGEN_SIM_EXIT_AFTER_S  flaky receiver crash period (default 15)
#   NEXIGEN_SIM_PERIOD_MS     vector period (default 1000)
set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
repo_root="$(cd "${script_dir}/../../.." && pwd)"
build_dir="${BUILD_DIR:-${repo_root}/build-com}"
# Normalise now: the driver changes into the demo root before starting anything.
build_dir="$(cd "${build_dir}" 2>/dev/null && pwd || printf '%s' "${build_dir}")"
demo_root="${NEXIGEN_SIM_DEMO_ROOT:-/tmp/opencode/nexigen-simulation-suite}"
exit_after_s="${NEXIGEN_SIM_EXIT_AFTER_S:-15}"
period_ms="${NEXIGEN_SIM_PERIOD_MS:-1000}"
sim_spin="${NEXIGEN_SIM_SPIN:-0}"
rt_priority="${NEXIGEN_SIM_RT_PRIORITY:-0}"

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
        "${build_dir}/examples/integration/simulation_suite/${name}" \
        "${build_dir}/debug/examples/integration/simulation_suite/${name}" \
        "${build_dir}/release/examples/integration/simulation_suite/${name}"; do
        if [[ -x "${candidate}" ]]; then
            printf '%s\n' "${candidate}"
            return 0
        fi
    done
    return 1
}

collect_binaries() {
    generator_bin="$(find_app ex_sim_generator || true)"
    receiver_bin="$(find_app ex_sim_receiver || true)"
    flaky_bin="$(find_app ex_sim_flaky_receiver || true)"
    exec_bin="$(find_bin nexigen-exec || true)"
    recd_bin="$(find_bin nexigen-recd || true)"
    sm_bin="$(find_bin nexigen-sm || true)"
    phmd_bin="$(find_bin nexigen-phmd || true)"
    trigger_helper="$(find_bin nexigen-sm-trigger-helper || true)"
}

collect_binaries
if [[ -z "${generator_bin}" || -z "${receiver_bin}" || -z "${flaky_bin}" ||
      -z "${exec_bin}" || -z "${recd_bin}" || -z "${sm_bin}" || -z "${phmd_bin}" ||
      -z "${trigger_helper}" ]]; then
    echo "run_simulation_suite: building examples and tools in ${build_dir}" >&2
    cmake --build "${build_dir}" --target ex_sim_generator ex_sim_receiver \
        ex_sim_flaky_receiver nexigen-exec nexigen-recd nexigen-sm nexigen-phmd \
        nexigen-sm-trigger-helper -j 64
    collect_binaries
fi

for required in "${generator_bin}" "${receiver_bin}" "${flaky_bin}" "${exec_bin}" \
    "${recd_bin}" "${sm_bin}" "${phmd_bin}" "${trigger_helper}"; do
    if [[ -z "${required}" ]]; then
        echo "run_simulation_suite: a required binary was not found under ${build_dir}" >&2
        exit 1
    fi
done

# A Debug tree measures several times the latency of a Release tree, because
# the application-side work between the timestamp and the publish is compiled
# without optimisation. Say so instead of letting the numbers mislead.
build_type="$(sed -n 's/^CMAKE_BUILD_TYPE:STRING=//p' "${build_dir}/CMakeCache.txt" 2>/dev/null)"
if [ "${build_type}" != "Release" ]; then
    echo "run_simulation_suite: note: ${build_dir} is '${build_type:-unspecified}'; latency is several times higher than in a Release tree" >&2
fi

# Prepare the demo root: control files, artifacts, per-app settings, session
# storage, and the generated configuration.
rm -rf -- "${demo_root}"
mkdir -p "${demo_root}/run" "${demo_root}/artifacts" "${demo_root}/config" \
    "${demo_root}/sessions"
cp -r "${script_dir}/config/." "${demo_root}/config/"

# The stack runs three applications whose metric sinks all publish on one
# iceoryx2 service, and iceoryx2 allows only two publishers per publish-subscribe
# service by default. iceoryx2 reads a project-local `config/iceoryx2.toml`
# relative to the working directory, so the stack starts from an isolated
# directory carrying that file; the host user's configuration is never touched.
# Every daemon, the Execution Manager, and the applications it launches inherit
# this working directory.
stack_dir="${demo_root}/stack"
mkdir -p "${stack_dir}/config"
cat > "${stack_dir}/config/iceoryx2.toml" <<'TOML'
[defaults.publish-subscribe]
max-publishers = 16
max-subscribers = 32
max-nodes = 64
TOML
cd "${stack_dir}"

global_settings="${script_dir}/settings"
manifest="${demo_root}/suite.json"
sm_manifest="${demo_root}/sm.json"
phm_manifest="${demo_root}/phm.json"

# --- StateManager manifest -------------------------------------------------
# RootFG is the reserved root group; Simulation requires RootFG:Run and is
# driven through the LSM, whose on_state trigger requests the verification
# group when Simulation shuts down to Off.
cat > "${sm_manifest}" <<EOF
{
  "function_groups": [
    {
      "name": "Simulation",
      "states": ["Off", "Running", "SafeState"],
      "allowed_transitions": [
        { "from": "Off", "to": "Running" },
        { "from": "Running", "to": "Off" },
        { "from": "Running", "to": "SafeState" },
        { "from": "SafeState", "to": "Off" }
      ],
      "start_requires": [{ "group": "RootFG", "state": "Run" }],
      "transition_max_time_ms": 2000,
      "preparation_timeout_ms": 200,
      "application_group": true
    },
    {
      "name": "verify_vector_simulation",
      "states": ["Off", "Running"],
      "allowed_transitions": [
        { "from": "Off", "to": "Running" },
        { "from": "Running", "to": "Off" }
      ],
      "start_requires": [{ "group": "Simulation", "state": "Off" }],
      "transition_max_time_ms": 1000,
      "preparation_timeout_ms": 200,
      "application_group": true
    }
  ],
  "state_machines": [
    {
      "name": "simulation_lsm",
      "function_group": "Simulation",
      "states": ["Off", "Running", "SafeState"],
      "initial_state": "Off",
      "actions": [
        {
          "type": "RequestFunctionGroupState",
          "function_group": "verify_vector_simulation",
          "target_state": "Running"
        }
      ],
      "transitions": [
        { "from": "Off", "to": "Running", "actions": [] },
        { "from": "Running", "to": "Off", "actions": [] },
        { "from": "Running", "to": "SafeState", "actions": [] },
        { "from": "SafeState", "to": "Off", "actions": [] }
      ],
      "on_state": [
        { "state": "Off", "actions": [0] }
      ]
    }
  ],
  "requester_priorities": [
    { "requester_id": "phm", "priority": 10 }
  ],
  "metrics_flush_interval_ms": 200,
  "startup_timeout_ms": 5000,
  "bg_thread": { "cpus": [3], "name": "sm-bg" },
  "audit_thread": { "cpus": [3], "name": "sm-audit" }
}
EOF

# --- PlatformHealthManagement manifest --------------------------------------
cat > "${phm_manifest}" <<EOF
{
  "processes": [
    {
      "name": "vector_generator",
      "service_name": "Nexigen/PHM/Simulation/vector_generator",
      "alive_reference_cycle_ms": 2000,
      "alive_min_margin_ms": 0,
      "alive_max_margin_ms": 0,
      "failed_supervision_cycles_tolerance": 1,
      "checkpoints": [1],
      "transitions": [{ "from": "1", "to": "1" }],
      "recovery_rules": []
    },
    {
      "name": "vector_receiver",
      "service_name": "Nexigen/PHM/Simulation/vector_receiver",
      "alive_reference_cycle_ms": 2000,
      "alive_min_margin_ms": 0,
      "alive_max_margin_ms": 0,
      "failed_supervision_cycles_tolerance": 1,
      "checkpoints": [1],
      "transitions": [{ "from": "1", "to": "1" }],
      "recovery_rules": []
    },
    {
      "name": "flaky_receiver",
      "service_name": "Nexigen/PHM/Simulation/flaky_receiver",
      "alive_reference_cycle_ms": 2000,
      "alive_min_margin_ms": 0,
      "alive_max_margin_ms": 0,
      "failed_supervision_cycles_tolerance": 1,
      "checkpoints": [1],
      "transitions": [{ "from": "1", "to": "1" }],
      "recovery_rules": []
    }
  ],
  "recovery_timeout_ms": 1000,
  "watchdog": { "enabled": false },
  "fault_storage_thread": { "cpus": [3], "name": "phm-faults" }
}
EOF

# --- ExecutionManager suite manifest ---------------------------------------
cat > "${manifest}" <<EOF
{
  "version": 1,
  "suite_id": "simulation-suite",
  "run_id": "run-1",
  "run_dir": "${demo_root}/run",
  "settings_path": "${global_settings}",
  "artifacts_path": "${demo_root}/artifacts",
  "log_level": "debug",
  "execution_manager_control_thread": { "cpus": [2], "name": "em-ctrl" },
  "execution_manager_logger_thread": { "cpus": [3], "name": "em-log" },
  "function_groups": [
    { "name": "RootFG", "states": ["Off", "Startup", "Verify", "Run", "Shutdown", "Restart"], "initial_state": "Startup" },
    { "name": "Simulation", "states": ["Off", "Running", "SafeState"], "initial_state": "Off" },
    { "name": "verify_vector_simulation", "states": ["Off", "Running"], "initial_state": "Off" }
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
      "app": "phmd",
      "instance": "1",
      "command": "${phmd_bin}",
      "function_group": "RootFG",
      "type": "daemon",
      "startup_configs": [
        { "state": "Startup", "args": ["--manifest", "${phm_manifest}", "--fault-log", "${demo_root}/faults.log", "--app-name", "phmd"], "dependencies": [{ "process": "recd", "state": "running" }] },
        { "state": "Verify", "args": ["--manifest", "${phm_manifest}", "--fault-log", "${demo_root}/faults.log", "--app-name", "phmd"], "dependencies": [{ "process": "recd", "state": "running" }] },
        { "state": "Run", "args": ["--manifest", "${phm_manifest}", "--fault-log", "${demo_root}/faults.log", "--app-name", "phmd"], "dependencies": [{ "process": "recd", "state": "running" }] },
        { "state": "Shutdown", "args": ["--manifest", "${phm_manifest}", "--fault-log", "${demo_root}/faults.log", "--app-name", "phmd"], "dependencies": [{ "process": "recd", "state": "running" }] },
        { "state": "Restart", "args": ["--manifest", "${phm_manifest}", "--fault-log", "${demo_root}/faults.log", "--app-name", "phmd"], "dependencies": [{ "process": "recd", "state": "running" }] }
      ],
      "impact_on_app_suite_operability": "failure"
    },
    {
      "app": "vector_receiver",
      "instance": "1",
      "app_id": "SIM_RECV",
      "command": "${receiver_bin}",
      "function_group": "Simulation",
      "type": "daemon",
      "startup_configs": [
        {
          "state": "Running",
          "env": {"NEXIGEN_SIM_RUN_FOREVER": "1", "NEXIGEN_SIM_PERIOD_MS": "${period_ms}", "NEXIGEN_SIM_SPIN": "${sim_spin}", "NEXIGEN_SIM_RT_PRIORITY": "${rt_priority}"},
          "restart_attempts": 100,
          "restart_delay_s": 1
        }
      ],
      "cpus": [8, 9],
      "allow_rt_priority": true,
      "impact_on_app_suite_operability": "not_impact"
    },
    {
      "app": "flaky_receiver",
      "instance": "1",
      "app_id": "SIM_FLKY",
      "command": "${flaky_bin}",
      "function_group": "Simulation",
      "type": "daemon",
      "startup_configs": [
        {
          "state": "Running",
          "env": {
            "NEXIGEN_SIM_RUN_FOREVER": "1",
            "NEXIGEN_SIM_EXIT_AFTER_S": "${exit_after_s}",
            "NEXIGEN_SIM_PERIOD_MS": "${period_ms}",
            "NEXIGEN_SIM_SPIN": "${sim_spin}",
            "NEXIGEN_SIM_RT_PRIORITY": "${rt_priority}"
          },
          "restart_attempts": 100,
          "restart_delay_s": 1
        }
      ],
      "cpus": [10, 11],
      "allow_rt_priority": true,
      "impact_on_app_suite_operability": "degrade"
    },
    {
      "app": "vector_generator",
      "instance": "1",
      "app_id": "SIM_GEN",
      "command": "${generator_bin}",
      "function_group": "Simulation",
      "type": "daemon",
      "startup_configs": [
        {
          "state": "Running",
          "env": {"NEXIGEN_SIM_RUN_FOREVER": "1", "NEXIGEN_SIM_PERIOD_MS": "${period_ms}"},
          "dependencies": [{ "process": "vector_receiver", "state": "running" }],
          "restart_attempts": 100,
          "restart_delay_s": 1
        }
      ],
      "cpus": [6, 7],
      "impact_on_app_suite_operability": "not_impact"
    }
  ]
}
EOF

wait_for_line() {
    local file="$1"
    local needle="$2"
    for _ in $(seq 1 100); do
        if grep -q "${needle}" "${file}" 2>/dev/null; then
            return 0
        fi
        sleep 0.1
    done
    return 1
}

echo "run_simulation_suite: suite manifest ${manifest}"
echo "run_simulation_suite: starting suite 'simulation-suite'"
"${exec_bin}" start --config "${manifest}"

sm_log="${demo_root}/artifacts/simulation-suite/sm/1/attempt-0001/stdout.log"
phmd_log="${demo_root}/artifacts/simulation-suite/phmd/1/attempt-0001/stdout.log"
if ! wait_for_line "${sm_log}" "nexigen-sm: ready"; then
    echo "run_simulation_suite: StateManager did not report ready" >&2
    cat "${sm_log}" 2>/dev/null >&2 || true
    exit 1
fi
if ! wait_for_line "${phmd_log}" "supervising 3 process(es)"; then
    echo "run_simulation_suite: PlatformHealthManagement did not start supervision" >&2
    cat "${phmd_log}" 2>/dev/null >&2 || true
    exit 1
fi

# RootFG reached Run; request the application group through SM so the start
# guard and EM transition engine launch the simulation applications.
"${trigger_helper}" Simulation Running sm Success >/dev/null

echo
echo "run_simulation_suite: stack is up; the flaky receiver crashes every ${exit_after_s}s"
echo "run_simulation_suite: observe with:"
echo "  ${exec_bin} status --config ${manifest}"
echo "  tail -f ${demo_root}/artifacts/simulation-suite/vector_receiver/1/attempt-0001/stdout.log"
echo "run_simulation_suite: recorder sessions ${demo_root}/sessions"
echo "run_simulation_suite: clean with: ${script_dir}/clean_simulation_suite.sh"
