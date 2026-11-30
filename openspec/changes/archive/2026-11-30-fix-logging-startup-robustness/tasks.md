# Tasks

## 1. Settings presence flags

- [x] 1.1 In `src/logging/settings.cpp`, move `set_flag = true` in
      `sanitize_positive_u32_field` into the successful-parse branch; a rejected
      value records a diagnostic and leaves the flag unchanged.
- [x] 1.2 Apply the same rule in `apply_positive_u32_env` for
      `NEXIGEN_LOG_RING_CAPACITY`, `NEXIGEN_LOG_MESSAGE_CAPACITY` and
      `NEXIGEN_LOG_MAX_PRODUCER_THREADS`.
- [x] 1.3 In `sanitize_worker_thread_field`, parse into a local `ThreadSpec`
      first and set `worker_thread_set`/`worker_cpus_set` only after success; a
      malformed spec leaves both flags unchanged.
- [x] 1.4 Update the comments/Doxygen on `Settings` and the sanitizers so the
      flags mean “explicitly accepted”, not “present”.

## 2. Repeated-initialize guard

- [x] 2.1 Add `LoggerCore::ensure_not_running()` returning
      `ErrorCode::Conflict` while the worker is joinable.
- [x] 2.2 Call the guard at the very start of `ConsoleLogger::initialize`,
      `FileLogger::initialize` and `Iceoryx2Logger::initialize`, before
      `bind_meter`, `prepare`, node creation, sink construction or validation
      side effects.
- [x] 2.3 Add the defense-in-depth `if (worker_.joinable()) return Conflict;`
      check to `AsyncWorker::start` before `sink_.emplace`.
- [x] 2.4 Confirm a quiesced logger (worker joined) is not blocked by the guard;
      document that initialization after `quiesce()` remains allowed.

## 3. Tests

- [x] 3.1 `tests/logging/settings_test.cpp`: malformed file values for
      `spsc_ring_buffer_capacity`, `max_producer_threads` and
      `message_capacity` leave `*_set` false, record a diagnostic, and
      `check_capacity<128, 32, 128>` returns OK.
- [x] 3.2 `tests/logging/settings_test.cpp`: malformed environment values for
      the same capacity fields leave the flags false and allow initialization.
- [x] 3.3 `tests/logging/settings_test.cpp`: a malformed `worker_thread` leaves
      `worker_thread_set`/`worker_cpus_set` false and does not apply a partial
      console worker spec.
- [x] 3.4 A default `ConsoleLogger<>` initializes successfully from settings
      that contained only a malformed capacity value.
- [x] 3.5 `tests/logging/logger_core_test.cpp` or `file_logger_test.cpp`:
      second `initialize()` on a running logger returns `ErrorCode::Conflict`;
      the first worker still flushes a subsequent record, and the sink is not
      replaced.
- [x] 3.6 If the COM test target is available, cover the same repeated
      initialization guard for `Iceoryx2Logger`; otherwise record the COM
      configuration used by the existing matrix.

## 4. Verification and docs

- [x] 4.1 Update Doxygen in `settings.cpp`/`settings.hpp`,
      `logger_core.hpp`, `async_worker.hpp`, and the three logger headers.
- [x] 4.2 Update `docs/articles/logging.md` where it describes malformed
      settings and initialization/reinitialization.
- [x] 4.3 Build and pass 100% of unit tests in Debug, Release
      (`-O3 -march=native -flto`, latency gates), TSan
      (`-DNEXIGEN_ENABLE_TSAN=ON`) and ASan (`-DNEXIGEN_ENABLE_ASAN=ON`).
- [x] 4.4 Run `clang-format` and `clang-tidy` on the changed sources.
- [x] 4.5 Run `openspec validate --strict fix-logging-startup-robustness`.
- [x] 4.6 Run `graphify update .` after the code changes.
