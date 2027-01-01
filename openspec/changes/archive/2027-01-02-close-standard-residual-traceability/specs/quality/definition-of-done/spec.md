# Spec Delta

## ADDED Requirements

### Requirement: Standard residual binding and closed-tier target are complete

Once the 14 baseline residual standard capabilities bind all 250 scenarios,
each SHALL keep floor `100.0` and `tier:standard` SHALL record floor and target
`100.0` only while the tier is closed. An incomplete standard tier or
`tier:low` SHALL still reject target `100.0`, and any residual regression SHALL
fail the scenario-map or ratchet gates without lowering a floor.

#### Scenario: Residual standard closure remains bound and records closed target

- **WHEN** the risk registry, scenario map and ratchet rows are inspected after closure
- **THEN** all 14 baseline residual standard capabilities have floor `100.0` with every one of their 250 scenarios bound, `tier:standard` records floor/target `100.0` only in the closed state, the global floor equals its truncated measured share, and critical remains floor/target `100.0` dated `2027-12-31`

#### Scenario: Residual or closed-target regression fails closed

- **WHEN** any of the 14 capabilities loses a bound annotation/floor or `target 100.0` is applied to an incomplete standard tier or `tier:low`
- **THEN** the scenario-map or ratchet gate exits non-zero naming the capability and affected scope, and no silent floor lowering is accepted
