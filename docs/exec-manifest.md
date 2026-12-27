# The Suite Manifest

The suite manifest is the declarative JSON document that describes one nexigen
suite: its identity, directories, logging, Function Groups, and applications.
`nexigen-exec` reads it, validates it before launching anything, and the
detached supervisor holds it read-only for the suite's lifetime.

This article documents the schema field by field, then gives complete,
copy-ready manifests for the typical cases. For the class that consumes the
manifest, see `docs/execution-manager.md`; for the namespace overview, see
`docs/exec.md`.

> The glossary warns: four different documents are called a "manifest" — the
> *Suite* manifest (this one), the *Machine* manifest (deployment machines),
> the *SM* manifest (state machines), and the *PHM* health manifest. Here we
> mean the Suite manifest.

---

## Top-level schema

```cpp
// include/nexigen/exec/suite/suite_manifest.hpp
struct SuiteManifest {
    std::uint32_t version{0};                            // must be 1
    std::string suite_id{};                              // safe identifier
    std::string execution_manager_name{};                // empty = "nexigen-exec"
    std::string run_id{};                                // shared by all apps
    std::string run_dir{};                               // absolute run directory
    std::string settings_path{};                         // absolute settings source dir (or "")
    std::string artifacts_path{};                        // absolute artifact root
    std::optional<core::LogLevel> log_level{};           // suite level -> snapshot logging.json (or inherit)
    std::uint32_t suite_restart_attempts{0};             // whole-suite relaunch budget
    std::uint64_t suite_restart_delay_s{5};              // delay before a relaunch
    std::string manifest_path{};                         // absolute manifest path
    runtime::ThreadSpec execution_manager_control_thread{}; // EM control-thread placement
    runtime::ThreadSpec execution_manager_logger_thread{};  // EM logger-thread placement
    runtime::CpuSet background_cpu_affinity{};              // suite background core pool -> snapshot application.json
    std::vector<ResourceGroupConfig> resource_groups{};  // named resource limits
    TrustedPlatformConfig trusted_platform{};            // executable-digest policy
    std::vector<SettingsDigest> settings_digests{};      // settings-source integrity (verified before snapshot build)
    std::string cgroup_root{};                           // cgroup v2 mount ("" = /sys/fs/cgroup)
    std::vector<FunctionGroupPortMapping> function_group_port_mapping{}; // authorized requesters
    std::vector<FunctionGroupConfig> function_groups{};  // declared Function Groups
    std::vector<AppSpec> apps{};                         // applications (non-empty)
    std::string time_base_process{};                     // time-base daemon name ("" = no gate)
    std::string time_base_segment{};                     // shm segment -> snapshot chrono.json segment_name (defaulted from suite_id)
};
```

The corresponding JSON uses exactly these keys (`suite_restart_attempts`,
`artifacts_path`, and so on), with a couple of nesting details: the time base is
nested under `time_base` as `{"process", "segment"}`, and thread placement uses
`execution_manager_control_thread` / `execution_manager_logger_thread` (legacy
`execution_manager_control_cpus` / `execution_manager_logger_cpus` are still
accepted).

### The application entry (`apps[]`)

```cpp
// include/nexigen/exec/instance/app_spec.hpp
struct AppSpec {
    std::string app{};                 // application name (part of instance identity)
    std::string instance{};            // instance id (part of instance identity)
    std::string app_id{};              // 1..16 byte telemetry label (empty = app name)
    std::string command{};             // executable (resolved or absolute)
    std::string function_group{};      // the Function Group it belongs to (written to snapshot supervision.json)
    std::vector<StateDependentStartupConfig> startup_configs{}; // per-state launch config
    runtime::CpuSet cpus{};               // affinity request (empty = unrestricted)
    runtime::CpuSet background_cpu_affinity{}; // per-app override of the suite pool -> snapshot application.json
    std::uint64_t idle_timeout_s{0};   // stop sequence after this many seconds (0 = none)
    ImpactOnAppSuiteOperability impact{ImpactOnAppSuiteOperability::Degrade};
    ProcessType type{ProcessType::Daemon};
    bool reporting{true};              // report readiness before Running
    std::string settings_path{};       // per-app settings source (replaces suite value)
    std::optional<core::LogLevel> log_level{}; // app level -> snapshot logging.json (empty = use suite level)
    std::string resource_group{};      // optional resource-group name
    std::string executable_digest{};   // optional SHA-256 hex
    std::optional<std::uint32_t> uid{}; // target user (0 rejected)
    std::optional<std::uint32_t> gid{}; // target group (requires uid)
    bool allow_rt_priority{false};     // keep CAP_SYS_NICE
};
```

