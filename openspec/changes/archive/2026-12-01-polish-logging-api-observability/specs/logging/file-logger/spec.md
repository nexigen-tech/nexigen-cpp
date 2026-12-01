# Spec Delta

## ADDED Requirements

### Requirement: Default file config matches the shared size default

A default-constructed `FileLoggerConfig` SHALL request
`max_file_size_bytes == 104857600`, matching `LoggerOptions`. An explicit `0`
SHALL remain the unlimited-size request.

#### Scenario: Default config requests 100 MiB

- **WHEN** a `FileLoggerConfig` is default-constructed
- **THEN** `max_file_size_bytes` is `104857600` and `to_string()` reports that
  value

#### Scenario: Explicit zero remains unlimited

- **WHEN** `max_file_size_bytes` is explicitly set to `0`
- **THEN** size-based segmentation stays disabled for that logger
