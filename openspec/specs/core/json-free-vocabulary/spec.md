# core/json-free-vocabulary Specification

## Purpose

Defines the JSON-free core vocabulary: the headers a hot-path or JSON-agnostic
translation unit can include for `ErrorCode`, `Result`, `Status` and the enum
name engine without parsing `nlohmann/json`, the guarantee that the existing
umbrella header keeps its behavior, and the check that keeps the property from
eroding.

## Requirements

### Requirement: The error vocabulary is available without JSON

The system SHALL provide a header that declares `ErrorCode`, its `to_string` and
`from_string`, and the `Result` and `Status` aliases, and a header that provides
the enum name engine (`EnumTraits`, `enum_name`, `enum_value`). Neither header SHALL
include `nlohmann/json.hpp`, `nlohmann/json_fwd.hpp` or any project header whose
include closure contains an `nlohmann` header.

#### Scenario: Error vocabulary compiles without a JSON include path

- **WHEN** a translation unit includes only the error-vocabulary header and the enum-engine header and is compiled with no `nlohmann` directory on the include path
- **THEN** it compiles and links

#### Scenario: Names round-trip without JSON

- **WHEN** every `ErrorCode` enumerator is rendered with `to_string` and parsed back with `from_string` in a translation unit that includes only the error-vocabulary header
- **THEN** each value parses back to the original enumerator and an unknown spelling leaves the target untouched

#### Scenario: Result and Status are the standard types

- **WHEN** a translation unit compares `Result<int>` with `std::expected<int, ErrorCode>` and `Status` with `std::expected<void, ErrorCode>` using `std::is_same_v`
- **THEN** both comparisons are true

### Requirement: The umbrella result header keeps its behavior

`nexigen/core/result.hpp` SHALL continue to provide everything it provided before this
change: the error vocabulary, the `ErrorCode` `to_json` / `from_json` pair, the
`std::formatter<ErrorCode>`, and the serialization-mandate machinery, so code that
includes only `result.hpp` compiles unchanged and produces identical `to_string`,
`std::format` and JSON output.

#### Scenario: ErrorCode JSON is unchanged

- **WHEN** every `ErrorCode` enumerator is stored with `to_json` and re-read with `from_json` in a translation unit that includes only `result.hpp`
- **THEN** the intermediate is a string equal to `to_string` of the code and the value round-trips, exactly as before

#### Scenario: ErrorCode formats by name

- **WHEN** `std::format("{}", ErrorCode::BufferFull)` is evaluated in a translation unit that includes only `result.hpp`
- **THEN** it yields `"BufferFull"`

#### Scenario: Enum JSON glue is unchanged

- **WHEN** a translation unit that includes only `enum_traits.hpp` calls `enum_to_json`, `enum_from_json`, `read_enum` and `read_optional_enum` on an enum with an `EnumTraits` specialization
- **THEN** each behaves as before, including no abort on a non-string or unknown input under `-fno-exceptions`

### Requirement: The serialization mandate header does not include the result header

`serialization_mandate.hpp` SHALL NOT include `result.hpp`, directly or through a
header that includes it, so the include graph of `core` has no file-level cycle.

#### Scenario: The mandate header compiles standalone

- **WHEN** `serialization_mandate.hpp` is the only project include of a translation unit
- **THEN** the unit compiles without errors or warnings under `-Wall -Wextra`

#### Scenario: No file-level include cycle exists

- **WHEN** the include graph of `include/` is scanned for strongly connected components of two or more files
- **THEN** none is found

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

### Requirement: Hot-path vocabulary headers are JSON-free

The headers of `core` that serve a real-time hot path or a bounded queue
(`spsc_ring_buffer`, `shard_pool`, `thread_management`, `affinity`) and every header
that the migration identifies as JSON-free SHALL be on the JSON-free list and SHALL
include the light vocabulary headers, not the umbrella.

#### Scenario: A hot-path header is on the list

- **WHEN** the JSON-free list is read
- **THEN** it contains the ring buffer, shard pool, thread management and affinity headers

#### Scenario: A hot-path header includes the light vocabulary

- **WHEN** a header on the list needs `Result` or `Status`
- **THEN** it includes the error-vocabulary header and not the umbrella `result.hpp`
