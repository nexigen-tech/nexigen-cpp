# Spec Delta

## MODIFIED Requirements

### Requirement: Group cgroups are prepared before launch

A resource group SHALL accept `cpu_quota_us`, `cpu_period_us` (default 100000),
and `memory_max_mb`; the manifest SHALL accept an optional absolute `cgroup_root`
(default `/sys/fs/cgroup`). For a group declaring a CPU or memory budget, the
manager SHALL create `<root>/nexigen/<run_id>/<suite_id>/groups/<group>` and
write `cpu.max` (`"<quota> <period>"`) or `memory.max` (bytes), failing start
with `SystemError` when unavailable. Unbudgeted groups SHALL write no limit
files.

#### Scenario: Budgeted group becomes a cgroup

- **WHEN** a group declares `cpu_quota_us = 50000` and `cpu_period_us = 100000`
- **THEN** the run-scoped group directory exists and `cpu.max` contains `50000 100000`

#### Scenario: An unavailable hierarchy fails the start

- **WHEN** a budget is configured and the cgroup directory cannot be created
- **THEN** the start fails with `SystemError` and no application is launched

#### Scenario: Groups without budgets are untouched

- **WHEN** no group declares a CPU or cgroup-memory budget
- **THEN** no `cpu.max` or `memory.max` is written and limit behavior is preserved while accounting follows the accounting-cgroups capability

### Requirement: The child joins its group cgroup

The child SHALL move itself into its application-instance leaf accounting
cgroup under its resource group (or the suite apps hierarchy) by writing `0`
to the leaf's `cgroup.procs` before `exec`, after the other privileged setup.
When the application is subject to a declared resource-group budget, a failed
join SHALL report a setup failure and start no application. For an
accounting-only application, a failed join SHALL be recorded as a visible
degradation and the application SHALL still start.

#### Scenario: The child joins the group cgroup

- **WHEN** an application in a budgeted group starts
- **THEN** `0` is written to its leaf `cgroup.procs` before `exec`

#### Scenario: A failed join starts nothing

- **WHEN** `cgroup.procs` cannot be written for an application subject to a declared budget
- **THEN** the setup handshake reports a failure and the application does not start

#### Scenario: Accounting-only join failure still starts

- **WHEN** `cgroup.procs` cannot be written for an application with no declared budget
- **THEN** the degradation is logged and counted and the application starts without accounting