### Settings snapshot and launch arguments

For every launch attempt the execution manager builds a complete settings
snapshot in `<run_dir>/<app>/<instance>/settings/` with six files:
`logging.json`, `metrics.json`, `tracing.json`, `chrono.json`,
`supervision.json`, and `application.json`. `settings_path` (suite) and the
per-application `settings_path` (which replaces the suite value) are **source
directories** for this generated snapshot: their optional `logging.json`,
`metrics.json`, `tracing.json`, `chrono.json`, and `supervision.json` are
loaded without applying environment variables from the execution-manager
process. Snapshot `application.json` is generated from the manifest-resolved
background pool as `background_cpus`.

Manifest fields flow into the snapshot as follows:

- `log_level` (application over `suite`) is written as `initial_log_level` into
  `logging.json`; the execution manager does not export a duplicate
  `NEXIGEN_LOG_LEVEL`.
- `background_cpu_affinity` (suite pool or application override) becomes
  `background_cpus` in `application.json`.
- when `time_base.process` is set, the resolved `time_base.segment` is written
  as `segment_name` in every application snapshot's `chrono.json`, preserving
  each application's source/default `required_domains`, `stale_after_ns`, and
  `holdover_ns`.
- the application `function_group` is written as `function_group` into
  `supervision.json`, preserving source channel/claim overrides.

The execution manager appends `--settings <instance_dir>/settings` to the
argv of a **non-RootFG** child after the manifest `startup_configs[].args` and
the reserved `--app-name`/`--app-id` flags, so manifests do not need to
duplicate `--settings` in `args`. A repeated `--settings` keeps the last value,
so an older manifest that still passes a path cannot redirect the child away
from the generated snapshot. `settings_digests` are verified against the
source files **before** the snapshot is built, so an altered source fails
startup instead of silently producing a different snapshot.

Snapshot settings use the nested sink schema: `logging.json`, `metrics.json`
and `tracing.json` keep provider options at top level and carry optional
`sinks.iceoryx2` and `sinks.file` objects. The typical iceoryx2-only profile
keeps `sinks.iceoryx2` and omits `sinks.file`; no `app.jsonl`/`metrics.jsonl`/
`traces.jsonl` files or file-sink paths are generated unless a file sink is
explicitly configured. Applications in `RootFG` are platform infrastructure:
they receive no application snapshot and no automatic `--settings`,
`--app-id` or `--app-name` arguments, only their explicit manifest
`args`/`env` and the reserved `NEXIGEN_*` identity variables.

When `RootFG` is declared, initial suite start requests only `RootFG:Startup`;
application Function Groups remain off-like until `RootFG` reaches `Run` and
the State Manager requests their transition. `RootFG` daemons are ordinary
`apps[]` entries ordered by same-group `startup_configs[].dependencies` and
kept alive across `Startup`/`Verify`/`Run`/`Shutdown` with identical startup
configurations.

### Function Groups

```cpp
// include/nexigen/exec/suite/suite_manifest.hpp
struct FunctionGroupConfig {
    std::string name{};                // e.g. "ADAS"
    std::vector<std::string> states{}; // the states it can be in
    std::string initial_state{};       // suite-start state (empty = first non-Off)
};
```

The reserved **RootFG** describes the suite as a whole; its `initial_state` is
`Startup`. Every group can rest in `Off`.

### State-dependent startup and dependencies

```cpp
// include/nexigen/exec/state/state_dependent_startup_config.hpp
struct StateDependentStartupConfig {
    std::string state{};                 // Function Group State this applies to
    std::vector<std::string> args{};     // args passed verbatim (no shell)
    std::vector<std::pair<std::string, std::string>> env{}; // child-only env additions
    std::uint64_t startup_timeout_ms{0}; // readiness budget (0 = none)
    std::uint64_t termination_timeout_ms{5000}; // SIGTERM grace before SIGKILL
    std::uint32_t restart_attempts{0};   // startup retries before the transition fails
    std::uint64_t restart_delay_s{0};    // delay between attempts
    std::vector<ExecutionDependency> dependencies{}; // required process states
};

// include/nexigen/exec/control/execution_dependency.hpp
struct ExecutionDependency {
    std::string process{};               // target application name
    ProcessState state{ProcessState::Running}; // Running or Terminated
};
```

