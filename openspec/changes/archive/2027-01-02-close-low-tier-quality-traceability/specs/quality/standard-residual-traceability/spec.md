# Spec Delta

## MODIFIED Requirements

### Requirement: All remaining standard residual scenarios are fully bound after closure

After closure every standard-tier capability that was only partially bound at
baseline (14 capabilities, 250 scenarios) SHALL bind every remaining spec
scenario through assertion-level `@scenario` annotations, so
`quality/scenario-map.tsv` holds each scenario exactly once, each of those 14
capability rows records floor `100.0`, and `tier:standard` reaches `100.00 %`
with zero unbound standard scenarios.

#### Scenario: All fourteen residual standard capabilities bind every scenario

- **WHEN** the closure check computes the baseline residual standard inventory from specs, the risk registry and the scenario map
- **THEN** all 14 capabilities have `bound == total` (250/250), floor `100.0`, zero unbound scenarios, and `tier:standard` reports `100.00 %` with every standard capability fully bound at floor `100.0`

#### Scenario: Baseline residual inventory is completely closed

- **WHEN** the 14 baseline residual standard capability paths are inspected after archive
- **THEN** each capability has floor `100.0` and no baseline residual standard capability remains partially bound

#### Scenario: Duplicate or unresolved residual annotation fails

- **WHEN** a residual standard scenario annotation is unresolved, ambiguous, duplicate or names an absent scenario
- **THEN** `cmake/gen_scenario_map.py --check` and the closure fixture exit non-zero naming the capability, scenario and offending source/line

#### Scenario: Unbound residual scenario regression fails the ratchet

- **WHEN** a bound residual standard scenario loses its annotation or a new scenario is added without a binding
- **THEN** the scenario-map and floor gates exit non-zero naming the capability, measured share and affected floor scope
