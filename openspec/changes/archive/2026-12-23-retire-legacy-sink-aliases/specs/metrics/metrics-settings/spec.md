# Spec Delta

## REMOVED Requirements

### Requirement: Legacy sink object aliases to the file sink

**Reason**: Retired alias — the canonical nested `sinks.file` schema is the
only supported metrics settings input, and accepting the old top-level `sink`
object keeps permanent compatibility branches in the loader and tests.

**Migration**: Move top-level `sink.path` and `sink.append` into
`sinks.file.path` and `sinks.file.append`; `to_json` already emits the nested
shape. A retired `sink` object is diagnosed and ignored (see `Retired legacy
sink object is rejected`).

## ADDED Requirements

### Requirement: Retired legacy sink object is rejected

A metrics settings file SHALL treat the top-level `sink` object as retired:
values under it SHALL NOT be applied, each field SHALL produce a diagnostic
naming the matching `sinks.file.*` key, and loading SHALL return failure while
applying remaining valid fields. `sinks.file` SHALL win when both are present.

#### Scenario: Retired sink object is rejected

- **WHEN** a metrics file sets top-level `sink.path` and `sink.append` and no `sinks.file`
- **THEN** loading returns failure, diagnostics name `sinks.file.path` and `sinks.file.append`, and the file sink stays unconfigured

#### Scenario: Nested file sink wins while retired sink is rejected

- **WHEN** a metrics file sets both `sink.path` and `sinks.file.path`
- **THEN** the nested path is applied and one diagnostic names the retired `sink.path` field
