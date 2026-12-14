# quality/tidy-baseline Specification

## Purpose
Defines the clang-tidy debt gate: one pinned analyzer version, accepted findings recorded as
counted `(path, check)` rows with deadlines and check-family reasons, failure on growth and
on stale rows, and an explicit regeneration mode. The gate keeps static analysis meaningful
without letting the accepted set grow unreviewed.

## Requirements

### Requirement: The analyzer version is pinned and enforced

The gate SHALL read the expected package pin and version string from a tracked toolchain
file, SHALL run the configured `clang-tidy` binary, and SHALL fail before analyzing when the
running version does not match. CI and the documented local command SHALL install the same
pin.

#### Scenario: A different analyzer fails before analysis

- **WHEN** the gate runs with a `clang-tidy` whose version is 21.1.8 while the pin says 19.1.0
- **THEN** it exits non-zero, names both versions and prints the install command, without analyzing any translation unit

#### Scenario: The pinned analyzer runs

- **WHEN** the gate runs with the pinned version
- **THEN** it analyzes the selected translation units and reports the accepted and observed counts

### Requirement: Accepted findings are counted per path and check

The baseline SHALL list `path`, `check`, `count`, `deadline` and `reason` per row, where
`count` is the number of accepted findings of that check in that file. The gate SHALL NOT
key acceptance on a line number.

#### Scenario: A line shift does not change acceptance

- **WHEN** code above an accepted finding is added or removed and the finding count and file are unchanged
- **THEN** the gate passes without editing the baseline row

#### Scenario: Duplicate rows are rejected

- **WHEN** the baseline contains two rows for the same path and check
- **THEN** the gate exits non-zero naming the duplicate row

### Requirement: More findings than accepted fail

The gate SHALL group observed findings by path and check and SHALL fail when the observed
count exceeds the accepted count, naming the file, the check and both counts.

#### Scenario: One new finding fails

- **WHEN** a file with three accepted `bugprone-use-after-move` findings reports four
- **THEN** the gate exits non-zero and reports 4 observed against 3 accepted

### Requirement: The baseline is shrink-only

The gate SHALL fail when a row has fewer observed findings than accepted, and when a row has
no observed finding at all, so that the accepted total can only decrease through a reviewed
edit of the file.

#### Scenario: A fixed finding leaves a stale row

- **WHEN** a row accepts 17 findings and the run observes 16
- **THEN** the gate exits non-zero and asks for the row to be shrunk or deleted

#### Scenario: A disappeared file leaves a stale row

- **WHEN** a row names a file that no longer produces that check
- **THEN** the gate exits non-zero and the row must be deleted

### Requirement: Rows carry a deadline and a check-family reason

Every row SHALL have an ISO deadline and a reason derived from the check family
(`analyzer`, `bugprone`, `performance`, `security`, `other`) that names the review rule and
the decision record. An expired row SHALL fail.

#### Scenario: An expired row fails

- **WHEN** a row's deadline is earlier than the check date
- **THEN** the gate exits non-zero and names the row

#### Scenario: An unknown reason family is rejected

- **WHEN** a row names a reason family outside the allowed set
- **THEN** the gate exits non-zero and lists the allowed families

### Requirement: Regeneration is explicit and reproducible

The gate SHALL provide an explicit write mode that rebuilds the baseline from a real run
under the pinned analyzer, prints the number of rows and findings written, and is never
invoked implicitly. A normal run SHALL only read the baseline.

#### Scenario: Write mode reports what it wrote

- **WHEN** the gate runs in write mode with the pinned analyzer
- **THEN** it rewrites the baseline as counted rows and prints the row and finding totals

#### Scenario: Write mode still enforces the pin

- **WHEN** write mode runs with a mismatched analyzer
- **THEN** it refuses to write and exits non-zero

### Requirement: The gate is reproducible in CI and locally

The CI tidy job and the documented local command SHALL install the same pinned analyzer, and
the tier script SHALL forward an explicitly configured binary to the gate.

#### Scenario: CI and the documented command agree

- **WHEN** the CI job and the local command are read
- **THEN** both install the same package pin and the gate verifies the same version string

#### Scenario: A configured binary is used

- **WHEN** `NEXIGEN_CLANG_TIDY` names a binary and the tidy tier runs
- **THEN** the gate analyzes with that binary and its version check applies
