# Proposal

## Why

The logging API is uniform in its record surface, but not in its configuration
and diagnostics:

- `CompositeLogger` forwards records, levels, `flush()` and `bind_meter()`, but
  has no aggregated `dropped()`/`pending()`: callers must reach every member
  through `get<>()` and sum by hand (`composite_logger.hpp:45-48`).
- `ConsoleLogger::initialize(Settings)` hand-copies the settings fields instead
  of using `apply_to`, and has no meter parameter; `FileLogger` has both
  (`console_logger.hpp:151-167` vs `file_logger.hpp:168`).
- `Iceoryx2Logger` has no `initialize(Settings)` at all; `Iceoryx2Policy`
  copies fields manually (`iceoryx2_policy.hpp:107-114`) and never checks the
  compile-time capacities. `ConsolePolicy` also skips the capacity check, while
  `FilePolicy` checks it with a hard-coded `128` instead of
  `Logger::message_capacity()` (`file_policy.hpp:46`).
- Only `ConsoleLogger` exposes `using Config`; file and iceoryx2 name their
  config types directly.
- `LoggerOptions` defaults `spsc_ring_buffer_capacity=65536` and
  `max_producer_threads=64` disagree with every default logger (`128/32`); a
  user who copies the documented defaults into `logging.json` gets rejected by
  `check_capacity`.

## What Changes

- Add `DroppedStats::operator+=` and make `CompositeLogger::dropped()` /
  `pending()` aggregate every member that provides those snapshots. Empty
  composites return zero; members without the snapshots keep the methods
  unavailable at compile time. `NullLogger` returns zero snapshots so it can
  participate.
- Add `using Config` to `FileLogger` and `Iceoryx2Logger`.
- Give all three loggers the same `initialize(Settings, M* meter = nullptr)`
  shape: check capacities, map the common settings through `apply_to`, and
  delegate to the config overload. Add `apply_to(Settings,
  Iceoryx2LoggerConfig&)` for level, worker, poll and anti-spam, preserving the
  service name and application id.
- Make every app policy run the compile-time capacity check with
  `Logger::message_capacity()` (not a hard-coded `128`): Console, File and
  Iceoryx2 policies return `InvalidArgument` before construction when explicit
  settings exceed the logger limits.
- Change `LoggerOptions` capacity defaults from `65536/64` to `128/32` so the
  documented defaults match the default logger instantiations and no longer
  trap explicit configuration.
- Tests: composite aggregation (including empty/Null), Settings overloads for
  all three loggers, ice `apply_to`, policy capacity rejection, and updated
  `LoggerOptions` defaults.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `logging/composite-logger`: aggregated `dropped()`/`pending()` snapshots.
- `logging/logging-settings`: one settings-to-config mapping for console, file
  and iceoryx2, including the ice `apply_to`.
- `app/policies`: every logger policy checks compile-time capacities.
- `logging/logger-options`: capacity defaults match the default logger
  instantiations.

## Impact

- **Code:** `dropped_stats.hpp`, `composite_logger.hpp`, `null_logger.hpp`,
  `console_logger.hpp`, `file_logger.hpp`, `iceoryx2_logger.hpp`,
  `*_logger_config.{hpp,cpp}`, the three app policies, and logging tests.
- **Performance:** none on the hot path; composite snapshots and policy checks
  are cold.
- **Memory:** no new runtime storage; only the additive `DroppedStats` addition
  operator and aliases.
- **APIs:** additive `CompositeLogger::dropped()`/`pending()`, `using Config`
  aliases, ice `initialize(Settings)`/`apply_to`; `LoggerOptions` default values
  change, but absent settings are not checked and runtime behavior is unchanged.
- **Dependencies:** none.
- **Docs:** Doxygen on the touched headers, the API section of
  `docs/articles/logging.md`, and the logger-options default table.

## Non-Goals

- Changing `FileLoggerConfig::max_file_size_bytes` (0) or the settings-side
  `LoggerOptions::max_file_size_bytes` (100 MiB) asymmetry.
- Changing settings status/`loaded` semantics or app/suite error handling.
- Flush error-cell serialization or throughput batching.