### Impact and process type

```cpp
enum class ImpactOnAppSuiteOperability : std::uint8_t {
    Failure,    // "failure"    — restart the whole suite
    Degrade,    // "degrade"    — retry this app, suite becomes degraded
    Not_impact, // "not_impact" — retry this app, suite state unchanged
};
enum class ProcessType : std::uint8_t {
    Daemon,  // "daemon"  — continuous, must report readiness
    Oneshot, // "oneshot" — self-terminating, exit 0 is success
};
```

### Platform and integrity sub-objects

```cpp
struct ResourceGroupConfig {     // "resource_groups"
    std::string name{};          // unique group name
    std::uint64_t memory_limit_mb{0};   // RLIMIT_AS (0 = unlimited)
    runtime::CpuSet cpus{};         // default CPU set
    std::string working_dir{};   // child working dir ("" = inherit)
    std::uint64_t cpu_quota_us{0};      // cgroup cpu.max quota (0 = unlimited)
    std::uint64_t cpu_period_us{100000}; // cgroup cpu.max period
    std::uint64_t memory_max_mb{0};     // cgroup memory.max (0 = unlimited)
};
struct TrustedPlatformConfig {   // "trusted_platform"
    bool require_executable_digest{false};
    bool require_non_root{false};
};
struct SettingsDigest {          // "settings_digests"
    std::string path{};          // absolute settings-file path
    std::string sha256{};        // 64-char hex digest
};
struct FunctionGroupPortMapping { // "function_group_port_mapping"
    std::string requester_id{};  // authorized requester identity
    std::string function_group{}; // group it may switch
};
```

### Background core pool and CPU budget

The suite declares one background core pool, and each application may override
it:

```json
{
  "background_cpu_affinity": [10],
  "apps": [
    {
      "app": "collector",
      "cpus": [8, 9, 10],
      "background_cpu_affinity": [9],
      "resource_group": "bounded"
    }
  ],
  "resource_groups": [
    {
      "name": "bounded",
      "cpus": [8, 9, 10],
      "cpu_quota_us": 50000,
      "cpu_period_us": 100000
    }
  ]
}
```

The Execution Manager resolves the pool per application (the app override wins,
otherwise the suite value), validates that every CPU is a member of that
application's `cpus` (or the joined resource group's `cpus`), and writes the
resolved set into the instance's `settings/application.json` as
`background_cpus`. The child applies it to its logger writer, metrics harvester,
tracing worker, and signal watcher; those threads stay on `SCHED_OTHER` and the
application's own run thread is untouched. The application expresses the logger
pool as a CPU-only `worker_thread` `ThreadSpec`; execution-manager/daemon
callers build validated logger configs through the nested `Builder`s or
`make_validated_*_config` settings factories (ADR 0120); logger configs no longer carry
`background_cpus` or `bg_cpu_affinity` data members, and legacy logger JSON
placement keys map into the canonical spec when no explicit CPUs are requested.

A background thread is a normal child thread, so it is charged to the same
cgroup as the rest of the process. `cpu_quota_us` / `cpu_period_us` therefore
cap the **sum** of the application's CPU time, background threads included.
To verify a budget on a running suite, read the child's cgroup accounting:

```bash
cat /sys/fs/cgroup/nexigen/<run_id>/<suite_id>/groups/<group>/apps/<app>/<instance>/cpu.stat
cat /sys/fs/cgroup/nexigen/<run_id>/<suite_id>/groups/<group>/cpu.max   # "<quota> <period>"
```

For a `background_cpu_affinity` that is not a subset of the application CPUs the
manifest is rejected with `InvalidArgument` and nothing starts.

---


`validate_suite_manifest` is pure — no I/O, no fork — and rejects, in order, a
wrong version, missing required fields, an empty `apps` array, duplicate
`(app, instance)` pairs, unsafe identifiers, relative `run_dir`/`artifacts_path`,
invalid settings paths, unknown impact or log-level values, negative counts, and
offline CPU sets. A bad manifest is a clean `InvalidArgument` before a single
process starts.

