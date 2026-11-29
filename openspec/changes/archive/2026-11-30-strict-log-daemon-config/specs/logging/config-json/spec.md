# Spec Delta

## ADDED Requirements

### Requirement: Log daemon configuration JSON is strict

`from_json` for `LogDaemonConfig` SHALL reject the whole document when any known
field is malformed: a wrong-typed string or unsigned value, an unknown
`min_log_level_storage`, a malformed `bg_cpu_affinity` array, or a malformed
`main_thread` spec. The target SHALL be left unchanged; unknown keys and
non-object documents SHALL be ignored; no exception SHALL escape under
`JSON_NOEXCEPTION=1`.

#### Scenario: Malformed scalar rejects the document

- **WHEN** `service_name` is not a string or `max_file_size_mb` is not an
  in-range unsigned value
- **THEN** `from_json` leaves the target unchanged

#### Scenario: Unknown storage level rejects the document

- **WHEN** `min_log_level_storage` carries a name outside the canonical levels
- **THEN** the target is left unchanged instead of keeping the default level

#### Scenario: Malformed CPU array rejects the document

- **WHEN** `bg_cpu_affinity` is not an array of unique CPU ids between 0 and 1023
- **THEN** the target is left unchanged

#### Scenario: Malformed main thread spec rejects the document

- **WHEN** `main_thread` carries a wrong-typed name, CPU list, policy, priority
  or mode
- **THEN** the target is left unchanged

#### Scenario: Unknown keys are ignored and valid documents apply

- **WHEN** the document carries unknown keys, or every known field is valid
- **THEN** unknown keys are ignored, and `to_json` then `from_json` recovers the
  complete daemon configuration
