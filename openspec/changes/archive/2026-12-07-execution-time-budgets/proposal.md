# Proposal

## Why

A budgeted application's CPU budget (`cpu_quota_us`/`cpu_period_us`, enforced as
a cgroup `cpu.max` quota) is enforced by the kernel through throttling, but
nothing observes that throttling: the `cpu.stat` throttled counters are never
read. An application that repeatedly exceeds its execution-time budget is
silently throttled, with no metric and no log. This is the gap behind safety
traceability row `RS_SAF_10031` ("no execution-time budgets").

## What Changes

- The Execution Manager periodically reads `cpu.stat` for every budgeted
  resource group (a group with a non-zero CPU quota) on its existing supervisor
  tick.
- A detected advance of the throttled counters (`nr_throttled`, `throttled_usec`)
  records an execution-time budget violation.
- Each violation is reported observably: a monotonic per-group throttled-time
  counter and an edge-triggered log record (logged only on the transition into
  throttling, not every tick).

## Capabilities

### New Capabilities

- `exec/execution-time-supervision`: the execution manager detects and reports
  when a budgeted application exceeds its CPU budget (is throttled).

### Modified Capabilities

- `exec/resource-groups`: budgeted group names are bounded so the
  execution-time counter name fits the metrics name limit; validation rejects a
  longer name before the suite starts.

## Impact

- **Code**: the suite supervisor tick (`suite_supervisor.cpp`), a new
  `cpu.stat` reader, the execution manager's observability surface (its logger,
  a minimal meter, and a COM-gated iceoryx2 sink), and an opt-in real-cgroup CI
  job.
- **Performance / latency / memory**: cold-path only — the read happens on the
  supervisor tick; no allocation or blocking on any application hot path.
- **Dependencies**: no new third-party dependency; the COM control target now
  links the existing `nexigen_metrics_com` interface target.
- **Breaking**: budgeted group names longer than 39 characters are rejected
  during manifest validation (previously accepted); non-budgeted groups are
  untouched.
