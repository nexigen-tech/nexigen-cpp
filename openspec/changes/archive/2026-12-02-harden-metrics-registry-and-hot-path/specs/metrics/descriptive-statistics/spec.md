# Spec Delta

## MODIFIED Requirements

### Requirement: Statistics serialization contract

`DescriptiveStatistics` and `StatisticsSnapshot` SHALL each provide `to_string() const`, a free `to_string(const T&)`, non-throwing `to_json`/`from_json` under `JSON_NOEXCEPTION=1`, and `std::formatter` support; the instrument itself SHALL NOT provide `from_json`, preserving the Meter-only creation rule. Diagnostic `to_json` on the instrument SHALL NOT consume a `ResetOnRead` window; only `read()`, `snapshot()`, and harvesting consume it.

#### Scenario: Summary serialization round-trips

- **WHEN** a `StatisticsSnapshot` holding moments is serialized and parsed back
- **THEN** every field survives the round-trip under `JSON_NOEXCEPTION=1`

#### Scenario: Diagnostics render

- **WHEN** `to_string()`, the free `to_string`, and `std::format` are applied to a statistics instrument and its snapshot
- **THEN** member and free results agree, they include the moments and policy names, and the formatter renders the same text

#### Scenario: Instrument JSON is write-only

- **WHEN** `to_json` serializes the instrument under `JSON_NOEXCEPTION=1` and a translation unit attempts `from_json` into it
- **THEN** the JSON describes its state and the `from_json` attempt fails at compile time

#### Scenario: Instrument JSON does not consume the window

- **WHEN** a reset-on-read statistics instrument records samples, is serialized with `to_json`, and is then read
- **THEN** the read still reports the recorded samples and the JSON carries the same summary
