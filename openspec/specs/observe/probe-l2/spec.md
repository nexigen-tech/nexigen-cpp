# observe/probe-l2 Specification

## Purpose

Defines the read-only L2 hardware and OS collection contract of `nexigen-probe`: PMU, resctrl, bounded per-cgroup eBPF, NVMe SMART/admin, and supported GPU metrics, with selector/identity mapping, degradation gap markers, and strict performance and allocation bounds.

## Requirements

### Requirement: L2 sampling cadence, timestamps, and series contract

Enabled L2 sources SHALL sample at the configured interval, default 1000 ms aligned with the observer/bridge platform default, and emit series identified by source/entity/cgroup/device/metric/unit labels. Timestamps SHALL use `CLOCK_MONOTONIC_RAW` nanoseconds, with UTC provided only when a valid clock mapping exists and otherwise nullable. Counters SHALL remain monotonic between resets; gaps SHALL be explicit rather than zero-filled; sampling SHALL honor configured selector and buffer bounds.

#### Scenario: Default sampling cadence and labels

- **WHEN** a source is enabled without an interval override
- **THEN** its samples are produced at the configured 1000 ms cadence with `CLOCK_MONOTONIC_RAW` timestamps and complete source/entity/cgroup/device/metric/unit labels

#### Scenario: Missing UTC never fabricates wall time

- **WHEN** UTC alignment is unavailable or a clock read fails
- **THEN** samples carry valid monotonic timestamps with nullable UTC and are still ordered per series

#### Scenario: Full buffers drop with explicit gaps

- **WHEN** a source's bounded ring is full because downstream dispatch is slower than sampling
- **THEN** the newest sample is dropped, the drop is counted, and the series records a gap rather than blocking collection or emitting zero values

### Requirement: L2 metric vocabulary serialization

`PmuMetric` (`L1dReferences`, `L1dMisses`, `LlcReferences`, `LlcMisses`, `BranchInstructions`, `BranchMisses`, `Cycles`, `Instructions`), `PmuScope` (`Cpu`, `Cgroup`, `Process`), `ResctrlMetric`, `EbpfMetric`, `NvmeMetric`, and `GpuMetric` SHALL provide `to_string`/`from_string`, ADL `to_json`/`from_json`, and `std::formatter` specializations. Serialization SHALL compile and operate under `JSON_NOEXCEPTION=1`; hostile or unknown JSON SHALL leave the destination unchanged and never throw.

#### Scenario: L2 enums round-trip through strings, JSON, and formatter

- **WHEN** every enumerator of `PmuMetric` (`L1dReferences`, `L1dMisses`, `LlcReferences`, `LlcMisses`, `BranchInstructions`, `BranchMisses`, `Cycles`, `Instructions`), `PmuScope` (`Cpu`, `Cgroup`, `Process`), `ResctrlMetric` (`LlcOccupancyBytes`, `MbmTotalBytes`, `MbmLocalBytes`), `EbpfMetric` (`NetworkRxBytes`, `NetworkTxBytes`, `BlockReadBytes`, `BlockWriteBytes`, `OffCpuNs`), `NvmeMetric` (`DataUnitsRead`, `DataUnitsWritten`, `HostReadCommands`, `HostWriteCommands`, `TemperatureCelsius`, `PercentageUsed`, `MediaErrors`, `CriticalWarning`), and `GpuMetric` (`UtilizationPercent`, `MemoryUsedBytes`, `MemoryTotalBytes`, `TemperatureCelsius`, `PowerWatts`) passes through `to_string`, `from_string`, JSON, and `std::format`
- **THEN** each canonical name round-trips, JSON emits the `to_string` spelling, and formatter output equals `to_string(e)`

#### Scenario: L2 enum JSON rejects wrong types without throwing

- **WHEN** `from_json` receives an array, number, null, or unknown string for an L2 enum pre-initialized to a fallback
- **THEN** the call returns normally and the enum keeps its pre-call value

### Requirement: Selector, cgroup, process, and device identity mapping

The probe SHALL open only configured allowed cgroups, processes, and devices. Cgroup series SHALL carry cgroup v2 path labels and consume the `exec/accounting-cgroups`/suite identity mapping owned by `platform-status-snapshots`/`run-scoped-platform-channels` without writing cgroup files or redefining those contracts. Process identity SHALL use `pid` plus `start_ticks`; missing or unmapped selectors SHALL degrade or gap.

#### Scenario: Allowed cgroup maps to suite labels read-only

- **WHEN** a configured cgroup selector matches an accounting cgroup from the prerequisite contract
- **THEN** samples carry the cgroup path and mapped suite/entity labels, and the probe opened the cgroup path read-only without creating or modifying cgroup files

#### Scenario: Process identity resists PID reuse

- **WHEN** a process selector resolves a process and the PID later disappears or changes `start_ticks`
- **THEN** the original series ends with a gap/unavailable indication and the new process is never mislabeled as the old entity

#### Scenario: Unlisted or unmapped selector is not collected

- **WHEN** a cgroup, process, or device is absent from the configured allowlist or cannot be resolved
- **THEN** no series is produced for it and health reports the selector/scope degradation without scanning or mutating unrelated host entities

