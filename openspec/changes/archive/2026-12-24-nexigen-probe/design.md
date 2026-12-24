# Design

## Context

See `proposal.md` — Why. The `platform-hw-apps-observability` idea splits host
observability into three levels: L1 is read-only `/proc`/`/sys` collected by
the unprivileged `nexigen-metrics-bridge` (separate change), L2 is optional
privileged hardware/OS collection owned by this change's `nexigen-probe`, and
L3 (Redfish/IPMI/BMC/DCGM) is deferred to Phase 2. `nexigen-observe` is the
read-only visualization console; it consumes L1/L2/probe health through
`Metrics` and never connects to the probe socket. `platform-status-snapshots`,
`run-scoped-platform-channels`, `rootfg-daemon-runtime-placement`,
`metrics-observable-labels`, and `nexigen-metrics-bridge` are separate changes;
this change does not edit their capability or implementation artifacts (shared
repository fact bookkeeping in `expected-facts.tsv`, archived amendment notes,
and generated documentation fact regions may be updated mechanically).

Repository constraints shaping the design:

- C++23, `-fno-exceptions`; no production `try`/`catch`/`throw`, RTTI, or
  `.value()`; fallible calls return `core::Result`/`core::Status`; `JSON_NOEXCEPTION=1`
  for nlohmann::json v3.12.0 (cold path only).
- No heap allocation, locks, formatting, or virtual dispatch on steady-state
  collection/IPC paths; preallocate everything at startup; align shared atomic
  indices/slots to 64 bytes and use explicit `std::memory_order`.
- Modules under `include/nexigen/` have fixed ranks (`cmake/layering.tsv`);
  this change adds no module/rank. Tool code stays under `tools/` with tool-only
  targets; tools may hold shared tool infrastructure (like `tools/can-support`).
- New public enum/struct/class types need member/free `to_string`, ADL
  `to_json`/`from_json` non-throwing under `JSON_NOEXCEPTION=1`, and
  `std::formatter` (enum type names through `to_string`, diagnostics cold-path).
- `nexigen-observe` owns the UI/HTTP API/live ring/desired-vs-actual and
  local host L1 detail; `nexigen-metrics-bridge` is the sole unprivileged
  probe client converting L1/L2 into labeled `MetricFrame`s; L2/probe health
  reaches the observer through `Metrics`/`StateGauge`. `platform-status-snapshots`
  owns `exec/accounting-cgroups` and status snapshot contracts;
  `run-scoped-platform-channels` owns run-scoped channel names. This change
  references those contracts but does not redefine them.

## Goals / Non-Goals

**Goals:**

- Deliver an opt-in, isolated, strictly read-only privileged L2 probe that is
  independently buildable without COM/Rust and does not affect real-time paths.
- Define a tight versioned local IPC contract for unprivileged clients
  (primarily `nexigen-metrics-bridge`), with peer-credential and token
  authentication, bounded payloads, explicit backpressure/gaps/resync, and
  L1-preserving client absence behavior.
- Collect PMU, resctrl, per-cgroup eBPF network/block/off-CPU, NVMe SMART/admin,
  and supported GPU metrics with deterministic identity labels, bounded memory,
  and typed degradation.
- Provide bounded offline snapshot write/read using the same series/gap model.

**Non-Goals:**

- Implementing or modifying `nexigen-observe` (UI, HTTP/JSON/SSE API, live ring,
  desired-vs-actual, local host L1 detail) or `nexigen-metrics-bridge` (L1
  collector, typed metrics conversion, suite lifecycle/config).
- Creating or modifying prerequisite contracts (`exec/accounting-cgroups`,
  status snapshots, run-scoped channels) or any existing OpenSpec capability.
- Implementing L3 Redfish/IPMI/BMC/DCGM, vendor GPU SDKs (CUDA/NVML/DCGM), or
  any control/actuation path (no SM/EM triggers, recovery, watchdog, process
  signals, config reload, sysctl, mount, cgroup/resctrl mutation, tracefs/kprobe
  control).
- Writing implementation code in this planning workflow.

## Decisions

### D1. Ownership, tool layout, and build isolation

**Layout:**

- `tools/probe-protocol/` — tool-only STATIC library `nexigen_probe_protocol`,
  namespace `nexigen::tools::probe::protocol`, headers under
  `tools/probe-protocol/include/nexigen/tools/probe/protocol/`, sources under
  `tools/probe-protocol/src/`. It contains shared vocabulary and protocol
  message types, the fixed little-endian codec, and bounded offline snapshot
  record codecs. It contains no privileged syscalls and installs no headers.
- `tools/nexigen-probe/` — executable target `nexigen-probe` plus tool-local
  static libraries in namespace `nexigen::tools::probe`:
  - `nexigen_probe_core`: config, lifecycle, health/status, offline snapshot
    file framing, CLI, diagnostics;
  - `nexigen_probe_l2`: Linux syscall facade (`ProbePlatform` cold/test seam)
    and PMU/resctrl/eBPF/NVMe/GPU collectors, identity mapping;
  - `nexigen_probe_service`: Unix endpoint, client sessions, outbound queues,
    binary server/client codec wiring;
  - unit/integration tests under `tools/nexigen-probe/tests/` (and
    `tools/probe-protocol/tests/`).
- No `include/nexigen/` additions; no module rank or `contracts` changes.

**Build:** add `option(NEXIGEN_BUILD_PROBE "Build nexigen-probe L2 host probe" OFF)`.
When ON: require Linux (fatal diagnostic otherwise), require
`NEXIGEN_BUILD_TOOLS=ON` (fatal otherwise), and require that
`tools/probe-protocol/` is configured before `tools/nexigen-probe/`. The
protocol library is added when `NEXIGEN_BUILD_PROBE` is ON or when the bridge
change's option (`NEXIGEN_BUILD_BRIDGE`, introduced by that change) is ON; it
is never installed and does not require the observer. `nexigen-probe` links only `nexigen_core`,
`nexigen_runtime`, `nexigen_chrono`, `nexigen_probe_protocol`,
`nexigen_probe_core`, `nexigen_probe_l2`, `nexigen_probe_service`,
`nlohmann_json::nlohmann_json` (through core), and `Threads::Threads`. It
requires neither `NEXIGEN_ENABLE_COM` nor Rust; it builds in both COM and
COM-free trees. The existing `nexigen_runtime` dependency supplies `CpuSet`,
`ThreadSpec`, and `WorkerThread` for probe's own per-thread placement; no new
module dependency is added. `install(TARGETS nexigen-probe RUNTIME DESTINATION bin)` is
inside the `NEXIGEN_BUILD_PROBE` guard. Tests register only when the option is
ON. No existing tool build path changes when the option is OFF.

**Alternatives considered:** putting protocol types in `contracts`/a new module
(rejected: tool-only IPC between executables, would touch module ranks and
public surface) and putting the shared protocol under the privileged tool tree
(rejected: keeps unprivileged client dependency inside privileged daemon
directory). A separate `tools/probe-protocol/` tool-support layer matches
`tools/can-support/` and preserves privilege separation at source/build level.

### D2. Shared type set and serialization

All new types live in tool-local headers, one top-level type per header, with
Doxygen comments and the full conversion set: member/free `to_string()`,
`std::formatter<T>` (enums delegate to `std::formatter<std::string_view>` over
`to_string`), ADL `to_json`/`from_json` that inspect types without throwing
(`JSON_NOEXCEPTION=1`), and hostile-input tests leaving destinations unchanged.
Wire encoding is binary; JSON is cold diagnostics/CLI/config only.

- Shared vocabulary (`tools/probe-protocol`): enums `ProbeSourceKind`,
  `ProbeSourceState`, `ProbeLifecycleState`, `ProbeDegradationReason`,
  `ProbeMessageKind`, `ProbeRequestKind`, `ProbeErrorCode`, `ProbeGapReason`;
  structs `ProbeProtocolVersion`, `ProbeHello`, `ProbeHelloAck`, `ProbeRequest`,
  `ProbeResponse`, `ProbeHealthStatus`, `ProbeSourceHealth`,
  `ProbeSeriesLabels`, `ProbeGapMarker`, `ProbeSeriesEnvelope`, `ProbeBatch`,
  `ProbePlacementStatus`, `ProbeResourceLimitsStatus`,
  `ProbeMetricCatalogEntry`, `ProbeMetricCatalog`, `ProbeClientStatus`,
  `ProbeClientList`, `ProbeMetricValue`, `ProbeValueSnapshot`.
