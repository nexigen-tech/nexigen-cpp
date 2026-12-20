## MODIFIED Requirements

### Requirement: Coverage denominator is the built source set

The coverage denominator SHALL be the built product source set compiled under `include/`, `src/` and `tools/`. Test-only tool sources (a `tests/` path segment, or `*_test.cpp`/`*_tests.cpp`) SHALL be reported separately as test-only and excluded from scored module and aggregate ratios; any excluded product file SHALL be declared in `cmake/coverage-exclusions.tsv` with a reason. Every report SHALL print excluded and test-only file and line counts.

#### Scenario: An unexecuted file scores zero

- **WHEN** a compiled product source file executes no line during the test run
- **THEN** the report counts its lines in the denominator with zero covered and the module percentage reflects it

#### Scenario: Exclusion is visible

- **WHEN** the coverage report is produced with a declared product exclusion
- **THEN** the report prints the excluded file count and line count and the reason recorded in the exclusion table

#### Scenario: An undeclared exclusion is rejected

- **WHEN** a scored product file is absent from the report and absent from the exclusion table
- **THEN** the coverage target exits non-zero and names the file

#### Scenario: An unbuilt file is not scored

- **WHEN** a source file is not part of the built configuration
- **THEN** it is absent from both the numerator and the denominator and the report does not name it

#### Scenario: Tool-colocated tests are reported separately

- **WHEN** a compiled source under `tools/` is a test-only path or `*_test`/`*_tests` file
- **THEN** the report lists it in a separate test-only file and line count and excludes those lines from scored module and aggregate ratios, while product headers exercised by its test object still count

#### Scenario: Product floors remain product-only

- **WHEN** test-only sources change under `tools/` while product code is unchanged
- **THEN** module and aggregate coverage percentages and ratchet floors are evaluated on product lines only and the test-only lines neither raise nor lower a floor
