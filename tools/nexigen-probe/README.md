# nexigen-probe — opt-in privileged read-only L2 host probe

`nexigen-probe` is an optional Linux-only C++23 tool under `tools/nexigen-probe/`
that collects hardware/OS L2 signals (PMU, resctrl, bounded per-cgroup eBPF,
NVMe SMART/admin, and supported GPU sysfs/hwmon attributes) and streams them
over an authenticated local Unix socket to unprivileged clients such as
`nexigen-metrics-bridge`. It is disabled by default:

```sh
cmake -DNEXIGEN_BUILD_PROBE=ON -DNEXIGEN_BUILD_TOOLS=ON ...
```

`NEXIGEN_BUILD_PROBE=OFF` omits the executable, tests, and install rule. The
tool links no COM/Rust dependency, builds in COM-enabled and COM-free trees,
and installs only `<prefix>/bin/nexigen-probe` (no probe or protocol headers).
`tools/probe-protocol/` supplies the shared versioned wire library.

## Configuration (`ProbeConfig`)

Configuration is strict JSON; unknown top-level/source/role keys,
wrong-typed fields, invalid enum names, duplicate/out-of-range CPU ids, and
out-of-range bounds fail before any privileged resource, endpoint, or capture
file is opened. `config_version` must be `1`.

- `sampling_interval_ms`: default `1000` (100..60000).
- `sources.pmu|resctrl|ebpf|nvme|gpu`: `enabled` default `false`,
  `ring_slots` default `1024` (64..4096), `ring_bytes` default `1 MiB`
  (64 KiB..8 MiB, must be >= `ring_slots * 384`).
- `selectors`: `allowed_cgroups` (<=64, `cgroup:<relative-v2-path>`),
  `allowed_processes` (<=64, `pid:<n>`/`comm:<name>`), `allowed_devices`
  (<=32, `nvme:<sysname>`/`pci:<addr>`/`drm:<card>`). Empty selector class
  means no targets of that class; PMU per-CPU scope uses online CPUs bounded
  to 256 (excess is gapped/diagnostic-visible).
- `ipc`: `enabled` default `true`, `socket_path` default
  `/run/nexigen-probe/probe.sock`, `client_group`, `allowed_peer_uids`
  (live mode requires non-empty, <=16), `auth_token_file` (live mode requires
  readable non-empty file <=4096 bytes), `max_payload_bytes` default `32768`
  (23402..65536), `max_queued_batches` default `32` (4..256), `max_clients`
  default `4` (1..16), `max_points_per_envelope` default `64` (1..64),
  `max_series_per_batch` default `8` (1..8), `handshake_timeout_ms` default
  `2000` (100..10000).
- `offline`: `capture_path`, `max_bytes` default `16 MiB` (64 KiB..256 MiB),
  `max_samples` default `60` (1..1000000).
- `placement`: `default` (`cpus`, `apply_mode: best_effort|required`) plus
  overrides `main`, `sources.pmu|resctrl|ebpf|nvme|gpu`, `dispatcher`,
  `endpoint`, `offline_writer`. Effective role placement is the role's
  non-empty CPU set/placement or `default`; empty CPU set inherits affinity.
  All probe threads use fixed `SCHED_OTHER` priority 0 (never RT), so suite RT
  cores are excluded and inherited `cpu.max` throttling applies.
- `resources`: `memory_limit_bytes` (0 or 1 MiB..1 GiB), `max_open_files`
  (0 or 256..65536), and read-only inherited cgroup v2 constraints under
  `cgroup`: `expected_path`, `cpu_quota_us`/`cpu_period_us`
  (default period `100000`, 1000..1000000), `memory_max_bytes`, `pids_max`.
  Non-zero limits are validated against the computed startup allocation/fd
  plan and inherited hard limit, lowered before resource opens, and cgroup
  files are verified read-only (mismatch, missing file, or `max` fails startup;
  probe never writes cgroup files).
- `run_as_uid`/`run_as_gid`: optional post-initialization drop; rejected when a
  capability must be retained (for example NVMe admin `CAP_SYS_ADMIN`).

## CLI modes

`nexigen-probe` supports:

- no `--config` or all sources disabled: inert `Disabled` status JSON on stdout,
  exit 0, no syscalls/socket/capture;
- `--config <path>`: live serving when at least one source is enabled, or inert
  `Disabled` when all sources are disabled;
