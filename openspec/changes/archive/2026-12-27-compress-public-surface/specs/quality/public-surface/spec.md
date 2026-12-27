# Spec Delta

## MODIFIED Requirements

### Requirement: The installed surface is budgeted and shrink-only

The repository SHALL record the installed public header count and the
header-to-source ratio as ceilings in `quality/build-budget.tsv`. A value above
its ceiling SHALL fail the build-budget check; a decrease SHALL lower the
ceiling in the same change; a recorded ceiling above the measured value SHALL
also fail. Raising either ceiling SHALL require an ADR that names the metric
and the new value.

#### Scenario: A new public header raises the count

- **WHEN** a change installs a header that was not in the recorded set
- **THEN** the build-budget check fails until the ceiling is deliberately raised by an ADR naming the metric and the new value, or the header is moved to `detail/`

#### Scenario: Consolidation lowers the ceiling

- **WHEN** a header is demoted and the installed count drops
- **THEN** the recorded ceiling is lowered in the same change, so the surface cannot grow back

#### Scenario: The reviewed ratio target is met

- **WHEN** the ratio is measured after this change
- **THEN** it is below 1.00, the installed count is at most 500 (at least 77 removals/consolidations), the shrink-only public-header and ratio ceilings are lowered in the same change when they decrease, and the ratio carries no dated target

#### Scenario: A stale ceiling fails

- **WHEN** the recorded ceiling is above the measured count or ratio
- **THEN** the build-budget check fails and asks for the ceiling to be lowered
