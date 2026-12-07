# Design

## Context

Budgeted resource groups already get a cgroup `cpu.max` quota (written from
`cpu_quota_us`/`cpu_period_us`), and the kernel throttles the group when its CPU
demand exceeds that quota. The EM's suite supervisor runs a periodic tick
(`supervisor_tick` at `suite_poll_interval_ms`). The EM owns a logger
(`execution_manager_logging`) but has no meter today. `cpu.stat` is never read.

See `proposal.md` for motivation.

## Goals / Non-Goals

**Goals:**

- Detect when a budgeted group is throttled (an execution-time budget
  violation) and report it as a metric and a log.

**Non-Goals:**

- A new budget field or a new enforcement mechanism: the budget is the existing
  `cpu_quota_us`/`cpu_period_us`, and the kernel already enforces it.
- PHM fault/recovery wiring for the violation — a follow-up change.
- A CPU-time or execution-duration budget distinct from the quota (the
  AUTOSAR per-cycle "execution time" supervision) — a separate, larger change.

## Decisions

### D1 — Detection is a throttled-counter advance

For each budgeted group, the EM reads `cpu.stat` (`nr_throttled`,
`throttled_usec`) each tick and records a violation when either counter advances
since the previous sample. A sample-to-sample diff, not an absolute threshold,
because `throttled_usec` is monotonic and cumulative.

*Rationale*: the counters are monotonic by construction; a diff is robust to
different quota magnitudes and avoids a magic threshold. Initialization takes
one baseline sample before applications launch, so the first tick counts
throttling that happened during startup.
*Alternatives*: an absolute threshold (rejected — depends on quota and period).

### D2 — Sampling runs on the existing supervisor tick

The read happens in `supervisor_tick`, only for groups with a non-zero
`cpu_quota_us`. Non-budgeted groups have no `cpu.max` and cannot be throttled,
so they are skipped.

*Rationale*: reuses the existing periodic loop; no new thread or timer.
*Alternatives*: a dedicated monitor thread (rejected — more moving parts for no
benefit at this cadence).

### D3 — Metric is a monotonic per-group throttled-time counter

The EM gains a minimal meter (per the observability-embedding boundary: the
runtime/service layer owns the logger and the meter), registering a monotonic
counter `exec.cpu.throttled_usec` per budgeted group at startup, before any
transport starts. The transport sink is constructed unstarted and only its
`start()` call opens the metrics transport, after every counter is registered.

*Rationale*: the EM currently owns a logger but no meter; this is the first
instrument and the trigger to add the meter. The counter is per-group because
`cpu.stat` is per-cgroup.
*Alternatives*: a file-only counter in `resource.json` (rejected — not a real
metric; the observability contract wants a meter).

### D4 — Log is edge-triggered

The EM logs one diagnostic on the transition from "not throttled" to
"throttled", naming the group and the throttled time, and does not log again
while the group remains throttled. Recovery (a tick with no advance) clears the
edge so a later violation logs again.

*Rationale*: a hot group must not flood the log; the edge is the actionable
signal. Matches the observability `OBS-EDGE` scenario.
*Alternatives*: log every tick (rejected — log flood); a periodic summary
(deferred).

### D5 — Cold path only, no hot-path allocation

The `cpu.stat` read and the diff are file I/O and arithmetic on the supervisor
tick; no application producer or worker hot path is touched, and no allocation
is added to one.

### D6 — Transport output is a COM-gated sink harvested on the tick

The EM binds an `ExecutionManagerMetricSink` from a process-wide factory. The
factory returns the sink unstarted; `ExecutionTimeMonitor::initialize()`
registers every counter, primes the baseline, and only then calls `start()`, so
a registration failure never reaches an open transport. The shipped COM
executables install an iceoryx2 sink that publishes
`exec.cpu.throttled_usec.<group>` on `Nexigen/<run_id>/Metrics` (the metrics
daemon stream); a COM-free build keeps a discarding sink and stays COM-free. A
suite without budgeted groups registers no counter and never starts the
transport. A transport that cannot start stays inactive while the in-process
counter and the edge log keep working. `publish()` harvests synchronously on the
supervisor tick (`collect_now`) instead of starting a background harvester,
because the suite supervisor forks per instance and must remain single-threaded
across forks. The counter is multi-threaded so a future harvester or diagnostic
reader is safe.

*Rationale*: mirrors the existing `ControlHost` factory boundary, keeps
`nexigen_exec` free of COM symbols, and preserves the fork-safety invariant.
*Alternatives*: a background harvester (rejected — fork-unsafe without a
suspend/join protocol); a COM dependency in `nexigen_exec` (rejected — breaks
the module boundary).

## Risks / Trade-offs

- **[Throttling is a lagging signal]** The kernel has already throttled the app
  by the time the counters advance, so detection is reactive, not preventive. →
  This is inherent to quota enforcement; the metric/log makes the violation
  visible so operators can re-tune the budget.
- **[The EM has no meter today]** Introducing one is a small architectural step
  (logger + meter at the runtime boundary). → Scoped to a single monotonic
  counter; no dashboard or aggregation is added here.
- **[Per-group, not per-app]** Two apps in one budgeted group share a counter. →
  Documented; per-app accounting would need per-app cgroups (out of scope).
- **[COM-off builds have no metric transport]** The counter and edge log still
  run; only `publish()` is skipped. Enable COM to export the counter to the
  metrics daemon.
- **[Budgeted group names are bounded]** 39 characters is the metric-name
  budget, not an arbitrary limit. → Validation rejects a longer name for a
  group with a CPU quota before the suite starts; non-budgeted and memory-only
  groups are unaffected.

## Migration Plan

Additive for manifests whose CPU-budgeted group names fit the metric-name
limit. The names of groups with a CPU quota are capped at 39 characters so
`exec.cpu.throttled_usec.<group>` fits the 63-character metrics name limit; a
longer name, which was previously accepted, is now rejected during manifest
validation. Groups without a CPU quota keep the previous name rules. In COM
builds the counter is published on the run-scoped metrics stream; COM-free
builds keep the in-process counter and the edge log. No data migration.

## Open Questions

_(none — all decisions that affect specs, approach, or tasks are resolved above.)_
