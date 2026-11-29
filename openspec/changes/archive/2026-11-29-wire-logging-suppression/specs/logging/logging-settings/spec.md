# Spec Delta

## MODIFIED Requirements

### Requirement: Merged settings apply to logger configuration

The system SHALL provide apply helpers that populate a `FileLoggerConfig` and a
`ConsoleLogger` configuration from merged settings. The file mapping SHALL
transfer the log level, log root directory, maximum file size, worker thread
spec, worker poll interval, and `spam_protection`; the console mapping SHALL
transfer the initial level, an explicitly supplied canonical worker thread spec,
the worker poll interval, and `spam_protection`. The file throttle
(`FileLoggerConfig::throttle`) SHALL NOT be synthesized from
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
