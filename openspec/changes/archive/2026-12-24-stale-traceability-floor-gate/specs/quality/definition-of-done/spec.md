# Spec Delta

## MODIFIED Requirements

### Requirement: Scenario-binding floors are mechanically ratcheted

Scenario-binding floors SHALL be mechanically ratcheted. The scenario-map gate SHALL fail when an existing global, module, tier or capability floor is below the truncated measured share; floors SHALL equal it, with critical's 100 % target dated `2027-12-31`. `--update-floors` SHALL raise floors to those shares without lowering or writing on errors. Risk floors SHALL be compared with `HEAD`; lowered floors or removed rows fail unless an ADR names `traceability.risk` and the capability.

#### Scenario: Measured growth raises the floor

- **WHEN** a global, module, tier or capability floor is below the truncated measured bound share
- **THEN** `--check` exits non-zero naming the scope or capability, recorded floor and truncated measured share until `--update-floors` raises it; after the raise a later drop below it fails

#### Scenario: Per-capability floor decrease is rejected

- **WHEN** a `quality/traceability-risk.tsv` floor is lower than the baseline at `HEAD` without an ADR override
- **THEN** the ratchet gate exits non-zero naming the capability, baseline floor and new floor

#### Scenario: ADR-backed floor decrease is accepted

- **WHEN** a lowered capability floor carries a fifth-column ADR naming `traceability.risk` and the capability
- **THEN** the ratchet gate accepts the decrease

#### Scenario: Removed risk row is rejected

- **WHEN** a capability that still exists in the specs loses its row in `quality/traceability-risk.tsv`
- **THEN** the ratchet gate exits non-zero naming the capability
