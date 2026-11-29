# Spec Delta

## ADDED Requirements

### Requirement: File configuration carries the anti-spam policy independently of the throttle

`FileLoggerConfig` SHALL carry `spam_protection` (default
`SpamProtectionConfig`) independently of `throttle`. `FileLogger::initialize`
SHALL publish it before the writer starts; the throttle keeps its own window
and `dropped.rate_limited`, while suppression contributes
`suppressed_repeat_total` and `suppressed_rate_total`. Settings-driven
construction sets only `spam_protection`. Both fields participate in
diagnostics and non-throwing JSON.

#### Scenario: Default file config uses the default anti-spam policy

- **WHEN** a `FileLoggerConfig` is default-constructed
- **THEN** `spam_protection` equals a default `SpamProtectionConfig` and
  `throttle.enabled` is false

#### Scenario: File logger applies the configured policy

- **WHEN** a file logger is initialized with repeat suppression enabled and the
  same message is logged repeatedly
- **THEN** only the first record occupies a ring slot and the suppressed total
  advances

#### Scenario: Anti-spam and throttle stay independent

- **WHEN** a file config enables both policies and traffic exceeds each limit
- **THEN** each policy rejects through its own path and only its own counters
  advance

#### Scenario: File config diagnostics include anti-spam fields

- **WHEN** `to_string()` is called on a populated `FileLoggerConfig`
- **THEN** the text names the anti-spam fields and `std::format("{}", cfg)`
  equals `to_string()`

#### Scenario: File config JSON round-trips the policy

- **WHEN** a `FileLoggerConfig` with a non-default anti-spam policy passes
  through `to_json` then `from_json` under `JSON_NOEXCEPTION=1`
- **THEN** every policy field is recovered without throwing
