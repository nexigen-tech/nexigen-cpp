# Spec Delta

## ADDED Requirements

### Requirement: Machine declares capacity

A `Machine` SHALL accept optional `cpu_count` and `memory_mb` fields; a zero
value SHALL mean "use the host default". Both fields SHALL round-trip through
`to_json`/`from_json` and SHALL participate in `to_string()` and
`std::format`.

#### Scenario: Machine capacity round-trips

- **WHEN** a machine with `cpu_count` and `memory_mb` passes through `to_json`,
  `from_json`, `to_string`, and `std::format`
- **THEN** both values are preserved and the text and JSON name them

#### Scenario: Zero capacity means the host default

- **WHEN** a machine declares a zero CPU count or memory size
- **THEN** admission uses the host-queried value for that field
