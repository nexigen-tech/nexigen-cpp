# Spec Delta

## ADDED Requirements

### Requirement: A budget is recorded per scenario

A p99.9 budget SHALL be recorded per metric in `quality/latency-budget.tsv` as
`scenario<TAB>metric<TAB>budget_ns<TAB>slack_pct<TAB>target_date<TAB>adr`: `latency.p999` for
all five scenarios and `jitter.p999` for `supervisor_tick`. `budget_ns` SHALL equal
`ceil(baseline × (1 + slack_pct/100))`; slack starts at 25 and only decreases; an increase or
an expired `target_date` requires an ADR naming the decision.

#### Scenario: Tightening is recorded

- **WHEN** a change raises `slack_pct` against the committed budget file without naming an ADR
  on the row
- **THEN** the gate exits non-zero

#### Scenario: An expired target date needs an ADR

- **WHEN** a budget row's `target_date` has passed and its `adr` column names no existing ADR
- **THEN** the gate exits non-zero naming the row and date

#### Scenario: A budget needs an observation window

- **WHEN** a budget row is enabled without a 30-day observation window recorded in the ADR that
  names the gate
- **THEN** the review rejects the row

### Requirement: An absolute breach fails

The gate SHALL fail when a measured p99.9 exceeds its recorded budget.

#### Scenario: An absolute breach fails

- **WHEN** a nightly run reports a p99.9 above the recorded budget
- **THEN** the gate exits non-zero and names the scenario, the budget and the measured value

### Requirement: A regression fails only when both bounds are exceeded

The gate SHALL compare two non-overlapping five-run windows from
`quality/latency-history.tsv` (latest five including the current run versus the five before
them). It SHALL fail only when the current median exceeds the previous median by more than
15 % AND two standard deviations; missing/short history or differing `method` SHALL fail.

#### Scenario: Both bounds fail, one bound passes

- **WHEN** the current median exceeds the previous median by 15 % and by two standard deviations
- **THEN** the gate fails; when only one of the two bounds is exceeded it reports the movement and passes

#### Scenario: Missing history blocks the regression check

- **WHEN** `quality/latency-history.tsv` is missing or has fewer than nine prior runs for a scenario
- **THEN** the gate exits non-zero and asks for a complete history or a fresh baseline

### Requirement: A method change blocks the comparison

A regression comparison SHALL NOT cross differing `method` values; the gate SHALL ask for a
fresh baseline instead.

#### Scenario: A method change blocks the comparison

- **WHEN** the current artifact and the history carry different `method` values
- **THEN** the gate exits non-zero, asks for a fresh baseline and names both methods

### Requirement: The rule is proven by injection

The benchmark SHALL accept a delay injection for `supervisor_tick` (benchmark harness only),
and the gate SHALL fail on the injected run.

#### Scenario: The rule is proven by injection

- **WHEN** the benchmark is run with a delay injection equal to the baseline p99.9 for `supervisor_tick`
- **THEN** the gate fails on that scenario, and passes again when the budget is loosened

### Requirement: The nightly job enforces the budget and keeps run history

The scheduled `latency-nightly` job SHALL restore `quality/latency-history.tsv` from its
persistent cache/store, append the validated current run, upload/save the history even on
failure, and run `check_latency.py --budget --history` after the schema/freshness check.
Pull-request jobs SHALL NOT run the budget gate.

#### Scenario: A nightly budget breach fails the job

- **WHEN** the nightly artifact exceeds its absolute budget or the two-window regression rule
- **THEN** the nightly job fails and names the scenario, budget and measured value

#### Scenario: History survives to the next nightly run

- **WHEN** one nightly run completes successfully
- **THEN** its scenario rows are available in the history for the next run's two-window comparison
