# Spec Delta

## ADDED Requirements

### Requirement: Measurement samples are calibrated to the repository

The committed incremental build-budget sample SHALL reference only existing repository translation units, and the header-cost sample SHALL reference only existing unique public headers whose ordered header list equals the data rows of `quality/header-cost.tsv`. A compiler-free static check SHALL enforce both properties and SHALL NOT gate on timing values.

#### Scenario: Build-budget sample paths exist

- **WHEN** the calibration check inspects the fixed incremental build-budget sample
- **THEN** every sample path is unique and resolves to an existing repository translation unit, and a missing path fails naming that path

#### Scenario: Header-cost sample matches the recorded artifact

- **WHEN** the calibration check compares `cmake/header-cost-sample.txt` with `quality/header-cost.tsv`
- **THEN** every sampled header exists under `include/nexigen/`, is unique, and the sample header list equals the artifact data rows in order

#### Scenario: Calibration check stays compiler-free

- **WHEN** the calibration check runs in the static quality suite
- **THEN** it needs only the Python standard library and repository files, reads no compiler or build tree, and does not assert timing values
