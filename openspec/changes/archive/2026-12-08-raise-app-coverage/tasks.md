# Tasks

## 1. app_settings error paths

- [x] 1.1 Add a test in `tests/app/app_settings_test.cpp` for the `FileRead::Failed` → `SystemError` branch of `load_application_settings` (using a non-privilege-dependent trigger such as a directory path), alongside the existing `Absent` → `{}` case. Verify the test passes and `src/app/app_settings.cpp:95-96` is now executed.
- [x] 1.2 Add a test that loads a valid settings document without a `background_cpus` key and asserts the default `core::CpuSet{}` result. Verify `src/app/app_settings.cpp:105-106` is now executed.

## 2. command_line edge cases

- [x] 2.1 Add a test that parses the `--app-name` option and asserts `collected.app_name` is set. Verify `src/app/command_line.cpp:70` is now executed.
- [x] 2.2 Add malformed-JSON diagnostic tests covering the non-string field, unparsable error-code, and non-string message branches of the command-line diagnostic parser. Verify `src/app/command_line.cpp` lines 249, 277, 302, 372, and 393 are now executed.

## 3. supervision_settings diagnostics and formatting

- [x] 3.1 Add tests that a non-object `claim` yields the "expected a JSON object" diagnostic and a non-object document yields the "document is not a JSON object" diagnostic. Verify `src/app/supervision_settings.cpp:102-104` and `:126-128` are now executed.
- [x] 3.2 Add tests that `to_string` and `to_json` of `SupervisionSettings` with two or more diagnostics produce the `"; "`-separated form and the JSON diagnostics array. Verify `src/app/supervision_settings.cpp:34-37` and `:54-57` are now executed.

## 4. telemetry_layout trailing separator

- [x] 4.1 Add a test that a `TelemetryLayout` identity with a trailing-`/` `instance_dir` is trimmed before the filename is appended. Verify `src/app/telemetry_layout.cpp:59` is now executed.

## 5. Verify the gate clears

- [x] 5.1 Build and run the `app` test binaries locally (`cmake --build build/coverage-com --target nexigen_app_tests -j 64` and run them) and confirm all pass. Verify no new failures.
- [x] 5.2 Re-run the COM coverage target and confirm the `app` module reports at or above 87.9 % (target ~89 %) and the coverage gate passes with no `app` failure. Verify `coverage: module 'app' is ... below` is gone from the report.
