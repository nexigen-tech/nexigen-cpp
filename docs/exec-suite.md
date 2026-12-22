# nexigen-exec application suites

`nexigen-exec` can supervise a coordinated set of applications from one JSON
manifest. Each application still runs as an independent instance with its own
per-instance supervisor; a detached **suite supervisor** owns restart and
impact policy for the set.

Single-instance forms remain available alongside the suite commands:

```bash
nexigen-exec start -- /opt/app --flag
nexigen-exec status /var/run/nexigen/app/1
nexigen-exec stop /var/run/nexigen/app/1
```

## Suite manifest

```json
{
  "version": 1,
  "suite_id": "hil",
  "execution_manager_name": "nexigen-exec",
  "run_id": "run-42",
  "run_dir": "/var/run/nexigen",
  "settings_path": "/etc/nexigen",
  "artifacts_path": "/var/log/nexigen",
  "log_level": "info",
  "suite_restart_attempts": 2,
  "suite_restart_delay_s": 10,
  "time_base": {"process": "chronod", "segment": "/nexigen-timebase-hil"},
  "background_cpu_affinity": [2],
  "execution_manager_control_thread": {"name": "suite-control", "cpus": [0, 1], "mode": "best_effort"},
  "execution_manager_logger_thread": {"name": "em-logger", "cpus": [2], "mode": "best_effort"},
  "function_groups": [
    {"name": "RootFG", "states": ["Off", "Startup", "Run", "Shutdown"], "initial_state": "Startup"},
    {"name": "app", "states": ["Off", "Running"], "initial_state": "Running"}
  ],
  "apps": [
    {
      "app": "plant",
      "instance": "1",
      "app_id": "PLANT_1",
      "command": "/opt/plant",
      "function_group": "app",
      "startup_configs": [
        {
          "state": "Running",
          "args": ["--bus", "can0", "--rate", "100"],
          "env": {"PLANT_MODE": "fast"},
          "restart_attempts": 3,
          "restart_delay_s": 2
        }
      ],
      "cpus": [0, 1],
      "idle_timeout_s": 0,
      "impact_on_app_suite_operability": "degrade",
      "type": "daemon",
      "reporting": true,
      "settings_path": "config/plant",
      "log_level": "debug"
    }
  ]
}
```

### Suite fields

| Field | Required | Meaning |
|---|---|---|
| `version` | yes | Must be `1`. |
| `suite_id` | yes | Safe identifier; also the suite metadata directory name. |
| `execution_manager_name` | no | Execution-manager telemetry name recorded in logs; empty selects `nexigen-exec`. |
| `run_id` | no | Copied into each application's identity. |
| `run_dir` | yes | Absolute control-file root. Instances live at `<run_dir>/<app>/<instance>/`. |
| `settings_path` | no | Absolute deployment settings source for the generated per-instance snapshot: optional `logging.json`, `metrics.json`, `tracing.json`, `chrono.json` and `supervision.json` (`application.json` is generated from the resolved background pool). |
| `artifacts_path` | yes | Absolute root for per-attempt logs, metrics, traces and timestamps. |
| `log_level` | no | Suite-wide `verbose`, `debug`, `info`, `warning`, `error`, `fatal`, or `off`. |
| `suite_restart_attempts` | no | Whole-suite relaunches for `failure` applications. Default `0`. |
| `suite_restart_delay_s` | no | Pause before a whole-suite relaunch. Default `5`. |
| `time_base` | no | `{"process": "<daemon app>", "segment": "/<shm name>"}`. Binds the time-base gate: dependents wait for the daemon to be `Running` **and** the published base to be `ready`, and the resolved `segment` is written into every application snapshot `chrono.json` as `segment_name`. `segment` defaults to `/nexigen-timebase-<suite_id>`; a segment without a process is rejected. |
| `background_cpu_affinity` | no | Suite-wide background core pool for the execution-manager logger and application workers; an application may override it. |
| `execution_manager_control_thread` | no | Thread spec (`name`, `cpus`, `policy`, `priority`, `mode`) for the CLI/suite-supervisor control thread. |
| `execution_manager_logger_thread` | no | Compatibility record for the EM logger thread; the logger worker follows `background_cpu_affinity`. |
| `resource_groups` | no | Named resource limits (CPUs, `RLIMIT_AS`, working directory, cgroup CPU/memory budget). |
| `trusted_platform` | no | Executable-digest and non-root policy. |
| `settings_digests` | no | SHA-256 digests verified before any application starts. |
| `cgroup_root` | no | cgroup v2 mount; empty selects `/sys/fs/cgroup`. |
| `function_group_port_mapping` | no | Authorized `(requester, Function Group)` pairs for SM transitions. |
| `function_groups` | no | Declared Function Groups and their states. |
| `apps` | yes | 1–256 application entries. |

