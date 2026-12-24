# exec/accounting-cgroups Specification

## Purpose

Defines run-scoped cgroup v2 accounting for every suite application, preserving declared resource-group limits while making accounting failures degradable and declared budget failures fatal.

## Requirements

### Requirement: Every suite application joins a run-scoped accounting cgroup

The suite supervisor SHALL create a unique leaf accounting cgroup for every suite application, including RootFG daemons, under `<cgroup_root>/nexigen/<run_id>/<suite_id>/` using validated safe path segments, and move each child into its leaf via `cgroup.procs` before `exec`. Grouped applications SHALL use `<...>/groups/<group>/apps/<app>/<instance>`; others SHALL use `<...>/apps/<app>/<instance>`; restarts SHALL reuse the leaf. Accounting cgroups SHALL exist even without declared limits.

#### Scenario: Every application has a leaf cgroup

- **WHEN** a suite starts with RootFG daemons and application processes and none declares limits
- **THEN** each application has its run-scoped leaf cgroup and its launched child pid appears in that leaf's `cgroup.procs`

#### Scenario: Resource-group applications nest under the group cgroup

- **WHEN** an application belongs to resource group `compute`
- **THEN** its leaf path is `<cgroup_root>/nexigen/<run_id>/<suite_id>/groups/compute/apps/<app>/<instance>` and the group cgroup is its parent

#### Scenario: Restart reuses the same accounting leaf

- **WHEN** an application is restarted in a new attempt within the same suite run
- **THEN** the new child joins the same application-instance leaf cgroup and no sibling leaf is created

#### Scenario: Unsafe identifiers never escape the hierarchy

- **WHEN** a run id, suite id, group, application, or instance cannot form a safe single path segment
- **THEN** cgroup path construction is rejected before creating any filesystem path outside the run-scoped hierarchy

### Requirement: Declared resource limits remain mandatory and unchanged

Resource-group limits SHALL remain intact: `memory_limit_mb` maps to `RLIMIT_AS`, `cpus` to affinity, `working_dir` to chdir, and declared `cpu_quota_us`/`cpu_period_us` and `memory_max_mb` write `cpu.max`/`memory.max` on the group cgroup. Applications without declared limits SHALL have no limit files. Failure to create/write a declared limit or join a budgeted child SHALL fail launch with `SystemError` and start no process.

#### Scenario: Declared limits are applied at the group cgroup

- **WHEN** a resource group declares `cpu_quota_us = 50000`, `cpu_period_us = 100000`, and `memory_max_mb = 256`
- **THEN** its group cgroup has `cpu.max` equal to `50000 100000` and `memory.max` equal to the byte budget, and an application in that group inherits the budget through its leaf

#### Scenario: Undeclared limits write no limit files

- **WHEN** a resource group or application declares no CPU or memory limit
- **THEN** its accounting cgroups have no `cpu.max` or `memory.max` written by the supervisor and launch behavior is otherwise preserved

#### Scenario: Declared limit failure is fatal

- **WHEN** the hierarchy cannot be created or a declared `cpu.max`/`memory.max`/`RLIMIT_AS` cannot be applied
- **THEN** the start fails with `SystemError`, the child is not launched, and no resource metadata for a started process is published

#### Scenario: Budgeted child cgroup join is fatal

- **WHEN** a child subject to a declared cgroup limit cannot write `0` to its leaf `cgroup.procs`
- **THEN** the setup handshake reports failure and the application does not run

### Requirement: Accounting failure degrades observability without blocking launch

When an application has no declared cgroup limit, failure to create/enable the accounting hierarchy, create its leaf, or move the child into the leaf SHALL degrade observability only: the child SHALL still start where possible, an `event=cgroup_accounting_degraded` warning is logged, and `exec.cgroup_accounting_failures_total` advances. Cleanup failure SHALL log `event=cgroup_cleanup_failed` and count without changing suite outcomes.

#### Scenario: Unavailable accounting hierarchy still launches apps

- **WHEN** the cgroup v2 hierarchy is unavailable and no application declares a resource-group limit
- **THEN** all applications still launch, the degradation log and counter are emitted, and suite state follows the same control rules

#### Scenario: Accounting-only join failure does not abort the app