- Probe-local (`tools/nexigen-probe`): `ProbeConfig`, `ProbeSourceConfig`,
  `ProbeSelectors`, `ProbeIpcConfig`, `ProbeOfflineConfig`,
  `ProbeThreadPlacement`, `ProbeSourcePlacements`, `ProbePlacementConfig`,
  `ProbeCgroupLimitsConfig`, `ProbeResourceLimitsConfig`,
  `ProbeSnapshotSummary`.
- Placement role bit mapping for `ProbePlacementStatus`: bit 0 `main`, bit 1
  `dispatcher`, bit 2 `endpoint`, bit 3 `offline_writer`, bits 4..8 the source
  collectors `pmu`, `resctrl`, `ebpf`, `nvme`, `gpu` in that order; bits 9..15
  are reserved zero.
- L2 metric enums (`tools/nexigen-probe`): `PmuMetric`, `PmuScope`,
  `ResctrlMetric`, `EbpfMetric`, `NvmeMetric`, `GpuMetric`.
- `ProbeHello` contains only protocol version, client id, and nonce; the auth
  token is a separate bounded credential field in the handshake payload; all
  diagnostics/JSON redact authentication material and zero token buffers after
  comparison.

### D3. Configuration contract, defaults, and CLI

`ProbeConfig` JSON fields and validation (all validated before any privileged
resource or file is opened; JSON parsing uses `core::detail` readers, no
throwing):

- `config_version`: `1` (required/validated).
- `sampling_interval_ms`: default `1000`, bounds `100..60000`; aligned with the
  observer/bridge 1 s platform default.
- `sources`: one entry per `ProbeSourceKind` (all default disabled):
  `enabled` (default `false`), `ring_slots` (default `1024`, bounds
  `64..4096`), `ring_bytes` (default `1 MiB`, bounds `64 KiB..8 MiB`);
  validation requires `ring_bytes >= ring_slots * 384` (slot size below).
- `selectors`: bounded lists `allowed_cgroups` (max 64 entries, each <=127
  bytes, `cgroup:<relative-v2-path>`), `allowed_processes` (max 64, <=127
  bytes, `pid:<n>` or `comm:<name>`), `allowed_devices` (max 32, <=127 bytes,
  `nvme:<sysname>`, `pci:<addr>`, or `drm:<card>`).
- `ipc`: `enabled` default `true` (only used when a source is enabled),
  `socket_path` default `/run/nexigen-probe/probe.sock`,
  `client_group` default empty (effective gid; resolved cold),
  `allowed_peer_uids` (live mode requires non-empty list, max 16),
  `auth_token_file` (live mode requires non-empty readable file, max 4096
  bytes), `max_payload_bytes` default `32768`, bounds `23402..65536`
  (must fit the fixed Resync/values response header and payload),
  `max_queued_batches` default `32`, bounds `4..256`, `max_clients` default
  `4`, bounds `1..16`, `max_points_per_envelope` default `64`, bounds
  `1..64`, `max_series_per_batch` default `8`, bounds `1..8`,
  `handshake_timeout_ms` default `2000`, bounds `100..10000`. Validation
  requires the worst-case single envelope plus batch header to fit
  `max_payload_bytes`.
- `offline`: `capture_path` (empty default; `--offline-capture` overrides),
  `max_bytes` default `16 MiB`, bounds `64 KiB..256 MiB`, `max_samples`
  default `60`, bounds `1..1000000`.
- `placement` (`ProbePlacementConfig`): `default` (`ProbeThreadPlacement`) plus
  overrides `main`, `sources` (`ProbeSourcePlacements`: `pmu`, `resctrl`,
  `ebpf`, `nvme`, `gpu`), `dispatcher`, `endpoint`, and `offline_writer`. Each
  `ProbeThreadPlacement` has `cpus` (`runtime::CpuSet`, empty = inherit) and
  `apply_mode` (`runtime::ThreadApplyMode`, default `BestEffort`). A role with
  non-empty `cpus` uses its own placement; otherwise it uses `default`; an
  empty effective set preserves inherited affinity. Duplicate/out-of-range CPU
  ids, unknown role keys, and invalid apply modes are rejected before resource
  access. Probe threads are always applied with `SchedulingPolicy::Other`
  priority 0 (`SCHED_OTHER`); RT policies are not configurable, so inherited
  RT scheduling is cleared where permitted and `cpu.max` throttling applies.
- `resources` (`ProbeResourceLimitsConfig`): `memory_limit_bytes` (0 = leave
  inherited limit; non-zero bounds `1 MiB..1 GiB`), `max_open_files` (0 = leave
  inherited; non-zero bounds `256..65536`), and read-only inherited cgroup v2
  constraints `ProbeCgroupLimitsConfig`: `expected_path` (empty = do not check
  path), `cpu_quota_us` (0 = no quota check), `cpu_period_us` default `100000`
  (`1000..1000000`), `memory_max_bytes` (0 = no check), `pids_max` (0 = no
  check). Non-zero RLIMIT requests are lowering-only: a request above the
  inherited hard limit or below the computed startup allocation/fd plan is
  rejected before resource access. Cgroup constraints are verified read-only
  from `/proc/self/cgroup` and the probe's own cgroup v2 files: normalized
  `0::<path>` must match `expected_path`; `cpu.max` must be numeric with
  effective `quota/period <= configured quota/period`; `memory.max`/`pids.max`
  must be numeric and `<=` configured values; missing files, `max`, or mismatch
  fail startup before sources or endpoint open. Probe never creates, writes,
  or removes cgroup files.
- Optional privilege drop identity: `run_as_uid`/`run_as_gid` (default `0` =
  do not change uid/gid; if non-zero, setresgid/setresuid after privileged
  initialization and capability drop, allowed only when no capability must be
  retained for ongoing work; otherwise config is rejected with a diagnostic).
- Default runtime: no `--config` or all sources disabled => lifecycle
  `Disabled`, no privileged syscall/socket/capture; default invocation prints
  cold `Disabled` status and exits zero. `--config <path>` starts live serving
  if at least one source is enabled; `--validate-config` validates config and
  prints capability/source diagnostics without opening resources;
  `--offline-capture <path>` runs finite bounded capture with no endpoint;
  `--offline-inspect <path>` validates a snapshot and prints
  `ProbeSnapshotSummary` JSON; `--help` documents these.
- Read-only introspection modes (never init sources, never require root; use
  `--config` IPC settings for socket/token and are mutually exclusive with live
  serving/offline capture):
  - `--status` performs handshake/`Status` and prints `ProbeHealthStatus` JSON
    including client aggregate summary (connected clients, batches/bytes
    enqueued/sent/dropped);
  - `--clients` issues `ListClients` and prints authenticated sessions with
    peer pid/uid/gid, connection flags, source mask, queue depth, connected/last
    activity/last send timestamps, enqueued/sent/dropped batches and bytes,
    gaps/resyncs; the issuing query connection is marked `self_query`;
  - `--metrics` issues `ListMetrics` and prints the bounded metric catalog
    (source, metric name, unit, scope/label bits, source state/reason);
  - `--values` issues paged `QueryValues` requests and prints latest cached
    series values/gaps/validity with timestamps; it never triggers sampling;
  - `--watch` opens a read-only subscription and emits newline-delimited JSON
    for received `ProbeBatch`, `ProbeGapMarker`, and `ProbeHealthStatus` until
    SIGINT, exiting cleanly;
  - `--source`, `--metric`, `--entity`, `--cgroup`, `--device` provide bounded
    filters mapped to `ProbeRequest` filters; `--format json|table` selects
    canonical JSON (default) or deterministic terminal columns for one-shot
    queries; `--values` follows `next_cursor` pages to completion (bounded by
    the latest-values cap). Successful queries exit zero; unreachable endpoint,
    `Unauthorized`, `VersionMismatch`, `Unsupported`, or invalid query/config
    exits non-zero with a redacted diagnostic. Query commands use client_id
    `nexigen-probe-cli` and never print token material.
  - `--offline-capture`/`--offline-inspect` remain separate offline modes;
    live query commands never open a listening socket.

