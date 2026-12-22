# Spec Delta

## MODIFIED Requirements

### Requirement: Invalid input degrades to best effort

The loader SHALL be best effort: missing/malformed input SHALL record a diagnostic and
keep the last valid/default field value while populating merged settings; it MUST NOT
abort, throw or stop logger initialization. Presence flags for
`spsc_ring_buffer_capacity`, `max_producer_threads`, `message_capacity`,
`max_file_size_bytes` SHALL be set only when present and validated; rejected values
leave flags false. Malformed `spam_protection` subfields SHALL be diagnosed
independently; siblings merge.

#### Scenario: Malformed JSON is reported but does not stop the load

- **WHEN** the settings file contains invalid JSON
- **THEN** the call returns a failure `Status`, the diagnostics name the local
  source and parse problem, and the merged settings keep the default values

#### Scenario: Invalid enum value keeps the previous value

- **WHEN** the settings file sets `initial_log_level` to `"chatty"`
- **THEN** a diagnostic is recorded and `initial_log_level` remains the default

#### Scenario: Malformed capacity is not an explicit request

- **WHEN** a settings file or environment variable sets a capacity field to a
  wrong type, zero where a positive value is required, or an out-of-range value
- **THEN** a diagnostic is recorded, the corresponding `*_set` flag remains
  false, the capacity check passes, and a default logger can still initialize

#### Scenario: Malformed worker spec leaves worker flags false

- **WHEN** a settings file still supplies a `worker_thread` object
- **THEN** the loader ignores it and no worker placement flag is set

#### Scenario: Missing files produce no diagnostics

- **WHEN** the supplied path is absent
- **THEN** the returned `Status` is OK and the diagnostic list is empty

#### Scenario: One invalid anti-spam field keeps its siblings

- **WHEN** `spam_protection` sets a valid message quota and an invalid
  `bypass_min_level`
- **THEN** the quota is merged, the level keeps its previous value, and one
  diagnostic names `spam_protection.bypass_min_level`

#### Scenario: Malformed file size is not an explicit request

- **WHEN** a source sets `max_file_size_bytes` to a negative value or a
  non-integer
- **THEN** a diagnostic is recorded, `max_file_size_set` remains false, and the
  merged size keeps its previous value

### Requirement: Merged settings apply to logger configuration

Helpers SHALL populate `FileLoggerConfig`, `ConsoleLoggerConfig`, `Iceoryx2LoggerConfig`
from merged settings. File maps log level, root dir, max file size, poll interval and
`spam_protection`; console/iceoryx2 map initial level, poll interval and
`spam_protection`, preserving service name and app id. `FileLoggerConfig::throttle`
SHALL NOT derive from `spam_protection`; app name comes from the app layer. Returned
views stay valid while `logging::Settings` lives.

#### Scenario: File config receives every mapped field

- **WHEN** merged settings set level `warning`, root `/var/log/hil`, max file
  size `4096`, worker poll interval `5000`, and an anti-spam policy with a
  `5000` message quota
- **THEN** the applied `FileLoggerConfig` carries those values, including
  `worker_poll_interval_us == 5000`, and
  `spam_protection.max_messages_per_sec_per_shard == 5000`

#### Scenario: Console config receives the poll interval

- **WHEN** merged settings set worker poll interval and anti-spam policy
- **THEN** the applied `ConsoleLogger` config carries those values, including
  the anti-spam policy

#### Scenario: Iceoryx2 config receives common fields

- **WHEN** merged settings set a level, poll interval and anti-spam policy while
  the iceoryx2 service name and application id are set separately
- **THEN** the applied `Iceoryx2LoggerConfig` carries the common settings and
  preserves the separately supplied service name and application id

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