### Requirement: PMU collection via perf_event_open

PMU collection SHALL open read-only `perf_event_open` groups only for allowed per-CPU, per-cgroup, or per-process scopes and expose L1D/LLC cache references/misses, branch instructions/misses, cycles, and instructions. Counters SHALL be read cumulatively, scaled by `time_enabled/time_running`, and gapped when running time is zero. Unsupported events or permission failures SHALL degrade only that event/scope; probe SHALL not modify other perf events or `perf_event_paranoid`.

#### Scenario: All PMU metrics and scopes are labeled

- **WHEN** PMU collection is enabled for allowed CPU, cgroup, and process scopes on supported hardware
- **THEN** the configured scope series appear with `PmuMetric` and `PmuScope` labels for cache references/misses (L1D/LLC), branches, cycles, and instructions

#### Scenario: Multiplexed counters are scaled

- **WHEN** a PMU event group reports `time_running < time_enabled` with non-zero running time
- **THEN** emitted values apply `value * time_enabled / time_running` and remain associated with the same scope/series

#### Scenario: Zero running time or unsupported event degrades

- **WHEN** an event cannot be scheduled (`time_running == 0`), is unsupported, or its open fails with permission denial
- **THEN** only the affected event/scope is degraded/gapped with the typed reason, and other PMU series continue

#### Scenario: Unlisted cgroup or process is never traced

- **WHEN** PMU is enabled with a bounded selector list
- **THEN** perf events are opened only for those allowed CPU/cgroup/process scopes and no other process is attached or modified

### Requirement: resctrl read-only monitoring

resctrl monitoring SHALL be read-only: the operator must mount resctrl with L3 monitoring at the standard `/sys/fs/resctrl` path and grant read access; the probe SHALL NOT mount, create directories, or write `schemata`/control files. It SHALL read available `llc_occupancy`, `mbm_total_bytes`, and `mbm_local_bytes` domain values and emit resctrl series with domain labels; missing mount/features/access or individual unavailable files SHALL degrade the source or metric with gaps, never zero-fill.

#### Scenario: resctrl values are read without mutation

- **WHEN** `/sys/fs/resctrl` is mounted with readable L3 monitor domains
- **THEN** the probe reads available occupancy and memory-bandwidth values into resctrl-labelled series and performs no write, mkdir, mount, or schemata operation

#### Scenario: Missing mount or permission degrades explicitly

- **WHEN** resctrl is not mounted, has no L3 monitoring, or its monitor files are unreadable
- **THEN** the resctrl source reports `Degraded`/`Unavailable` with `HardwareMissing`, `KernelUnsupported`, or `PermissionDenied` and never attempts to mount or change permissions

#### Scenario: Partial monitor features emit only available metrics

- **WHEN** a domain exposes occupancy but not a bandwidth feature or an individual file disappears mid-run
- **THEN** only available metrics are emitted and the missing metric/interval is represented by a gap

### Requirement: Bounded eBPF per-cgroup accounting

eBPF collection SHALL be explicitly enabled and gated by capability and kernel checks (cgroup v2, bpf syscall, `CAP_BPF`+`CAP_PERFMON` or allowed `CAP_SYS_ADMIN` fallback). It SHALL load only its own bounded reviewed programs with preallocated bounded maps keyed by allowed cgroup id, account per-cgroup network/block bytes and off-CPU nanoseconds without hot-path allocations, attach only own hooks, and detach/close on stop. Missing capabilities/features SHALL degrade the source.

#### Scenario: Per-cgroup network, block, and off-CPU series

- **WHEN** eBPF is explicitly enabled, feature checks pass, and an allowed cgroup performs network, block, and scheduled-out activity
- **THEN** cgroup-labelled `.network_rx_bytes`, `.network_tx_bytes`, `.block_read_bytes`, `.block_write_bytes`, and `.off_cpu_ns` series advance from bounded per-CPU map counters without per-event heap allocation

#### Scenario: Disabled or unprivileged eBPF never loads

- **WHEN** eBPF is disabled, lacks `CAP_BPF`/`CAP_PERFMON` (or allowed fallback), or the kernel lacks required features
- **THEN** no eBPF program/map is loaded or attached, the source is `Disabled`/`Degraded`/`Unavailable` with the typed reason, and other sources continue

#### Scenario: Bounded maps and hooks stay scoped and cleaned up

- **WHEN** the configured cgroup bound is exceeded or the probe stops
- **THEN** excess cgroups do not grow maps (excess activity is counted/gapped), programs use only bounded preallocated maps and own hooks, and stop detaches/closes all own BPF links, maps, and program fds

### Requirement: NVMe SMART and admin read-only access

NVMe collection SHALL target only configured allowed devices using read-only sysfs attributes and an allowlist of read-only admin operations (SMART/health log and identify). Devices SHALL be opened read-only with preallocated bounded buffers and timeouts; format, firmware, sanitize, reset, set-features, write, and other mutating admin commands SHALL never be issued. Permission or device loss SHALL degrade or gap only affected metrics and devices.

#### Scenario: NVMe SMART metrics come from read-only sources

