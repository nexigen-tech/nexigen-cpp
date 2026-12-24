# tools/nexigen-probe Specification

## Purpose

Defines the optional privileged `nexigen-probe` L2 host tool: its opt-in isolated build, default-disabled JSON configuration and serialization, least-privilege read-only execution, lifecycle/health/status, bounded offline snapshots, graceful per-source degradation, and packaging contract.

## Requirements

### Requirement: Tool location and opt-in isolated build

`nexigen-probe` SHALL be a Linux-only C++23 executable under `tools/nexigen-probe/` with tool-local libraries, built only when `NEXIGEN_BUILD_PROBE=ON` (default `OFF`). It SHALL build with `NEXIGEN_ENABLE_COM=OFF` and `ON`, SHALL NOT require COM, Rust, or new third-party libraries, and SHALL install only the executable in `<prefix>/bin` when enabled. Shared protocol code SHALL live in the tool-only `tools/probe-protocol/` library and SHALL install no headers.

#### Scenario: Disabled build omits the probe

- **WHEN** the project is configured with `NEXIGEN_BUILD_PROBE=OFF`
- **THEN** the `nexigen-probe` target, its tests, and its install rule are absent and existing tools build unchanged

#### Scenario: Enabled Linux build works without COM

- **WHEN** the project is configured on Linux with `NEXIGEN_BUILD_PROBE=ON` and `NEXIGEN_ENABLE_COM=OFF`
- **THEN** `nexigen-probe` and its unit tests build and register without any Rust or iceoryx2 dependency

#### Scenario: Non-Linux configuration is rejected

- **WHEN** the project is configured with `NEXIGEN_BUILD_PROBE=ON` on a non-Linux platform
- **THEN** configuration fails with a clear Linux-only diagnostic

#### Scenario: Install contains only the executable

- **WHEN** a build with `NEXIGEN_BUILD_PROBE=ON` is installed into a scratch prefix
- **THEN** `<prefix>/bin/nexigen-probe` exists and no probe or probe-protocol headers are installed under `<prefix>/include`

### Requirement: Default-disabled runtime and JSON configuration

`nexigen-probe` SHALL default to disabled: without `--config` or with all sources disabled it performs no privileged syscalls, opens no endpoint/capture, and reports `Disabled`. `--config <path>` SHALL load `ProbeConfig` JSON with `sampling_interval_ms` (default `1000`), source ring settings, selectors, IPC settings, offline limits, per-role placement, and resource limits. Malformed, wrong-typed, unknown-source/role, or out-of-range config SHALL fail before resources open.

#### Scenario: Missing or disabled config stays inert

- **WHEN** `nexigen-probe` runs without `--config` or with all five sources (PMU, resctrl, eBPF, NVMe, GPU) disabled
- **THEN** it opens no perf, bpf, resctrl, NVMe, or GPU resources and no Unix socket, writes no snapshot, and reports lifecycle state `Disabled`

#### Scenario: Config enables selected sources with default cadence

- **WHEN** a valid config enables PMU and omits `sampling_interval_ms`
- **THEN** the loaded configuration has a 1000 ms interval aligned with the observer/bridge platform default and enables only the PMU source with its configured bounded ring sizes and selectors

#### Scenario: Invalid configuration fails before resource access

- **WHEN** the config is malformed, contains an unknown source/role, an out-of-range interval/ring/queue/limit/CPU id, or a wrong-typed field
- **THEN** startup exits non-zero naming the rejected field and creates no endpoint, privileged fd, or capture file

### Requirement: Configuration and snapshot value serialization

`ProbeConfig` and its nested types (`ProbeSourceConfig`, `ProbeSelectors`, `ProbeIpcConfig`, `ProbeOfflineConfig`, `ProbeThreadPlacement`, `ProbeSourcePlacements`, `ProbePlacementConfig`, `ProbeCgroupLimitsConfig`, `ProbeResourceLimitsConfig`) plus `ProbeSnapshotSummary` SHALL provide member/free `to_string()`, ADL `to_json`/`from_json` (`JSON_NOEXCEPTION=1`), and `std::formatter` equal to `to_string()`. Deserialization SHALL be non-throwing and leave destinations unchanged for hostile JSON.

#### Scenario: Configuration structs round-trip and render

