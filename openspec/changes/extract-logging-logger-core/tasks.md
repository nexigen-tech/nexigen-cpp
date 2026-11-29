# Tasks

## 1. Shared core scaffold

- [x] 1.1 Add `include/nexigen/logging/detail/logger_core.hpp` with
      `detail::LoggerCore<Sink, ShardCapacity, MessageCapacity, MaxThreads, M>`
      and the `detail::ProducerFor` alias.
- [x] 1.2 Move the shared members into the core: `producer_`, `worker_`,
      `capacity()`, `max_threads()`, `message_capacity()`, `set_level()`,
      `level()`, `bind_meter()`, `log()` and the six severity methods, `flush()`,
      `quiesce()`, `dropped()`, `pending()`, `writer_started()`,
      `writer_start_code()`, `writer_thread_report()`, `writer_mask()`, and
      `core_to_string()`.
- [x] 1.3 Make `message_capacity()` a shared `static constexpr` returning
      `MessageCapacity` and `writer_mask()` a shared `const noexcept` delegate to
      `worker_.writer_mask()`; delete the File/Ice copies.
- [x] 1.4 Add protected `prepare()` and the variadic `start_worker()`,
      preserving the current bind-meter -> level -> spam -> throttle ->
      producer-initialize order (each derived `initialize()` keeps the leading
      `bind_meter()` call) and constructing the sink on the worker thread.
- [x] 1.5 Add `tests/logging/logger_core_test.cpp` with a generic
      `exercise_common_logger<Logger>` covering level control, `bind_meter`,
      `dropped`/`pending`, writer diagnostics (`writer_started`,
      `writer_start_code`, `writer_thread_report`, `writer_mask`),
      `message_capacity`, `flush`/`quiesce`, and non-empty `to_string`; register
      it in CMake and CTest.
- [x] 1.6 Document the shared accessors with mechanics-only Doxygen (no per-logger
      `@note Spec ...` references in the core).

## 2. Migrate ConsoleLogger

- [x] 2.1 Derive `ConsoleLogger` from `LoggerCore<detail::ConsoleSink, ...>` and
      delete the duplicated members.
- [x] 2.2 Keep `initialize(Config, M*)` and `initialize(const Settings&)` with
      identical validation and call order.
- [x] 2.3 Preserve the exact `to_string()` prefix and fields, including the
      documented spec references that stay on the derived class.
- [x] 2.4 Run `console_logger_test`, `null_logger_test`, and `logging_test`.

## 3. Migrate FileLogger

- [x] 3.1 Derive `FileLogger` from `LoggerCore<detail::FileSink, ...>`; keep the
      rotation/size settings, path validation and the `to_string()` suffix in
      the derived class.
- [x] 3.2 Keep both `initialize` overloads' validation and ordering unchanged.
- [x] 3.3 Delete `FileLogger::writer_mask()` and the duplicated capacity helpers;
      inherit them from the core and keep only the sink settings, path
      validation and the `to_string()` suffix in the derived class.
- [x] 3.4 Run `file_logger_test`, the rotation tests, and `latency_test`.

## 4. Migrate Iceoryx2Logger

- [x] 4.1 Derive `Iceoryx2Logger` from
      `LoggerCore<detail::Iceoryx2Sink<detail::ProducerFor<...>>, ...>`.
- [x] 4.2 Keep `node_`, `diagnostic_`, `verify_existing_service_shape()`, and
      `startup_diagnostic()` in the derived class; delete the duplicated
      `writer_mask()` and `message_capacity()` (now inherited).
- [x] 4.3 Pass `&this->producer_` and `&*node_` to `start_worker` exactly as
      today.
- [x] 4.4 Run the COM test suite including `iceoryx2_logger_test`.

## 5. Integration and verification

- [x] 5.1 Update Doxygen (`@brief`, `@param`, `@return`, `@tparam`) on the new
      header and every touched logger.
- [x] 5.2 Update the Mermaid diagrams in `docs/architecture.md` if they depict
      logger internals.
- [x] 5.3 Build and pass 100% of unit tests in Debug, Release
      (`-O3 -march=native -flto`, latency gates included), ThreadSanitizer, and
      AddressSanitizer.
- [x] 5.4 Verify the Release latency gates: accepted record <=20 ns, metered path
      <=20 ns.
- [x] 5.5 Run the `clang-format` check and `clang-tidy` on the changed sources.
- [x] 5.6 Confirm no unintended API drift: `concepts::Logger`, `capacity()`,
      `max_threads()`, policy `bind_meter`, examples, and `App` tests are
      unchanged.
- [x] 5.7 Confirm the additive surface: `ConsoleLogger<>::{writer_mask,
      message_capacity}` and `FileLogger<>::message_capacity` compile, and
      `NullLogger` / `CompositeLogger` remain unchanged.
- [x] 5.8 Run `openspec validate --strict` for the change.
