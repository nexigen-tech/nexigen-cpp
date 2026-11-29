# Design

## Context

See `proposal.md` — Why. `LogDaemonConfig::from_json`
(`src/logging/log_daemon_config.cpp:38`) is the last tolerant logger config:
`core::detail::read_string`/`read_unsigned` ignore wrong types, an unknown
`min_log_level_storage` keeps the default, and `tools/nexigen-logd/main.cpp:129`
ignores the void result. `logging/config-json` currently covers the three sink
configs and their nested types.

## Goals / Non-Goals

**Goals:**

- One strict document-level parse for `LogDaemonConfig`, consistent with the sink
  configs.
- Startup rejection that names the offending field, instead of silent defaults.
- Reuse the existing shared JSON helpers; no new dialect.
- Keep the daemon config JSON shape and `to_string` unchanged.

**Non-Goals:**

- Changing the daemon's runtime behavior, rotation, or log-frame contract.
- Making `LoggerOptions` or the settings-override layer strict (they stay
  best-effort by design).
- Adding a new diagnostic type.

## Decisions

### D1: Strict document-level semantics

`LogDaemonConfig::from_json` builds into a local copy and assigns only when every
known field validates; a rejected field rejects the document, unknown keys and
non-object documents are ignored. This mirrors `logging/config-json` for the
sink configs.

*Alternative rejected:* keeping tolerance and only validating semantics — a typo
in `max_archive_files` would still be invisible.

### D2: A status-returning entry point carries the reason

A `void from_json` has no error channel, and the daemon must print why startup
failed. Add:

```cpp
core::Status parse_log_daemon_config(const nlohmann::json& j, LogDaemonConfig& out,
                                     core::SettingsDiagnostic* why = nullptr) noexcept;
```

`why` (when non-null) receives `{SettingsSource::Local, field, message}` — the
config file is the local source, and the existing diagnostic vocabulary already
provides `to_string`, JSON and the formatter. `from_json` becomes a thin wrapper
that discards the status, keeping the nlohmann signature.

*Alternative rejected:* a new `LogDaemonConfigError` type — duplicates the
diagnostic vocabulary for one caller.

### D3: Reuse the shared JSON helpers

The parser uses `logging::detail::read_optional_level`,
`read_optional_worker` (or `core::parse_thread_spec_json`),
`core::detail::read_optional_string`/`read_optional_unsigned` and
`core::parse_cpu_set_json`. No new parsing rules or copies.

### D4: The tool fails fast with the field name

`load_config` returns a status plus the optional diagnostic; `main` prints
`nexigen-logd: <field>: <message>` to stderr and exits 1 before any node,
subscriber, or thread is created. A syntactically invalid document reports
`nexigen-logd: malformed JSON at <path>`. Valid documents and semantic checks
(empty service name, relative log directory) keep their current behavior.

### D5: Tests cover the parser and the process boundary

Unit cases in `tests/logging/log_daemon_test.cpp` pin the strict behavior
(wrong-typed scalar, unknown storage level, malformed `bg_cpu_affinity`,
malformed `main_thread`, unknown keys, valid round-trip). A forked-daemon case
writes a config with a bad field, waits for exit, and asserts status 1 plus the
field name on stderr — the same pattern as the existing
`test_real_daemon_rejects_unknown_version`.

## Risks / Trade-offs

- **Previously tolerated files now fail** -> intended: the daemon is
  configuration, not a best-effort settings layer. The diagnostic names the
  field so the fix is obvious.
- **Diagnostic source naming** -> `SettingsSource::Local` is reused for the
  config file; no new enum value.
- **Forked test timing** -> reuse the existing wait/cleanup helpers in the test
  translation unit.

## Migration Plan

1. Add the parser and the `from_json` wrapper; run the daemon unit suite.
2. Switch the tool to the status-returning parser; add the forked rejection case.
3. Full matrix; rollback is a revert (no persisted state).

## Open Questions

None.
