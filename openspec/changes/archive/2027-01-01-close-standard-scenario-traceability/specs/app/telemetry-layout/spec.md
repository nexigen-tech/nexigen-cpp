# Spec Delta

## MODIFIED Requirements

### Requirement: Run identity is read from a fixed environment contract

The system SHALL read run identity only from these environment variables: `NEXIGEN_RUN_ID`, `NEXIGEN_EXEC_DIR`, `NEXIGEN_INSTANCE_ID`, and `NEXIGEN_INSTANCE_DIR`. Unset or empty variables SHALL leave the corresponding `RunIdentity` field empty; the loader MUST NOT consult the current directory, hostname, process id, or any other implicit source. The application name is not part of run identity and SHALL be supplied separately (see `app/settings`).

#### Scenario: Complete environment populates every field

- **WHEN** all four variables are set to non-empty values
- **THEN** the loaded `RunIdentity` carries exactly those run, directory, and instance values

#### Scenario: Missing variables do not fail the load

- **WHEN** no identity variable is set
- **THEN** the loader returns a `RunIdentity` with empty fields and does not report an error or diagnostic

#### Scenario: Partial environment is preserved

- **WHEN** only `NEXIGEN_INSTANCE_ID` is set
- **THEN** that field is populated and the other fields remain empty

### Requirement: Instance directory is derived when not supplied

`derive_instance_dir(run_dir, app_name, instance_id)` SHALL join `<run_dir>/<app_name>/<instance_id>` after trimming trailing `/` from `run_dir`. At launch, when `NEXIGEN_INSTANCE_DIR` is empty and `NEXIGEN_EXEC_DIR`, `NEXIGEN_INSTANCE_ID`, and the application name are non-empty, the system SHALL derive the instance directory; an explicit `NEXIGEN_INSTANCE_DIR` wins. `load_run_identity` SHALL leave `instance_dir` empty when `NEXIGEN_INSTANCE_DIR` is unset.

#### Scenario: Derived instance directory

- **WHEN** the run directory is `/var/nexigen/runs/r1`, the supplied app name is `controller`, and the instance is `i42`
- **THEN** the resolved instance directory is `/var/nexigen/runs/r1/controller/i42`

#### Scenario: Explicit instance directory wins

- **WHEN** `NEXIGEN_INSTANCE_DIR` is set together with the derivation inputs
- **THEN** the explicit value is kept and no derivation occurs

#### Scenario: Incomplete inputs leave the directory empty

- **WHEN** `NEXIGEN_EXEC_DIR` or `NEXIGEN_INSTANCE_ID` is empty and no explicit instance directory is set
- **THEN** the loaded instance directory remains empty

### Requirement: Sink paths resolve from settings, then instance identity

The system SHALL resolve metrics and tracing sink paths independently. For each stream, a non-empty explicit settings sink path SHALL win. Otherwise, when a validated identity carries an instance directory, the resolver SHALL use `<instance_dir>/metrics.jsonl` or `<instance_dir>/traces.jsonl` respectively. Otherwise the resolved path SHALL be empty, meaning the helper does not configure that sink.

#### Scenario: Explicit settings path wins

- **WHEN** metrics settings set `sink.path` to `/tmp/run/metrics.jsonl` and an instance directory is also available
- **THEN** the resolved metrics path is `/tmp/run/metrics.jsonl`

#### Scenario: Instance fallback fills an absent path

- **WHEN** no stream has an explicit path and the instance directory is `/tmp/run/controller/i42`
- **THEN** the resolved paths are `/tmp/run/controller/i42/metrics.jsonl` and `/tmp/run/controller/i42/traces.jsonl`

#### Scenario: Signals resolve independently

- **WHEN** tracing has an explicit path while metrics does not
- **THEN** tracing keeps its explicit path and metrics uses its instance fallback

#### Scenario: No identity and no explicit path yields empty paths

- **WHEN** the identity is empty and no sink path is configured
- **THEN** every resolved path is empty and the application remains free to choose its own sink policy

### Requirement: Identity and resolved paths are serializable

`RunIdentity` and `TelemetryPaths` SHALL provide member and free `to_string()`, non-throwing ADL `to_json`/`from_json` under `JSON_NOEXCEPTION=1`, and a `std::formatter` specialization whose rendering equals `to_string()`.

#### Scenario: Run identity round-trips through JSON

- **WHEN** a populated `RunIdentity` passes through `to_json` then `from_json`
- **THEN** every identity field equals its original value

#### Scenario: Telemetry paths round-trip through JSON

- **WHEN** a populated `TelemetryPaths` passes through `to_json` then `from_json`
- **THEN** the metrics and traces paths equal their originals

#### Scenario: Hostile JSON leaves identity unchanged

- **WHEN** `from_json` receives a non-object, wrong field types, or extra fields
- **THEN** the target keeps its previous values, no exception escapes under `JSON_NOEXCEPTION=1`, and no field is corrupted

#### Scenario: Values format through std::format

- **WHEN** `std::format("{}", value)` is evaluated for a loaded `RunIdentity` and a resolved `TelemetryPaths`
- **THEN** each result equals the corresponding `to_string()` text
