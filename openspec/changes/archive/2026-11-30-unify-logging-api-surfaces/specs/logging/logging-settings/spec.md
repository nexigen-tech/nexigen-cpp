# Spec Delta

## MODIFIED Requirements

### Requirement: Merged settings apply to logger configuration

The system SHALL provide apply helpers that populate a `FileLoggerConfig`, a
`ConsoleLoggerConfig` and an `Iceoryx2LoggerConfig` from merged settings. The
file mapping SHALL transfer the log level, log root directory, maximum file
size, worker thread spec, worker poll interval, and `spam_protection`; the
console mapping SHALL transfer the initial level, an explicitly supplied
canonical worker thread spec, the worker poll interval, and `spam_protection`;
the iceoryx2 mapping SHALL transfer the initial level, an explicitly supplied
canonical worker thread spec, the worker poll interval, and `spam_protection`,
while preserving the configured service name and application identifier. The
file throttle (`FileLoggerConfig::throttle`) SHALL NOT be synthesized from
`spam_protection`: it remains an independent policy for callers that configure
the file logger directly, so settings users get one anti-spam policy instead of
two overlapping rate limiters. The application name SHALL be supplied separately
through the app layer, not through logging settings. Returned string views SHALL
remain valid while the source `logging::Settings` is alive.

#### Scenario: File config receives every mapped field

- **WHEN** merged settings set level `warning`, root `/var/log/hil`, max file
  size `4096`, a worker thread on CPUs `{1, 64}` with RR priority 40, worker
  poll interval `5000`, and an anti-spam policy with a `5000` message quota
- **THEN** the applied `FileLoggerConfig` carries those values, including the
  complete worker spec, `worker_poll_interval_us == 5000`, and
  `spam_protection.max_messages_per_sec_per_shard == 5000`

#### Scenario: Console config receives the poll interval

- **WHEN** merged settings set a canonical worker thread spec, worker poll
  interval, and anti-spam policy
- **THEN** the applied `ConsoleLogger` config carries those values, including
  the anti-spam policy

#### Scenario: Iceoryx2 config receives common fields

- **WHEN** merged settings set a level, worker spec, poll interval and
  anti-spam policy while the iceoryx2 service name and application id are set
  separately
- **THEN** the applied `Iceoryx2LoggerConfig` carries the common settings and
  preserves the separately supplied service name and application id

#### Scenario: Settings do not synthesize the file throttle

- **WHEN** merged settings enable repeat suppression and a message quota but do
  not configure a file throttle
- **THEN** the applied `FileLoggerConfig` carries the anti-spam policy and
  leaves `throttle.enabled` false

#### Scenario: Empty affinity means OS placement

- **WHEN** the merged file-worker CPU set is empty
- **THEN** the applied `FileLoggerConfig` requests no affinity operation

#### Scenario: Absent anti-spam settings keep the default policy

- **WHEN** neither settings source provides `spam_protection`
- **THEN** the merged policy equals a default `SpamProtectionConfig`
  (repeat suppression off, `Fatal` bypass)

## ADDED Requirements

### Requirement: Settings initialization is uniform across loggers

`ConsoleLogger`, `FileLogger` and `Iceoryx2Logger` SHALL each provide
`initialize(const Settings&, M* meter = nullptr) noexcept`. Each overload SHALL
run `check_capacity` for its compile-time capacities, map the accepted settings
through the corresponding `apply_to`, and delegate to its config overload. A
capacity violation SHALL return `InvalidArgument`.

#### Scenario: Every logger initializes from the same settings

- **WHEN** a valid merged `Settings` is passed to `initialize()` on a console,
  file or iceoryx2 logger
- **THEN** each logger starts its worker with the mapped level, worker spec,
  poll interval and anti-spam policy

#### Scenario: Capacity overflow is rejected uniformly

- **WHEN** the same settings explicitly exceed a logger's compile-time
  capacities
- **THEN** that logger's settings overload returns `InvalidArgument` and does
  not start a worker

#### Scenario: Iceoryx2 transport identity is applied separately

- **WHEN** the iceoryx2 policy applies common settings to a config whose
  service name and application id were set by the policy
- **THEN** the common fields change and the service name and application id are
  preserved
