# Spec Delta

## MODIFIED Requirements

### Requirement: The link check uses the owning target

An include found in a header owned by target T SHALL be satisfied by a link of T itself,
with a propagating visibility when the header is in T's public file set. A link of a
sibling target of the same module SHALL NOT satisfy it. An include found in a source file
under `src/` SHALL be satisfied by any link of the module's targets, as before.

#### Scenario: A sibling adapter no longer satisfies a primary header

- **WHEN** a primary header of module M includes a header of N and only a `*_com` adapter of M links N
- **THEN** the check reports a violation naming the owning target and the include

#### Scenario: An adapter header is satisfied by its own links

- **WHEN** `logging/iceoryx2_logger.hpp`, owned by `nexigen_logging_com`, includes `com`
- **THEN** the check reports no violation, because the owning target links `com`

#### Scenario: A source include still uses the module's links

- **WHEN** `src/exec/suite/suite_supervisor.cpp` includes a header of `app` and `nexigen_exec` links `app`
- **THEN** the check reports no violation