- **WHEN** NVMe collection is enabled for an allowed device with readable sysfs or permitted SMART log access
- **THEN** the device-labelled SMART series report data units read/written, host read/write commands, temperature, percentage used, media errors, and critical warning from read-only sources, and the probe issued no mutating admin opcode or device write

#### Scenario: Admin permission failure degrades or falls back

- **WHEN** the probe lacks permission for read-only NVMe admin log access
- **THEN** it reads any available read-only sysfs attributes, marks missing metrics `Degraded`/`Unavailable` with `PermissionDenied`, and never retains or requests write access

#### Scenario: Device removal produces a gap

- **WHEN** a monitored NVMe device disappears or its SMART read fails mid-run
- **THEN** its series receive a gap/unavailable marker and resume only if the same device returns; other devices continue

### Requirement: GPU read-only metrics where supported

GPU collection SHALL discover only allowed GPU devices and read only supported read-only sysfs/procfs/hwmon/DRM attributes, exposing utilization, memory used/total, temperature, and power where the device/driver provides them. It SHALL NOT require or load CUDA, NVML, or DCGM in v1, SHALL NOT perform mutating device ioctls or sysfs writes, and shall report unsupported devices/metrics as `Degraded`/`Unavailable` with gaps rather than fabricated values.

#### Scenario: Supported GPU attributes produce labelled series

- **WHEN** an allowed GPU exposes readable utilization, memory, temperature, or power attributes
- **THEN** device-labelled `GpuMetric` series report those values without vendor SDK dependencies or device mutation

#### Scenario: Unsupported GPU interface degrades server and metrics

- **WHEN** a GPU driver exposes no readable metric interface or an individual attribute is unavailable
- **THEN** the GPU source or affected metric is `Degraded`/`Unavailable` with a typed reason and gap, other sources continue, and no write/ioctl probing is attempted

### Requirement: L2 degradation, counter resets, and gap markers

Permission denial, missing hardware, unsupported kernel features, selector loss, buffer overflow, and counter resets SHALL be isolated to the affected source/scope/metric and reported as typed degradation or gap markers with monotonic time range and lost count. No failed source SHALL produce fabricated zero values; healthy sources SHALL continue; recovered sources SHALL resume series after an explicit gap; health/status counters SHALL reflect collections, drops, and gaps.

#### Scenario: Partial hardware/permission failure isolates metrics

- **WHEN** one L2 source or scope lacks permission/hardware while others are healthy
- **THEN** healthy series keep advancing, failed series are marked degraded/gapped with the reason, and health counters report the degradation

#### Scenario: Counter reset is observable not negative

- **WHEN** an L2 counter decreases because a kernel object, device, or cgroup was recreated
- **THEN** the probe emits a reset gap marker and restarts the counter baseline instead of emitting a negative or wrapped value

#### Scenario: Recovery resumes with a gap

- **WHEN** a degraded source/scope becomes available again
- **THEN** it emits a new gap boundary and resumes ordered values with fresh timestamps and unchanged labels

### Requirement: L2 allocation and concurrency bounds

After startup initialization, steady-state L2 collection, map/file reads, counter scaling, and ring/queue enqueue SHALL perform zero heap allocations, no blocking locks, no `std::string`/nlohmann JSON, and no dynamic container growth. Rings, buffers, maps, and per-scope state SHALL be preallocated with validated bounds; producer enqueue SHALL be wait-free SPSC and full buffers SHALL drop with counted gaps.

#### Scenario: Allocation trap on steady-state collection path

- **WHEN** collection, counter scaling, and ring enqueue run under an armed allocation trap after initialization
- **THEN** no heap allocation or dynamic container growth occurs and samples are still enqueued

#### Scenario: Bounded memory and non-blocking full buffers

- **WHEN** a source produces faster than dispatch or a slow client consumes series
- **THEN** fixed buffers overflow via counted drops and gap markers without unbounded growth, blocking the collector, or allocating on the sampling path

### Requirement: L2 latency and isolation budgets

Producer enqueue SHALL target p99 <= 1000 ns (1 us), each source sampling tick SHALL stay within a 5 ms budget at default selectors, and probe threads SHALL apply configured per-role CPU placement and remain on `SCHED_OTHER` priority 0 so suite real-time cores are excluded and `cpu.max` applies. Collection overhead on monitored workloads SHALL be bounded by short read-only kernel probes with no per-event allocation and no blocking waits.

#### Scenario: Tick budget and sanitizer-safe concurrency

- **WHEN** the probe runs collection and IPC dispatch loops at the default 1 s cadence under TSan/ASan and latency measurement
- **THEN** ring/queue accesses have no data races or use-after-free, enqueue latency stays within the p99 <= 1000 ns target, and each source tick stays within the 5 ms design budget at default selectors

#### Scenario: Configured placement keeps probe off RT cores

- **WHEN** config pins source, dispatcher, and endpoint roles to non-RT CPU sets
- **THEN** started probe threads run only on their resolved CPU sets with `SCHED_OTHER` priority 0, no RT policy is requested, and collection/dispatch latency remains within the stated budgets
