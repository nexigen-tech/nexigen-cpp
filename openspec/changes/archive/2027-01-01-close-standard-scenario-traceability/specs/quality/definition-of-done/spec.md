# Spec Delta

## ADDED Requirements

### Requirement: Standard zero-bound scenario binding is complete

Once the 39 baseline standard zero-floor capabilities bind all 658 scenarios,
each SHALL keep floor `100.0`; `quality/scenario-map.tsv`,
`quality/traceability-risk.tsv` and `quality/ratchet.tsv` SHALL record the
closure at the truncated measured standard and global shares, and a regression
or unbound scenario in any of those capabilities SHALL fail the scenario-map
or floor gates.

#### Scenario: Standard zero-bound closure remains bound

- **WHEN** the risk registry, scenario map and ratchet rows are inspected after closure
- **THEN** all 39 baseline standard zero-floor capabilities have floor `100.0` with every one of their 658 scenarios bound, and the `tier:standard` and global floors equal their truncated measured shares

#### Scenario: Standard zero-bound regression fails closed

- **WHEN** any of the 39 capabilities loses a bound annotation or gains an unbound scenario
- **THEN** the scenario-map or floor gate exits non-zero naming the capability and affected scope, and no silent floor lowering is accepted