**Selector semantics:** empty selector class means no targets of that class
(PMU per-CPU scope is bounded by online CPUs with hard cap 256; exceeding the
cap marks excess CPUs unavailable/gapped and is diagnostic-visible). Processes
are resolved once at startup from read-only `/proc` to fixed entries
`{pid, start_ticks, comm}`; cgroups to `{path, cgroup_id}` via read-only
`/sys/fs/cgroup`; devices to read-only sysfs identities. Runtime loss/resolution
failure is a typed degradation/gap, never dynamic re-labeling or writes.

### D4. Lifecycle, privilege model, and read-only enforcement

**Capability mapping (least privilege):**

| Source / need | Required capability or access | Notes |
|---|---|---|
| PMU system-wide/per-CPU/per-cgroup | `CAP_PERFMON` (Linux >=5.8) or legacy `CAP_SYS_ADMIN` | Per-process same-uid may work without cap depending on `perf_event_paranoid`; diagnostic names exact missing cap |
| PMU cross-process access | `CAP_SYS_PTRACE` only if kernel denies cross-process `perf_event_open` and selector requires it | Needed only during event open; drop after |
| eBPF load/attach | `CAP_BPF` + `CAP_PERFMON` (or legacy `CAP_SYS_ADMIN` fallback) | Raw tracepoint programs only; no `CAP_NET_ADMIN` needed because no cgroup-skb attach |
| resctrl monitoring | Read permission on `/sys/fs/resctrl` monitor files | No mount done by probe; operator mounts/grants |
| NVMe SMART/admin | Readable sysfs attributes; read-only admin passthrough via `/dev/nvme*` needs `CAP_SYS_ADMIN` (or root/device access) | Keep `CAP_SYS_ADMIN` only if NVMe source explicitly enabled and admin path needs it; otherwise clear |
| GPU metrics | Readable sysfs/procfs/hwmon/DRM files | No vendor SDK, no device mutation |

**Startup order:**

1. Parse/validate CLI+config, including placement CPU sets/apply modes and
   resource limits/cgroup constraints; compute the fixed startup allocation
   and open-fd plan and reject invalid or insufficient limits before any
   resource access. If disabled, print/report `Disabled`.
2. Compute required capability set *for enabled sources only*; probe effective
   capabilities with `capget`/`geteuid` (no hard-coded root assumption).
3. Apply the `main` placement `ThreadSpec` (affinity/name, `Other` priority 0)
   before resource access. Apply process-local resource controls: lower
   `RLIMIT_AS` before any source buffer/map allocation and `RLIMIT_NOFILE`
   before opening source or endpoint descriptors when configured; verify
   configured inherited cgroup v2 constraints read-only via
   `/proc/self/cgroup` and own cgroup files. Any placement/limit/cgroup failure
   reports `Failed` before resources or endpoint open.
4. Initialize only enabled sources into preallocated structures: open perf
   events / cgroup fds, check/open resctrl files, load own bounded BPF programs
   and preallocated maps if eBPF enabled, open read-only NVMe/GPU attributes,
   resolve selectors via read-only `/proc`/`/sys`. Per-source failures are
   recorded as typed degradation; they do not abort healthy sources.
5. Validate/prepare the live endpoint runtime directory (own path only, mode
   `0750`, owned by root/probe euid, not group/world-writable) and verify the
   target is absent or a socket owned by the probe euid; non-socket or insecure
   paths fail startup before privilege drop.
6. Drop privileges: clear ambient capabilities, retain only the control
   capabilities needed while temporarily dropping non-required bounding
   capabilities with `PR_CAPBSET_DROP` and applying configured
   `setresgid`/`setresuid`, then clear all non-ongoing capabilities from
   effective/permitted/inheritable/ambient and set `PR_SET_NO_NEW_PRIVS`.
   `CAP_PERFMON`/`CAP_BPF`/`CAP_SYS_PTRACE` used only during initialization are
   cleared; `CAP_SYS_ADMIN` is retained only for ongoing NVMe admin ioctls and
   only when the operator enabled that path.
7. After privilege drop, bind/listen the prepared `AF_UNIX` `SOCK_SEQPACKET`
   socket with mode `0660` and configured client group (own socket inode only),
   then start collector/dispatcher/endpoint threads with their resolved role
   `ThreadSpec` applied before each thread body (fixed `Other`/priority 0);
   lifecycle enters `Running` (or `Degraded` when any source is degraded). A
   `Required` placement failure before endpoint open aborts startup as `Failed`
   and leaves no socket; a `BestEffort` failure records the failed role
   bit/diagnostic and continues.
8. SIGTERM/SIGINT (only self-lifecycle) => `Stopping`: stop accepting, close
   endpoint/unlink own socket, signal collector shutdown, drain/finalize offline
   writer, close fds/maps/detach own BPF links, join threads => `Stopped` exit 0.
   Fatal config/endpoint failure => `Failed` non-zero, no listening socket.

**Read-only enforcement:** every host-data interaction goes through the
`ProbePlatform` syscall facade, which exposes only read-only open/read/stat/
socket/ioctl/BPF wrappers needed by sources; tests inject recording fakes.
The endpoint's own runtime-directory/socket setup uses direct POSIX Unix-socket
syscalls outside the host read-only facade (own runtime inode only).
Allowed opens use `O_RDONLY|O_CLOEXEC` (plus `O_DIRECTORY` for cgroup/resctrl/
sysfs directories); never `O_WRONLY`/`O_RDWR`/`O_CREAT` on host paths. No
`mount`, `chmod` on host paths, `sysctl`, tracefs/ftrace/kprobe/uprobe writes,
or cgroup/resctrl writes exist in the facade. Resource configuration never
writes cgroup/resctrl paths: process-local `setrlimit` and thread
affinity/scheduler attributes are the only self-resource mutations, and cgroup
limits are verified read-only from the inherited cgroup. The only writes are
own runtime socket inode setup and own offline snapshot temp/target files. `perf_event_open`
events are created with `disabled=0` and read via `read()`; no
`PERF_EVENT_IOC_RESET/ENABLE/DISABLE` mutations are needed and none are issued
except `PERF_EVENT_IOC_SET_BPF`/raw-tracepoint attach on the probe's own BPF
links if required by the chosen raw-tracepoint API (own objects only); when
eBPF is disabled no `bpf()` syscall is made. Failure diagnostics are typed
(`ProbeDegradationReason`) and include source, missing capability name, or
kernel feature/hardware requirement; diagnostics redact auth tokens and
privileged data.

**Delegation:** probe does not own suite/observer/bridge state, does not read
`nexigen::com` status channels, and exposes no control commands; only its own
lifecycle signals are handled.

### D5. Local IPC protocol and bounded streaming

**Endpoint and authentication:**

- `socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0)` bound to
  configured path; directory `0750`, socket `0660`, group per config; no
  network sockets or abstract namespace. Parent directory checked
  (`lstat`) not group/world-writable? Policy: require parent directory owned by
  root or probe euid and no world-writable bit; target must be absent or a
  socket owned by probe euid (stale cleanup only for own socket).
