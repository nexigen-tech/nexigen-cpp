# Spec Delta

## MODIFIED Requirements

### Requirement: Run identity is read from a fixed environment contract

The system SHALL read run identity only from these environment variables: `NEXIGEN_RUN_ID`, `NEXIGEN_RUN_DIR`, `NEXIGEN_INSTANCE_ID`, and `NEXIGEN_INSTANCE_DIR`. Unset or empty variables SHALL leave the corresponding `RunIdentity` field empty; the loader MUST NOT consult the current directory, hostname, process id, or any other implicit source. The application name is not part of run identity and SHALL be supplied separately (see `app/settings`).

#### Scenario: Complete environment populates every field

- **WHEN** all four variables are set to non-empty values
- **THEN** the loaded `RunIdentity` carries exactly those run, directory, and instance values

#### Scenario: Missing variables do not fail the load

- **WHEN** no identity variable is set
- **THEN** the loader returns a `RunIdentity` with empty fields and does not report an error or diagnostic

#### Scenario: Partial environment is preserved

- **WHEN** only `NEXIGEN_INSTANCE_ID` is set
- **THEN** that field is populated and the other fields remain empty

### Requirement: Identity validation rejects unsafe values

The system SHALL validate a populated `RunIdentity`: a present run id or instance id SHALL be non-empty, at most 128 bytes, and limited to `A-Z`, `a-z`, `0-9`, `.`, `_`, and `-`; a present run directory or instance directory SHALL be an absolute path. A completely empty identity SHALL validate successfully for observed applications that do not use the contract. The application name SHALL be validated separately where it is supplied (see `app/settings`).

#### Scenario: Safe identity validates

- **WHEN** every present id uses only the allowed characters and both directories are absolute
- **THEN** validation returns success

#### Scenario: Path separator in an id is rejected

- **WHEN** an instance id contains `..`
- **THEN** validation returns `ErrorCode::InvalidArgument`

#### Scenario: Relative directory is rejected

- **WHEN** a present run directory or instance directory is relative
- **THEN** validation returns `ErrorCode::InvalidArgument`

#### Scenario: Empty identity is valid

- **WHEN** every field is empty
- **THEN** validation returns success and no identity is imposed on the application

### Requirement: Invalid identity fails path resolution

`resolve_telemetry_paths` SHALL return `ErrorCode::InvalidArgument` and SHALL leave the output paths unmodified when the supplied `RunIdentity` does not validate. The resolver MUST NOT create directories, open files, or write bytes.

#### Scenario: Invalid identity is rejected before resolution

- **WHEN** the identity contains a relative run directory or an unsafe id
- **THEN** the resolver returns `InvalidArgument` and no path is populated

#### Scenario: Resolution has no I/O side effects

- **WHEN** valid identity and settings are resolved against a non-existent directory
- **THEN** the call succeeds with derived path strings and no directory or file is created

### Requirement: Identity and resolved paths are serializable

`RunIdentity` and `TelemetryPaths` SHALL provide member and free `to_string()`, non-throwing ADL `to_json`/`from_json` under `JSON_NOEXCEPTION=1`, and a `std::formatter` specialization whose rendering equals `to_string()`.

#### Scenario: Run identity round-trips through JSON

- **WHEN** a populated `RunIdentity` passes through `to_json` then `from_json`
- **THEN** every identity field equals its original value

#### Scenario: Telemetry paths round-trip through JSON

- **WHEN** a populated `TelemetryPaths` passes through `to_json` then `from_json`
- **THEN** the metrics, traces, and chrono paths equal their originals

#### Scenario: Hostile JSON leaves identity unchanged

- **WHEN** `from_json` receives a non-object, wrong field types, or extra fields
- **THEN** the target keeps its previous values, no exception escapes under `JSON_NOEXCEPTION=1`, and no field is corrupted

#### Scenario: Values format through std::format

- **WHEN** `std::format("{}", value)` is evaluated for a loaded `RunIdentity` and a resolved `TelemetryPaths`
- **THEN** each result equals the corresponding `to_string()` text