- `--validate-config`: validate config and print config/capability/source
  diagnostics without opening perf/BPF/resctrl/NVMe/GPU/IPC resources;
- `--status`: authenticated read-only `Status` query printing
  `ProbeHealthStatus` JSON (lifecycle, privilege drop, placement masks,
  resource/cgroup limits, per-source states/reasons/counters, client aggregate
  counters);
- `--clients`: read-only `ListClients` query (peer pid/uid/gid, flags, source
  mask, queue depth, timestamps, enqueued/sent/dropped batches and bytes,
  gaps/resyncs; querying connection carries `self_query`);
- `--metrics [--source ...] [--metric ...]`: bounded fixed catalog with source
  state/reason and descriptor flags; never fabricates series;
- `--values`: pages `QueryValues` with `cursor`/`limit` (limit <=64) to
  completion, printing latest cached values/gaps/validity/timestamps; does not
  trigger sampling;
- `--watch`: opens a read-only subscription and emits newline-delimited JSON
  objects for batches, gaps, and health until SIGINT, exiting cleanly without
  sending control requests;
- filters `--source`, `--metric`, `--entity`, `--cgroup`, `--device` and
  `--format json|table` (default canonical JSON; table is deterministic);
- `--offline-capture <path>`: bounded capture with no endpoint, stopping at
  `max_samples`/`max_bytes`/SIGTERM, atomically finalizing a complete or
  limit-truncated snapshot via temp file + `fsync` + `rename`, removing the
  temp file on failure;
- `--offline-inspect <path>`: streaming CRC/schema/bounds validation and
  `ProbeSnapshotSummary` JSON output; corrupt/truncated/oversized input exits
  non-zero;
- `--help`: lists all supported modes and options.

Query modes (including `--status`/`--clients`/`--metrics`/`--values`/`--watch`)
need no root, start no source collectors, no endpoint, and no capture; failures
(unreachable endpoint, `Unauthorized`, `VersionMismatch`, `Unsupported`,
`InvalidRequest`, invalid config/filter) exit non-zero with a redacted
diagnostic on stderr and no stdout payload. Authentication tokens are never
printed.

## Security and least privilege

The probe is strictly read-only: it does not write `/proc`, `/sys`,
`/proc/irq`, tracefs, or sysctls, does not mount filesystems or change
permissions on host paths, and exposes no control/actuation commands. All host
access goes through the `ProbePlatform` read-only facade (audited in tests with
recording fakes); only own runtime socket inode setup and own offline temp/target
files are writable. Required capabilities depend on enabled sources:
`CAP_PERFMON` (or legacy `CAP_SYS_ADMIN`) for PMU, `CAP_BPF` + `CAP_PERFMON`
(or legacy `CAP_SYS_ADMIN`) for eBPF, `CAP_SYS_PTRACE` only for configured
cross-process perf access if needed, and `CAP_SYS_ADMIN` retained only for
ongoing NVMe admin ioctls when NVMe is enabled. After initialization the probe
clears non-required effective/permitted/inheritable/ambient capabilities,
drops bounding capabilities with `PR_CAPBSET_DROP`, sets `PR_SET_NO_NEW_PRIVS`,
and applies optional uid/gid drop. Missing capabilities degrade only the
affected source with a diagnostic naming the exact capability.

The local endpoint is an `AF_UNIX` `SOCK_SEQPACKET` socket in a directory
owned by root/probe euid and not world-writable (mode `0750`), socket mode
`0660`, refusing non-socket targets and insecure paths. Peers are checked with
`SO_PEERCRED` against the UID allowlist before data exchange; handshake uses
constant-time token comparison and zeroization, bounded timeout, and explicit
major/minor version negotiation.

## L2 sources, access requirements, metric names, and limits

All sources sample at the configured cadence and emit labels `source`, `entity`,
`cgroup`, `device`, `metric`, `unit` with `CLOCK_MONOTONIC_RAW` nanoseconds and
nullable UTC; gaps are explicit markers (buffer overflow, source unavailable,
counter reset, backpressure, resync), never fabricated zeros. Steady-state
collection/dispatch/queue paths after startup are allocation-free, lock-free/wait-free
bounded operations; sample slots are 384 bytes, ring control is cache-line
separated, and enqueue targets p99 <= 1000 ns in Release.