- **WHEN** each of `ProbeConfig`, `ProbeSourceConfig`, `ProbeSelectors`, `ProbeIpcConfig`, `ProbeOfflineConfig`, `ProbeThreadPlacement`, `ProbeSourcePlacements`, `ProbePlacementConfig`, `ProbeCgroupLimitsConfig`, and `ProbeResourceLimitsConfig` passes through member/free `to_string()`, `std::format`, and JSON `to_json`/`from_json`
- **THEN** every field is recovered, free `to_string` equals the member result, and formatter output equals `to_string()`

#### Scenario: Snapshot summary round-trips and renders

- **WHEN** a populated `ProbeSnapshotSummary` passes through JSON, member/free `to_string()`, and `std::format`
- **THEN** all fields survive the round-trip and the formatter renders the same diagnostic text

#### Scenario: Hostile configuration JSON is ignored without throwing

- **WHEN** `from_json` for any configuration struct or `ProbeSnapshotSummary` receives an array, wrong-typed fields, or an invalid enum name under `-fno-exceptions`
- **THEN** the call returns normally and the destination keeps its previous values

### Requirement: Probe thread CPU placement

`nexigen-probe` SHALL support per-role thread CPU placement via `ProbePlacementConfig` with `default` and overrides for `main`, `sources` (`pmu`, `resctrl`, `ebpf`, `nvme`, `gpu`), `dispatcher`, `endpoint`, and `offline_writer`. Each role SHALL resolve `CpuSet`/`ThreadApplyMode`, apply a `runtime::ThreadSpec` before its thread body, and use `SCHED_OTHER` priority 0 (never RT). Invalid CPU ids or role keys fail config validation before resources open.

#### Scenario: Default placement inherits affinity

- **WHEN** a valid config omits `placement`
- **THEN** started probe threads preserve inherited CPU affinity, apply their names with `SCHED_OTHER` priority 0, and health reports every used role applied

#### Scenario: Per-role placement applies before thread bodies

- **WHEN** config sets a non-empty `placement.default` and overrides for source collectors, `dispatcher`, `endpoint`, and `offline_writer`
- **THEN** each started thread runs on its resolved CPU set before entering its body, and config/status diagnostics report resolved role specs

#### Scenario: Best-effort placement failure stays observable

- **WHEN** a `best_effort` role's affinity syscall fails
- **THEN** that role starts unpinned, its failed-role bit and diagnostic appear in health/status, and the probe keeps serving

#### Scenario: Required placement failure aborts startup

- **WHEN** a `required` role's affinity syscall fails
- **THEN** startup reports `Failed`, exits non-zero, and opens no endpoint or capture

#### Scenario: Offline mode applies source and writer roles

- **WHEN** offline capture runs with source and `offline_writer` placement configured
- **THEN** capture and writer threads use their resolved CPU sets, no endpoint is opened, and no unused endpoint role is reported failed

### Requirement: Probe process resource limits

`nexigen-probe` SHALL support `ProbeResourceLimitsConfig.memory_limit_bytes` and `max_open_files` as process-local limits. Non-zero values SHALL be validated against the computed startup allocation/fd plan and inherited hard limits, then applied lowering-only as `RLIMIT_AS` before source preallocation and `RLIMIT_NOFILE` before opening source or endpoint descriptors; invalid, insufficient, or above-hard-limit requests fail before resources open.

#### Scenario: Memory limit applies before preallocation

- **WHEN** config sets `memory_limit_bytes` at or above the computed startup allocation plan and within the inherited hard limit
- **THEN** `RLIMIT_AS` is lowered before source rings, queues, PMU tables, and eBPF maps are allocated and health/status reports the applied limit

#### Scenario: Open-file limit applies before resource opens

- **WHEN** config sets `max_open_files` at or above the computed fd requirement and within the inherited hard limit
- **THEN** `RLIMIT_NOFILE` is lowered before source or endpoint descriptors open and health/status reports the applied value

#### Scenario: Invalid or insufficient resource limits fail first

- **WHEN** a non-zero `memory_limit_bytes` or `max_open_files` is out of bounds, below the computed startup plan, or above the inherited hard limit
- **THEN** startup exits non-zero naming the rejected limit and opens no resource, endpoint, or capture file

### Requirement: Inherited cgroup limit verification

