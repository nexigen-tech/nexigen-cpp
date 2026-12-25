# Spec Delta

## MODIFIED Requirements

### Requirement: Logger configuration JSON rejects malformed documents

`from_json` for `ConsoleLoggerConfig`, `FileLoggerConfig`,
`Iceoryx2LoggerConfig` and their nested `ThrottleConfig`, `RotationConfig` and
`SpamProtectionConfig` SHALL reject the whole document when any known field is
malformed: wrong type, out-of-range value, or unknown enum name. A malformed
`background_cpus` array or `worker_thread` spec SHALL also reject the document,
as SHALL malformed `FileLoggerConfig::max_files` or `max_total_bytes` values.
The target SHALL be left unchanged and no exception SHALL escape under
`JSON_NOEXCEPTION=1`.

#### Scenario: Malformed scalar rejects the document

- **WHEN** a config document sets a known scalar field to a wrong type or an
  out-of-range value
- **THEN** `from_json` leaves the target unchanged and applies no other field

#### Scenario: Malformed nested object rejects the document

- **WHEN** `throttle`, `rotation`, `spam_protection`, `background_cpus` or
  `worker_thread` carries a malformed value
- **THEN** the parent config is left unchanged instead of applying the valid
  siblings

#### Scenario: Spam protection is strict

- **WHEN** `spam_protection` contains a wrong-typed or unknown-valued field
- **THEN** the target `SpamProtectionConfig` (and the parent config) is unchanged

#### Scenario: Malformed worker spec rejects the config

- **WHEN** `worker_thread` carries a wrong-typed name/CPU list/policy/priority/mode
- **THEN** `from_json` leaves the whole `FileLoggerConfig` or `ConsoleLoggerConfig` unchanged

#### Scenario: Malformed retention fields reject the config

- **WHEN** `FileLoggerConfig` carries a wrong-typed, negative, or out-of-range `max_files` or `max_total_bytes`
- **THEN** `from_json` leaves the whole `FileLoggerConfig` unchanged and applies no sibling field

#### Scenario: Settings overrides stay best effort

- **WHEN** a settings document (not a complete logger config) carries a malformed
  field
- **THEN** the settings loader records a diagnostic, keeps the default for that
  field, and applies the remaining fields
