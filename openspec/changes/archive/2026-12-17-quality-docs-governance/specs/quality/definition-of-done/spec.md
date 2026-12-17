# Spec Delta

## ADDED Requirements

### Requirement: Build-budget ceilings are shrink-only against the committed baseline

`quality/build-budget.tsv` SHALL carry a per-row `adr` column and SHALL be compared with the committed baseline (`HEAD`, or an explicit `--baseline`/`--git-ref`). Raising a ceiling or target, or removing or extending a target date, SHALL fail unless the row names an existing `docs/adr/` record that mentions the metric; lowering ceilings and stale-ceiling checks SHALL remain enforced.

#### Scenario: Silent relaxation is rejected

- **WHEN** a build-budget ceiling or target is raised, or a target date is removed or moved later, relative to the baseline without the row naming an ADR
- **THEN** `cmake/check_build_budget.py` exits non-zero and names the metric and both values

#### Scenario: Recorded decision permits relaxation

- **WHEN** a build-budget row names an existing `docs/adr/` file that mentions the metric and that row relaxes a ceiling, target or target date
- **THEN** `cmake/check_build_budget.py` accepts the row

#### Scenario: Shrink-only and stale ceilings remain enforced

- **WHEN** a measured value exceeds the recorded ceiling or falls below that ceiling by more than its tolerance
- **THEN** `cmake/check_build_budget.py` exits non-zero and requires the ceiling to be lowered in the same change