- On accept, `getsockopt(SO_PEERCRED)` yields pid/uid/gid; reject if uid not in
  configured allowlist (max 16). The parent directory is owned by root or probe
  euid and not group/world-writable; target must be absent or a socket owned by
  probe euid (stale cleanup only for own socket). Then handshake with 2 s timeout:
  - Client sends frame kind `Hello` with payload: encoded `ProbeHello`
    (`protocol_version`, bounded `client_id`, `nonce`) followed by
    `u16 token_len` (0..4096) and token bytes. Token file is read once at
    startup (cold), trimmed, stored fixed-size and zeroized on stop.
  - Server compares token in constant time over the bounded token size
    (`volatile` accumulator), zeroizes both receive and decoded token buffers,
    and the client zeroizes its hello payload/frame copies; checks
    version (same major; negotiated minor = min(client minor, server minor)),
    enforces per-connection one attempt, replies `HelloAck` with encoded
    `ProbeHelloAck` (negotiated `ProbeProtocolVersion`, instance id, session
    id, supported source mask, configured payload/queue/points bounds,
    sampling interval). Bad token => `Unauthorized` close; major mismatch =>
    `VersionMismatch` close; no health/series before successful handshake.
- `ProbeHello` contains no token field, so its JSON/diagnostic round-trip is
  complete while token redaction is tested at handshake/frame level.

**Framing (binary, fixed little-endian, no JSON on IPC):**

- 32-byte frame header: `magic u32` (`"NXP1"`), `kind u16` (`ProbeMessageKind`
  value), `flags u16` (bit0 `resync_required`), `schema_version u32`,
  `payload_size u32`, `sequence u64`, `request_id u64`.
- `payload_size <= max_payload_bytes`; receiver allocates a single fixed
  `max_payload_bytes` buffer per connection at accept (bounded, no per-frame
  allocation), uses `recvmsg`/`MSG_PEEK|MSG_TRUNC` or `SOCK_SEQPACKET`
  truncation flag to reject oversized datagrams before decoding, validates
  magic/kind/version/lengths against fixed schemas, and returns `InvalidRequest`
  /`InvalidPayload` or closes on malformed input. Unknown future kinds return
  `Unsupported` without state change; optional minor fields are ignored only
  when the negotiated minor rules allow it.
- Messages: `Hello`, `HelloAck`, `Request` (`ProbeRequest`), `Response`
  (`ProbeResponse` + optional cold payload: status health, resync baseline,
  metric catalog, client list, or value snapshot), `Batch` (`ProbeBatch`),
  `Gap` (`ProbeGapMarker`), `Health` (`ProbeHealthStatus`), `Bye`.
  `resync_required` is a header flag on `Gap` or `Response`, with gap range in
  payload; no new message structs.
- `ProbePlacementStatus` = 4 bytes: `uint16_t applied_roles_mask`,
  `uint16_t failed_roles_mask` using the role bit mapping in D2 (probe-local
  configured roles apply; bits for unused roles are zero). `ProbeResourceLimitsStatus`
  = 56 bytes: six `uint64_t` effective values (`memory_limit_bytes`,
  `max_open_files`, `cgroup_cpu_quota_us`, `cgroup_cpu_period_us`,
  `cgroup_memory_max_bytes`, `cgroup_pids_max`), `uint8_t flags` (bit0
  `RLIMIT_AS` applied, bit1 `RLIMIT_NOFILE` applied, bit2 cgroup verified) and
  `uint8_t reserved[7]`. `ProbeHealthStatus` includes both fixed structs, plus
  client aggregate fields (`connected_clients`, `client_batches_enqueued`,
  `client_batches_sent`, `client_batches_dropped`, `client_bytes_sent`,
  `client_bytes_dropped`); they add bounded fixed fields to health payloads and
  introduce no new message kinds.
- Read-only query response layouts (all fixed little-endian, bounded by
  `max_payload_bytes`, no heap allocation on encode/decode):
  - `ProbeMetricCatalogEntry` = 72 bytes: `ProbeSourceKind source` (1),
    `uint8_t flags` (bit0 enabled, bit1 available, bit2 monotonic counter,
    bit3 state/status), `uint16_t scope_bits` (bit0 entity, bit1 cgroup,
    bit2 device, bit3 per-CPU/domain), `uint32_t reserved` (4), `char
    metric[48]` (48), `char unit[16]` (16). `ProbeMetricCatalog` = 24-byte
    header (`schema_version u32`, `total u16`, `count u16`,
    `ProbeSourceState source_states[5]`, `ProbeDegradationReason
    source_reasons[5]`, `uint8_t reserved[6]`) + `ProbeMetricCatalogEntry
    entries[64]` = 4632 bytes; `count <= 64`, catalog fixed at compile time.
  - `ProbeClientStatus` = 176 bytes: `char client_id[64]`, `uint32_t
    peer_pid/peer_uid/peer_gid/flags` (flags bit0 connected, bit1 subscribed,
    bit2 self_query, bit3 resync_pending, bit4 closing), `uint16_t
    source_mask/queue_depth/queue_capacity/reserved`, `uint64_t
    connected_since_ns/last_activity_ns/last_send_ns`, `batches_enqueued/
    batches_sent/batches_dropped`, `bytes_enqueued/bytes_sent/bytes_dropped`,
    and `gaps_sent/resyncs`. `ProbeClientList` = 16-byte header
    (`schema_version u32`, `count u16`, `self_index u16`, `uint32_t reserved`,
    `uint32_t connected_total`) + `ProbeClientStatus clients[16]` = 2832 bytes;
    `count <= max_clients <= 16`, `self_index = 0xffff` if absent.
  - `ProbeMetricValue` = 360 bytes: `ProbeSeriesLabels labels` (328),
    `int64_t t_mono_ns` (8), `uint64_t t_utc_ns` (8), `double value` (8),
    `uint8_t flags` (bit0 valid, bit1 utc_valid, bit2 gap, bit3 stale),
    `ProbeGapReason gap_reason` (1), `uint8_t reserved[6]`. `ProbeValueSnapshot`
    = 24-byte header (`schema_version u32`, `count u16`, `flags u16`,
    `next_cursor u64`, `total_matched u64`) + `ProbeMetricValue entries[64]` =
    23064 bytes; `next_cursor = 0` means done.
- `ProbeRequestKind` is limited to `Status`, `Subscribe`, `Resync`, `Bye`,
  `ListMetrics`, `ListClients`, `QueryValues` (read-only queries/stream
  control only; appended enum values keep existing numeric order).
  `ProbeRequest` carries request id, kind, source mask, bounded
  entity/cgroup/device/metric filters, `cursor u64` (0 = start), `limit u16`
  (0 = server default/max 64, values above max clamp), and schema_version; no
  host-mutating fields exist in the codec. Responses always echo `request_id`
  and `ProbeErrorCode`; `InvalidRequest` covers bad filter/cursor/limit or an
  unsupported query on an older endpoint.

**Series envelope bounds (fixed public struct layout, also used by offline):**

- `ProbeSeriesLabels` = 328 bytes: `ProbeSourceKind source` (u8) + 7 reserved
  bytes, `char entity[64]`, `char cgroup[128]`, `char device[64]`,
  `char metric[48]`, `char unit[16]` (all NUL-terminated/truncated-safe,
  validated on encode).
- `ProbeGapMarker` = 32 bytes: `int64_t start_mono_ns`, `int64_t end_mono_ns`,
  `uint64_t lost_count`, `ProbeGapReason reason` (u8) + 7 padding.
- `ProbeSeriesEnvelope`: `uint32_t schema_version` (4), `uint16_t point_count`
  (2), `uint16_t gap_count` (2), `ProbeSeriesLabels labels` (328),
  `int64_t t_mono_ns[64]` (512), `uint64_t t_utc_ns[64]` (512),
  `uint64_t utc_valid_bits` (8), `double values[64]` (512),
  `ProbeGapMarker gaps[8]` (256) = 2136 bytes. `ProbeBatch`: `uint32_t
  schema_version`, `uint16_t series_count`, `uint16_t flags` (8),
  `uint64_t batch_seq` (8), `ProbeSeriesEnvelope series[8]` (17,088) = 17,104
  bytes payload worst case, below default `max_payload_bytes=32768` and hard
  maximum 65536. Points within a series are timestamp-ordered; `batch_seq`
  increases per connection; `schema_version` is `1` and mismatches return
  `Unsupported`/resync.
