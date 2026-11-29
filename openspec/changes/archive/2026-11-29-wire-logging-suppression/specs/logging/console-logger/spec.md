# Spec Delta

## ADDED Requirements

### Requirement: Console configuration carries the anti-spam policy

`ConsoleLoggerConfig` SHALL carry a `spam_protection` field (default
`SpamProtectionConfig`) alongside the level and worker settings.
`ConsoleLogger::initialize` SHALL publish that policy to the producer before the
writer starts, so repeat suppression, the token bucket, and the bypass level
take effect for console output. The field SHALL participate in `to_string()`,
`std::formatter`, and non-throwing `nlohmann::json` serialization.

#### Scenario: Default console config uses the default anti-spam policy

- **WHEN** a `ConsoleLoggerConfig` is default-constructed
- **THEN** `spam_protection` equals a default `SpamProtectionConfig`

#### Scenario: Console logger applies the configured policy

- **WHEN** a console logger is initialized with repeat suppression enabled and
  the same message is logged repeatedly
- **THEN** only the first record reaches the console and the suppressed total
  advances

#### Scenario: Console config diagnostics include anti-spam fields

- **WHEN** `to_string()` is called on a populated `ConsoleLoggerConfig`
- **THEN** the text names the anti-spam fields and `std::format("{}", cfg)`
  equals `to_string()`

#### Scenario: Console config JSON round-trips the policy

- **WHEN** a `ConsoleLoggerConfig` with a non-default anti-spam policy passes
  through `to_json` then `from_json` under `JSON_NOEXCEPTION=1`
- **THEN** every policy field is recovered without throwing
