# Spec Delta

## ADDED Requirements

### Requirement: Iceoryx2 configuration carries the anti-spam policy

`Iceoryx2LoggerConfig` SHALL carry a `spam_protection` field (default
`SpamProtectionConfig`) alongside its transport, worker, level, and throttle
parameters. `Iceoryx2Logger::initialize` SHALL publish that policy to the
producer before the writer starts, so repeat suppression, the token bucket, and
the bypass level take effect before any frame is published. The field SHALL
participate in `to_string()`, `std::formatter`, and non-throwing
`nlohmann::json` serialization.

#### Scenario: Default Iceoryx2 config uses the default anti-spam policy

- **WHEN** an `Iceoryx2LoggerConfig` is default-constructed
- **THEN** `spam_protection` equals a default `SpamProtectionConfig`

#### Scenario: Iceoryx2 logger applies the configured policy

- **WHEN** an iceoryx2 logger is initialized with repeat suppression enabled and
  the same message is logged repeatedly
- **THEN** only the first frame is published and the suppressed total advances

#### Scenario: Iceoryx2 config diagnostics include anti-spam fields

- **WHEN** `to_string()` is called on a populated `Iceoryx2LoggerConfig`
- **THEN** the text names the anti-spam fields and `std::format("{}", cfg)`
  equals `to_string()`

#### Scenario: Iceoryx2 config JSON round-trips the policy

- **WHEN** an `Iceoryx2LoggerConfig` with a non-default anti-spam policy passes
  through `to_json` then `from_json` under `JSON_NOEXCEPTION=1`
- **THEN** every policy field is recovered without throwing
