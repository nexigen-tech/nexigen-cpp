# Spec Delta

## Purpose

Defines the optional privileged `nexigen-probe` L2 host tool: its opt-in isolated build, default-disabled JSON configuration and serialization, least-privilege read-only execution, lifecycle/health/status, bounded offline snapshots, graceful per-source degradation, and packaging contract.

## ADDED Requirements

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

`nexigen-probe` SHALL default to disabled: without `--config` or with every source disabled it performs no privileged syscalls, opens no endpoint/capture, and reports `Disabled`. `--config <path>` SHALL load `ProbeConfig` JSON with `sampling_interval_ms` (default `1000`), per-source enable and bounded ring settings, bounded cgroup/process/device selectors, IPC settings, and offline path/limits. Malformed, wrong-typed, unknown-source, or out-of-range config SHALL fail before opening resources.

#### Scenario: Missing or disabled config stays inert

- **WHEN** `nexigen-probe` runs without `--config` or with all five sources (PMU, resctrl, eBPF, NVMe, GPU) disabled
- **THEN** it opens no perf, bpf, resctrl, NVMe, or GPU resources and no Unix socket, writes no snapshot, and reports lifecycle state `Disabled`

#### Scenario: Config enables selected sources with default cadence

- **WHEN** a valid config enables PMU and omits `sampling_interval_ms`
- **THEN** the loaded configuration has a 1000 ms interval aligned with the observer/bridge platform default and enables only the PMU source with its configured bounded ring sizes and selectors

#### Scenario: Invalid configuration fails before resource access

- **WHEN** the config is malformed, contains an unknown source, an out-of-range interval/ring/queue/limit, or a wrong-typed field
- **THEN** startup exits non-zero naming the rejected field and creates no endpoint, privileged fd, or capture file

### Requirement: Configuration and snapshot value serialization

`ProbeConfig`, `ProbeSourceConfig`, `ProbeSelectors`, `ProbeIpcConfig`, `ProbeOfflineConfig`, and `ProbeSnapshotSummary` SHALL provide member and free `to_string()`, ADL `to_json`/`from_json` under `JSON_NOEXCEPTION=1`, and `std::formatter` specializations whose output equals `to_string()`. Deserialization SHALL be non-throwing and SHALL leave the destination unchanged for wrong-typed or hostile JSON.

#### Scenario: Configuration structs round-trip and render

- **WHEN** each of `ProbeConfig`, `ProbeSourceConfig`, `ProbeSelectors`, `ProbeIpcConfig`, and `ProbeOfflineConfig` passes through member/free `to_string()`, `std::format`, and JSON `to_json`/`from_json`
- **THEN** every field is recovered, free `to_string` equals the member result, and formatter output equals `to_string()`

#### Scenario: Snapshot summary round-trips and renders

- **WHEN** a populated `ProbeSnapshotSummary` passes through JSON, member/free `to_string()`, and `std::format`
- **THEN** all fields survive the round-trip and the formatter renders the same diagnostic text

#### Scenario: Hostile configuration JSON is ignored without throwing

- **WHEN** `from_json` for any configuration struct or `ProbeSnapshotSummary` receives an array, wrong-typed fields, or an invalid enum name under `-fno-exceptions`
- **THEN** the call returns normally and the destination keeps its previous values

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

`nexigen-probe` SHALL expose `ProbeHealthStatus` with per-source `ProbeSourceHealth` (`ProbeSourceState`: `Disabled`/`Available`/`Degraded`/`Unavailable`, `ProbeDegradationReason`, counters). Health SHALL report lifecycle, per-source state/reason, privilege-drop state, and counters through protocol status and cold JSON `--status`; `--validate-config` SHALL report config/capability diagnostics; unreachable `--status` SHALL exit non-zero naming unavailability.

#### Scenario: Status and validation are cold diagnostics

- **WHEN** `--validate-config` runs or `--status` queries a reachable endpoint, or `--status` finds no reachable endpoint
- **THEN** healthy calls emit `ProbeHealthStatus` JSON and exit zero, while an unreachable endpoint exits non-zero with an explicit unavailability diagnostic

#### Scenario: Health reports privilege drop and source states

- **WHEN** a client requests status after startup
- **THEN** the response reports lifecycle state, whether privileges were dropped, and each source's state, degradation reason, and counters

### Requirement: CLI modes and exit behavior

`nexigen-probe` SHALL support `--config <path>`, `--validate-config`, `--status`, `--offline-capture <path>`, `--offline-inspect <path>`, and `--help`. Live serving is default when config enables a source; validation opens no sources/endpoint, offline capture opens no IPC endpoint, and inspect performs no collection/privilege use. Successful operations and `Disabled` status SHALL exit zero; rejected config, failed operations, or corrupt snapshots SHALL exit non-zero with a diagnostic.

#### Scenario: Help lists supported modes

- **WHEN** `nexigen-probe --help` runs
- **THEN** the output documents the config, validation, status, offline capture, offline inspect, and help options and exits zero

#### Scenario: Validate mode touches no privileged resource

- **WHEN** `nexigen-probe --config <path> --validate-config` runs with a valid config
- **THEN** it prints configuration and capability diagnostics and exits zero without opening perf, bpf, resctrl, NVMe, GPU, or IPC resources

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
