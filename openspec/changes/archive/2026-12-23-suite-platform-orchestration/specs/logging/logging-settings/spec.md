# Spec Delta

## ADDED Requirements

### Requirement: Nested sink sections separate provider and sink settings

`logging.json` SHALL keep provider options at the top level and carry
sink-specific settings under `sinks.<kind>`: `sinks.file` for
`log_root_directory`/`max_file_size_bytes` and `sinks.iceoryx2` for
`service_name`/`throttle`. An absent `sinks` object SHALL be valid.

#### Scenario: Provider options remain top-level

- **WHEN** a logging file sets `initial_log_level`, capacities, poll interval, and anti-spam policy without a `sinks` object
- **THEN** the merged provider options carry those values and both sink sections remain unconfigured

#### Scenario: File sink settings are nested

- **WHEN** a logging file sets `sinks.file.log_root_directory` and `sinks.file.max_file_size_bytes`
- **THEN** the file-sink configuration carries those values and the common logger options do not expose file-sink fields

#### Scenario: Iceoryx2 sink settings are nested

- **WHEN** a logging file sets `sinks.iceoryx2.service_name` and `sinks.iceoryx2.throttle`
- **THEN** the merged iceoryx2 sink configuration carries the service name and throttle policy

#### Scenario: Missing sink section is valid

- **WHEN** a logging file contains only provider options and no `sinks` object
- **THEN** loading succeeds with no diagnostic and both sink configurations keep their defaults

#### Scenario: Sink configuration is serialized canonically

- **WHEN** `to_string()`, `std::format("{}", settings)`, and `to_json` are evaluated on merged logging settings with configured sinks
- **THEN** the text names each configured sink and its fields, the formatter output equals `to_string()`, and the JSON uses the nested `sinks` shape

### Requirement: Iceoryx2 sink is the primary logging sink configuration

The loader SHALL accept `sinks.iceoryx2` as the primary sink without requiring
`sinks.file`. Invalid known sink fields SHALL be diagnostics; identity
(`app_id`) and fixed capacities SHALL NOT be configurable there.

#### Scenario: Iceoryx2-only profile loads

- **WHEN** a logging file configures only `sinks.iceoryx2` and omits `sinks.file`
- **THEN** loading succeeds and the file-sink configuration remains absent

#### Scenario: Invalid iceoryx2 field keeps siblings

- **WHEN** `sinks.iceoryx2` contains a valid `service_name` and an invalid `throttle.enabled`
- **THEN** the service name is merged, the throttle keeps its previous value, and one diagnostic names `sinks.iceoryx2.throttle.enabled`

#### Scenario: Identity and capacity fields are not sink settings

- **WHEN** a logging file puts `app_id`, `max_subscribers`, or `history_size` inside `sinks.iceoryx2`
- **THEN** those keys are ignored as unknown sink fields and the identity and shared log-service capacities keep their existing sources

### Requirement: Legacy flat file fields alias to the file sink

The loader SHALL accept the legacy top-level `log_root_directory` and
`max_file_size_bytes` keys as deprecated aliases for `sinks.file`. When both a
legacy key and its nested equivalent are present, the nested value SHALL win and
one diagnostic SHALL name the legacy field. Serialization SHALL emit only the
nested `sinks` shape.

#### Scenario: Legacy flat fields still load

- **WHEN** a logging file sets top-level `log_root_directory` and `max_file_size_bytes` and no `sinks.file`
- **THEN** the file-sink configuration receives those values and diagnostics identify the deprecated fields

#### Scenario: Nested field wins over legacy alias

- **WHEN** a logging file sets both top-level `log_root_directory` and `sinks.file.log_root_directory`
- **THEN** the nested value is applied and a diagnostic names the ignored legacy field

#### Scenario: Legacy generated sink object is not a file-sink path

- **WHEN** a logging file contains a legacy `sink` object without `sinks.file`
- **THEN** the object is ignored and the file-sink configuration keeps its defaults

## MODIFIED Requirements

### Requirement: File-size explicit presence is tracked

`Settings::max_file_size_set` SHALL be true only when `max_file_size_bytes` was
present in a source and successfully parsed. A rejected or absent value SHALL
leave it false. An explicit `0` SHALL count as present and request unlimited
size.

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

- **WHEN** a source sets the legacy top-level `max_file_size_bytes`
- **THEN** the alias maps to the file-sink configuration, the value is applied, and `max_file_size_set` is true

### Requirement: Merged settings apply to logger configuration

Helpers SHALL populate `FileLoggerConfig`, `ConsoleLoggerConfig`, `Iceoryx2LoggerConfig`
from merged settings. File maps log level, `sinks.file.log_root_directory`,
`sinks.file.max_file_size_bytes`, poll interval and `spam_protection`;
console/iceoryx2 map initial level, poll interval and `spam_protection`, with
iceoryx2 also mapping `sinks.iceoryx2.service_name` and
`sinks.iceoryx2.throttle` while preserving the policy-supplied application id.
`FileLoggerConfig::throttle` SHALL NOT derive from `spam_protection`; app name
comes from the app layer. Returned views stay valid while `logging::Settings`
lives.

#### Scenario: File config receives every mapped field

- **WHEN** merged settings set level `warning`, `sinks.file.log_root_directory` `/var/log/hil`, `sinks.file.max_file_size_bytes` `4096`, worker poll interval `5000`, and an anti-spam policy with a `5000` message quota
- **THEN** the applied `FileLoggerConfig` carries those values, including
  `worker_poll_interval_us == 5000`, and
  `spam_protection.max_messages_per_sec_per_shard == 5000`

#### Scenario: Console config receives the poll interval

- **WHEN** merged settings set worker poll interval and anti-spam policy
- **THEN** the applied `ConsoleLogger` config carries those values, including
  the anti-spam policy

#### Scenario: Iceoryx2 config receives common fields

- **WHEN** merged settings set a level, poll interval, anti-spam policy, and `sinks.iceoryx2.service_name`/`throttle` while the application id is set separately
- **THEN** the applied `Iceoryx2LoggerConfig` carries the common settings and sink fields and preserves the separately supplied application id

#### Scenario: Settings do not synthesize the file throttle

- **WHEN** merged settings enable repeat suppression and a message quota but do
  not configure a file throttle
- **THEN** the applied `FileLoggerConfig` carries the anti-spam policy and
  leaves `throttle.enabled` false

#### Scenario: Empty affinity means OS placement

- **WHEN** a `FileLoggerConfig` is built from merged settings
- **THEN** the config carries no worker affinity request and the OS places the
  writer thread

#### Scenario: Absent anti-spam settings keep the default policy

- **WHEN** neither settings source provides `spam_protection`
- **THEN** the merged policy equals a default `SpamProtectionConfig`
  (repeat suppression off, `Fatal` bypass)
