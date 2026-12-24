# Spec Delta

## ADDED Requirements

### Requirement: PHM manifest carries telemetry spool settings

`PhmManifest` SHALL carry `telemetry_spool_path` (empty string defaults to `<instance_dir>/telemetry-spool` at runtime) and `telemetry_spool_max_bytes` (default `16777216`, i.e. 16 MiB). Both fields SHALL participate in JSON round-trip and diagnostics; zero or negative budgets SHALL fail validation with `InvalidArgument`; hostile JSON SHALL leave existing values unchanged.

#### Scenario: Spool settings round-trip and render

- **WHEN** a `PhmManifest` with a spool path and non-default budget passes through JSON, `to_string()`, and `std::format`
- **THEN** both values are preserved and the diagnostic text names the path and budget

#### Scenario: Telemetry spool defaults apply when omitted

- **WHEN** a manifest omits both spool fields
- **THEN** the parsed manifest has an empty path and a 16 MiB budget, and existing manifest validation remains unchanged

#### Scenario: Invalid spool budget is rejected

- **WHEN** a manifest sets `telemetry_spool_max_bytes` to zero or a negative value
- **THEN** manifest validation fails with `InvalidArgument`

#### Scenario: Hostile spool JSON is ignored

- **WHEN** `from_json` receives wrong-typed spool fields or a non-object manifest
- **THEN** the destination keeps its previous values and no exception escapes
