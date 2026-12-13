# Spec Delta

## ADDED Requirements

### Requirement: Documented ranks come from the rank table

The module tables of `docs/architecture.md`, `docs/project-brief.md` and
`docs/project-overview-rus.md` SHALL state every module's rank from `cmake/layering.tsv`, SHALL
list every ranked module exactly once, and SHALL use the `R<rank>` notation.

#### Scenario: A wrong documented rank fails

- **WHEN** a document states rank 3 for `exec`, whose rank is 6
- **THEN** the check exits non-zero and names the document, the line, the module, the documented rank and the real rank

#### Scenario: A missing module fails

- **WHEN** `runtime` is absent from a document's module table
- **THEN** the check exits non-zero and names the document and the missing module

#### Scenario: A duplicated module fails

- **WHEN** a document lists `recorder` in two rows, even with the same rank
- **THEN** the check exits non-zero and names both lines

#### Scenario: A second layer numbering fails

- **WHEN** a rank cell uses `L<n>` instead of `R<n>`
- **THEN** the check exits non-zero and states that the rank table is the only numbering

### Requirement: The diagram places each module by rank

The mermaid map in `docs/architecture.md` SHALL place each module node under the subgraph whose
label names its rank, and SHALL be parsed by the check rather than read by eye.

#### Scenario: A misplaced diagram node fails

- **WHEN** a module node sits inside a subgraph whose label names a different rank
- **THEN** the check exits non-zero and names the module, its subgraph and its real rank

#### Scenario: An unparsable diagram fails instead of passing

- **WHEN** the mermaid map cannot be parsed
- **THEN** the check exits non-zero with the expected shape rather than reporting success

### Requirement: The documentation parity check runs with the static gates

The check SHALL run in `scripts/run-quality-gates.sh` beside the layering gate, SHALL be
registered as a CTest entry with its own self-test, and SHALL be documented in
`docs/agents/quality-gates.md`. Rule 1.5 in `docs/agents/architecture-rules.md` SHALL be `[now]`
and SHALL name the check.

#### Scenario: The hook runs the parity check

- **WHEN** a commit is prepared with the repository hooks installed
- **THEN** the parity check runs and a drifting document blocks the commit
