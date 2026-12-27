# Spec Delta

## MODIFIED Requirements

### Requirement: Test source size is budgeted and shrink-only

Test source files under `tests/` and `tools/*/tests/` (`.cpp`/`.hpp`) SHALL stay
at or below 1 500 lines; after the final nine suites are split,
`cmake/test-size-budget.tsv` SHALL remain `# ceiling 0` with no rows. The gate
SHALL keep enforcing budget-row mechanics for any future over-threshold source:
missing, stale or expired rows, growth, new rows above `# ceiling`, or a count
below a ceiling without lowering it fail naming file and counts.

#### Scenario: Test file over threshold needs a budget row

- **WHEN** a future test source under `tests/` or `tools/*/tests/` exceeds 1 500 lines and has no row in `cmake/test-size-budget.tsv`
- **THEN** the test-size gate exits non-zero naming the file and its line count

#### Scenario: Test file growth above budget fails

- **WHEN** a listed test file's measured line count exceeds its recorded ceiling
- **THEN** the test-size gate exits non-zero naming the file, measured count and ceiling

#### Scenario: Shrinking below budget lowers the ceiling

- **WHEN** a listed test file falls below its recorded ceiling but remains above 1 500 lines
- **THEN** the test-size gate exits non-zero until the ceiling is lowered to the measured count

#### Scenario: Stale or expired budget row fails

- **WHEN** a listed test file falls to 1 500 lines or fewer, or its deadline has passed
- **THEN** the test-size gate exits non-zero naming the stale or expired row and file

#### Scenario: New row above ceiling fails

- **WHEN** the registry has more rows than its recorded `# ceiling` value
- **THEN** the test-size gate exits non-zero naming the row count and ceiling

#### Scenario: Split preserves registered tests and scenario bindings

- **WHEN** an oversized test file is split into suite-seam files within the same test executable
- **THEN** the registered CTest names are unchanged and every `@scenario` annotation remains a valid binding in `quality/scenario-map.tsv`