`nexigen-probe` SHALL verify optional inherited cgroup v2 constraints (`expected_path`, `cpu_quota_us`/`cpu_period_us`, `memory_max_bytes`, `pids_max`) by reading `/proc/self/cgroup` and own cgroup files only. It SHALL require normalized path equality, numeric `cpu.max` with effective quota/period no greater than configured, and numeric `memory.max`/`pids.max` no greater than configured; mismatch, missing file, or `max` fails startup before resources or endpoint; probe never writes cgroup files.

#### Scenario: Matching inherited cgroup is verified read-only

- **WHEN** config declares an expected cgroup path and limits matching the inherited cgroup v2 values
- **THEN** startup reads own cgroup files, health/status reports the verified limits, and no cgroup write or creation occurs

#### Scenario: Cgroup mismatch or missing limit rejects startup

- **WHEN** the actual cgroup path differs, a required cgroup file is missing or contains `max`, or its effective CPU/memory/pids budget exceeds the configured constraint
- **THEN** startup reports `Failed`, exits non-zero, and opens no source resource or endpoint

### Requirement: Least-privilege capability selection and dropping

`nexigen-probe` SHALL run as root or with only capabilities required by enabled sources: `CAP_PERFMON` for PMU/eBPF, `CAP_BPF` for eBPF, `CAP_SYS_ADMIN` for monolithic BPF/NVMe admin, and `CAP_SYS_PTRACE` for cross-process perf access. After initializing fds/maps/programs it SHALL drop capabilities no longer needed, clear unnecessary permitted/effective sets, and set `no_new_privs`. Missing capability or permission SHALL disable only that source with a diagnostic naming source and capability.

#### Scenario: Root drops capabilities after initialization

- **WHEN** the probe starts as root with only PMU enabled
- **THEN** after opening its own perf events it clears effective and permitted capabilities, sets `no_new_privs`, and retains no write-capable privilege

#### Scenario: Explicit capabilities enable sources without full root

- **WHEN** the probe runs with only `CAP_PERFMON` and `CAP_BPF` and enables PMU and eBPF
- **THEN** those sources start without requiring uid 0 and no additional capability is requested

#### Scenario: Missing capability reports least-privilege failure

- **WHEN** an enabled source lacks its required capability or permission
- **THEN** status names the source, state, reason, and required capability (`CAP_PERFMON`, `CAP_BPF`, `CAP_SYS_ADMIN`, or `CAP_SYS_PTRACE`), other sources continue, and the probe does not attempt privilege escalation, mounting, or permission changes

### Requirement: Strict read-only operation and no control surface

`nexigen-probe` SHALL be strictly read-only: it SHALL NOT write `/proc`, `/sys`, `/proc/irq`, tracefs, or sysctls, SHALL NOT mount filesystems or modify existing perf/BPF/tracing state, and SHALL expose no control or actuation endpoints/commands for host, suite, or application state. With eBPF enabled it SHALL only load/attach its own bounded reviewed programs and maps; disabled eBPF SHALL make no `bpf()` calls. Only signal self-lifecycle and own endpoint/offline files are permitted.

#### Scenario: No mutating host access on read paths

- **WHEN** the probe runs startup, sampling, status, and shutdown with read-only sources enabled
- **THEN** no open/write path targets `/proc` for writing, `/sys` for writing, `/proc/irq`, or tracefs, and no mount, chmod-on-host, or sysctl call occurs

#### Scenario: eBPF is opt-in and limited to own objects

- **WHEN** eBPF is disabled, or enabled after capability and feature checks pass
- **THEN** disabled eBPF makes zero `bpf()` syscalls while enabled eBPF only loads/attaches its own bounded programs, preallocated maps, and own perf/tracepoint hooks without modifying other kernel tracing objects

#### Scenario: Control and actuation requests are rejected

- **WHEN** an endpoint client or CLI tries a control, write, configuration-reload, or actuation request
- **THEN** the request is rejected with an error and no host, suite, or application state changes

### Requirement: Lifecycle state machine

`nexigen-probe` SHALL expose `ProbeLifecycleState` (`Disabled`, `Starting`, `Running`, `Degraded`, `Stopping`, `Stopped`, `Failed`). Startup SHALL validate config, initialize enabled sources, drop privileges, then open the endpoint; SIGTERM/SIGINT SHALL stop accepting, finalize/close resources, and report `Stopped`; fatal config or endpoint failure SHALL report `Failed` with non-zero exit.

