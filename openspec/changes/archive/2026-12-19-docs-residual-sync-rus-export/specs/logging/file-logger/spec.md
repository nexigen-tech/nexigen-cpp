# Spec Delta

## MODIFIED Requirements

### Requirement: Rotation schedule vocabulary

`RotationSchedule` (`detail::Rotation_kind`) SHALL provide, in its namespace: `[[nodiscard]] constexpr std::string_view to_string(RotationSchedule) noexcept` naming each enumerator (`"none"`, `"hourly"`, `"daily"`, `"custom"`); `from_string` accepting those spellings; ADL `to_json`/`from_json` (from_json non-throwing under `JSON_NOEXCEPTION=1`, leaving the target unchanged on invalid input); and a `std::formatter` specialization delegating to `std::string_view`.

#### Scenario: Schedule round-trips through JSON

- **WHEN** each `RotationSchedule` enumerator passes through `to_json` then `from_json`
- **THEN** the JSON is the lowercase name string and the recovered value is the original enumerator

#### Scenario: Invalid schedule JSON is rejected silently

- **WHEN** `from_json` reads `{"kind": 7}` or `{"kind": "weekly"}` into a `RotationSchedule` pre-set to `Hourly`
- **THEN** the call returns normally and the value remains `Hourly`

#### Scenario: Schedule formats directly

- **WHEN** `std::format("rotate={}", RotationSchedule::Daily)` is evaluated
- **THEN** it yields `"rotate=daily"`

### Requirement: File logger vocabulary diagnostic strings

`ThrottleConfig`, `RotationConfig`, `FileLoggerConfig`, and `DroppedStats`
SHALL each provide a cold-path `std::string to_string() const` (plus matching
free `to_string(const T&)`) rendering every field (enabled flag, budgets and
windows, schedule and custom period,
app/base_dir/file_name/level/max_file_size_bytes/background_cpus/worker_poll_interval_us,
per-cause drop totals) for configuration dumps and test evidence.
`FileLoggerConfig` SHALL also provide non-throwing JSON round-trip and formatter
coverage for its background CPU set.

#### Scenario: Config dump is complete

- **WHEN** `to_string()` is called on a populated `FileLoggerConfig`
- **THEN** the returned string contains the app name, base directory, file name, level name, maximum file size, throttle window, rotation schedule name, background CPU set, and worker poll interval

#### Scenario: Config thread spec round-trips

- **WHEN** a config with a background CPU set is serialized and parsed under `JSON_NOEXCEPTION=1`
- **THEN** the CPU set is recovered and `std::format("{}", config)` equals `to_string()`

#### Scenario: Drop snapshot renders

- **WHEN** `to_string()` is called on a `DroppedStats` with nonzero counters
- **THEN** the string names each cause and count

### Requirement: Runnable file logger example

The project SHALL provide an `ex_file_logger` executable that initializes a `FileLogger` from a complete `FileLoggerConfig` (application name, base directory `/tmp/nexigen-examples-logs`, file name, hourly rotation, a pinned worker CPU set, and an enabled throttle budget), logs through the variadic API, flushes, and exits 0.

#### Scenario: Configured JSONL file is produced

- **WHEN** the example logs accepted records and flushes successfully
- **THEN** a JSON-lines file exists under the configured base directory in the current hourly period directory and contains one complete JSON object per accepted record

#### Scenario: Configuration is inspectable

- **WHEN** the example renders `FileLoggerConfig::to_string()`
- **THEN** the text names the application, base directory, file name, initial level, throttle policy, rotation schedule, and worker thread spec

#### Scenario: Affinity outcome is reported

- **WHEN** initialization starts the writer with the configured worker CPU set
- **THEN** the example reports the writer's effective mask or start failure code without hiding pinning problems

#### Scenario: UTF-8 messages survive the pipeline

- **WHEN** the example logs `logger.debug("Прямой вызов метода debug. Давление: {:.4f}", 0.0025);` and flushes
- **THEN** the file contains the rendered Cyrillic sentence with `0.0025` intact and valid JSON escaping

#### Scenario: Cold-path read-back verification

- **WHEN** the example has flushed and reopens the produced file
- **THEN** it verifies the expected records and message text are present, reports a mismatch on failure, and exits 0 only when verification succeeds
