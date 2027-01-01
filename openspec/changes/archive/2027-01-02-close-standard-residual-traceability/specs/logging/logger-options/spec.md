# Spec Delta

## MODIFIED Requirements

### Requirement: SpamProtectionConfig defines anti-spam quotas

`SpamProtectionConfig` SHALL be the nested config in `LoggerOptions`, carrying hot-path
quotas: repeat-suppression flag and window, per-shard token bucket and bypass level.
Repeat suppression SHALL default to `false` because it adds an FNV hash per accepted
record. Defaults SHALL be window `1000` ms, token bucket `100000` messages/s/shard (`0`
= no limit), bypass `LogLevel::Fatal`. Byte-budget quotas no engine reads SHALL NOT be
in the surface.

#### Scenario: Default-constructed spam protection carries documented defaults

- **WHEN** a `SpamProtectionConfig` is default-built
- **THEN** `enable_repeat_suppression` is `false`, `repeat_suppression_window_ms`
  is `1000`, `max_messages_per_sec_per_shard` is `100000` (0 = no limit), and
  `bypass_min_level` is `LogLevel::Fatal`

#### Scenario: Repeat suppression is opt-in

- **WHEN** a logger runs with the default `SpamProtectionConfig` and the same
  message is logged repeatedly from one thread
- **THEN** every message is accepted into the producer shard and no suppression
  hash is computed on the accepted path

#### Scenario: `to_string` renders every spam-protection field

- **WHEN** `to_string()` is called on a `SpamProtectionConfig`
- **THEN** the result is non-empty and contains each field name and its value

#### Scenario: Spam protection JSON round-trips

- **WHEN** a `SpamProtectionConfig` with a non-default enable flag, window,
  quota, and bypass level passes through `to_json` then `from_json` under
  `JSON_NOEXCEPTION=1`
- **THEN** every field is recovered and a malformed document is rejected
  atomically without throwing

#### Scenario: Spam protection formatter matches to_string

- **WHEN** a `SpamProtectionConfig` is formatted with `std::format("{}", cfg)`
- **THEN** the text equals `cfg.to_string()`

### Requirement: Runtime reconfiguration is wait-free

Loggers SHALL provide `set_level(core::LogLevel) noexcept` and the producer hot-path
engine SHALL provide `set_spam_protection_config(const SpamProtectionConfig&) noexcept`
publishing new thresholds/quotas through relaxed atomics without blocking, allocating,
or taking mutexes.

#### Scenario: Runtime reconfiguration never blocks producers

- **WHEN** `set_level` or `set_spam_protection_config` is called concurrently with producer logging
- **THEN** the call completes in bounded steps with no mutex, spin, yield, sleep, or CAS loop, and producers observe the new values on subsequent calls without stalling
