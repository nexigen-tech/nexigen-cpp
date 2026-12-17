# Spec Delta

## ADDED Requirements

### Requirement: Quarantine re-admission requires a clean 1,000-run loop

A quarantined test SHALL be removed from `cmake/quarantine.tsv` only after its root cause is
fixed and it has completed 1,000 consecutive clean runs on a quiet host, recorded in that
change; the row SHALL be removed in the same change. A quarantine file with only its header
(zero rows) SHALL be valid and SHALL cause no tests to be ignored.

#### Scenario: Re-admission requires a fixed test and clean loop

- **WHEN** a quarantined test is removed from `cmake/quarantine.tsv`
- **THEN** its cause is fixed, 1,000 consecutive clean runs are recorded in the change, and
  the normal test run no longer ignores it

#### Scenario: An empty quarantine table is valid

- **WHEN** `cmake/quarantine.tsv` contains only its header and no test rows
- **THEN** `cmake/check_flake_policy.py` passes and CMake generates an empty ignore list
  without ignoring any test