Legacy `execution_manager_control_cpus` and `execution_manager_logger_cpus` arrays remain
accepted inputs and normalize to best-effort thread specs.

### Application fields

| Field | Required | Meaning |
|---|---|---|
| `app` | yes | Safe identifier; must not be `.suite`. |
| `instance` | yes | Safe identifier; `(app, instance)` must be unique. |
| `app_id` | no | Telemetry identifier: 1–16 bytes from `A-Z`, `a-z`, `0-9`, `_`, `-`. Unique within the suite; defaults to `app`; a longer or malformed name is a validation error, never a truncation. Passed to the child as `--app-id`. Two different suites may reuse a code. |
| `command` | yes | `argv[0]`, resolved through the child's `PATH` when relative. |
| `function_group` | yes | The single Function Group this application belongs to; written into the generated `supervision.json` (and enables supervision in the child). |
| `startup_configs` | yes | One or more state-dependent launch configurations: `state`, `args`, `env`, `startup_timeout_ms`, `termination_timeout_ms` (SIGTERM grace before SIGKILL, default `5000`), `restart_attempts`, `restart_delay_s`, and `dependencies`. |
| `cpus` | no | Allowed CPU indices; empty means no affinity restriction (or the resource group default). |
| `background_cpu_affinity` | no | Per-application override of the suite background core pool; must be a subset of the application CPUs. |
| `idle_timeout_s` | no | Terminate the application after this many seconds; `0` disables. |
| `impact_on_app_suite_operability` | no | `failure`, `degrade`, or `not_impact` (default `degrade`). |
| `type` | no | `daemon` (default) or `oneshot`; selects termination classification and readiness contract. |
| `reporting` | no | When `true` (default), readiness must be reported before the process is `Running`; `false` enters `Running` immediately. |
| `settings_path` | no | Settings source directory replacing the suite value (absolute or relative to the manifest); seeds the generated per-instance snapshot. |
| `log_level` | no | Per-application level overriding the suite level; written into snapshot `logging.json` as `initial_log_level`. |
| `resource_group` | no | Optional named resource-group binding. |
| `executable_digest` | no | Optional SHA-256 hex digest of the executable. |
| `uid` / `gid` | no | Optional target user/group for the child; `0` is rejected and `gid` requires `uid`. |
| `allow_rt_priority` | no | Keep `CAP_SYS_NICE` in the child's bounding set (incompatible with a non-root `uid`). |

## Settings resolution

The execution manager prepares one complete, self-contained settings snapshot
for every launch attempt under `<run_dir>/<app>/<instance>/settings/` with all
six files: `logging.json`, `metrics.json`, `tracing.json`, `chrono.json`,
`supervision.json` and `application.json`.

Per application the selected settings source starts from built-in defaults and,
when configured, the suite `settings_path`; an application `settings_path`
**replaces** the suite value and is resolved relative to the manifest
directory when relative. The manager loads the source files for the five
file-backed subsystems (`logging.json`, `metrics.json`, `tracing.json`,
`chrono.json`, `supervision.json`) **without applying environment variables
from the execution-manager process**, so the supervisor environment never
leaks into a child snapshot. It then applies only its own fields:

- the nested `sinks.iceoryx2` section is preserved, an explicitly configured
  `sinks.file` keeps its path inside the current attempt artifact directory
  (`log_root_directory` / `path`) so a source sink path cannot redirect the
  child outside it; the typical iceoryx2-only profile emits no `sinks.file`
  and no file-stream paths;
- the effective suite or application `log_level` is written as
  `initial_log_level` in `logging.json`;
- when `time_base.process` is bound, `chrono.json` keeps the source/default
  `required_domains`, `stale_after_ns` and `holdover_ns` while
  `segment_name` becomes the resolved suite `time_base.segment`
  (`/nexigen-timebase-<suite_id>` by default);
- `supervision.json` carries the application `function_group` as
  `function_group` while preserving source channel and claim overrides; and
- `application.json` carries the resolved background core pool as
  `background_cpus`.