#### Scenario: Startup follows validate-initialize-drop-serve order

- **WHEN** a valid configuration with available sources starts
- **THEN** lifecycle reports `Starting` during setup, privileges are dropped before the endpoint accepts clients, and `Running` reports per-source health

#### Scenario: Signal triggers graceful shutdown

- **WHEN** the running probe receives SIGTERM or SIGINT
- **THEN** it stops accepting clients, closes sources/endpoint, removes its socket path, finalizes any offline capture, and exits with `Stopped`

#### Scenario: Fatal startup failure is Failed

- **WHEN** configuration is rejected or the endpoint cannot be secured
- **THEN** the probe reports `Failed`, exits non-zero, and leaves no listening socket

### Requirement: Health and status diagnostics

`nexigen-probe` SHALL expose `ProbeHealthStatus` with `ProbeSourceHealth` entries (`ProbeSourceState`: `Disabled`/`Available`/`Degraded`/`Unavailable`, `ProbeDegradationReason`, counters). Status SHALL report lifecycle, privilege-drop, placement masks, resource/cgroup limits, client aggregates (connected, enqueued/sent/dropped batch/byte counters), and source state/reason/counters via status JSON; `--validate-config` reports config/capability diagnostics; unreachable `--status` exits non-zero.

#### Scenario: Status and validation are cold diagnostics

- **WHEN** `--validate-config` runs or `--status` queries a reachable endpoint, or `--status` finds no reachable endpoint
- **THEN** healthy calls emit `ProbeHealthStatus` JSON and exit zero, while an unreachable endpoint exits non-zero with an explicit unavailability diagnostic

#### Scenario: Health reports privilege drop and source states

- **WHEN** a client requests status after startup
- **THEN** the response reports lifecycle state, whether privileges were dropped, placement applied/failed role masks, effective resource/cgroup limits, client aggregate counters, and each source's state, degradation reason, and counters

### Requirement: CLI modes and exit behavior

`nexigen-probe` SHALL support `--config <path>`, `--validate-config`, `--status`, `--offline-capture <path>`, `--offline-inspect <path>`, `--help`, and read-only introspection options `--clients`, `--metrics`, `--values`, `--watch`, filters (`--source`, `--metric`, `--entity`, `--cgroup`, `--device`), and `--format`. Validation opens no sources/endpoint, offline capture no IPC endpoint, inspect no collection/privilege use; rejected config/operation or corrupt snapshot exits non-zero.

#### Scenario: Help lists supported modes

- **WHEN** `nexigen-probe --help` runs
- **THEN** the output documents the config, validation, status, clients, metrics, values, watch, filters, format, offline capture, offline inspect, and help options and exits zero

#### Scenario: Validate mode touches no privileged resource

- **WHEN** `nexigen-probe --config <path> --validate-config` runs with a valid config
- **THEN** it prints configuration and capability diagnostics and exits zero without opening perf, bpf, resctrl, NVMe, GPU, or IPC resources

### Requirement: Terminal probe introspection queries

`nexigen-probe` SHALL provide read-only introspection modes `--clients`, `--metrics`, `--values`, `--watch` (and `--status`) using `--config` IPC settings without initializing sources or requiring root. One-shot queries SHALL support bounded filters and `--format json|table` (default `json`); `--watch` SHALL stream newline-delimited JSON batches/gaps/health until SIGINT. Query failures SHALL exit non-zero with redacted diagnostics.

#### Scenario: Status includes client aggregate summary

- **WHEN** `--status` runs after authenticated clients have received batches
- **THEN** `ProbeHealthStatus` JSON reports connected client count and enqueued/sent/dropped batch/byte totals without exposing tokens or client payloads

#### Scenario: Clients query reports sessions and transfer counters

- **WHEN** `--clients` queries a probe serving clients (including the query connection itself)
- **THEN** `ListClients` returns peer pid/uid/gid, connection flags, source mask, queue depth, timestamps, enqueued/sent/dropped batches and bytes, gaps/resyncs, and marks the query session `self_query`

#### Scenario: Metrics query lists the available catalog

- **WHEN** `--metrics` runs, optionally filtered by `--source`
- **THEN** `ListMetrics` returns the fixed catalog entries with source/metric/unit/scope/label flags and current source state/reason, including disabled or degraded sources without fabricating series