- Labels map source/entity/cgroup/device/metric/unit directly to the bridge/metrics
  JSON series envelope; `t_mono_ns` is `CLOCK_MONOTONIC_RAW`; UTC is nullable via
  `utc_valid_bits`; gaps carry explicit reason/range instead of zero-fill.

**Backpressure and concurrency layout:**

- One dispatcher thread is sole consumer of per-source SPSC rings and sole
  producer into per-client bounded outbound queues. One endpoint event-loop
  thread handles accept/reads/writes via bounded `poll` and is sole consumer of
  all client queues (non-blocking `send(MSG_NOSIGNAL|MSG_DONTWAIT)`; on `EAGAIN`
  keeps slot/head until `POLLOUT` completes the frame).
- Per-client outbound ring: `max_queued_batches` slots, preallocated at init
  with stride `align_up(32 + max_payload_bytes, 64)` (default
  `align_up(32 + 32768, 64) = 32832` bytes; 32 slots = 1,050,624 B ≈ 1.0 MiB
  per client, max 4 clients ≈ 4.0 MiB). Each slot holds the 32-byte frame
  header + payload bytes. Control block is cache-line separated:
  `struct alignas(64) QueueControl { alignas(64) std::atomic<uint64_t> head;
  alignas(64) std::atomic<uint64_t> tail; alignas(64) std::atomic<uint64_t> dropped;
  alignas(64) std::atomic<bool> close_requested; };` (4 × 64 = 256 bytes,
  each atomic cache-line aligned).
  - Producer (dispatcher): load `head` with `memory_order_acquire`; if full,
    do not block — drop the batch, `dropped.fetch_add(1, memory_order_relaxed)`,
    accumulate a gap range in dispatcher-owned client state, and after a bounded
    consecutive-overflow threshold (8 batches) store `close_requested` with
    `memory_order_release`; when space is available enqueue a pending gap/resync
    frame first, then write slot payload, then store `tail` with
    `memory_order_release`.
  - Consumer (endpoint event loop): load `tail` with `memory_order_acquire`;
    send slot; only after complete send store `head` with
    `memory_order_release`; load `close_requested` with
    `memory_order_acquire`.
  - Counters (`enqueued`, `dropped`, `bytes_dropped`) are
    `std::atomic<uint64_t>` with `fetch_add(1, relaxed)` / relaxed reads for
    health snapshots. A pending gap is remembered by dispatcher; `Gap` frame
    carries lost time range and `lost_count`, and sets header
    `resync_required` flag when continuity cannot be reconstructed.
- `Resync` request is read-only: dispatcher builds a bounded baseline response
  from the latest-values table plus current health state and enqueues it; it
  never changes collection configuration or host state. Subscription filters
  update only client-local selection state. `QueryValues` uses the same
  latest-values snapshot with filters/cursor/limit and sends no new samples.
- Per-client statistics: endpoint session owns `client_id`, peer pid/uid/gid,
  connection flags, connected/last-activity/last-send timestamps, and sent
  batches/bytes; dispatcher owns source mask/queue depth and enqueued/dropped
  batches/bytes/gaps/resyncs. Updates use relaxed atomic predicates/counters
  owned by each side; query snapshot reads them without locks or blocking the
  sample/dispatch path. `ListClients` includes the issuing query connection with
  `self_query` set; `connected_total` counts all authenticated sessions.
  `QueryValues`/`ListMetrics`/`ListClients` responses are built on the cold
  query path and enqueued through the existing bounded client queue; a full
  queue applies the same drop/gap rules as batches.

### D6. Memory layout for SPSC rings and concurrency orders

All shared/atomic indices and slots are `alignas(64)`; no locks on steady-state
paths.

**Per-source sample ring (one per source, producer = source collector thread,
consumer = dispatcher):**

- `ProbeSampleEvent` (slot payload) exact 384 bytes (align 8):
  - offset 0 `uint64_t sequence` (8)
  - offset 8 `int64_t t_mono_ns` (8)
  - offset 16 `uint64_t t_utc_ns` (8)
  - offset 24 `double value` (8)
  - offset 32 `ProbeSeriesLabels labels` (328)
  - offset 360 `uint8_t flags` (bit0 `utc_valid`, bit1 `gap`, bit2 `scaled`,
    bit3 `counter_reset`)
  - offset 361 `uint8_t metric_class` (1), offset 362 `uint8_t reserved[22]`
    => total 384 bytes.
- Ring slot `struct alignas(64) ProbeRingSlot { ProbeSampleEvent event; };` has
  `static_assert(sizeof(ProbeRingSlot) == 384)` (384 is a multiple of 64).
  Each enabled source thread owns one shard ring with no cross-producer
  sharing: `ring_slots` contiguous slots (`default 1024 -> 393,216 B = 384 KiB
  per source`; max `4096 -> 1,572,864 B = 1.5 MiB per source`, bounded by
  `ring_bytes`). Total default for all five enabled sources = 1.875 MiB.
- Control block:
  `struct alignas(64) SampleRingControl { alignas(64) std::atomic<uint64_t> head{0};
  alignas(64) std::atomic<uint64_t> tail{0}; alignas(64) std::atomic<uint64_t> dropped{0};
  alignas(64) std::atomic<uint64_t> produced{0}; };` (4 × 64 = 256 bytes;
  `head` is consumer-owned published read index, `tail` is producer-owned write
  index; `dropped`/`produced` are relaxed statistics).
- Producer (collector): load `head` with `memory_order_acquire`; if
  `tail - head == capacity`, `dropped.fetch_add(1, memory_order_relaxed)` and
  record gap state (no blocking), else write slot, store `tail` with
  `memory_order_release`; `produced.fetch_add(1, memory_order_relaxed)`.
- Consumer (dispatcher): load `tail` with `memory_order_acquire`; if `head ==
  tail` empty; read slot; store `head` with `memory_order_release`. Slot writes
  happen-before acquire visibility and slot reads happen-before release reuse.
- Shutdown: `std::atomic<bool> stop_requested` stored with
  `memory_order_release`, loaded with `memory_order_acquire`; collector exits
  after current tick; dispatcher drains rings after collectors join before
  closing snapshot/endpoint.
- Health/source state: single-writer control/dispatcher updates
  `std::atomic<ProbeSourceState>` (store `memory_order_release`) and
  `std::atomic<ProbeDegradationReason>` (relaxed) plus relaxed counters; status
  reads with `memory_order_acquire` and never blocks on a data-plane lock.

**Other bounded buffers:**

- Offline writer queue: same slot layout/stride as client outbound queue with
  `16` slots default (≈ 525 KiB) allocated only in offline mode; same SPSC
  acquire/release head/tail rules; full/error drops set limit/error state and
  record a `ProbeGapMarker`/truncation flag in final header.
- eBPF maps: `BPF_MAP_TYPE_PERCPU_HASH` key 8-byte `cgroup_id`, value 56-byte
  per-CPU counter struct (`rx_bytes`, `tx_bytes`, `block_read_bytes`,
  `block_write_bytes`, `offcpu_ns`, `rx_packets`, `retransmits`), max_entries
  bounded to `min(configured allowed cgroup count, 256)` (default 256);
  preallocated at load and prepopulated at init for allowed cgroup ids so
  programs only `lookup_elem`/update existing values (no kernel allocation on
  event path). Per-CPU scratch `BPF_MAP_TYPE_PERCPU_ARRAY` max_entries=1 value
  16 bytes (`u64 start_ns`, `u64 cgroup_id`) preallocated. Map memory bound:
  `entries * nr_cpus * 56 + nr_cpus * 16` bytes (default 256 entries, 64 CPUs:
  917,504 + 1,024 B ≈ 898 KiB); harvest uses a preallocated userspace buffer
  for all configured entries, sums per-CPU values, computes deltas without
  allocation.
- PMU fixed arrays: up to 8 events per group, per-scope arrays sized from
  startup CPU/cgroup/process counts (hard cap 256 CPUs and configured selectors
  max 64); stack read buffer fixed for `PERF_FORMAT_GROUP` (leader + 8 values ×
  `{u64 value, enabled, running}`), zero allocation per tick.
