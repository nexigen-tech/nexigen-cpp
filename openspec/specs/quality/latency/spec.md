# quality/latency Specification

## Purpose

Measure the five declared p99.9 latency scenarios on a pinned host, publish the numbers in a
freshness-checked nightly artifact, and report them without enforcing a threshold until a
budget change adds one.

## Requirements

### Requirement: Five scenarios are measured, one row each

The benchmark SHALL measure `supervisor_tick`, `com_publish_receive`,
`logging_emit_drain`, `recorder_capture_pwrite` and `waitset_try_wait_drain`, and SHALL write
one artifact row per scenario.

The `recorder_capture_pwrite` row name follows P3-40. The shipped `SessionWriter` segment write
is `write(2)`, so the row's measured path is capture → segment write.

#### Scenario: A pinned run writes one row per scenario

- **WHEN** `nexigen-latency` runs on a host that grants CPU affinity
- **THEN** it writes one row per scenario with the sample count, repeat count, host, CPU and the four percentiles

### Requirement: The harness pins the thread and reads a raw monotonic clock

Every run SHALL pin the measuring thread with `sched_setaffinity` and SHALL read
`CLOCK_MONOTONIC_RAW`. A run that cannot pin SHALL exit non-zero and SHALL NOT write a row.

#### Scenario: A denied pin fails the run

- **WHEN** `sched_setaffinity` is refused, for example by a cpuset restriction
- **THEN** the executable exits non-zero and writes no artifact row

#### Scenario: A scenario without its build option fails the run

- **WHEN** `com_publish_receive` is requested from a build configured with `NEXIGEN_ENABLE_COM=OFF`
- **THEN** the executable exits non-zero and names the missing option instead of reporting a skipped row

### Requirement: Sampling and repeats are fixed

Each scenario SHALL record at least 10 000 samples per repeat and at least five repeats, and
SHALL report the median of the repeats for p50, p99, p99.9 and max.

#### Scenario: A short sample count is rejected

- **WHEN** a row records fewer than 10 000 samples or fewer than five repeats
- **THEN** the checker exits non-zero and names the scenario and the value

### Requirement: The artifact has a fixed schema and a freshness rule

The run SHALL write `quality/latency.tsv` with the header
`# scenario<TAB>method<TAB>samples<TAB>p50_ns<TAB>p99_ns<TAB>p99_9_ns<TAB>max_ns<TAB>repeats<TAB>host<TAB>cpu<TAB>last_run`.
The artifact SHALL be a nightly artifact and SHALL NOT be committed. The checker SHALL require
the header, a row for every declared scenario and a `last_run` no older than seven days.

#### Scenario: A complete artifact passes

- **WHEN** the artifact lists all five scenarios with a timestamp within seven days
- **THEN** the checker exits zero and the release bar reports `latency PASS` with the worst p99.9 and the host

#### Scenario: A stale artifact fails

- **WHEN** the newest `last_run` is older than seven days
- **THEN** the checker exits non-zero and names the scenario and the timestamp

#### Scenario: A scenario row is missing

- **WHEN** the artifact lists four of the five declared scenarios
- **THEN** the checker exits non-zero and names the missing scenario

### Requirement: The release bar reports the artifact and evaluates no threshold

The release bar SHALL report the gate as `SKIP` when the artifact is absent and `PASS` with the
worst p99.9 and the host otherwise. It SHALL NOT evaluate a latency threshold until a budget
change adds one.

#### Scenario: A missing artifact is skipped, not passed

- **WHEN** `quality/latency.tsv` does not exist
- **THEN** the release bar reports `latency SKIP` naming the absent artifact, and a strict run fails

### Requirement: The benchmark is opt-in and isolated from production

The benchmark SHALL build only when `NEXIGEN_BUILD_LATENCY_BENCHMARKS` is enabled and SHALL NOT
change installed or public production headers, the production libraries' object set (they SHALL
link the same objects as before), installed artifacts or the default target set. It SHALL add no
runtime instrumentation, counter or log to a production path.

#### Scenario: Default build excludes the benchmark

- **WHEN** the project is configured with default options
- **THEN** no `nexigen-latency` target exists and the production target set is unchanged

#### Scenario: The benchmark adds no production instrumentation

- **WHEN** the benchmark switch is enabled
- **THEN** the production libraries link the same objects as before, with no new metric or trace instrument

### Requirement: A budget is recorded per scenario

A p99.9 budget SHALL be recorded per scenario in `quality/latency-budget.tsv` as
`scenario<TAB>metric<TAB>budget_ns<TAB>slack_pct<TAB>target_date<TAB>adr`, derived from the
measured baseline. The starting slack SHALL be 25 % and MAY only decrease.

#### Scenario: Tightening is recorded

- **WHEN** a change raises `slack_pct` without naming an ADR on the row
- **THEN** the gate exits non-zero

#### Scenario: A budget needs an observation window

- **WHEN** a budget row is enabled without a 30-day observation window recorded in the ADR that names the gate
- **THEN** the review rejects the row

### Requirement: An absolute breach fails

The gate SHALL fail when a measured p99.9 exceeds its recorded budget.

#### Scenario: An absolute breach fails

- **WHEN** a nightly run reports a p99.9 above the recorded budget
- **THEN** the gate exits non-zero and names the scenario, the budget and the measured value

### Requirement: A regression fails only when both bounds are exceeded

The gate SHALL fail when the five-run median of p99.9 exceeds the previous five-run median by
more than 15 % AND by more than two standard deviations of those five runs.

#### Scenario: Both bounds fail, one bound passes

- **WHEN** the five-run median exceeds the previous median by 15 % and by two standard deviations
- **THEN** the gate fails; when only one of the two bounds is exceeded it reports the movement and passes

### Requirement: A method change blocks the comparison

A regression comparison SHALL NOT cross differing `method` values; the gate SHALL ask for a
fresh baseline instead.

#### Scenario: A method change blocks the comparison

- **WHEN** the current artifact and the previous series carry different `method` values
- **THEN** the gate exits non-zero, asks for a fresh baseline and names both methods

### Requirement: The rule is proven by injection

The benchmark SHALL accept a delay injection for `supervisor_tick`, and the gate SHALL fail on
the injected run.

#### Scenario: The rule is proven by injection

- **WHEN** the benchmark is run with a delay injection equal to the baseline p99.9 for `supervisor_tick`
- **THEN** the gate fails on that scenario, and passes again when the budget is loosened
