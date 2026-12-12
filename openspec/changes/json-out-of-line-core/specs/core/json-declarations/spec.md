# Spec Delta

## Purpose

Defines how the core vocabulary declares its JSON surface: a vocabulary header never pulls the
parser, the definitions are compiled in the core library, and consumers see the same ADL
functions and the same output as before.

## ADDED Requirements

### Requirement: A vocabulary header declares JSON without the parser

A core vocabulary header that provides `to_json`/`from_json` for its own type SHALL declare
them with a forward-declared JSON type and SHALL NOT include `nlohmann/json.hpp`, directly or
through a project header. The definitions SHALL live in a compiled unit of the core library.

#### Scenario: The result header is JSON-free

- **WHEN** `nexigen/core/result.hpp` is included standalone
- **THEN** its preprocessed includes contain no `nlohmann/json.hpp`, and the header is on the JSON-free list

#### Scenario: The log level header is JSON-free

- **WHEN** `nexigen/core/log_level.hpp` is included standalone
- **THEN** the same holds

#### Scenario: The definitions are in the library

- **WHEN** a program calls `to_json` or `from_json` on `ErrorCode` or `LogLevel`
- **THEN** it compiles against the headers and resolves the definitions from `nexigen::core`

### Requirement: ADL and output are unchanged

The JSON pair SHALL remain discoverable by ADL in `nexigen::core`, SHALL emit exactly the
`to_string` name, and SHALL accept exactly that name, including the non-throwing behaviour for
a non-string or unknown value.

#### Scenario: Round trip holds

- **WHEN** every `ErrorCode` and `LogLevel` enumerator is stored with `to_json` and read with `from_json`
- **THEN** the intermediate is a string equal to `to_string` and the value round-trips

#### Scenario: Invalid input does not terminate

- **WHEN** `from_json` receives a number, a mismatched string or null under `-fno-exceptions`
- **THEN** it returns normally and leaves the target unchanged

### Requirement: The core library compiles the JSON definitions

`nexigen_core` SHALL be a compiled library that contains the vocabulary JSON definitions, SHALL
keep its include directories and compile definitions as usage requirements, and SHALL be
covered by the core module's coverage floor.

#### Scenario: Core is a compiled target

- **WHEN** the build is inspected
- **THEN** `nexigen_core` produces an archive and every consumer that links it resolves the definitions

#### Scenario: Coverage sees the new units

- **WHEN** the coverage gate runs
- **THEN** the two JSON units are scored in the core module and the core floor holds

### Requirement: The JSON-share ceiling follows the measured split

The `json_reach_share` budget row SHALL be lowered to the value measured after the split, and
its dated target SHALL reflect what this change makes reachable; the long-term direction SHALL
be recorded where the next step is planned, not left as an unmet date.

#### Scenario: The ceiling drops with the change

- **WHEN** the change lands
- **THEN** the recorded ceiling equals the measured share and the budget gate passes

#### Scenario: The interim target is reachable

- **WHEN** the interim target date passes
- **THEN** the share is at or below the interim target, because this change plus the planned module program is accounted for

#### Scenario: The long-term direction is recorded

- **WHEN** the ADR and `TODO.md` are read
- **THEN** they name the program needed to reach the earlier 40 % ambition and why this change alone cannot
