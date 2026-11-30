# Tasks

## 1. Composite diagnostics

- [x] 1.1 Add `DroppedStats::operator+=` (sum four fields, return `*this`)
      and update `DroppedStats` tests/JSON expectations if needed.
- [x] 1.2 Add `NullLogger::dropped()` returning `DroppedStats{}` and
      `NullLogger::pending()` returning `0`; update its Doxygen.
- [x] 1.3 Add constrained `CompositeLogger::dropped()` and `pending()` folds;
      empty packs return zero, and a member without snapshots makes the method
      unavailable at compile time.
- [x] 1.4 Update composite Doxygen to describe cumulative aggregation and keep
      `get<>()` for per-member pending details.

## 2. Uniform settings initialization

- [x] 2.1 Add `using Config = FileLoggerConfig;` to `FileLogger` and
      `using Config = Iceoryx2LoggerConfig;` to `Iceoryx2Logger`.
- [x] 2.2 Add `apply_to(const Settings&, Iceoryx2LoggerConfig&)` mapping level,
      canonical worker spec, poll interval and `spam_protection`; preserve
      service name, app id, subscriber/history limits, throttle and rotation.
- [x] 2.3 Rewrite `ConsoleLogger::initialize(const Settings&, M* meter = nullptr)`
      to run `check_capacity`, call `apply_to`, and delegate to the config
      overload; delete the hand-written mapping.
- [x] 2.4 Add `Iceoryx2Logger::initialize(const Settings&, M* meter = nullptr)`
      with the same three steps and the ice `apply_to`.
- [x] 2.5 Keep `FileLogger::initialize(Settings, M*)` using the shared helper;
      ensure all three overloads have identical signatures and error behavior.

## 3. Policy capacity checks

- [x] 3.1 Change `FilePolicy::emplace_logger` to use
      `Logger::message_capacity()` instead of the hard-coded `128`.
- [x] 3.2 Make `ConsolePolicy::emplace_logger` initialize through
      `Logger::initialize(settings)` (or the same check + apply mapping) so
      capacity excess is rejected before the worker starts.
- [x] 3.3 Add the same `check_capacity<Logger::capacity(), Logger::max_threads(),
      Logger::message_capacity()>` guard to `Iceoryx2Policy` before setting the
      app id / creating the logger.
- [x] 3.4 Keep policy diagnostics/return codes consistent: capacity excess
      returns `InvalidArgument` before any worker, subscriber or node.

## 4. LoggerOptions defaults

- [x] 4.1 Change `LoggerOptions::spsc_ring_buffer_capacity` to `128` and
      `max_producer_threads` to `32`; keep `message_capacity` at `128`.
- [x] 4.2 Update `tests/logging/logger_options_test.cpp`, JSON round-trip
      expectations and `docs/articles/logging.md` default table.
- [x] 4.3 Add a test that explicitly setting the documented defaults `128/32/128`
      passes `check_capacity` for the default console/file/ice instantiations.

## 5. Tests

- [x] 5.1 `tests/logging/composite_logger_test.cpp`: aggregate dropped/pending
      across members; empty and `NullLogger` composites return zero; constrained
      method availability with a member lacking snapshots.
- [x] 5.2 `tests/logging/console_logger_test.cpp` and
      `tests/logging/file_logger_test.cpp`: the `initialize(Settings, M*)`
      overloads start successfully from the same valid settings.
- [x] 5.3 `tests/logging/iceoryx2_logger_test.cpp` (COM): ice `initialize(Settings)`
      starts, and the policy `apply_to` path preserves service/app id.
- [x] 5.4 App policy tests: console/ice capacity overflow returns
      `InvalidArgument` before worker/node; file uses the actual message
      capacity.
- [x] 5.5 Confirm existing logger/arm/composite tests remain green.

## 6. Docs and verification

- [x] 6.1 Update Doxygen in all touched headers.
- [x] 6.2 Update `docs/articles/logging.md` for the uniform settings overloads,
      composite aggregates and `LoggerOptions` defaults.
- [x] 6.3 Build and pass 100% of unit tests in Debug, Release
      (`-O3 -march=native -flto`, latency gates), TSan
      (`-DNEXIGEN_ENABLE_TSAN=ON`) and ASan (`-DNEXIGEN_ENABLE_ASAN=ON`).
- [x] 6.4 Run `clang-format` and `clang-tidy` on the changed sources.
- [x] 6.5 Run `openspec validate --strict unify-logging-api-surfaces`.
- [x] 6.6 Run `graphify update .` after the code changes.
