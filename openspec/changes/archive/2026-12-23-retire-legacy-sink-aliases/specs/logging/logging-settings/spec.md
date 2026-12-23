# Spec Delta

## MODIFIED Requirements

### Requirement: File-size explicit presence is tracked

`Settings::max_file_size_set` SHALL be true only when
`max_file_size_bytes` was present in a source (`sinks.file.max_file_size_bytes`
or the documented environment override) and successfully parsed. A rejected or
absent value SHALL leave it false. An explicit `0` SHALL count as present and
request unlimited size.

#### Scenario: Explicit file size is flagged

- **WHEN** the settings file sets `sinks.file.max_file_size_bytes` to `4096`
- **THEN** the merged value is `4096` and `max_file_size_set` is true

#### Scenario: Environment file size is flagged

- **WHEN** `NEXIGEN_LOG_MAX_FILE_SIZE_BYTES` is set and no file value applies
- **THEN** the merged value comes from the environment and
  `max_file_size_set` is true

#### Scenario: Rejected or absent file size is not flagged

- **WHEN** no source sets `max_file_size_bytes`, or the only supplied value is
  rejected
- **THEN** `max_file_size_set` is false and the file-sink configuration keeps its default

#### Scenario: Explicit zero is flagged

- **WHEN** a source sets `sinks.file.max_file_size_bytes` to `0`
- **THEN** `max_file_size_set` is true and the merged value requests unlimited
  size

#### Scenario: Legacy flat file size is flagged

- **WHEN** a source sets the retired top-level `max_file_size_bytes`
- **THEN** a diagnostic names `sinks.file.max_file_size_bytes`, the value is ignored, and `max_file_size_set` is false

## REMOVED Requirements

### Requirement: Legacy flat file fields alias to the file sink

**Reason**: Retired alias — the canonical nested `sinks.file` schema is the
only supported settings input, and accepting two schemas keeps permanent
compatibility branches in the loader and tests.

**Migration**: Move top-level `log_root_directory` and `max_file_size_bytes`
into `sinks.file.log_root_directory` and `sinks.file.max_file_size_bytes`;
`to_json` already emits the nested shape. A retired key is diagnosed and
ignored (see `Retired legacy flat file fields are rejected`).

## ADDED Requirements

### Requirement: Retired legacy flat file fields are rejected

Top-level `log_root_directory`, `max_file_size_bytes` and the legacy `sink`
object SHALL be treated as retired in logging JSON: their values SHALL NOT be
applied, each SHALL produce a diagnostic naming the retired field and its
`sinks.file.*` replacement (or `sinks.file` for `sink`), and loading SHALL
return failure while applying remaining valid fields. `sinks.file` SHALL win
when both are present.

#### Scenario: Retired flat fields are rejected

- **WHEN** a logging file sets top-level `log_root_directory` and `max_file_size_bytes` and no `sinks.file`
- **THEN** loading returns failure, diagnostics name `sinks.file.log_root_directory` and `sinks.file.max_file_size_bytes`, and the file sink stays unconfigured

#### Scenario: Nested file sink wins while retired flat field is rejected

- **WHEN** a logging file sets both top-level `log_root_directory` and `sinks.file.log_root_directory`
- **THEN** the nested value is applied and one diagnostic names the retired top-level field

#### Scenario: Retired legacy sink object is rejected

- **WHEN** a logging file contains a top-level `sink` object without `sinks.file`
- **THEN** loading returns failure with a diagnostic naming `sink` as retired, and the file sink keeps its defaults