- Latest-values cache: dispatcher-owned preallocated table of
  `ProbeMetricValue` entries sized at startup from configured enabled
  sources/scope/selector bounds with a hard cap of `8192` entries (360 B each,
  <= 2.95 MiB worst case), counted in the startup allocation/`RLIMIT_AS` plan.
  Dispatcher updates one entry per series on each sample/gap event before
  batching: valid samples update timestamps/value/flags; gap/reset/unavailable
  markers update `gap_reason`/flags without fabricating a zero. Overflow of the
  hard cap increments `latest_values_dropped_total` in health and leaves the
  affected series absent/gapped; it never grows dynamically. `QueryValues` and
  `Resync` read the same table in stable table order with opaque `cursor`
  (index+1) and `limit <= 64`; query handling is cold-path and does not sample
  sources or block the dispatcher/sample hot path.

### D7. L2 collection design

**Common source loop:** one background thread per enabled source wakes on
`CLOCK_MONOTONIC_RAW` at `sampling_interval_ms` (drift-corrected next deadline;
no busy-wait, sleeps via `clock_nanosleep` with remaining time; interruptible
by shutdown flag). Each tick samples its scope(s), computes scaled/counter
values and deltas, fills `ProbeSampleEvent` slots, pushes to its ring with gap
accounting. All selectors/scope tables/previous counter arrays are allocated at
startup. Each source collector thread resolves its `sources.<kind>` placement
(or `placement.default`), applies that `ThreadSpec` (CPU set/name and fixed
`Other` priority 0) before its loop body, and follows the configured
`BestEffort`/`Required` failure mode; source threads request no RT priority and
stay on allocated CFS cores isolated from suite RT cores by configured
placement/operator cgroup policy (probe is a separate process).

**PMU (`PmuMetric`, `PmuScope`):**

- `perf_event_open` mappings: cycles `PERF_COUNT_HW_CPU_CYCLES`, instructions
  `PERF_COUNT_HW_INSTRUCTIONS`, branch instructions/misses
  `PERF_COUNT_HW_BRANCH_INSTRUCTIONS`/`MISSES`, L1D references/misses
  `PERF_TYPE_HW_CACHE` with `PERF_COUNT_HW_CACHE_L1D` and
  `PERF_COUNT_HW_CACHE_OP_READ`/`PERF_COUNT_HW_CACHE_RESULT_ACCESS` or `MISS`,
  LLC references/misses with `PERF_COUNT_HW_CACHE_LL` and the same op/result
  encoding.
- Scopes (`PmuScope`: `Cpu`/`Cgroup`/`Process`; no separate wire scope field):
  per-CPU `pid=-1`, `cpu=N` labeled `entity=cpu=N`/`device=cpuN`; per-cgroup
  `cgroup_fd` of allowed cgroup with `PERF_FLAG_PID_CGROUP`, `cpu=N`, labeled
  `cgroup=<path>`/`entity=<suite-or-unknown>`; per-process `pid=pid` with
  `cpu=-1` for resolved allowed process identities labeled
  `entity=pid=<pid>;start_ticks=<n>`. Catalog `scope_bits` publishes which
  label fields apply. Only selector/cap-bounded scopes are
  opened; no inheritance beyond configured process scope unless explicit
  `pid` open. `attr.disabled=0`, `read_format=PERF_FORMAT_GROUP |
  PERF_FORMAT_TOTAL_TIME_ENABLED | PERF_FORMAT_TOTAL_TIME_RUNNING`,
  `exclude_hv=1`; no sampling/mmap ring is needed (counting read at tick), no
  ioctl reset/enable; cumulative counters are read into fixed stack buffer and
  deltas/values emitted. Scaling: with group `time_enabled`/`time_running`, if
  `time_running == 0` emit gap/unavailable for affected events; if
  `0 < time_running < time_enabled`, emit `value * time_enabled / time_running`
  (128-bit integer multiply before double conversion where feasible) and set
  `scaled` flag; otherwise emit exact value. Open failure for a metric/scope
  (`EACCES`, `EPERM`, `ENOENT`, `EINVAL`, unsupported cache event) degrades just
  that event/scope with `PermissionDenied`/`KernelUnsupported`/`HardwareMissing`
  and a gap; healthy events/scopes continue.

**resctrl (`ResctrlMetric`):**

- Standard mount `/sys/fs/resctrl` (operator-provided; no mount from probe).
  Feature check reads `/sys/fs/resctrl/info/L3_MON/mon_features` (read-only) for
  supported features; values read from `mon_data/mon_L3_*/llc_occupancy`,
  `mbm_total_bytes`, `mbm_local_bytes` (root monitoring domains); directory
  listing is bounded (max 256 domains; excess marked degraded/gap) and parsed
  cold into fixed domain table. All opens read-only; parsing uses fixed buffers
  without allocation per tick. Partial features/files: emit available metrics;
  missing file mid-run emits a gap; missing mount/feature/access yields
  `HardwareMissing`/`KernelUnsupported`/`PermissionDenied` with explicit
  operator requirement diagnostic; never zero-fill.

**eBPF (`EbpfMetric`):**

- Explicit config opt-in only; before any `bpf()` call probe checks cgroup v2
  mount (`/sys/fs/cgroup/cgroup.controllers` readable), `bpf()` syscall
  availability, kernel feature probe, and capabilities (`CAP_BPF` +
  `CAP_PERFMON`, or legacy `CAP_SYS_ADMIN`; diagnostic names exact missing
  cap). No libbpf/libelf dependency; bounded reviewed bytecode is embedded in
  probe sources and loaded via a thin `bpf()` syscall facade after verify.
- Allowed program type/attach: own bounded `BPF_PROG_TYPE_TRACEPOINT`/raw
  tracepoint programs attached to an allowlist of accounting tracepoints
  (`net:net_dev_xmit`, `net:netif_receive_skb`, `block:block_rq_issue`,
  `sched:sched_switch` or equivalent reviewed accounting hooks), each link
  owned by probe; no kprobe/uprobe/ftrace/tracefs modification, no writing
  other programs/maps, no debug helpers, no `bpf_probe_write_user`.
- Bounded program/map contract: each program <= 512 instructions, no unbounded
  loops, stack <= 512 B, helper allowlist limited to cgroup-id/ktime/map
  lookup/update on own preallocated maps; maps fixed at load with max entries
  <= 256 (keyed by allowed cgroup ids prepopulated at init); no ringbuf/dynamic
  map allocation on event path; per-CPU counters summed at the 1s harvest.
  Network/block bytes use tracepoint payload sizes attributed to current cgroup;
  off-CPU time stores per-CPU `{start_ns, cgroup_id}` scratch and accumulates
  elapsed time on switch. Map full/unknown cgroup events are dropped/counted
  (gap/resource limit), never grow maps. Stop detaches links and closes program/
  map fds; if load/attach fails verify/permission checks degrade source with
  `PermissionDenied`/`KernelUnsupported`/`ResourceExhausted` and no partial
  maps remain.
- Metric names: `ebpf.network_rx_bytes`, `ebpf.network_tx_bytes`,
  `ebpf.block_read_bytes`, `ebpf.block_write_bytes`, `ebpf.off_cpu_ns` (unit
  `bytes`/`ns`) with cgroup labels; per-cgroup value is cumulative since attach
  (counter reset gap on cgroup id recreation/detach).

**NVMe (`NvmeMetric`):**

- Selectors match read-only sysfs inventory (`/sys/class/nvme/nvme*/` and PCI
  symlinks) against `allowed_devices`; devices opened `O_RDONLY|O_CLOEXEC`.
  Read-only sysfs attributes are preferred; for SMART log fields not exposed by
  sysfs, issue only allowlisted `NVME_IOCTL_ADMIN_CMD` opcodes: Identify
  controller (CNS 0x01) and Get Log Page for SMART/health log (LID 0x02) with
  preallocated 4096-byte aligned buffer and bounded timeout; every command is
  checked against the allowlist before ioctl; no format/firmware/sanitize/
  reset/set-features/write opcode exists in the API. Map SMART fields to
  `NvmeMetric` (`data_units_read`, `data_units_written`, `host_read_commands`,
  `host_write_commands`, `temperature_celsius`, `percentage_used`,
  `media_errors`, `critical_warning`) with device labels. If admin permission
  is missing, keep readable sysfs metrics and mark the rest
  `Degraded`/`PermissionDenied`/gap; never retry with escalated permissions;
  keep `CAP_SYS_ADMIN` only when this ongoing path is configured/needed, drop
  it otherwise. Device unplug/read failure emits gap and degrades that device
  only.

