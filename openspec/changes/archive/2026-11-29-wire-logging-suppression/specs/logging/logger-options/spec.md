# Spec Delta

## MODIFIED Requirements

### Requirement: SpamProtectionConfig defines anti-spam quotas

The system SHALL provide `SpamProtectionConfig` as the nested anti-spam
configuration inside `LoggerOptions`, carrying the quotas the hot-path engine
consumes: the repeat-suppression enable flag and window, the per-shard token
bucket, and the bypass level. Repeat suppression SHALL default to `false`
(opt-in) because enabling it adds one FNV hash to every accepted record on the
producer hot path; the default logging budget does not include that cost. The
window SHALL default to `1000` ms, the token bucket to `100000` messages per
second per shard (`0` = no limit), and the bypass level to `LogLevel::Fatal`.
Byte-budget quotas that no engine path reads SHALL NOT be part of the
configuration surface.

#### Scenario: Default-constructed spam protection carries documented defaults

- **WHEN** a `SpamProtectionConfig` is default-constructed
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
- **THEN** every field is recovered and a malformed document leaves the target
  unchanged without throwing

#### Scenario: Spam protection formatter matches to_string

- **WHEN** a `SpamProtectionConfig` is formatted with `std::format("{}", cfg)`
- **THEN** the text equals `cfg.to_string()`