---

## JSON schema contracts

The suite manifest and generated suite/instance documents are registered in
`quality/json-schemas.tsv` (ADR 0107/0109): `suite-manifest`
(`schemas/config/suite-manifest.schema.json`), `metrics-bridge-config` (v2
platform contract, schema source `schemas/config/metrics-bridge-config.schema.json`),
`logging-config`, `file-logger-config`, `console-logger-config`,
`iceoryx2-logger-config`, `log-daemon-config`, `metric-provider-config`,
`metric-daemon-config`, `iceoryx2-metric-sink-config`, `metrics-config`,
`tracing-config`, `recorder-config`, `chrono-config`, `supervision-config`,
`application-config` and `probe-config` (all under `schemas/config/`; 22
registered schemas in total with ADR 0113/0115). The suite manifest schema is intentionally
lenient (`additionalProperties: true`) to match current `from_json` tolerance;
the metrics-bridge section rejects unknown keys and `metrics_bridge` remains
v1-compatible. Golden examples under `schemas/examples/` are validated by the
shared `cmake/json_schema_engine.py` through `cmake/check_json_schema_compatibility.py`;
generated C++ descriptors in `tools/json-contracts/` are drift-checked by
`cmake/check_json_contract_generated.py` and real emitters/loaders are covered
by `nexigen_json_schema_conformance_tests` without any production schema
dependency. `SuiteManifest`, `MetricsBridgeConfig` and `RecorderConfig` parse
through the owner-local generated production validator
(`src/exec/generated/json_schema_validation.hpp`; `recd.json` uses the
`src/recorder/generated/` mirror) before projection, keeping lenient unknown
keys and existing semantic checks; suite-manifest dependency-state
normalization uses the generated `normalize_suite_manifest_full` normalizer,
`RecorderConfig::from_json` uses the declared `manifest` profile for empty
`session_root` while the recorder daemon keeps full validation, and field
coverage including `parser-partial` is enforced by
`quality/json-schema-field-coverage.tsv`,
`tests/contracts/fixtures/field-coverage-probes.tsv`,
`cmake/check_json_schema_field_coverage.py` and
`cmake/check_json_schema_enforcement.py`
(`docs/agents/json-schema-production-validation.md`,
`docs/agents/json-schema-enforcement.md`, ADR 0110, ADR 0111).

## Examples

### 1. Minimal single daemon

One long-running application, reporting readiness, default `degrade` impact.

```json
{
  "version": 1,
  "suite_id": "minimal",
  "run_id": "run-1",
  "run_dir": "/var/run/nexigen/minimal",
  "artifacts_path": "/var/log/nexigen/minimal",
  "function_groups": [
    { "name": "RootFG", "states": ["Off", "Startup", "Run"], "initial_state": "Startup" },
    { "name": "app", "states": ["Off", "Running"], "initial_state": "Running" }
  ],
  "apps": [
    {
      "app": "sensor",
      "instance": "1",
      "command": "/opt/nexigen/sensor",
      "function_group": "app",
      "startup_configs": [
        { "state": "Running", "args": ["--config", "/etc/nexigen/sensor.json"] }
      ],
      "type": "daemon",
      "reporting": true,
      "impact_on_app_suite_operability": "degrade"
    }
  ]
}
```

### 2. Daemon + oneshot with dependency-ordered startup

A oneshot runs once the daemon has reported `Running`.

```json
{
  "version": 1,
  "suite_id": "setup",
  "run_dir": "/var/run/nexigen/setup",
  "artifacts_path": "/var/log/nexigen/setup",
  "function_groups": [
    { "name": "RootFG", "states": ["Off", "Startup", "Run"], "initial_state": "Startup" },
    { "name": "app", "states": ["Off", "Running"], "initial_state": "Running" }
  ],
  "apps": [
    {
      "app": "server",
      "instance": "1",
      "command": "/opt/nexigen/server",
      "function_group": "app",
      "type": "daemon",
      "reporting": true,
      "startup_configs": [
        { "state": "Running", "args": [] }
      ],
      "impact_on_app_suite_operability": "failure"
    },
    {
      "app": "migrate",
      "instance": "1",
      "command": "/opt/nexigen/migrate",
      "function_group": "app",
      "type": "oneshot",
      "reporting": false,
      "startup_configs": [
        {
          "state": "Running",
          "args": ["--once"],
          "dependencies": [
            { "process": "server", "state": "Running" }
          ]
        }
      ],
      "impact_on_app_suite_operability": "not_impact"
    }
  ]
}
```