The execution manager appends `--settings <instance_dir>/settings` to the
argv of a non-RootFG child after the manifest arguments and the reserved
`--app-name` / `--app-id` flags. Manifests do not need to (and should not)
repeat a manual `--settings` in `startup_configs[].args`; when an older
manifest still does, the application parser keeps the last value, so the
execution-manager snapshot still wins. Applications whose `function_group` is
`RootFG` are platform infrastructure: they receive only their explicit
manifest `args`/`env` and the reserved `NEXIGEN_*` identity environment, never
automatic `--settings`, `--app-id` or `--app-name` flags, and no application
snapshot is generated for them.

At application load time the resolution order is explicit and uniform:
`built-in defaults -> snapshot files (or built-in defaults when --settings is
absent) -> documented narrow environment overrides -> CLI overrides`. Only the
per-subsystem variables documented by the loaders take part
(`NEXIGEN_LOG_LEVEL`, `NEXIGEN_LOG_DIR`, `NEXIGEN_LOG_MAX_FILE_SIZE_BYTES`,
`NEXIGEN_LOG_CPU_AFFINITY`, `NEXIGEN_LOG_RING_CAPACITY`,
`NEXIGEN_LOG_MAX_PRODUCER_THREADS`, `NEXIGEN_LOG_MESSAGE_CAPACITY`,
`NEXIGEN_METRICS_COLLECT_INTERVAL_NS`, `NEXIGEN_TRACING_MAX_TRACERS`,
`NEXIGEN_TRACING_MAX_SPANS_PER_WINDOW`, `NEXIGEN_TRACING_WINDOW_NS`,
`NEXIGEN_CHRONO_CORE_MASK`, `NEXIGEN_CHRONO_COLLECT_INTERVAL_NS`); other
environment names do not change settings, and `NEXIGEN_FUNCTION_GROUP` remains
the legacy supervision toggle. An explicit `NEXIGEN_LOG_LEVEL` supplied in
`startup_configs[].env` is therefore a child-only environment override that
wins over the snapshot when the application loads.

The execution manager does **not** export an automatic `NEXIGEN_LOG_LEVEL`:
the effective level is delivered only through snapshot `logging.json`. When
neither the suite nor the application names a `log_level`, the merged settings
value from the source or defaults is kept. On the standalone no-`--settings`
path the application still applies the same documented narrow environment
overrides; its metrics collection interval remains one second unless a
documented environment override selected another cadence.

Identity variables (`NEXIGEN_*`) always win over manifest `env` values.

## Runtime artifacts

Each launch attempt has an artifact root and a separate attempt directory:

```
<run_dir>/<app>/<instance>/             # control files, resource.json, exit.json, settings/
<artifacts_path>/<suite_id>/<app>/<instance>/attempt-0001/
├── stdout.log
├── stderr.log
├── app.jsonl        # only when logging.json configures sinks.file
├── metrics.jsonl    # only when metrics.json configures sinks.file
├── traces.jsonl     # only when tracing.json configures sinks.file
└── chrono.jsonl     # only when the chrono file sink is configured
```

The typical iceoryx2 profile therefore creates only `stdout.log` and
`stderr.log`; nested `sinks.iceoryx2` settings and `NEXIGEN_RUN_ID` select the
run-scoped recorder services (`Nexigen/<run_id>/Log|Metrics|Tracing`).

A restart increments the attempt number and creates `attempt-0002`, and so on.
Earlier attempts are never truncated or overwritten. Control files
(`resource.json`, `exit.json`, `settings/`) stay in the instance directory and
are rewritten for the current attempt.

## RootFG infrastructure and Function Group dependencies

When the manifest declares `RootFG`, the supervisor requests only
`RootFG:Startup` at suite start. Platform daemons are ordinary `apps[]`
entries with `function_group: "RootFG"` and same-group dependencies; startup
confirms only after every bound RootFG process is ready. Application groups
remain in their off-like state until `RootFG` reaches `Run` and the State
Manager requests their transition.

