# Tasks

## 1. Shared cold-path helpers header

- [x] 1.1 Create `include/nexigen/logging/detail/logger_cold_path.hpp` in `nexigen::logging::detail` with `apply_common_settings(const Settings&, core::LogLevel&, std::uint32_t&, SpamProtectionConfig&)` copying `initial_log_level`, `worker_poll_interval_us`, `spam_protection`. Verify: header compiles standalone (include it in a scratch TU) and every helper carries a `/// @brief`/`@param` Doxygen comment per mandate 8.
- [x] 1.2 Add `apply_canonical_worker_thread(const Settings&, core::ThreadSpec&)` to the same header — inherit `worker_thread` only when `settings.worker_thread_set`, and clear the CPU set when `!settings.worker_cpus_set`. Verify: mirrors the current console/iceoryx2 `apply_to` block exactly (diff the extracted body against console_logger_config.hpp:102-107).
- [x] 1.3 Add `throttle_error(const ThrottleConfig&) -> std::string_view` returning `"throttle"` when `enabled` and a zero quota, else `{}`. Verify: matches the current guard in file_logger.hpp:239-242 / iceoryx2_logger.hpp:284-287.
- [x] 1.4 Add `map_settings<ShardCapacity, MaxThreads, MessageCapacity>(const Settings&, Config&) -> core::Status` running `check_capacity<...>` then `apply_to(settings, out)`. Verify: a scratch TU instantiates it against `FileLoggerConfig` and `ConsoleLoggerConfig` and observes the same accept/reject as the current inline sequence.

## 2. `apply_to` consolidation (D1)

- [x] 2.1 Rewrite `ConsoleLoggerConfig::apply_to` (console_logger_config.hpp) to call `apply_common_settings` + `apply_canonical_worker_thread`. Verify: `tests/logging/console_logger_test.cpp` still passes unchanged.
- [x] 2.2 Rewrite `Iceoryx2LoggerConfig::apply_to` (iceoryx2_logger_config.hpp) to the same two-call body. Verify: `tests/logging/iceoryx2_logger_test.cpp` still passes unchanged.
- [x] 2.3 Rewrite `FileLoggerConfig::apply_to` (src/logging/file_logger_config.cpp) to use `apply_common_settings` for the three scalar fields, keeping its own `log_root_directory` validation, reset, `base_dir`/`max_file_size_bytes` and direct `worker_thread` copy. Verify: `tests/logging/file_logger_test.cpp` still passes unchanged.

## 3. `initialize(const Settings&)` consolidation (D2)

- [x] 3.1 Replace the duplicated body in `ConsoleLogger::initialize(const Settings&)` with `clear_startup_diagnostic` → `detail::map_settings<ShardCapacity, MaxThreads, MessageCapacity>` → delegate to `initialize(cfg, meter)`. Verify: `tests/logging/console_logger_test.cpp` green.
- [x] 3.2 Apply the same to `Iceoryx2Logger::initialize(const Settings&)`. Verify: `tests/logging/iceoryx2_logger_test.cpp` green.
- [x] 3.3 Apply the same to `FileLogger::initialize(const Settings&)`. Verify: `tests/logging/file_logger_test.cpp` green and `tests/logging/logger_options_test.cpp` green.

## 4. Throttle validation consolidation (D3)

- [x] 4.1 Replace the duplicated throttle guard in `FileLogger::config_error` with `detail::throttle_error(cfg.throttle)`. Verify: an invalid throttle config still reports `startup_diagnostic() == "throttle"` (file_logger_test startup-rejection scenario).
- [x] 4.2 Replace the duplicated throttle guard in `Iceoryx2Logger::config_error` the same way. Verify: iceoryx2_logger_test startup-rejection scenario still names `throttle`.

## 5. `to_string()` suffix consolidation (D4)

- [x] 5.1 Add protected `LoggerCore::finish_to_string(std::string_view name, bool include_writer) const` producing the `writer_started`/`skipped`/`startup`/`)` suffix after `core_to_string(name)`, with a `/// @brief`/`@param`/`@return` comment. Verify: logger_core_test still passes.
- [x] 5.2 Route `FileLogger::to_string()` and `Iceoryx2Logger::to_string()` through `finish_to_string(name, true)`. Verify: `to_string()` output is byte-identical to before (compare against the pre-change diagnostic captured from file_logger_test / iceoryx2_logger_test).
- [x] 5.3 Route `ConsoleLogger::to_string()` through `finish_to_string(name, false)`. Verify: console diagnostic output unchanged.

## 6. Flush cell layout pin (D5)

- [x] 6.1 Add `static_assert(sizeof(FlushCell) == 64)` in `detail/async_worker.hpp` (next to the `FlushCell` definition). Verify: compiles in Debug and Release; no layout change (`sizeof(FlushCell)` is already 64).

## 7. Full verification

- [x] 7.1 Debug build (`scripts/build.sh build-debug`) and full `ctest` green, including every `tests/logging/*` target. Verify: zero failures.

  Note: `build-debug` full `ctest` is green except one pre-existing failure
  unrelated to this change — `nexigen_complexity_gate` flags
  `AsyncWorker::run_loop` at CCN 16 (hard budget 15), introduced by change
  `ae217b9` ("bound flush wait") and already failing at HEAD before this work.
  The logging suite itself is green; reducing `run_loop`'s complexity is out of
  scope here.
- [x] 7.2 Release build with `-O3 -march=native -flto` (`scripts/build.sh build-release`) and full `ctest` green, latency gates unchanged (producer hot path untouched). Verify: logging throughput benchmarks unchanged within gate.
- [x] 7.3 ThreadSanitizer build (`-DNEXIGEN_ENABLE_TSAN=ON`) and the logging suite race-free. Verify: no TSan reports.
- [x] 7.4 AddressSanitizer build (`-DNEXIGEN_ENABLE_ASAN=ON`) and the logging suite leak/error-free. Verify: no ASan reports.
- [x] 7.5 `openspec validate "dedupe-logging-cold-path"` clean. Verify: change remains valid with `skip_specs: true`.

## Workflow follow-up

- Archive the change after review; `skip_specs: true` means the archive performs no spec-update operations.
