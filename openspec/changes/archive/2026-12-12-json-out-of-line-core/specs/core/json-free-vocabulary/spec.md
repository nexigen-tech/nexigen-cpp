# Spec Delta

## Purpose

Defines the JSON-free core vocabulary: the headers a hot-path or JSON-agnostic
translation unit can include for `ErrorCode`, `Result`, `Status` and the enum
name engine without parsing `nlohmann/json`, the guarantee that the existing
umbrella header keeps its behavior, and the check that keeps the property from
eroding.

## MODIFIED Requirements

### Requirement: The JSON-free property is listed and checked

The repository SHALL list, in one tracked file, every header that is required to
be free of the full JSON parser. A check SHALL compute the transitive closure of
project includes of each listed header and fail, naming the listed header and the
shortest include chain to the offending `nlohmann/json.hpp`, when the closure
reaches the parser. Reaching only `nlohmann/json_fwd.hpp` SHALL NOT fail: the
forward declaration is cheap and is how a vocabulary header declares its JSON pair
without pulling the parser. The check SHALL also fail when a listed path does not
exist.

#### Scenario: A listed header that reaches JSON fails

- **WHEN** a header on the list includes a header that includes `nlohmann/json.hpp`
- **THEN** the check exits non-zero and prints the listed header and the include chain ending at `nlohmann/json.hpp`

#### Scenario: A forward-declared JSON pair is allowed

- **WHEN** a listed header includes `nlohmann/json_fwd.hpp` directly or through a project header and never reaches `nlohmann/json.hpp`
- **THEN** the check exits zero

#### Scenario: A clean listed header passes

- **WHEN** every listed header's closure contains no `nlohmann/json.hpp`
- **THEN** the check exits zero

#### Scenario: A stale list entry fails

- **WHEN** the list names a header that no longer exists
- **THEN** the check exits non-zero and names the entry

#### Scenario: The check runs with the other static gates

- **WHEN** the shared quality-gate runner executes
- **THEN** the JSON-free check is among the gates and its failure fails the runner
