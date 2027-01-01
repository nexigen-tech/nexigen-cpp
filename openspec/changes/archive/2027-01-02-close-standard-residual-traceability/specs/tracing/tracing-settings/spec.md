# Spec Delta

## MODIFIED Requirements

### Requirement: Merge precedence is file then environment

Merged tracing settings SHALL follow the precedence built-in defaults, then the
settings file, then environment overrides, field by field: a field absent from a
higher-priority source SHALL inherit the lower-priority value. Legacy
`core_mask` and its environment variable are not tracing settings fields and
SHALL remain ignored.

#### Scenario: Environment overrides the file

- **WHEN** a tracing file sets `max_tracers` to 1 and
  `NEXIGEN_TRACING_MAX_TRACERS` sets it to 4
- **THEN** the merged `max_tracers` is 4

#### Scenario: Absent environment keeps the file value

- **WHEN** the file sets `max_tracers` to 7 and no environment override applies
- **THEN** the merged value equals the file value (7)