#### Scenario: Values query returns paginated cached values

- **WHEN** `--values` runs with optional filters and cached samples/gaps exist
- **THEN** paged `QueryValues` responses return up to the configured value-page limit with `next_cursor` until exhausted, including timestamps/validity/gap flags and no fabricated values; an empty cache returns an empty valid result without triggering sampling

#### Scenario: Values query filters and page bounds reject bad input

- **WHEN** a filter, cursor, or limit is invalid, or the peer/server does not support the query kind
- **THEN** the request is rejected with `InvalidRequest`/`Unsupported`, the CLI exits non-zero with a redacted diagnostic, and no probe/config/host state changes

#### Scenario: Watch streams read-only events until interrupted

- **WHEN** `--watch` connects with optional filters and receives batches, gaps, or health updates
- **THEN** it emits one newline-delimited JSON object per received message and exits cleanly on SIGINT without sending any control request

#### Scenario: Formatting and error exits stay bounded

- **WHEN** one-shot query output is requested with `--format table` or the default `json`, or the endpoint is unreachable/unauthorized/version-mismatched
- **THEN** JSON is canonical default, table columns are deterministic, and failures exit non-zero with a redacted diagnostic on stderr and no stdout payload

#### Scenario: Query modes do not start a local probe service

- **WHEN** an introspection mode runs with a config that enables sources
- **THEN** it opens only the authenticated client socket, initializes no source/perf/bpf/cgroup resources, opens no endpoint or capture, and requires no root privilege

### Requirement: Graceful per-source degradation

When a PMU, resctrl, eBPF, NVMe, or GPU source lacks permission, hardware, or a required kernel feature, `nexigen-probe` SHALL degrade only that source (`Degraded` or `Unavailable` with a typed `ProbeDegradationReason` and diagnostic), keep healthy sources and health/status serving, never fabricate zero values, never retry via privilege escalation, and emit a gap marker for that source. Losing a source mid-run SHALL emit a gap marker and resume series after recovery.

#### Scenario: Missing permission or hardware isolates one source

- **WHEN** an enabled source reports permission denial, missing hardware, or an unsupported kernel feature
- **THEN** that source is `Degraded`/`Unavailable` with its reason while other enabled sources remain `Available` and no series values are invented for the failed source

#### Scenario: Mid-run source loss and recovery produce gaps

- **WHEN** an available source becomes unavailable and later becomes available again
- **THEN** its stream carries a gap marker covering the loss and resumes with fresh values; counter resets produce a reset gap rather than a negative or wrapped value

#### Scenario: All enabled sources unavailable still serves health

- **WHEN** every enabled source is unavailable at startup
- **THEN** the probe enters `Degraded`, keeps the health/status endpoint serving, and does not crash or exit

### Requirement: Bounded offline snapshot write and read

`nexigen-probe --offline-capture <path>` SHALL collect configured sources into a versioned bounded snapshot, stopping at `max_samples`, `max_bytes`, or SIGTERM and atomically finalizing a complete or limit-truncated file with magic, version, schema version, timestamps, counts, CRCs, and live series/gap schema. `--offline-inspect <path>` SHALL validate the file and stream-report `ProbeSnapshotSummary`; corrupt, truncated, or oversized input SHALL be rejected with bounded memory.

#### Scenario: Offline capture is bounded and finalizes atomically

- **WHEN** offline capture reaches its configured sample or byte limit or receives SIGTERM
- **THEN** it stops collecting, marks limit truncation when applicable, closes and atomically renames the snapshot to the requested path, and opened no listening socket

#### Scenario: Offline inspect validates and summarizes

- **WHEN** `--offline-inspect` reads a finalized snapshot
- **THEN** it verifies header, record sizes, schema version, and CRCs, reports `ProbeSnapshotSummary` JSON, and exits zero

#### Scenario: Corrupt or unbounded snapshot input is rejected

- **WHEN** `--offline-inspect` reads a file with bad magic/version, a truncated or CRC-invalid record, or a payload exceeding the configured/format bound
- **THEN** it exits non-zero with a diagnostic and uses bounded memory without emitting fabricated series

#### Scenario: Offline write failure leaves no partial target

- **WHEN** the offline capture path is unwritable or finalization fails
- **THEN** the probe removes its temporary file, exits non-zero with a diagnostic, and leaves no partial snapshot at the target path
