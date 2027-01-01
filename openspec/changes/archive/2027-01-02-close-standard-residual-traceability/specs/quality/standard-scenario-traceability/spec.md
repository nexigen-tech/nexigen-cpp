# Spec Delta

## MODIFIED Requirements

### Requirement: Standard closure floors and risk reasons are ratcheted

After closure `quality/traceability-risk.tsv` SHALL record floor `100.0` for
each of the 39 standard zero-floor capabilities with a current `N/N scenarios
bound` reason, and `quality/ratchet.tsv` SHALL record raised global, module and
tier floors equal to truncated measured shares without lowering any floor.
Incomplete `tier:standard` and `tier:low` targets SHALL stay below 100 %; a
closed standard tier SHALL permit target `100.0`, and critical 100 % policy
SHALL stay intact.

#### Scenario: Standard capability floors and reasons are current

- **WHEN** the risk rows for the 39 baseline standard zero-floor capabilities are inspected
- **THEN** each has floor `100.0` and a reason reporting the current `N/N` bound share

#### Scenario: Global, module and tier floors record closure

- **WHEN** the `traceability.scenario` rows in `quality/ratchet.tsv` are inspected after archive
- **THEN** the global, `tier:standard`, `tier:low` and affected module floors equal their truncated measured shares, incomplete standard and low targets stay below 100 %, a closed standard tier records target `100.0` under the residual rule, and the critical floor/target/date remain `100.0 / 100.0 / 2027-12-31`

#### Scenario: No existing floor is lowered

- **WHEN** `check_ratchet.py` compares pre-change baseline and post-archive floor rows
- **THEN** every changed floor is raised or unchanged, and no ADR override lowers a standard, low or critical floor

#### Scenario: Update-floors is idempotent on the closure state

- **WHEN** `cmake/gen_scenario_map.py --root . --update-floors` runs twice after closure
- **THEN** the first run raises stale floors and the second reports zero changes without modifying registries