- **WHEN** an accounting-only leaf cannot be joined by the child
- **THEN** the child still starts, the failure is logged and counted, and the supervisor does not treat it as a fatal setup error

#### Scenario: Cleanup failure is visible but non-fatal

- **WHEN** removing a run-scoped accounting cgroup fails after stop
- **THEN** `event=cgroup_cleanup_failed` is logged, the cleanup counter advances, and suite stop/exit status is unaffected

### Requirement: Accounting cgroups expose cgroup v2 CPU, memory, I/O, and PSI data

The supervisor SHALL enable the required cgroup v2 controllers so each application leaf exposes CPU/memory/I/O accounting (`cpu.stat`, `memory.current`, `memory.stat`, `io.stat`) and available pressure files (`cpu.pressure`, `memory.pressure`, `io.pressure`) without enabling limits. A missing optional statistics file SHALL be reported as unavailable rather than failing the app or fabricating zeroes.

#### Scenario: Per-application cgroup v2 counters are readable

- **WHEN** an application runs inside its accounting leaf
- **THEN** its leaf exposes CPU usage/throttling, memory current/stat, and I/O stat files plus available CPU/memory/I/O pressure files

#### Scenario: Accounting-only leaves remain unlimited

- **WHEN** an application has no declared limits
- **THEN** its leaf exposes accounting files and no supervisor-written limit files, so accounting does not cap its CPU, memory, or I/O

#### Scenario: Missing optional pressure file is explicit

- **WHEN** the kernel or hierarchy does not expose one optional pressure file
- **THEN** readers report that datum unavailable and the application continues unaffected

### Requirement: cpu.max is CFS-only and real-time tasks stay accounted

`cpu.max` on a resource-group cgroup SHALL limit only CFS bandwidth; it SHALL NOT throttle `SCHED_FIFO` or `SCHED_RR` tasks. Real-time CPU consumption SHALL remain accounted through `cpu.stat` and `/proc` process counters, and the system SHALL NOT present real-time usage as throttled by `cpu.max`. The execution-time throttling detection SHALL continue to read the group cgroup `cpu.stat` only for groups declaring a CPU quota.

#### Scenario: Real-time task is not throttled by cpu.max

- **WHEN** a `SCHED_FIFO` or `SCHED_RR` task in a group with a declared `cpu.max` runs beyond the CFS quota
- **THEN** it is not CFS-throttled, its CPU time advances in `cpu.stat`/proc accounting, and no cpu.max throttling claim is produced for it

#### Scenario: CFS throttling remains detected for budgeted groups

- **WHEN** a CFS task in a resource group with `cpu_quota_us` exceeds its quota
- **THEN** the group cgroup's `cpu.stat` reports throttled counters and existing throttling detection/logging/counter behavior remains active

#### Scenario: Non-budgeted groups are not throttling-probed

- **WHEN** a group declares no `cpu_quota_us`
- **THEN** the throttling detector does not read its `cpu.stat`, while accounting readers may still read the application's cgroup stats

### Requirement: Run-scoped accounting cgroups are cleaned up after suite stop

After all suite processes are stopped and reaped, the supervisor SHALL remove its own run-scoped tree `<cgroup_root>/nexigen/<run_id>/<suite_id>/` deepest-first. Cleanup SHALL be best-effort, SHALL remove only that run/suite hierarchy, SHALL NEVER remove `<cgroup_root>` or other runs' cgroups, and SHALL run only after children exit.

#### Scenario: Clean stop removes the suite cgroup tree

- **WHEN** a suite stops normally and every child has been reaped
- **THEN** the `<cgroup_root>/nexigen/<run_id>/<suite_id>/` hierarchy is removed and no leaf or group cgroup remains

#### Scenario: Failed budget or launch cleanup leaves no suite path

- **WHEN** a launch fails because of a declared budget error or an application fails terminally and the suite stops
- **THEN** cleanup removes the supervisor-created run-scoped cgroups for that suite after all running children are reaped

#### Scenario: Other runs and cgroup root are untouched

- **WHEN** cleanup runs for `run-A` while `run-B` or another suite exists under the hierarchy
- **THEN** only `run-A`'s suite tree is removed, `run-B`'s cgroups and `<cgroup_root>` remain intact
