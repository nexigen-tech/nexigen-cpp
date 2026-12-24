# exec/resource-groups Specification

## Purpose

Defines resource-group vocabulary and the rules that resolve each application to one group and enforce its resource limits before launch.

## Requirements

### Requirement: Resource group vocabulary

`nexigen::exec` SHALL expose a `ResourceGroupConfig` value carrying a name, a
memory limit in mebibytes (`0` = unlimited), a CPU set, and an optional working
folder. It SHALL provide a cold-path `to_string()` member plus free helper, ADL
`to_json`/`from_json` under `JSON_NOEXCEPTION=1`, and a `std::formatter`
specialization.

#### Scenario: Resource group round-trips

- **WHEN** a resource group with a memory limit, CPU set, and working folder passes through `to_string`, `std::format`, `to_json`, and `from_json`
- **THEN** every field is preserved and the text/JSON name the group

#### Scenario: Hostile JSON leaves the group unchanged

- **WHEN** `from_json` receives a non-object or a wrong-typed field
- **THEN** the destination group keeps its previous values

### Requirement: Applications resolve one resource group

An application MAY name one resource group in its manifest entry. The EM SHALL
resolve the effective launch values as: app `cpus` when non-empty, otherwise
the group's CPU set; the group's memory limit; the group's working folder.
Validation SHALL reject duplicate or unsafe group names, a reference to an
unknown group, and a working folder outside the allowed absolute/run-root
forms.

#### Scenario: Group defaults apply

- **WHEN** an application references a group with a memory limit and CPU set and declares no CPU override
- **THEN** the launch uses the group's memory limit and CPU set

#### Scenario: Application CPU override wins

- **WHEN** an application references a group with a CPU set and also declares its own non-empty CPU set
- **THEN** the application CPU set is applied and the group CPU set is ignored

#### Scenario: Unknown group is rejected

- **WHEN** an application references a resource group that the manifest does not declare
- **THEN** manifest validation rejects the suite

### Requirement: Resource limits are enforced at launch

Before `exec`, the child SHALL change to the resolved working folder when one is
configured and SHALL apply `RLIMIT_AS` when the memory limit is non-zero. A
failed `chdir` or `setrlimit` SHALL fail the start visibly, and no
`resource.json` SHALL be published for that failed start.

#### Scenario: Memory limit is applied

- **WHEN** an application with a non-zero memory limit starts
- **THEN** the child is limited to that virtual-address-space budget

#### Scenario: Working folder is applied

- **WHEN** an application with a configured working folder starts
- **THEN** the child's current directory is that folder before `exec`

#### Scenario: Limit failure is visible

- **WHEN** `chdir` or `setrlimit` fails in the child
- **THEN** `start` reports a failure and publishes no `resource.json`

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

### Requirement: Budget validation

Manifest validation SHALL reject a relative `cgroup_root`, a `cpu_period_us`
outside 1000–1000000 when a quota is set, any group whose CPU or memory budget
cannot be represented, and the name of a group with a non-zero `cpu_quota_us`
longer than `max_budgeted_group_name_length` (39 characters). The
39-character bound leaves room for the 24-character
`exec.cpu.throttled_usec.` prefix inside the 63-character metrics name limit, so
every budgeted group can expose its throttled-time counter.

#### Scenario: A relative cgroup root is rejected

- **WHEN** the manifest sets `cgroup_root` to a relative path
- **THEN** validation fails with `InvalidArgument`

#### Scenario: A short CPU period is rejected

- **WHEN** a group sets `cpu_quota_us` with `cpu_period_us = 500`
- **THEN** validation fails with `InvalidArgument`

#### Scenario: A budgeted group name that cannot fit the metric is rejected

- **WHEN** a group with a non-zero `cpu_quota_us` has a name longer than 39
  characters
- **THEN** validation fails with `InvalidArgument`
- **AND** a group without a CPU budget may keep a longer name