- **PMU** (`pmu.*`): `perf_event_open` counts L1D/LLC read references/misses,
  branch instructions/misses, cycles, instructions; `PmuScope` enumerates
  `Cpu`/`Cgroup`/`Process` (canonical `metric_name` values `cpu`/`cgroup`/
  `process`). There is no separate wire scope field: per-CPU scopes (`cpu=N`,
  online CPUs capped 256) carry `entity=cpu=N` and `device=cpuN`; per-cgroup
  scopes (`PERF_FLAG_PID_CGROUP` for allowed cgroups) carry `cgroup=<path>` and
  `entity=<mapped suite/unknown>`; per-process scopes (`pid` with `start_ticks`
  identity guard) carry `entity=pid=<pid>;start_ticks=<n>`. Catalog
  `scope_bits` publishes which label fields apply. Cumulative values are scaled
  by `time_enabled/time_running`; zero running or open failures degrade only the
  affected event/scope; no perf ioctl reset/enable mutations. Requires
  `CAP_PERFMON` or legacy `CAP_SYS_ADMIN` (same-UID per-process may work per
  `perf_event_paranoid`; cross-process may need `CAP_SYS_PTRACE`).
- **resctrl** (`resctrl.llc_occupancy_bytes`, `resctrl.mbm_total_bytes`,
  `resctrl.mbm_local_bytes`): operator mounts resctrl at `/sys/fs/resctrl`
  with L3 monitoring readable; probe never mounts/mkdirs/writes `schemata`.
  Domains capped at 256; missing feature/file emits typed degradation/gaps.
- **eBPF** (`ebpf.network_rx_bytes`, `ebpf.network_tx_bytes`,
  `ebpf.block_read_bytes`, `ebpf.block_write_bytes`, `ebpf.off_cpu_ns`):
  explicit opt-in only; gated by cgroup v2, `bpf()` availability, and
  `CAP_BPF`+`CAP_PERFMON` (or legacy `CAP_SYS_ADMIN`). Loads only its own
  reviewed bounded programs (<=512 instructions) and preallocated per-CPU maps
  keyed by allowed cgroup ids (max 256); allowed attach hooks are the reviewed
  network/block/scheduler tracepoints; stop detaches/closes own links/maps/fds.
  Disabled or unprivileged eBPF makes zero `bpf()` calls. No libbpf/libelf.
- **NVMe** (`nvme.data_units_read`, `nvme.data_units_written`,
  `nvme.host_read_commands`, `nvme.host_write_commands`,
  `nvme.temperature_celsius`, `nvme.percentage_used`, `nvme.media_errors`,
  `nvme.critical_warning`): allowed devices only, opened read-only; readable
  sysfs attributes first, and only allowlisted read-only admin commands
  (Identify CNS 0x01, Get Log Page SMART log LID 0x02) with preallocated
  4096-byte buffer and 100 ms timeout. No format/firmware/sanitize/reset/
  set-features/write opcode exists in the API. Missing admin permission keeps
  readable sysfs metrics and degrades/gaps the rest; device loss gaps only that
  device.
- **GPU** (`gpu.utilization_percent`, `gpu.memory_used_bytes`,
  `gpu.memory_total_bytes`, `gpu.temperature_celsius`, `gpu.power_watts`):
  allowed DRM/PCI devices only, standard read-only sysfs/hwmon attributes;
  no CUDA/NVML/DCGM, no vendor SDK, no mutating ioctl. Unsupported devices or
  individual missing attributes degrade/gap without fabrication.

Selectors are resolved once at startup via read-only `/proc`/`/sys`; PID reuse
is guarded by stored `pid`+`start_ticks` and a replaced process is gapped rather
than mislabeled. Suite/accounting cgroup entity mapping is owned by
`exec/accounting-cgroups` (in `platform-status-snapshots`) and run-scoped
channel contracts; this change does not redefine or implement that mapping.
`probe_cgroup_entity_label` is the read-only seam: when the prerequisite
contract supplies a suite mapping the probe uses it as `entity`, otherwise it
emits the raw cgroup v2 path with `entity=unknown` (processes emit
`pid=...;start_ticks=...`) and never writes cgroup files.
L3 Redfish/IPMI/BMC/DCGM is explicitly deferred to Phase 2 (non-goal); `nexigen-observe`
owns the UI/HTTP/SSE/live ring and consumes bridge metrics through `Metrics`,
not the probe socket directly. The unprivileged `nexigen-metrics-bridge` is the
sole probe client and treats the probe as optional L2 input, continuing L1 when
it is absent/unavailable and reconnecting with bounded backoff.
