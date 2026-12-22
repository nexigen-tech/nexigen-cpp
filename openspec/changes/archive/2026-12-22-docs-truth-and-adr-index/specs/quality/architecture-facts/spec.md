# Spec Delta

## ADDED Requirements

### Requirement: Documentation and specification hygiene are checked

The architecture-docs gate SHALL reject a specification requirement body longer than 500 characters, a missing, empty or placeholder `## Purpose` section, and a `docs/adr/README.md` index that omits, duplicates or links to a missing ADR; each failure SHALL name the offending file and requirement or ADR.

#### Scenario: Long requirement fails the specification hygiene gate

- **WHEN** a specification requirement body exceeds 500 characters
- **THEN** the architecture-docs gate exits non-zero naming the specification file, line and requirement, and passes after the body is shortened to at most 500 characters

#### Scenario: Placeholder Purpose fails the specification hygiene gate

- **WHEN** a specification `## Purpose` section is missing, empty or starts with `TBD`/`TODO` or the archive placeholder sentence
- **THEN** the gate exits non-zero naming the specification file and purpose line, and passes after an authored Purpose replaces it

#### Scenario: ADR index mismatch fails the architecture-docs gate

- **WHEN** `docs/adr/README.md` omits an ADR file, duplicates an index entry, or links to a missing or stale ADR path
- **THEN** the gate exits non-zero naming the missing, duplicate or stale ADR, and passes when every ADR appears exactly once and all links resolve
