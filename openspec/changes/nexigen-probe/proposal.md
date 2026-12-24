# Proposal

## Why

The observability idea exposes host L1 data from read-only `/proc` and `/sys` (later collected by the unprivileged `nexigen-metrics-bridge`), but hardware-level L2 signals (PMU cache/branch/cycle counters, resctrl bandwidth/occupancy, per-cgroup network/block/off-CPU accounting, NVMe SMART, and supported GPU metrics) require privileges that must not be granted to unprivileged platform processes. Separating this collection into an opt-in, least-privilege, strictly read-only privileged tool keeps host and suite observability available without widening the observer's or bridge's attack surface or affecting real-time workloads.

## What Changes

- **New privileged L2 host probe tool.** Add an optional Linux-only C++23 executable at `tools/nexigen-probe/` with tool-local libraries and shared tool-only protocol library `tools/probe-protocol/`. It is disabled by default (`NEXIGEN_BUILD_PROBE=OFF`), needs no COM/Rust dependency, has a JSON configuration contract (source enable/disable, 1 s default sampling aligned with the observer/bridge platform default, bounded per-source rings/buffers, allowed cgroup/process/device selectors, IPC and offline capture paths), lifecycle/health/status reporting, least-privilege capability selection and dropping, strict read-only operation with no control/actuation endpoints, graceful per-source degradation, and bounded offline snapshot write/inspect.
- **New versioned local IPC protocol.** Add `observe/probe-protocol`: an authenticated, peer-credential-checked local Unix domain socket contract between privileged `nexigen-probe` and unprivileged clients, primarily `nexigen-metrics-bridge`; versioned handshake, query-only request/response, bounded streaming series batches (`schema_version`, monotonic/UTC timestamps, values, gaps, source/entity/cgroup/device labels), health/availability/gap/resync messages, bounded payloads/backpressure, and defined client behavior when the probe is absent or unavailable.
- **New L2 collection contract.** Add `observe/probe-l2`: PMU collection via `perf_event_open` (L1D/LLC cache references/misses, branch instructions/misses, cycles, instructions; per-CPU/per-cgroup/process scopes; counter scaling; bounded rings), read-only resctrl monitoring, bounded per-cgroup eBPF network/block/off-CPU accounting gated by explicit opt-in and kernel features, read-only NVMe SMART/admin access, supported GPU read-only metrics, cgroup/process identity labels aligned with `exec/accounting-cgroups` and suite process identities, permission/hardware/feature degradation with gap markers, and strict sanitizer/compatibility/performance/allocation constraints.
- **Explicit non-goals.** `nexigen-observe` (separate change) owns the UI, HTTP API, live ring, desired-vs-actual model, and host L1 detail; `nexigen-metrics-bridge` (separate change) is the sole unprivileged probe client converting L1/L2/probe health into `nexigen::metrics` frames; `platform-status-snapshots` (including `exec/accounting-cgroups`) and `run-scoped-platform-channels` retain ownership of their contracts; L3 Redfish/IPMI/BMC/DCGM is deferred to Phase 2.

## Capabilities

### New Capabilities

- `tools/nexigen-probe`: optional opt-in privileged L2 host probe executable, configuration, lifecycle/health/status, least-privilege read-only security model, offline snapshots, graceful degradation, and isolated packaging.
- `observe/probe-protocol`: versioned authenticated local IPC between the privileged probe and unprivileged clients (bridge), bounded streaming series batches, gap/resync/health handling, and client behavior when the probe is absent.
- `observe/probe-l2`: read-only L2 hardware/OS collection contract (PMU, resctrl, bounded eBPF accounting, NVMe SMART/admin, GPU), identity/cgroup mapping, gap markers, degradation, and performance/allocation limits.

### Modified Capabilities

None.

## Impact

- **Code/tooling:** new `tools/nexigen-probe/` executable and tool-local libraries, plus shared tool-only `tools/probe-protocol/` library consumed by `nexigen-metrics-bridge` (and offline tooling). No `include/nexigen/` library headers, public installed headers, existing tool behavior, or module ranks change; no COM/Rust or new third-party dependencies are required for the probe itself.
- **Security/operations:** the probe is opt-in at build and runtime, requires root or an explicit minimal capability set (`CAP_PERFMON`, `CAP_BPF`, and only where applicable `CAP_SYS_ADMIN`/`CAP_SYS_PTRACE`), drops unnecessary capabilities, uses a restricted local Unix socket with `SO_PEERCRED` allowlist and an operator-provisioned auth token, never writes `/proc`, `/sys`, or `/proc/irq`, and loads only its own bounded eBPF programs when eBPF is explicitly enabled.
- **Performance/latency/allocation:** existing real-time paths are untouched (0 ns added). Steady-state probe collection/dispatch paths are wait-free or lock-free bounded operations with zero heap allocations after startup and no `std::string`/nlohmann JSON on sample paths; preallocated per-source SPSC rings, per-client bounded outbound queues, and bounded eBPF maps are sized at initialization. Default sampling is 1 Hz (1000 ms) aligned with the observer/bridge platform default; the enqueue path targets p99 <= 1000 ns (1 us) and each source sampling tick stays within a 5 ms budget, leaving the 1 s cadence dominated by wall time. Default config memory is bounded to a few MiB (sample rings, per-client queues, offline buffer, and BPF maps), with all sizes validated at startup.
- **Tests/docs:** tool-local and tool-support tests for conversion sets, protocol framing/backpressure, fake-syscall L2 collection, privilege/read-only guards, offline snapshots, and packaging isolation; documentation updates for `docs/architecture.md` (privileged tool architecture Mermaid + tool table), probe protocol/L2 docs, and GLOSSARY entries where new terms appear.
