# Spec Delta

## MODIFIED Requirements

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
