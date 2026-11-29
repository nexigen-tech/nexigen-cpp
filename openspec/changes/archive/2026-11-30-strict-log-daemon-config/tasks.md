# Tasks

## 1. Strict daemon config parser

- [x] 1.1 Declare `parse_log_daemon_config(const nlohmann::json&,
      LogDaemonConfig&, core::SettingsDiagnostic* = nullptr) noexcept ->
      core::Status` in `include/nexigen/logging/log_daemon_config.hpp` with full
      Doxygen (`@brief`, `@param`, `@return`).
- [x] 1.2 Implement it in `src/logging/log_daemon_config.cpp` using the shared
      helpers: `read_optional_string`, `read_optional_unsigned`,
      `detail::read_optional_level`, `core::parse_cpu_set_json` and
      `core::parse_thread_spec_json`; a rejected known field rejects the whole
      document and fills the diagnostic.
- [x] 1.3 Make `from_json` a thin strict wrapper over the parser; keep the JSON
      shape and `to_string` unchanged.

## 2. Daemon startup behavior

- [x] 2.1 `tools/nexigen-logd/main.cpp`: `load_config` returns the status and
      the diagnostic; print `nexigen-logd: <field>: <message>` and exit 1 before
      creating a node, subscriber, or thread. Report malformed JSON separately.
- [x] 2.2 Keep the existing semantic checks (service name, absolute log
      directory) after the parse.

## 3. Tests

- [x] 3.1 `tests/logging/log_daemon_test.cpp`: wrong-typed `service_name`,
      out-of-range `max_file_size_mb`, unknown `min_log_level_storage`,
      malformed `bg_cpu_affinity`, malformed `main_thread` — each leaves the
      target unchanged and reports the field.
- [x] 3.2 Unknown keys are ignored; a valid document round-trips through
      `to_json`/`from_json`.
- [x] 3.3 A forked daemon with a malformed config exits 1 before opening a
      subscriber and prints the offending field on stderr.
- [x] 3.4 A valid config still starts and stops cleanly (existing e2e case
      remains green).

## 4. Verification and docs

- [x] 4.1 Update Doxygen on the touched header and tool; mention the strict
      contract in `docs/articles/logging.md` where the daemon config is listed.
- [x] 4.2 Build and pass 100% of unit tests in Debug, Release
      (`-O3 -march=native -flto`), TSan and ASan.
- [x] 4.3 Confirm the logging latency gates still pass (parsing is cold path,
      so this is a regression guard).
- [x] 4.4 Run `clang-format` and `clang-tidy` on the changed sources.
- [x] 4.5 Run `openspec validate --strict` for the change.
