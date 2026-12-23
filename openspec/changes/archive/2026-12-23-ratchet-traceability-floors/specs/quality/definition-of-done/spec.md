# Spec Delta

## ADDED Requirements

### Requirement: Scenario-binding floors are mechanically ratcheted

Scenario-binding floors SHALL be mechanically ratcheted. Every change that raises measured coverage SHALL raise the global, module and tier floors in `quality/ratchet.tsv` to the truncated measured share at archive. `quality/traceability-risk.tsv` floors SHALL be compared with the baseline at `HEAD`; a lowered floor or removed row SHALL fail naming the capability, baseline and new value unless the row carries an accepted ADR naming `traceability.risk`.

#### Scenario: Measured growth raises the floor

- **WHEN** a change raises the measured bound share above a committed floor
- **THEN** after archive the floor is raised to the truncated measured share and a later drop below it fails naming the scope, measured share and floor

#### Scenario: Per-capability floor decrease is rejected

- **WHEN** a `quality/traceability-risk.tsv` floor is lower than the baseline at `HEAD` without an ADR override
- **THEN** the ratchet gate exits non-zero naming the capability, baseline floor and new floor

#### Scenario: ADR-backed floor decrease is accepted

- **WHEN** a lowered capability floor carries a fifth-column ADR naming `traceability.risk` and the capability
- **THEN** the ratchet gate accepts the decrease

#### Scenario: Removed risk row is rejected

- **WHEN** a capability that still exists in the specs loses its row in `quality/traceability-risk.tsv`
- **THEN** the ratchet gate exits non-zero naming the capability
