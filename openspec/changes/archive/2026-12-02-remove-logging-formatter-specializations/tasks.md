# Tasks

## 1. Remove the delegate formatter specializations

- [x] 1.1 Delete the `std::formatter` specializations for `ConsoleLoggerConfig`, `DroppedStats`, `FileLoggerConfig`, `Iceoryx2LoggerConfig`, `LogDaemonConfig`, `LogFrame`, and `SpamProtectionConfig`. Verify: each affected header still compiles and `std::format("{}", value)` still renders the `to_string()` text.

## 2. Verification

- [x] 2.1 Debug build (`scripts/build.sh build-debug`) and full `ctest` green, including `nexigen_complexity_gate`. Verify: 100% pass, and the logging diagnostics/formatter tests still pass.

- [x] 2.2 Build the four trees (`scripts/build.sh build-debug build-release build-tsan build-asan`) and run the logging suite in each (`ctest -R logging`). Verify: all pass.

- [x] 2.3 `openspec validate "remove-logging-formatter-specializations"` clean. Verify: change remains valid with `skip_specs: true`.

## Workflow follow-up

- Archive the change after review; `skip_specs: true` means the archive performs no spec-update operations.
