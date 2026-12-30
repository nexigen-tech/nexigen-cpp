# quality/header-cost Specification

## Purpose

Defines what the project measures about header cost: which numbers are enforced, which one is only a reference, how each is computed, and where the checks run.

## Requirements

### Requirement: The header ratio is a reference metric, not a target

`header_ratio` SHALL remain recorded and SHALL keep a shrink-only ceiling, but SHALL NOT carry a dated target. A value above the ceiling SHALL fail, and a value below the ceiling SHALL fail until the ceiling is lowered in the same change. No date SHALL be attached to the metric.

#### Scenario: A ratio above the ceiling fails

- **WHEN** the ratio exceeds the recorded ceiling
- **THEN** the budget check fails and names the value and the ceiling

#### Scenario: A lower ratio lowers the ceiling

- **WHEN** the ratio drops below the ceiling
- **THEN** the check fails until the ceiling is lowered in the same change

#### Scenario: No dated target is enforced

- **WHEN** the ratio is compared with 1.4 after a date
- **THEN** no failure is produced, because the metric has no target date

### Requirement: JSON reachability is enforced as a shrink-only share

The build-budget check SHALL compute the percentage of public headers (non-`detail/`, non-shim) whose transitive project-include closure reaches `nlohmann/json.hpp` directly or through a project header. The value SHALL be recorded as `json_reach_share`, SHALL fail above its ceiling, SHALL fail below its ceiling until the ceiling is lowered, and SHALL fail after its target date when it is above the target.

#### Scenario: A new JSON carrier raises the share

- **WHEN** a header starts reaching `nlohmann/json.hpp` and the share rises above the ceiling
- **THEN** the check fails and names the share, the ceiling and the header count

#### Scenario: A split lowers the share

- **WHEN** a header stops reaching the JSON parser and the share drops
- **THEN** the change lowers the ceiling in the same commit and the check passes

#### Scenario: The dated target is enforced

- **WHEN** the target date has passed and the share is still above the target
- **THEN** the check fails and names the target and its date

### Requirement: Closure concentration is enforced as a count

The build-budget check SHALL count the public headers whose transitive project-include closure contains more than 50 headers, record the count as `header_closure_over_50`, and enforce it with the same ceiling, monotonicity and dated-target rules as the JSON share.

#### Scenario: A new wide header fails

- **WHEN** a public header's closure grows above 50 and the count exceeds the ceiling
- **THEN** the check fails and names the count and the ceiling

#### Scenario: Narrowing a header lowers the count

- **WHEN** a wide header's closure falls to 50 or below
- **THEN** the count drops and the ceiling is lowered in the same change

### Requirement: Sampled include cost is measured and reported

The repository SHALL measure the standalone include cost of a fixed sample of public headers (one per module plus the recorded heavy headers) with the project's semantic front-end flags (no optimizer, LTO or machine-code flags), and SHALL record median, p95 and maximum in `quality/header-cost.tsv` with the compiler, the flags and the date. The measurement SHALL run in the release bar and SHALL NOT run in the pre-commit gate. A sample header above a hard bound SHALL fail the release bar.

#### Scenario: The release bar reports the cost

- **WHEN** the release bar runs
- **THEN** it reports a header-cost row with the measured median and p95 for the sample

#### Scenario: The pre-commit gate stays fast

- **WHEN** the pre-commit static gates run
- **THEN** they do not compile headers for timing and do not depend on machine load

#### Scenario: A pathological header fails the release bar

- **WHEN** a sample header's standalone include time exceeds the hard bound
- **THEN** the release bar reports a failure naming the header and the measured time

### Requirement: The budget parser and its self-test describe the new semantics

The budget file SHALL keep the `metric<TAB>value<TAB>target<TAB>target_date` shape, allow `-` for the target and the date, and the check's self-test SHALL cover the reference-metric behaviour, the two new metrics and their monotonicity.

#### Scenario: A reference row parses

- **WHEN** a row has `-` as its target and its date
- **THEN** the row is accepted and no dated failure is produced for it

#### Scenario: The self-test covers the new metrics

- **WHEN** the budget check's self-test runs
- **THEN** it exercises a reference row, a JSON-share violation, a closure-count violation and both monotonicity failures

### Requirement: Compile-cost decisions separate graph metrics from timing

