# Spec Delta

## ADDED Requirements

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