```json
{
  "function_groups": [
    {"name": "RootFG", "states": ["Off", "Startup", "Verify", "Run", "Shutdown", "Restart"], "initial_state": "Startup"},
    {"name": "rt-simulation", "states": ["Off", "Running"], "initial_state": "Off"}
  ],
  "apps": [
    {
      "app": "recd", "instance": "1", "command": "nexigen-recd",
      "function_group": "RootFG",
      "startup_configs": [
        {"state": "Startup", "args": ["--session-root", "/var/lib/nexigen/sessions", "--app-name", "recd"]},
        {"state": "Verify", "args": ["--session-root", "/var/lib/nexigen/sessions", "--app-name", "recd"]},
        {"state": "Run", "args": ["--session-root", "/var/lib/nexigen/sessions", "--app-name", "recd"]},
        {"state": "Shutdown", "args": ["--session-root", "/var/lib/nexigen/sessions", "--app-name", "recd"]}
      ]
    },
    {
      "app": "sm", "instance": "1", "command": "nexigen-sm",
      "function_group": "RootFG",
      "startup_configs": [
        {"state": "Startup", "args": ["--config", "/etc/nexigen/sm.json", "--app-name", "sm"],
         "dependencies": [{"process": "recd", "state": "running"}]},
        {"state": "Verify", "args": ["--config", "/etc/nexigen/sm.json", "--app-name", "sm"],
         "dependencies": [{"process": "recd", "state": "running"}]},
        {"state": "Run", "args": ["--config", "/etc/nexigen/sm.json", "--app-name", "sm"],
         "dependencies": [{"process": "recd", "state": "running"}]},
        {"state": "Shutdown", "args": ["--config", "/etc/nexigen/sm.json", "--app-name", "sm"],
         "dependencies": [{"process": "recd", "state": "running"}]}
      ]
    }
  ]
}
```

The companion State Manager manifest expresses cross-group order with
`start_requires` and post-transition triggers (`on_state`):

```json
{
  "function_groups": [
    {
      "name": "rt-simulation", "states": ["Off", "Running", "Shutdown"],
      "allowed_transitions": [
        {"from": "Off", "to": "Running"},
        {"from": "Running", "to": "Shutdown"},
        {"from": "Shutdown", "to": "Off"}
      ],
      "start_requires": [{"group": "RootFG", "state": "Run"}],
      "application_group": true
    },
    {
      "name": "verify-rt-simulation-result", "states": ["Off", "Running"],
      "allowed_transitions": [{"from": "Off", "to": "Running"}],
      "start_requires": [{"group": "rt-simulation", "state": "Shutdown"}],
      "application_group": true
    }
  ],
  "state_machines": [{
    "name": "rt-simulation-lsm", "function_group": "rt-simulation",
    "states": ["Off", "Running", "Shutdown"], "initial_state": "Off",
    "actions": [{"type": "RequestFunctionGroupState", "function_group": "verify-rt-simulation-result", "target_state": "Running"}],
    "transitions": [
      {"from": "Off", "to": "Running", "actions": []},
      {"from": "Running", "to": "Shutdown", "actions": []},
      {"from": "Shutdown", "to": "Off", "actions": []}
    ],
    "on_state": [{"state": "Shutdown", "actions": [0]}]
  }]
}
```

`on_state` actions run only after the EM confirms the transition; a failed
transition or timeout discards them. Guards are evaluated before leaving an
off-like state and do not block shutdown transitions.

## Restart and impact policy

Restarts happen only on **abnormal termination**: a non-zero exit code or death
by a signal. Exit code `0` and an operator-issued `stop` are final.

| Impact | On abnormal termination | Budget | On exhaustion |
|---|---|---|---|
| `failure` | Stop the whole suite, wait `suite_restart_delay_s`, relaunch every application with new attempt directories | `suite_restart_attempts` (shared) | Suite `failed`, reason `restart_exhausted` |
| `degrade` | Retry only that application after `restart_delay_s` | Its `restart_attempts` | Application `failed`, suite `degraded` |
| `not_impact` | Retry only that application after `restart_delay_s` | Its `restart_attempts` | Application `failed`, suite state unchanged |

A `failure` application ignores its own `restart_attempts`/`restart_delay_s`:
the suite-wide budget applies. Per-application counters reset on a whole-suite
relaunch; attempt numbers keep increasing so artifact directories stay unique.

## Commands

```bash
# Start the detached suite supervisor.
nexigen-exec start --config /etc/nexigen/hil.json

# Aggregate + per-application state, text or JSON.
nexigen-exec status --config /etc/nexigen/hil.json
nexigen-exec status --suite-dir /var/run/nexigen/.suite/hil --json

# Final stop: SIGTERM, grace, SIGKILL; no restarts.
nexigen-exec stop --config /etc/nexigen/hil.json --grace 10
nexigen-exec stop --suite-dir /var/run/nexigen/.suite/hil
```

`--config` resolves the suite directory from the manifest; `--suite-dir`
addresses it directly. Both report the same state. `status` returns `0` for any
known state; the state itself is the payload.

Suite metadata lives in `<run_dir>/.suite/<suite_id>/`:

- `suite.json` — suite resource record;
- `suite-state.json` — aggregate and per-application state, attempt, artifact
  directory, and restart counters;
