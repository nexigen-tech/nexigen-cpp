# Spec Delta

## MODIFIED Requirements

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
