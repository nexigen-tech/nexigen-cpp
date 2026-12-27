# logging/config-json Specification

## Purpose

Defines the single JSON dialect shared by the logger sink configurations and
their nested policy objects, so the same document is accepted or rejected the
same way regardless of the logger type, while the settings override layer keeps
its documented best-effort behavior. The four logger-config JSON dialects are registered in `quality/json-schemas.tsv` with partial profiles and generated validators per ADR 0113.

## Requirements

### Requirement: Logger configuration JSON rejects malformed documents

`from_json` for logger configurations and nested policies SHALL reject the whole document on any malformed known field (wrong type, out-of-range value, unknown enum, malformed legacy `background_cpus`/`bg_cpu_affinity`, canonical `worker_thread`/`main_thread`, `max_files`, or `max_total_bytes`). The target SHALL remain unchanged and no exception SHALL escape under `JSON_NOEXCEPTION=1`.

#### Scenario: Malformed scalar rejects the document

- **WHEN** a config document sets a known scalar field to a wrong type or an
  out-of-range value
- **THEN** `from_json` leaves the target unchanged and applies no other field

#### Scenario: Malformed nested object rejects the document

- **WHEN** `throttle`, `rotation`, `spam_protection`, legacy `background_cpus`
  or canonical `worker_thread` carries a malformed value
- **THEN** the parent config is left unchanged instead of applying the valid
  siblings

#### Scenario: Spam protection is strict

- **WHEN** `spam_protection` contains a wrong-typed or unknown-valued field
- **THEN** the target `SpamProtectionConfig` (and the parent config) is unchanged

#### Scenario: Malformed worker spec rejects the config

- **WHEN** `worker_thread` carries a wrong-typed name/CPU list/policy/priority/mode
- **THEN** `from_json` leaves the whole `ValidatedFileLoggerConfig` or `ValidatedConsoleLoggerConfig` unchanged

#### Scenario: Malformed retention fields reject the config

- **WHEN** `ValidatedFileLoggerConfig` carries a wrong-typed, negative, or out-of-range `max_files` or `max_total_bytes`
- **THEN** `from_json` leaves the whole `ValidatedFileLoggerConfig` unchanged and applies no sibling field

#### Scenario: Settings overrides stay best effort

- **WHEN** a settings document (not a complete logger config) carries a malformed
  field
- **THEN** the settings loader records a diagnostic, keeps the default for that
  field, and applies the remaining fields

### Requirement: Logger configuration JSON ignores unknown keys and non-objects

`from_json` for those types SHALL ignore keys the configuration does not define
and SHALL ignore a non-object document, so a partial or extended document parses
exactly like the known fields it carries.

#### Scenario: Unknown keys are ignored

- **WHEN** the document carries keys the configuration does not define
- **THEN** parsing succeeds and every known field applies normally

#### Scenario: Non-object document is ignored

- **WHEN** `from_json` receives an array, a number, or a string
- **THEN** the target is left unchanged and no exception path is taken

#### Scenario: Valid document applies

- **WHEN** every known field has a valid value
- **THEN** `to_json` then `from_json` recovers the complete configuration

### Requirement: Log daemon configuration JSON is strict

`from_json` for `ValidatedLogDaemonConfig` SHALL reject the whole document on any malformed known field: wrong-typed values, unknown `min_log_level_storage`, malformed legacy `bg_cpu_affinity` or canonical `main_thread`. Legacy `bg_cpu_affinity` maps into `main_thread` when no explicit CPUs are requested; `to_json` emits only `main_thread`. The target stays unchanged; unknown keys and non-objects are ignored; no exception escapes under `JSON_NOEXCEPTION=1`.

#### Scenario: Malformed daemon scalar rejects the document

- **WHEN** `service_name` is not a string or `max_file_size_mb` is not an
  in-range unsigned value
- **THEN** `from_json` leaves the target unchanged

#### Scenario: Unknown storage level rejects the document

- **WHEN** `min_log_level_storage` carries a name outside the canonical levels
- **THEN** the target is left unchanged instead of keeping the default level

#### Scenario: Malformed CPU array rejects the document

- **WHEN** legacy `bg_cpu_affinity` is not an array of unique CPU ids between 0 and 1023
- **THEN** the target is left unchanged

#### Scenario: Malformed main thread spec rejects the document

- **WHEN** `main_thread` carries a wrong-typed name, CPU list, policy, priority
  or mode
- **THEN** the target is left unchanged

#### Scenario: Unknown keys are ignored and valid documents apply

- **WHEN** the document carries unknown keys, or every known field is valid
- **THEN** unknown keys are ignored, and `to_json` then `from_json` recovers the
  complete daemon configuration