**GPU (`GpuMetric`):**

- Discover only allowed GPU devices from read-only DRM/PCI sysfs inventory
  (`/sys/class/drm/card*`, `/sys/bus/pci/devices/*`, hwmon under device);
  read only standard read-only attributes where exposed (e.g. utilization,
  VRAM used/total, hwmon temperature/power). No CUDA/NVML/DCGM dependency in
  v1 and no device ioctls that mutate state (L3 DCGM/Redfish is Phase 2).
  Missing interface/attributes => `Unavailable`/`Degraded` `HardwareMissing`/
  `KernelUnsupported` with gap, no fabricated values; individual attribute loss
  gaps only that metric.

**Identity/cgroup mapping:**

- Cgroup selectors open `/sys/fs/cgroup/<path>` read-only and derive cgroup id
  via `stat`/`name_to_handle_at` or `bpf_get_current_cgroup_id`-compatible
  identity; labels preserve normalized cgroup v2 path. Suite/entity mapping
  follows the `exec/accounting-cgroups`/suite process identity contract owned
  by `platform-status-snapshots` and `run-scoped-platform-channels`; probe only
  consumes labels when available, otherwise emits `entity` as process
  `pid=<pid>;start_ticks=<n>` or `unknown` with raw cgroup/device labels, never
  redefining or mutating those contracts. Process selectors resolve via
  read-only `/proc/<pid>/stat`/`comm`/`cgroup`; PID reuse guarded by matching
  stored `start_ticks`; disappearance/replacement produces gap/unavailable, not
  misattribution.

**Gap/reset semantics:** per series/scope preallocated previous-value table;
counter decrease => `ProbeGapMarker{CounterReset}` and new baseline; source
unavailable/loss/recovery => `SourceUnavailable` gap on loss boundary;
buffer overflow/drop => `BufferOverflow`/`Backpressure` gap with lost counts;
resync => `Resync` gap/marker; never negative/wrapped/fabricated zero values.

### D8. Offline snapshot format and mode

- CLI/config offline capture runs the same config validation/capability
  initialization/degradation logic but opens no IPC socket. Each enabled source
  collects on its own role-placed thread into a bounded SPSC ring; the main
  thread drains rings into a 16-slot offline bounded queue (same slot layout and
  stride as client queues) consumed by a role-placed writer thread that opens
  and writes the snapshot. Any required main/source/writer placement failure
  aborts before the writer file is opened. Capture stops at `max_samples`
  ticks/records, `max_bytes`, queue overflow (marked truncated), or SIGTERM;
  write errors abort and remove the temporary file without finalizing a target.
- File layout: 64-byte file header, little-endian:
  - offset 0 `magic u32` (`"NXPP"`), 4 `format_version u16=1`, 6 `header_size
    u16=64`, 8 `schema_version u32=1`, 12 `flags u32` (bit0 complete, bit1
    limit_truncated, bit2 utc_valid), 16 `created_mono_ns i64`, 24
    `created_utc_ns u64`, 32 `record_count u64`, 40 `payload_bytes u64`, 48
    `max_bytes u64`, 56 `header_crc32c u32`, 60 `reserved u32`.
  - Records: 16-byte record header (`record_type u16` = batch/gap/health,
    `flags u16`, `payload_size u32`, `payload_crc32c u32`, `sequence u32`),
    payload starting at 8-byte alignment and using the exact `ProbeBatch`,
    `ProbeGapMarker`, or `ProbeHealthStatus` codecs from the protocol library.
    Max record payload bounded by protocol `max_payload_bytes`/hard 65536.
  - Writer creates `<path>.tmp.<pid>` with `O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC`
    in the target directory, writes bounded records, finalizes header
    counts/CRC/flags, `fsync`+`close`, then `rename()` to target atomically; on
    any error (including queue/write failure from the writer thread) capture
    aborts, unlinks its temp file and leaves no target with non-zero exit.
    Reader validates magic/version/header size/CRC, hard file-size bound,
    `header.max_bytes`/record-count consistency, per-record size/CRC/sequence,
    rejects trailing garbage/truncated/corrupt/oversized input using a single
    bounded read buffer, streams records without unbounded allocation, and
    `--offline-inspect` prints `ProbeSnapshotSummary` JSON (cold path) or exits
    non-zero with diagnostic.
- Offline mode uses same least-privilege initialization and drop rule; if
  `run_as_uid` requires writing target after drop, operator ensures directory
  permissions (or pre-created target temp path owned appropriately) or
  configuration is rejected before capture.

### D9. Performance, latency, memory, and observability

- **Existing real-time/suite paths:** zero change and zero added latency
  (separate optional process; no library/hot-path edits).
- **Probe sample path:** allocation-free after init, no locks, no formatting/
  JSON/virtual dispatch; SPSC producer is wait-free O(1) with 384-byte slot
  write and release tail; target p99 <= 1000 ns (1 us) (tested under allocation
  trap and latency gate). Dispatcher batch assembly and binary serialization use
  preallocated frame buffers; per-client enqueue is O(1) bounded; slow clients
  drop/gap without blocking.
- **Sampling tick budgets (design targets):** <= 5 ms per source tick at
  default selectors (PMU fixed reads, resctrl fixed file reads, eBPF map
  harvest/sum at 1 Hz, NVMe bounded read-only command, GPU fixed attribute
  reads) so 1 s cadence has at least ~200x headroom; syscall timeouts bounded
  (NVMe admin command <= 100 ms; file reads regular). Release latency tests
  gate enqueue p99 <= 1000 ns and tick budget for fake/stub sources; real hardware
  benchmarks report not gate.
- **Memory bounds (defaults; all preallocated, no steady-state growth):**
  sample rings 5 × 384 KiB = 1.875 MiB (only enabled sources allocated);
  per-client outbound queues up to 4 × 1,050,624 B ≈ 4.0 MiB max; offline
  queue 16 × 32,832 B ≈ 525 KiB (offline mode only); eBPF maps <= 898 KiB at
  256 entries/64 CPUs; PMU/resctrl/NVMe/GPU fixed tables bounded by max
  selectors (64/64/32) and domain cap 256; latest-values cache <= 8192 ×
  360 B ≈ 2.95 MiB worst case (scaled down from configured selectors); config
  validation caps all. Per-client stats descriptors (16 × 176 B + header) and
  catalog descriptors (<= 64 × 72 B) are fixed negligible buffers; query
  responses reuse the existing client outbound queue slot bound
  (`ProbeValueSnapshot` 23064 B < default `max_payload_bytes` 32768). `std::string`
  and nlohmann JSON exist only in config/CLI/status/offline-inspect/query-output cold paths.
- **Resource bounds and placement:** `RLIMIT_AS` (when configured) is lowered
  before source preallocation and `RLIMIT_NOFILE` before opening source/endpoint
  descriptors; the config is rejected when either is below the computed startup
  plan or above the inherited hard limit. Inherited cgroup v2 limits
  (`cpu.max`, `memory.max`, `pids.max`) are verified read-only, never written;
  external systemd/launcher cgroups provide hard throttling. Probe threads are
  fixed `SCHED_OTHER` priority 0, so configured `cpu.max` applies; RT policies
  are neither requested nor configurable. Per-role `ThreadSpec` placement
  covers main, source collectors, dispatcher, endpoint, and offline writer;
  failures follow the role `apply_mode` and are visible in health.
