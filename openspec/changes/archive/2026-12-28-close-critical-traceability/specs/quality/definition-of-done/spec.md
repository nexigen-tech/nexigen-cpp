# Spec Delta

## ADDED Requirements

### Requirement: Critical scenario binding is complete and permanent

Once critical scenario traceability is complete, every `critical` capability
SHALL keep floor `100.0` and bind every scenario; `quality/traceability-risk.tsv`
and `cmake/gen_scenario_map.py` SHALL reject a critical floor below `100.0` or
an unbound critical scenario immediately, before the `2027-12-31` date, and a
new `critical` capability SHALL bind all its scenarios at introduction.

#### Scenario: Critical floor below 100 is rejected immediately

- **WHEN** a `critical` risk row records a floor below `100.0` or a critical capability has an unbound scenario
- **THEN** the scenario-map gate exits non-zero naming the capability, floor/share and unbound count without waiting for a target date

#### Scenario: New critical capability must bind all scenarios

- **WHEN** a new capability is classified `critical` in `quality/traceability-risk.tsv`
- **THEN** it is accepted only when every scenario in its spec has a valid `@scenario` test binding and its floor is `100.0`; otherwise the gate fails closed before merge
