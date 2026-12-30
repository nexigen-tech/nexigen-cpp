# Spec Delta

## RENAMED Requirements

- FROM: `### Requirement: Iceoryx2 sink is the primary logging sink configuration`
- TO: `### Requirement: COM sink is the primary logging sink configuration`

## MODIFIED Requirements

### Requirement: Merged settings apply to logger configuration

Settings mapping SHALL produce validated `ValidatedFileLoggerConfig`, `ValidatedConsoleLoggerConfig` and `ValidatedComLoggerConfig` values from merged settings. File maps level, log root directory, max file size, poll interval and `spam_protection`; console/COM map common policies; COM maps `sinks.com.service_name`/`throttle` and preserves app id. `ValidatedFileLoggerConfig::throttle()` SHALL NOT derive from `spam_protection`; views live with settings.

#### Scenario: File config receives every mapped field

- **WHEN** merged settings set level `warning`, `sinks.file.log_root_directory` `/var/log/hil`, `sinks.file.max_file_size_bytes` `4096`, worker poll interval `5000`, and an anti-spam policy with a `5000` message quota
- **THEN** the mapped `ValidatedFileLoggerConfig` carries those values in nested `policy`/`file`,
  including `policy.worker_poll_interval_us == 5000` and
  `policy.spam_protection.max_messages_per_sec_per_shard == 5000`

#### Scenario: Console config receives the poll interval

- **WHEN** merged settings set worker poll interval and anti-spam policy
- **THEN** the applied `ConsoleLogger` config carries those values, including
  the anti-spam policy

#### Scenario: Iceoryx2 config receives common fields

- **WHEN** merged settings set a level, poll interval, anti-spam policy, and `sinks.com.service_name`/`throttle` while the application id is set separately
- **THEN** the applied `ValidatedComLoggerConfig` carries the common settings and sink fields and preserves the separately supplied application id

#### Scenario: Settings do not synthesize the file throttle

- **WHEN** merged settings enable repeat suppression and a message quota but do
  not configure a file throttle
- **THEN** the mapped `ValidatedFileLoggerConfig` carries the anti-spam policy in `policy().spam_protection` and leaves `throttle().enabled` false

#### Scenario: Empty affinity means OS placement

- **WHEN** a `ValidatedFileLoggerConfig` is built from merged settings through its settings factory
- **THEN** `worker_thread` carries no affinity request and the OS places the
  writer thread

#### Scenario: Absent anti-spam settings keep the default policy

- **WHEN** neither settings source provides `spam_protection`
- **THEN** the merged policy equals a default `SpamProtectionConfig`
  (repeat suppression off, `Fatal` bypass)

### Requirement: Settings initialization is uniform across loggers

`ConsoleLogger`, `FileLogger` and `ComLogger` SHALL each provide
`initialize(const Settings&, M* meter = nullptr) noexcept`. Each overload SHALL
run `check_capacity` for its compile-time capacities, map the accepted settings
through the corresponding `make_validated_*_config` settings factory, and delegate to its validated config overload; these documented `initialize(const Settings&)` convenience overloads validate internally. A
capacity violation SHALL return `InvalidArgument`.

#### Scenario: Every logger initializes from the same settings

- **WHEN** a valid merged `Settings` is passed to `initialize()` on a console,
  file or COM logger
- **THEN** each logger starts its worker with the mapped level, worker spec,
  poll interval and anti-spam policy

#### Scenario: Capacity overflow is rejected uniformly

- **WHEN** the same settings explicitly exceed a logger's compile-time
  capacities
- **THEN** that logger's settings overload returns `InvalidArgument` and does
  not start a worker

#### Scenario: Iceoryx2 transport identity is applied separately

- **WHEN** the COM policy applies common settings to a config whose
  service name and application id were set by the policy
- **THEN** the common fields change and the service name and application id are
  preserved

### Requirement: Nested sink sections separate provider and sink settings

`logging.json` SHALL keep provider options at the top level and carry
sink-specific settings under `sinks.<kind>`: `sinks.file` for
`log_root_directory`/`max_file_size_bytes` and `sinks.com` for
`service_name`/`throttle`. An absent `sinks` object SHALL be valid.

#### Scenario: Provider options remain top-level

- **WHEN** a logging file sets `initial_log_level`, capacities, poll interval, and anti-spam policy without a `sinks` object
- **THEN** the merged provider options carry those values and both sink sections remain unconfigured

#### Scenario: File sink settings are nested

- **WHEN** a logging file sets `sinks.file.log_root_directory` and `sinks.file.max_file_size_bytes`
- **THEN** the file-sink configuration carries those values and the common logger options do not expose file-sink fields

#### Scenario: Iceoryx2 sink settings are nested

- **WHEN** a logging file sets `sinks.com.service_name` and `sinks.com.throttle`
- **THEN** the merged COM sink configuration carries the service name and throttle policy

#### Scenario: Missing sink section is valid

- **WHEN** a logging file contains only provider options and no `sinks` object
- **THEN** loading succeeds with no diagnostic and both sink configurations keep their defaults

#### Scenario: Sink configuration is serialized canonically

- **WHEN** `to_string()`, `std::format("{}", settings)`, and `to_json` are evaluated on merged logging settings with configured sinks
- **THEN** the text names each configured sink and its fields, the formatter output equals `to_string()`, and the JSON uses `sinks.com` and never emits `sinks.iceoryx2`

### Requirement: COM sink is the primary logging sink configuration

The loader SHALL accept `sinks.com` as the primary sink without requiring
`sinks.file`. Invalid known sink fields SHALL be diagnostics; identity
(`app_id`) and fixed capacities SHALL NOT be configurable there.

#### Scenario: Iceoryx2-only profile loads

- **WHEN** a logging file configures only `sinks.com` and omits `sinks.file`
- **THEN** loading succeeds and the file-sink configuration remains absent

#### Scenario: Invalid iceoryx2 field keeps siblings

- **WHEN** `sinks.com` contains a valid `service_name` and an invalid `throttle.enabled`
- **THEN** the service name is merged, the throttle keeps its previous value, and one diagnostic names `sinks.com.throttle.enabled`

#### Scenario: Identity and capacity fields are not sink settings

- **WHEN** a logging file puts `app_id`, `max_subscribers`, or `history_size` inside `sinks.com`
- **THEN** those keys are ignored as unknown sink fields and the identity and shared log-service capacities keep their existing sources
## ADDED Requirements

### Requirement: Retired iceoryx2 sink key is rejected

The logging loader SHALL treat `sinks.iceoryx2` as retired: it SHALL NOT apply its values, SHALL record a diagnostic naming the retired key and its `sinks.com` replacement, and SHALL return failure while applying remaining valid fields. When both `sinks.com` and `sinks.iceoryx2` are present, `sinks.com` SHALL apply and the retired key SHALL still produce a diagnostic.

#### Scenario: Retired iceoryx2 sink key is rejected

- **WHEN** a logging file contains `sinks.iceoryx2` and no `sinks.com`
- **THEN** loading returns failure with a diagnostic naming `sinks.com`, and the COM sink keeps its defaults

#### Scenario: Canonical COM sink wins while retired key is rejected

- **WHEN** a logging file contains both `sinks.com.service_name` and `sinks.iceoryx2.service_name`
- **THEN** the `sinks.com` value is applied and one diagnostic names the retired `sinks.iceoryx2` key

#### Scenario: Nested retired key is rejected

- **WHEN** a logging file sets `sinks.iceoryx2.throttle.enabled`
- **THEN** loading returns failure with a diagnostic naming `sinks.com` and the retired value is not applied
