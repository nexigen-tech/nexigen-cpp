# Tasks

## 1. Core vocabulary

- [x] 1.1 Replace `core::SettingsPaths{global_file, local_file}` with
      `core::SettingsPath{file}`; update member/free `to_string`, `std::formatter`,
      ADL `to_json`/`from_json`, and their docs.
- [x] 1.2 Remove `SettingsSource::Global`; keep `Local`/`Environment`/`Computed`;
      update `to_string`/`from_string`, enum traits, JSON and formatter tables.
- [x] 1.3 Simplify `core::settings_io::load_settings_document` to one file phase
      plus environment; keep the `SystemError`/`InvalidArgument`/OK ladder.
- [x] 1.4 Update `tests/core/core_test.cpp` for the new path/location and source
      vocabulary.

## 2. App and CLI

- [x] 2.1 `app_settings_paths`: four `SettingsPath` members; update `to_string`,
      `std::format`, `to_json`/`from_json`.
- [x] 2.2 `CommandLineOptions`: replace `global_settings_dir`/`local_settings_dir`
      with `settings_dir`; update the struct docs, formatter, JSON and help text.
- [x] 2.3 Parser: accept `-s/--settings`, reject the legacy flags as unknown,
      validate a non-empty directory (absolute or relative) and keep `--settings`
      optional.
- [x] 2.4 `make_app_settings_paths`: join one directory with the four fixed file
      names, normalize the trailing slash, leave locations empty when the flag is
      absent.
- [x] 2.5 Update `src/app/app_settings.cpp` and `src/exec/execution_manager*.cpp`
      plus the suite plumbing that forwarded global/local directories.

## 3. Subsystem loaders

- [x] 3.1 `logging`: replace the private load loop with
      `core::settings_io::load_settings_document`, keep sanitizers/flags, expose one
      `loaded` flag, and remove the stale `NEXIGEN_LOG_OVERFLOW_POLICY` handling.
- [x] 3.2 `chrono`: drop the second file phase and one loaded flag.
- [x] 3.3 `metrics`: same.
- [x] 3.4 `tracing`: same.
- [x] 3.5 Ensure diagnostics name `local` / `environment` / `computed` and that a
      missing file stays non-diagnostic.

## 4. Tests

- [x] 4.1 `tests/app/command_line_test.cpp`: `--settings` value forms, optional
      flag, legacy flags rejected, directory shape, fixed file names, trailing
      slash; remove the global/local precedence test.
- [x] 4.2 `tests/app/app_settings_test.cpp` and `app_runtime_test.cpp`: four single
      locations and the new status ladder.
- [x] 4.3 `tests/logging/settings_test.cpp`: file < environment precedence,
      single loaded flag, missing file, malformed file, capacity flags.
- [x] 4.4 `tests/chrono/chrono_test.cpp` and the metrics/tracing settings tests:
      single source, precedence, loaded flag.
- [x] 4.5 Add a case proving an env-only run works with every file source empty.

## 5. Examples, scripts and docs

- [x] 5.1 Update `examples/logging/ex_logging_settings*.cpp` to one settings file
      and `core::SettingsPath`.
- [x] 5.2 Update the CLI examples (`ex_app_cli_settings`, `ex_suite_app`,
      `ex_receiver`, `ex_generator`, `sim_common`) to `--settings`.
- [x] 5.3 Update the suite scripts (`run_suite_demo*.sh`,
      `run_simulation_suite.sh`, `run_suite_2_apps.sh`) to pass `--settings`.
- [x] 5.4 Update `docs/architecture.md`, `docs/runner-suite.md` and
      `docs/articles/logging.md` (one file, one flag).

## 6. Verification

- [x] 6.1 Update Doxygen in every touched header (`@brief`, `@param`, `@return`,
      `@tparam`).
- [x] 6.2 Build and pass 100% of unit tests in Debug, Release
      (`-O3 -march=native -flto`), ThreadSanitizer (`-DNEXIGEN_ENABLE_TSAN=ON`) and
      AddressSanitizer (`-DNEXIGEN_ENABLE_ASAN=ON`).
- [x] 6.3 Confirm the logging latency gates still pass (accepted <= 20 ns,
      metered <= 20 ns) and that steady-state logging allocates nothing.
- [x] 6.4 Run `clang-format` and `clang-tidy` on the changed sources.
- [x] 6.5 Run `openspec validate --strict` for the change.