- **Observability of the probe itself:** typed `ProbeHealthStatus`
  per-source counters (samples, drops, gaps, collection errors, latest-values
  overflow), client aggregate counters, plus `ProbePlacementStatus` role
  applied/failed masks and `ProbeResourceLimitsStatus` effective
  limits/verification, are served through protocol status and CLI status;
  lifecycle/degradation diagnostics to `stderr` as structured key=value lines
  (no logger dependency) and never on sample paths; auth token and secrets
  redacted. No suite telemetry channels/spans/events are added by this change.

### D10. Cross-change boundaries and architecture docs

- **`nexigen-metrics-bridge`**: separate change is the sole unprivileged probe
  client; consumes `nexigen_probe_protocol` client helpers, streams L2 into
  labeled `MetricFrame`/`StateGauge` on `Metrics`, and reports probe
  absence/reconnect/degradation via metrics/validity; its capability or
  implementation artifacts are not modified here (shared fact bookkeeping is
  updated mechanically as needed by repository gates).
- **`nexigen-observe`**: separate read-only console owns UI, HTTP JSON/SSE API,
  live ring, desired-vs-actual, and local host L1 detail; it consumes bridge
  metrics through `Metrics`/`MetricsEvent`, does not link
  `nexigen_probe_protocol`, and never connects to the probe socket for series.
- **`platform-status-snapshots`**: owns `exec/accounting-cgroups`, status
  snapshots, `ApplicationPhase`, `SessionTail`, accounting cgroups; probe
  consumes cgroup/process identity conventions for labels and never changes
  them. **`run-scoped-platform-channels`**: owns run-scoped suite channels; the
  probe's local Unix socket is not an iceoryx channel and does not define
  suite channel names.
- **Local terminal introspection boundary:** `--status`/`--clients`/`--metrics`/
  `--values`/`--watch` are read-only authenticated clients of the probe's own
  Unix endpoint; they use the same `ProbeHello`/token/`SO_PEERCRED` gate,
  expose no control/config/host mutation, and do not add suite channels,
  telemetry frames, or observer dependencies. `nexigen-metrics-bridge`/observer
  continue to consume published `Metrics`/health as before; they are not
  replaced by the CLI.
- **Operator/systemd cgroup boundary:** `nexigen-probe` is a standalone
  privileged host tool, not a suite application; suite `exec/resource-groups`
  do not manage it. Operators provision its dedicated cgroup v2 leaf
  (`cpu.max`, `memory.max`, `pids.max`, optional `cpuset.cpus`) through
  systemd/launcher before exec; `ProbeConfig.resources.cgroup` only verifies
  those inherited values read-only, while per-thread affinity and
  `RLIMIT_AS`/`RLIMIT_NOFILE` are applied inside the probe without cgroup
  writes.
- **L3** Redfish/IPMI/BMC/DCGM is explicitly Phase 2; v1 has no vendor SDK or
  remote management.
- **Docs/Mermaid:** `docs/architecture.md` gains a privileged tool/L2 probe
  architecture Mermaid diagram and updates the tools table/TOOLS node to show
  `nexigen-probe` (opt-in Linux-only) → `nexigen-metrics-bridge` → `Metrics`/
  `nexigen-observe`, plus `tools/probe-protocol`; `GLOSSARY.md`/`GLOSSARY_RUS.md` add new terms
  (`L2 probe`, probe protocol, PMU/resctrl/eBPF accounting, offline probe
  snapshot) as needed; probe/protocol docs and Doxygen comments in touched
  headers are updated by implementation tasks.

## Risks / Trade-offs

- **Kernel capability/capability split differences** (`CAP_PERFMON`/`CAP_BPF`
  vs monolithic `CAP_SYS_ADMIN`, perf_event_paranoid, cgroup v2/BTF feature
  availability) → explicit capability/feature probes and typed diagnostics;
  enabled sources degrade independently; operator can disable eBPF/NVMe admin
  to avoid retaining `CAP_SYS_ADMIN`.
- **Retained `CAP_SYS_ADMIN` for NVMe admin** (kernel checks per ioctl) →
  retained only when NVMe source is explicitly enabled and sysfs fallback is
  insufficient; no other capabilities retained; documented least-privilege
  requirement; alternative sysfs-only mode degrades missing metrics.
- **eBPF verifier/kernel compatibility and per-event overhead** → bounded
  bytecode (<=512 instructions), preallocated maps with prepopulated entries,
  no per-event allocation/ringbuf, explicit feature gate, compat/fake-syscall
  tests, opt-in config; failure degrades only eBPF.
- **Privileged tool becomes a target** → default build OFF and runtime disabled,
  strict read-only facade, Unix socket perms + SO_PEERCRED + constant-time token
  (redacted/zeroized), bounded payloads/queues, no control surface, separate
  tool-local library, no COM/Rust dependencies, sanitizer/fuzz-style hostile
  input tests.
- **Counters as IEEE-754 double precision** (probe wire/bridge conversion
  shape) → exact integers up to 2^53; values beyond that are represented as
  scaled/interval values with reset/gap markers; counter resets never wrap.
- **Probe crash or slowdown affects observability** → probe is optional and
  isolated; bridge L1/bridge metrics work without it; bounded queues/timeouts
  prevent blocking probe collection; no impact on suite RT paths.
- **Placement/resource-limit mistakes or inherited cgroup drift** → validated
  before resource access; startup fails before endpoint on invalid/required
  placement or cgroup mismatch; best-effort failures visible as role masks;
  probe threads stay CFS so `cpu.max` throttles; no cgroup writes preserve the
  strict read-only boundary.
- **Introspection query cost/overflow or privacy leak** → query payloads are
  bounded fixed structs/pages (`<=64` values, `<=16` clients, fixed catalog),
  latest cache has hard cap with explicit overflow counter, queries are
  read-only/auth-gated and never reveal token/payload; CLI outputs are bounded
  and non-blocking, with query connection marked `self_query`.
- **Offline capture large/partial files** → atomic temp+rename finalization,
  hard byte/sample/format bounds, streaming CRC-validated reader with bounded
  buffers, rejection of malformed/oversized inputs.
- **Cross-change dependency availability** (`exec/accounting-cgroups`/suite
  identity not yet implemented) → probe labels raw cgroup path and
  `pid`+`start_ticks` with `unknown` entity until mapping contract is
  available; no runtime dependency on `nexigen::com` or bridge.

## Migration Plan

1. Add `tools/probe-protocol/` vocabulary/types/codec/offline codecs, CMake
   targets/options and conversion/hostile/framing unit tests.
2. Add `tools/nexigen-probe/` core: config/CLI/lifecycle/health, per-role
   placement/`RLIMIT`/inherited-cgroup verification, privilege probing/dropping,
   read-only facade, offline snapshot writer/reader, terminal introspection
   mode wiring, and tests; integrate `NEXIGEN_BUILD_PROBE` option/Linux guard/
   COM-free build.
3. Add Unix endpoint, peer/auth handshake, read-only request/response
   (`Status`, `Subscribe`, `Resync`, `Bye`, `ListMetrics`, `ListClients`,
   `QueryValues`), bounded streaming queues/backpressure/gap/resync, latest
   values table, per-client stats and tests (including client-side
   codec/session contract tests used by `nexigen-metrics-bridge`).
4. Add L2 collectors (PMU, resctrl, eBPF, NVMe, GPU), selector/identity
   mapping, gap/reset handling, fake-syscall compatibility tests, allocation/
   latency tests.
5. Wire packaging/install, docs/architecture/Mermaid/GLOSSARY/Doxygen, scenario
   bindings/traceability, and run full build/test matrix verification.
6. Rollback: remove `NEXIGEN_BUILD_PROBE` option, `tools/nexigen-probe/`,
   `tools/probe-protocol/`, and docs/tests in one revert; no existing module,
   wire format, or persistent storage changes, so rollback is self-contained.
   The separate `nexigen-metrics-bridge` change consumes the protocol library
   and is the sole unprivileged probe client; `nexigen-observe` consumes its
   metrics through `Metrics` and reports probe unavailable via bridge
   health/freshness when this tool is absent.
