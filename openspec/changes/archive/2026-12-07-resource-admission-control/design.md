# Design

## Context

Resource groups already declare CPU and memory budgets (`cpu_quota_us`/
`cpu_period_us` → cgroup `cpu.max`, and `memory_max_mb` → cgroup `memory.max`).
Budget validation today is syntactic only (CPU-period range, relative
`cgroup_root`); nothing checks that the declared budgets are collectively
satisfiable against the machine. There is no machine-capacity model.
`detail/cpu_validation.hpp` already queries `sysconf(_SC_NPROCESSORS_ONLN)` for
CPU-set validation, and `validate_execution_against_machine` cross-checks the
execution manifest against a Machine Manifest.

See `proposal.md` for motivation.

## Goals / Non-Goals

**Goals:**

- A machine-capacity model (CPU count, total memory) resolved from the host by
  default with a per-machine manifest override.
- Admission validation that rejects a manifest, before any process starts, when
  the declared CPU bandwidth or memory cannot be admitted.

**Non-Goals:**

- Execution-time budgets (runtime detection of violations) — a separate change.
- `SCHED_DEADLINE` bandwidth admission — deferred until deadline is supported.
- `RLIMIT_AS` (virtual address space) admission — the kernel overcommits virtual
  memory, so only resident-memory (`memory_max_mb`) is admitted.
- Cross-suite/multi-tenant admission (coordinating several suites on one
  machine) — out of scope; admission is per suite.

## Decisions

### D1 — Capacity source: host query with a manifest override

CPU count comes from `sysconf(_SC_NPROCESSORS_ONLN)` and memory from
`sysconf(_SC_PHYS_PAGES) * sysconf(_SC_PAGESIZE)`, as the default. A `Machine`
in the Machine Manifest MAY declare `cpu_count` and `memory_mb`; a declared value
overrides the host value for that machine's cross-check.

*Rationale*: host query matches the existing `cpu_validation.hpp` pattern and
works with no manifest; the override covers cross-compiled/deployed targets where
the host query would answer for the wrong machine.
*Alternatives*: host-only (rejected — no way to pin the deployed machine's
capacity); manifest-only (rejected — adds a mandatory field where a default
suffices).

### D2 — CPU admission is per-CPU, conservatively accounted

For each CPU index `i` in `[0, cpu_count)`, the EM sums the declared bandwidth
`quota_us / period_us` of every budgeted group whose CPU set is empty (runs
anywhere) or contains `i`, and rejects when that per-CPU total exceeds `1.0`.

*Rationale*: a single global sum false-accepts the case where two groups are
pinned to the same CPU (two `1.0` quotas on one CPU, total `2.0` on a two-CPU
machine would pass a global check but over-subscribe one CPU). Charging a group's
full quota to each of its cpuset CPUs is conservative — it never over-admits, at
the cost of rejecting some multi-CPU-group layouts that would be satisfiable
under an even-distribution model.
*Alternatives*: global sum (rejected — unsafe); proportional
`quota / cpuset_size` distribution (deferred — fairer but not conservative).

### D3 — Memory admission is resident memory only

The EM sums `memory_max_mb` over budgeted groups and rejects when it exceeds the
machine memory. `memory_limit_mb` (`RLIMIT_AS`) is excluded because virtual
memory is overcommitted.

*Rationale*: `memory.max` is a hard resident-memory limit and is the meaningful
admission resource.
*Alternatives*: admit `RLIMIT_AS` too (rejected — virtual overcommit makes it a
non-resource for admission).

### D4 — Admission runs at validation, before any process starts

The check is part of the suite validation path: when a Machine Manifest with
capacity is supplied, its capacity is used; otherwise the host capacity. The
verdict is the bare `InvalidArgument` error code: `core::Status` carries no
free-form diagnostic payload, so the exceeded resource (CPU or memory) and the
first over-subscribed CPU are not named in the returned status.

*Rationale*: the codebase already guarantees "validation completes before any
process starts"; admission is a validation concern, not a runtime one.
*Alternatives*: a separate admission entry point (rejected — duplicates the
existing validation flow).

### D5 — No concurrent/atomic component

Admission is a cold-path, single-threaded validation over the parsed manifest. No
`alignas(64)` cell, shard, or `std::memory_order` choice is introduced.

## Risks / Trade-offs

- **[Conservative over-rejection]** A group with a large quota spread across
  several cpuset CPUs is charged its full quota on each CPU, rejecting some
  satisfiable layouts. → Documented as a v1 trade-off; a proportional model is a
  follow-up.
- **[Host query vs deployed target]** `sysconf` answers for the build/runtime
  host, which may differ from the target. → The Machine Manifest override is the
  escape hatch; document that CI/targets should declare capacity.
- **[No cross-suite coordination]** Two suites could each pass their own
  admission and still jointly over-subscribe a machine. → Explicitly out of
  scope; documented.

## Migration Plan

Admission is additive and non-breaking: manifests with no budgets, or budgets
within capacity, validate exactly as before. No data migration.

## Open Questions

_(none — all decisions that affect specs, approach, or tasks are resolved above.)_
