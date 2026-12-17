# Spec Delta

## ADDED Requirements

### Requirement: Full test matrix runs sequentially and records complete results

The verification matrix SHALL cover eight cells: Debug, Release (native architecture and LTO with strict latency gates), TSan and ASan/UBSan, each with COM on and off. Each cell SHALL configure its declared flags, build and run 100% of registered tests with `-j 64`, one cell at a time, and record its test totals and verdict; any failed build, failed test, zero-test run or missing cell SHALL fail the matrix.

#### Scenario: All eight cells run one at a time

- **WHEN** the full matrix runner executes
- **THEN** it configures, builds and tests all eight cells in manifest order with `-j 64`, and no two cells overlap

#### Scenario: Release uses production flags and latency gates

- **WHEN** the Release cells are configured
- **THEN** they use Release with native architecture, LTO and strict latency tests enabled

#### Scenario: Sanitizer cells use their CI settings

- **WHEN** the TSan and ASan/UBSan cells run
- **THEN** TSan uses RelWithDebInfo with `NEXIGEN_ENABLE_TSAN=ON`, ASan/UBSan uses Debug with `NEXIGEN_ENABLE_ASAN=ON` and abort/halt sanitizer options, and enabling both is rejected

#### Scenario: Failures and incomplete matrix are red

- **WHEN** any cell fails configure, build or test, reports zero tests, or the manifest omits a required cell
- **THEN** the runner exits non-zero and names the cell, and an absent build tree is never reported as a pass

#### Scenario: Evidence covers every cell

- **WHEN** the matrix passes for a change
- **THEN** the change records the commit, commands and per-cell passed/failed/skipped totals with wall time, and no cell is omitted or presented as passed when skipped

### Requirement: Local heavy validation runs sequentially and fails on missing trees

Local heavy validation SHALL run one configuration at a time: no script or documented local command SHALL launch Release, TSan, ASan, coverage or matrix configurations as background or concurrent jobs. `scripts/validate.sh` SHALL pass its configured job count (default 64) to every build and test command and SHALL fail instead of skipping a configured tree that is missing.

#### Scenario: CI tier is sequential

- **WHEN** `scripts/validate.sh --tier ci` runs its Release, ASan and TSan trees
- **THEN** each tree builds and tests before the next starts and no background job is launched

#### Scenario: Missing configured tree fails

- **WHEN** a tree expected by `scripts/validate.sh` does not exist
- **THEN** the tier exits non-zero and names the missing tree instead of reporting green

#### Scenario: Default parallelism is 64

- **WHEN** a local build or test runs without an explicit jobs override
- **THEN** `-j 64` is passed to `cmake --build` and `ctest`