- `suite-exit.json` — final `stopped`/`failed` outcome and reason;
- `stop.request` — empty marker used by `stop`.

## Execution manager logging

`nexigen-exec` writes its own JSONL log through `nexigen::logging::FileLogger`:

```text
<artifacts_path>/<suite_id>/execution_manager.jsonl
```

When no manifest is available (single-instance commands, invalid manifest, or
unreadable suite metadata), it uses:

```text
<cwd>/.nexigen-exec/execution_manager.jsonl
```

Level selection is:

1. suite manifest `log_level`;
2. `initial_log_level` from `<settings_path>/logging.json`;
3. `info`.

`--suite-dir` uses the settings path recorded in `suite.json` and the
same file-level fallback. Per-application `log_level` does not affect the
execution manager.

Operational logger fields from `logging.json` are honored when the file loads:
`max_file_size_bytes` (size segmentation) and `spam_protection` (anti-spam/rate
throttle); `worker_poll_interval_us` controls the worker poll ceiling. Path, file
name, app name, and scheduled rotation remain execution-manager-specific:
`execution_manager.jsonl`, app `nexigen-exec` (or `execution_manager_name`),
and `RotationSchedule::None`. Without a file, the execution manager uses no size
limit and no throttle.

The log contains CLI `command` records and suite-supervisor lifecycle records
(`suite_started`, `app_launch`, `app_exit`, `retry_scheduled`, `app_failed`,
`suite_restart`, `stop_requested`, `suite_stopped`, `suite_failed`,
`thread_spec_warning`). Logging is best-effort: failures never change command
results or supervision policy.

The logger worker is flushed and joined before every fork performed after
initialization, then recreated afterwards. Before `_exit`, accepted records are
flushed.

## Execution manager thread affinity

The shared `CpuSet`/`ThreadSpec` contract and the report semantics are documented
in [`thread-management.md`](thread-management.md).

```json
{
  "execution_manager_control_thread": {
    "name": "suite-control",
    "cpus": [0, 1],
    "policy": "other",
    "priority": 0,
    "mode": "best_effort"
  },
  "execution_manager_logger_thread": {
    "name": "em-logger",
    "cpus": [2, 64],
    "policy": "rr",
    "priority": 40,
    "mode": "required"
  }
}
```

- Each spec accepts `name` (up to 15 bytes), `cpus` (0–1023), `policy`
  (`other`, `fifo`, `rr`), `priority`, and `mode` (`best_effort` or `required`).
  Empty `cpus` means inherited placement. Legacy
  `execution_manager_control_cpus` and `execution_manager_logger_cpus` arrays
  remain valid inputs and normalize to best-effort specs.
- The control spec is applied on the CLI/suite-supervisor calling thread through
  `apply_execution_manager_thread_spec`; the logger worker follows the suite
  `background_cpu_affinity` pool (the `execution_manager_logger_thread` record is
  retained for compatibility).
- Best-effort failures are warnings/partial startup reports and do not stop
  supervision. The warning is rendered from the resulting `ThreadApplyReport`:
  it names which of name, affinity, and scheduler were requested, applied, and
  failed, plus the first error, so a partial application never masquerades as an
  entirely unpinned or invalid-CPU thread. Required failures abort initialization
  before applications are launched; there is no silent fallback to `other` or an
  unpinned worker.
- The suite supervisor reports its control-thread warning on stderr (it forks
  before the logger bridge is available); the CLI path records
  `event=thread_spec_warning thread=control detail=<report>` once the execution
  manager log is active.
- Application processes and per-instance supervisors do not inherit the control
  pin. Forked children reset to all online CPUs, and an application with
  explicit `cpus` applies that list afterwards.
- `suite.json` records both thread specs so `stop --suite-dir` and
  `status --suite-dir` can reproduce the affinity without the manifest.

## Limitations

- Applications launch in manifest order; a dependency declared in a
  state-dependent startup configuration holds the dependent until the dependency
  reaches the required state. When `time_base` is bound, the dependent also waits
  for the published base to report `ready`, and an application that exits with
  the `time_base_lost` code is not retried until the daemon is running again.
- No dynamic manifest reload.
- No scheduled log rotation; every application attempt keeps its own files, so
  disk usage grows with attempts. The execution-manager log also uses no scheduled
  rotation; `max_file_size_bytes` from `logging.json` may create segments.
- If the suite supervisor dies, per-instance supervisors keep the applications
  running and `status`/`stop` still work, but automatic restarts stop.
- Stopping an individual suite member directly is not supported; use the suite
  stop command so the supervisor does not treat the stop as a failure.
