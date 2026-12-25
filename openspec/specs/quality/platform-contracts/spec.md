# quality/platform-contracts Specification

## Purpose
Defines the platform-contracts compatibility contract: a strict seven-column registry, exact source version markers, baseline-aware version/ADR enforcement and removal rejection checked by a deterministic gate.

## Requirements

### Requirement: Platform contracts are versioned and changes require an ADR

Externally visible platform contracts SHALL be registered in `quality/platform-contracts.tsv` and checked by `cmake/check_contract_compatibility.py`. Each row SHALL name an owner, kind, major version, source file and exact source marker, and an accepted ADR mentioning `platform-contracts` and the contract id. Removing a contract, decreasing its version, or changing a contract row without a new ADR-backed version SHALL fail; every source marker SHALL match.

#### Scenario: New contract needs source marker and ADR

- **WHEN** a contract row is added with a valid owner, kind, version, source file, matching source marker and ADR mentioning `platform-contracts` and its id
- **THEN** the compatibility gate accepts the contract and reports it in the registry

#### Scenario: Contract change needs a new ADR-backed version

- **WHEN** an existing contract row changes its source marker or metadata or raises its version
- **THEN** the gate rejects the change unless the row references a new ADR (different from the baseline row ADR) naming the contract and version

#### Scenario: Version decrease is rejected

- **WHEN** a registered contract's version is lower than the baseline version
- **THEN** the gate exits non-zero naming the contract, old version and new version

#### Scenario: Removed contract is rejected

- **WHEN** a contract present in the baseline is absent from the current registry
- **THEN** the gate exits non-zero naming the removed contract

#### Scenario: Source marker drift fails

- **WHEN** a registered source file no longer contains the exact version marker recorded for its contract
- **THEN** the gate exits non-zero naming the contract, source and marker

#### Scenario: Malformed or stale registry row fails

- **WHEN** a row has a duplicate id, unknown kind, missing source/owner, missing ADR, malformed version or bad path
- **THEN** the gate exits non-zero naming the row and problem

#### Scenario: Unchanged registered contracts pass

- **WHEN** every registered contract has a matching source marker, valid ADR and unchanged version against the baseline
- **THEN** the gate exits zero and reports the contract count