Deterministic include-graph metrics SHALL decide compile-surface budget changes; sampled timing SHALL be corroborating evidence only. Sampled runs SHALL discard a warmup, interleave headers across repeated rounds, and record per-header spread; an unchanged control header drifting beyond the documented noise bound SHALL make timing inconclusive and SHALL NOT justify a budget change.

#### Scenario: Graph metrics remain the decision authority

- **WHEN** a compile-surface change proposes a build-budget, closure, JSON-free or floor adjustment
- **THEN** the decision and gate are based on deterministic include-graph metrics, and sampled timing is reported only as corroboration

#### Scenario: Interleaved warmup measurement records spread

- **WHEN** the header-cost measurement runs with the protocol enabled
- **THEN** each header has one discarded warmup, the measured rounds interleave headers in rotated order, and each row records its run count and `spread_pct`

#### Scenario: Noisy timing is inconclusive

- **WHEN** unchanged control headers drift by more than the documented 15 % median bound between before and after measurements, or a run reports an unstable spread
- **THEN** the timing result is recorded as inconclusive and is not cited as evidence for a budget change

### Requirement: Measurement samples are calibrated to the repository

The committed incremental build-budget sample SHALL reference only existing repository translation units, the header-cost sample SHALL reference only existing unique public headers whose ordered list equals `quality/header-cost.tsv`, and the tracked `quality/release-bar.tsv` SHALL list the twelve canonical gates in order with no FAIL and a PASS `header-cost` row whose sample count matches that sample. A compiler-free check SHALL enforce these properties and SHALL NOT gate on timing values.

#### Scenario: Build-budget sample paths exist

- **WHEN** the calibration check inspects the fixed incremental build-budget sample
- **THEN** every sample path is unique and resolves to an existing repository translation unit, and a missing path fails naming that path

#### Scenario: Header-cost sample matches the recorded artifact

- **WHEN** the calibration check compares `cmake/header-cost-sample.txt` with `quality/header-cost.tsv` and `quality/release-bar.tsv`
- **THEN** every sampled header exists under `include/nexigen/`, is unique, the sample list equals the artifact data rows in order, the release-bar report contains the exact header, three columns per row, the twelve canonical gates in order with PASS/SKIP-only verdicts and one PASS `header-cost` row whose detail is well-formed and whose reported sample count equals the current sample size (48), and stale 30-header reports or missing/extra/duplicate/reordered/malformed/FAIL/wrong-count rows fail closed naming the expected sample count

#### Scenario: Calibration check stays compiler-free

- **WHEN** the calibration check runs in the static quality suite
- **THEN** it needs only the Python standard library and repository files, reads no compiler or build tree, invokes no subprocess, and does not assert timing magnitudes, spread thresholds or elapsed times

### Requirement: Header source size is budgeted and shrink-only

Headers under `include/nexigen/` exceeding 1 000 lines SHALL be listed in `cmake/header-size-budget.tsv` with a line ceiling, deadline and reason, and SHALL also have a closure budget row in `cmake/header-closure-budget.tsv`. A missing, stale or expired row, growth above the ceiling, a new row above `# ceiling`, or a count below the ceiling without lowering it SHALL fail the header-size gate naming the header and counts.

#### Scenario: Header over threshold needs a budget row

- **WHEN** a header under `include/nexigen/` exceeds 1 000 lines and has no row in `cmake/header-size-budget.tsv`
- **THEN** the header-size gate exits non-zero naming the header and its line count

#### Scenario: Header growth above budget fails

- **WHEN** a listed header's measured line count exceeds its recorded ceiling
- **THEN** the header-size gate exits non-zero naming the header, measured count and ceiling

#### Scenario: Shrinking below budget lowers the ceiling

- **WHEN** a listed header's count falls below its recorded ceiling but remains above 1 000 lines
- **THEN** the header-size gate exits non-zero until the ceiling is lowered to the measured count

#### Scenario: Stale or expired budget row fails

- **WHEN** a listed header falls to 1 000 lines or fewer, or its deadline has passed
- **THEN** the header-size gate exits non-zero naming the stale or expired row and header

#### Scenario: New row above ceiling fails

- **WHEN** the registry has more rows than its recorded `# ceiling` value
- **THEN** the header-size gate exits non-zero naming the row count and ceiling

#### Scenario: Size-budgeted header has a closure budget row

- **WHEN** a header listed in `cmake/header-size-budget.tsv` has no row in `cmake/header-closure-budget.tsv`
- **THEN** the header-size gate exits non-zero naming the header
