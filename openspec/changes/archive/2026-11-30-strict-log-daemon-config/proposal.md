# Proposal

## Why

`LogDaemonConfig` is the last logger configuration that parses JSON tolerantly.
`src/logging/log_daemon_config.cpp:38-68` uses `read_string`/`read_unsigned`,
which ignore a wrong-typed value, and an unknown `min_log_level_storage` keeps
the default. `tools/nexigen-logd/main.cpp:129` then calls
`logging::from_json(j, cfg)` and returns OK, so a typo in the daemon config
silently starts the daemon with defaults; only the service name and log
directory are validated afterwards. This is the same failure class that
`harden-logging-config-and-console` closed for the sink configs, and
`logging/config-json` currently names only those three configs.

## What Changes

- `LogDaemonConfig::from_json` becomes strict document-level: any malformed
  known field (string type, unsigned range, unknown log level, bad
  `bg_cpu_affinity` array, bad `main_thread` spec) leaves the target unchanged;
  unknown keys and non-object documents are ignored; no exception escapes.
- A new `parse_log_daemon_config(const nlohmann::json&, LogDaemonConfig&,
  core::SettingsDiagnostic* why) noexcept -> core::Status` reports the offending
  field and a message; `from_json` becomes a thin strict wrapper.
- `nexigen-logd --config` uses the status-returning parser: a malformed field
  fails startup with `nexigen-logd: <field>: <message>` on stderr instead of
  running with defaults. A syntactically invalid document keeps its existing
  failure but reports the parse problem.
- The parser reuses the shared `include/nexigen/logging/detail/config_json.hpp`
  helpers (`read_optional_level`, `read_optional_worker`, unsigned readers) plus
  `core::parse_cpu_set_json`, so no new parsing dialect appears.
- Tests: strictness cases for the daemon config (wrong scalar type, unknown log
  level, malformed CPU array, malformed `main_thread`, unknown keys, valid
  round-trip) and a daemon smoke case proving a bad config exits non-zero with a
  field diagnostic.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `logging/config-json`: a new requirement extends the strict dialect to the log
  daemon configuration.
- `logging/log-daemon`: the configuration requirement now demands a
  status-returning parse and a visible startup rejection naming the field.

## Impact

- **Code:** `include/nexigen/logging/log_daemon_config.hpp`,
  `src/logging/log_daemon_config.cpp`, `tools/nexigen-logd/main.cpp`,
  `tests/logging/log_daemon_test.cpp`, and the daemon smoke test.
- **Performance:** none; parsing stays on the cold startup path.
- **Memory:** none.
- **APIs:** additive `parse_log_daemon_config`; `from_json` keeps the nlohmann
  signature but rejects malformed documents. `nexigen-logd` behavior changes
  from "silently run with defaults" to "fail with a field diagnostic".
- **Dependencies:** none.
- **Docs:** Doxygen on the touched header and the tool, plus the daemon config
  section of `docs/articles/logging.md` if it lists the JSON contract.