### 3. Restart and impact policy

Three apps with the three impact levels, plus a per-app restart budget.

```json
{
  "version": 1,
  "suite_id": "policy",
  "run_dir": "/var/run/nexigen/policy",
  "artifacts_path": "/var/log/nexigen/policy",
  "suite_restart_attempts": 2,
  "suite_restart_delay_s": 5,
  "function_groups": [
    { "name": "RootFG", "states": ["Off", "Startup", "Run"], "initial_state": "Startup" },
    { "name": "app", "states": ["Off", "Running"], "initial_state": "Running" }
  ],
  "apps": [
    {
      "app": "critical",
      "instance": "1",
      "command": "/opt/nexigen/critical",
      "function_group": "app",
      "startup_configs": [
        { "state": "Running", "restart_attempts": 1, "restart_delay_s": 2 }
      ],
      "impact_on_app_suite_operability": "failure"
    },
    {
      "app": "best-effort",
      "instance": "1",
      "command": "/opt/nexigen/best-effort",
      "function_group": "app",
      "startup_configs": [
        { "state": "Running", "restart_attempts": 5, "restart_delay_s": 3 }
      ],
      "impact_on_app_suite_operability": "not_impact"
    }
  ]
}
```

### 4. State-dependent startup

The same binary launches with different arguments and environment depending on
the Function Group state it is started in.

```json
{
  "version": 1,
  "suite_id": "stateful",
  "run_dir": "/var/run/nexigen/stateful",
  "artifacts_path": "/var/log/nexigen/stateful",
  "function_groups": [
    { "name": "RootFG", "states": ["Off", "Startup", "Run"], "initial_state": "Startup" },
    { "name": "telemetry", "states": ["Off", "Running", "Degraded"], "initial_state": "Running" }
  ],
  "apps": [
    {
      "app": "collector",
      "instance": "1",
      "command": "/opt/nexigen/collector",
      "function_group": "telemetry",
      "startup_configs": [
        {
          "state": "Running",
          "args": ["--mode", "full"],
          "env": { "NEXIGEN_COLLECT_SCOPE": "all" }
        },
        {
          "state": "Degraded",
          "args": ["--mode", "reduced"],
          "env": { "NEXIGEN_COLLECT_SCOPE": "essential" }
        }
      ],
      "impact_on_app_suite_operability": "degrade"
    }
  ]
}
```

### 5. Least privilege, RT priority, resource groups, trusted platform

A child dropped to an unprivileged account, a resource group with a cgroup
budget, and a trust policy that requires executable digests.

```json
{
  "version": 1,
  "suite_id": "hardened",
  "run_dir": "/var/run/nexigen/hardened",
  "artifacts_path": "/var/log/nexigen/hardened",
  "resource_groups": [
    {
      "name": "bounded",
      "cpu_quota_us": 50000,
      "cpu_period_us": 100000,
      "memory_max_mb": 512,
      "memory_limit_mb": 1024
    }
  ],
  "trusted_platform": { "require_executable_digest": true, "require_non_root": true },
  "function_groups": [
    { "name": "RootFG", "states": ["Off", "Startup", "Run"], "initial_state": "Startup" },
    { "name": "app", "states": ["Off", "Running"], "initial_state": "Running" }
  ],
  "apps": [
    {
      "app": "worker",
      "instance": "1",
      "command": "/opt/nexigen/worker",
      "function_group": "app",
      "uid": 1000,
      "gid": 1000,
      "resource_group": "bounded",
      "executable_digest": "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
      "allow_rt_priority": false,
      "startup_configs": [
        { "state": "Running", "args": [] }
      ],
      "impact_on_app_suite_operability": "degrade"
    }
  ]
}
```

### 6. Settings integrity + time-base gate

The suite verifies its settings files and gates startup on the time base.

```json
{
  "version": 1,
  "suite_id": "integrity",
  "run_dir": "/var/run/nexigen/integrity",
  "artifacts_path": "/var/log/nexigen/integrity",
  "settings_digests": [
    { "path": "/etc/nexigen/metrics.json", "sha256": "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef" }
  ],
  "time_base": { "process": "nexigen-chronod" },
  "function_groups": [
    { "name": "RootFG", "states": ["Off", "Startup", "Run"], "initial_state": "Startup" },
    { "name": "app", "states": ["Off", "Running"], "initial_state": "Running" }
  ],
  "apps": [
    {
      "app": "telemetry",
      "instance": "1",
      "command": "/opt/nexigen/telemetry",
      "function_group": "app",
      "startup_configs": [
        { "state": "Running", "args": [] }
      ],
      "impact_on_app_suite_operability": "degrade"
    }
  ]
}
```

When `time_base.process` is set and `time_base.segment` is empty, the segment
defaults to `/nexigen-timebase-<suite_id>`; the suite gates on the time-base
daemon's published base before treating the application as ready.

### 7. Platform infrastructure in RootFG and group dependencies

RootFG daemons are ordinary applications with same-group dependencies; the
application groups remain off-like until the State Manager requests them after
RootFG reaches `Run`.

```json
{
  "version": 1,
  "suite_id": "platform",
  "run_id": "run-1",
  "run_dir": "/var/run/nexigen/platform",
  "artifacts_path": "/var/log/nexigen/platform",
  "function_groups": [
    {"name": "RootFG", "states": ["Off", "Startup", "Verify", "Run", "Shutdown", "Restart"], "initial_state": "Startup"},
    {"name": "rt-simulation", "states": ["Off", "Running"], "initial_state": "Off"},
    {"name": "verify-rt-simulation-result", "states": ["Off", "Running"], "initial_state": "Off"}
  ],
  "apps": [
    {
      "app": "chronod", "instance": "1", "command": "nexigen-chronod",
      "function_group": "RootFG", "reporting": false,
      "startup_configs": [
        {"state": "Startup"}, {"state": "Verify"}, {"state": "Run"}, {"state": "Shutdown"}
      ]
    },
    {
      "app": "recd", "instance": "1", "command": "nexigen-recd",
      "function_group": "RootFG",
      "startup_configs": [
        {"state": "Startup", "args": ["--app-name", "recd"], "dependencies": [{"process": "chronod", "state": "running"}]},
        {"state": "Verify", "args": ["--app-name", "recd"], "dependencies": [{"process": "chronod", "state": "running"}]},
        {"state": "Run", "args": ["--app-name", "recd"], "dependencies": [{"process": "chronod", "state": "running"}]},
        {"state": "Shutdown", "args": ["--app-name", "recd"], "dependencies": [{"process": "chronod", "state": "running"}]}
      ]
    },
    {
      "app": "sm", "instance": "1", "command": "nexigen-sm",
      "function_group": "RootFG",
      "startup_configs": [
        {"state": "Startup", "args": ["--config", "/etc/nexigen/sm.json", "--app-name", "sm"], "dependencies": [{"process": "recd", "state": "running"}]},
        {"state": "Run", "args": ["--config", "/etc/nexigen/sm.json", "--app-name", "sm"], "dependencies": [{"process": "recd", "state": "running"}]}
      ]
    }
  ]
}
```

The matching `sm.json` declares `rt-simulation` with
`start_requires: [{"group": "RootFG", "state": "Run"}]`, and
`verify-rt-simulation-result` with
`start_requires: [{"group": "rt-simulation", "state": "Shutdown"}]`; an LSM
`on_state` entry can request the verification group when simulation enters
`Shutdown`. Unknown groups/states and dependency cycles are rejected by
`validate(SmManifest)`.

---

## Code map

| Concern | File |
|---|---|
| Manifest structs | `include/nexigen/exec/suite/suite_manifest.hpp`, `app_spec.hpp`, `state_dependent_startup_config.hpp`, `execution_dependency.hpp`, `process_type.hpp`, `impact_on_app_suite_operability.hpp` |
| Platform / integrity sub-objects | `include/nexigen/exec/control/platform_controls.hpp`, `settings_digest.hpp` |
| Load + validate + JSON | `src/exec/suite/suite_manifest.cpp` |
| Real demo manifest | `examples/suite/run_suite_demo.sh` |
