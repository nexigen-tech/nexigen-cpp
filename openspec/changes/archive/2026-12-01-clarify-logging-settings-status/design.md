# Design

## Context

See `proposal.md` - Why. The concrete gaps are:

- `execution_manager_logging.cpp` gates worker affinity, maximum file size and
  anti-spam on `settings.loaded`, so environment-only values never reach the
  logger when no `logging.json` exists.
- `suite_supervisor.cpp` replaces the whole `Settings` with defaults when the
  loader returns any diagnostic, discarding valid fields.
- `exec` builds `FileLoggerConfig` by hand, bypasses `apply_to`, ignores
  `worker_poll_interval_us`, and turns `spam_protection` into a file throttle.
- `sanitize_spam_protection_field` keeps the nested object only when every
  subfield is valid.
- The app prints only the aggregate error code; the settings diagnostics are
  populated but unused.

`apply_to` already produces the shared mapping. The change is about how its
result and the loader diagnostics are consumed; the producer and worker paths do
not change.

## Goals / Non-Goals

**Goals:**

- Make `loaded` a file-presence diagnostic only.
- Keep every valid field after a diagnostic and surface the rest.
- Preserve the execution_manager's unlimited default while honoring explicit
  file and environment size limits.
- Use one settings-to-config mapping for app and execution_manager.
- Keep the app fail-fast policy and the execution_manager best-effort policy.

**Non-Goals:**

- Changing loader status codes or making diagnostics fatal/non-fatal globally.
- Changing the `FileLoggerConfig`/`LoggerOptions` maximum-size defaults.
- Loading environment overrides in the app path that has no settings directory.
- Hot-path work, flush control plane, or throughput behavior.

## Decisions

### D1: `loaded` is observability, not permission

The loader keeps `loaded` as "the settings file existed and was read". It keeps
returning `InvalidArgument` when any diagnostic was recorded and `SystemError`
when a supplied file cannot be read. Consumers that initialize a logger from
merged settings use `settings.options` regardless of the status and log
`settings.diagnostics`; they do not reset the structure and do not branch on
`loaded`.

Alternative considered: make the loader return OK despite field diagnostics.
Rejected because callers rely on the status to print a warning and because the
logging-settings spec already defines the three-state result.

### D2: `max_file_size_set` distinguishes absent from default

`Settings` gains:

```cpp
bool max_file_size_set{false};
```

It is set only when a source supplies a valid `max_file_size_bytes`, including
an explicit `0`. `sanitize_unsigned_field` and `apply_u64_env` gain an optional
presence-flag pointer; the existing capacity flags keep their current behavior.
`Settings::to_string()` and `to_json()` name every presence flag, including
`worker_thread_set` and `worker_cpus_set`, which the current rendering omits.

The execution_manager maps `max_file_size_bytes` from settings and then applies:

```cpp
if (!settings.max_file_size_set) {
    config.max_file_size_bytes = 0; // execution_manager keeps its unlimited default
}
```

This is why a new flag is needed instead of comparing against the
`LoggerOptions` default: an explicit `100 MiB` would be indistinguishable from an
absent value. The flag also lets environment-only size limits reach the
execution_manager.

No concurrency is involved: `Settings` is cold-path configuration data, the flag
is a plain `bool`, and no `alignas`/memory-order changes are needed. The struct
grows by one byte and is not used on the producer or worker hot path.

### D3: One execution_manager config mapper

Add a testable cold-path helper:

```cpp
[[nodiscard]] core::Status
make_execution_manager_logger_config(const logging::Settings& settings,
                                     std::string_view primary_dir,
                                     std::string_view execution_manager_name,
                                     core::LogLevel level,
                                     const core::ThreadSpec& logger_thread,
                                     logging::FileLoggerConfig& out) noexcept;
```

Implementation order:

1. Copy `settings` and replace `log_root_directory` with `primary_dir`; `apply_to`
   validates the root directory, and the execution_manager owns that path anyway.
2. `apply_to(normalized, out)` maps level, worker spec, poll interval,
   maximum size and `spam_protection`.
3. Override `app_name` (manifest name or `nexigen-exec`), `base_dir`,
   `file_name` (`execution_manager.jsonl`), `rotation.kind = None`, and
   `initial_level = level`.
4. Override `worker_thread` with the already-resolved execution_manager spec
   (manifest request first, merged worker spec second).
5. Clear `max_file_size_bytes` when `max_file_size_set` is false.
6. Leave `throttle` at its default disabled state; `apply_to` resets the config
   and never synthesizes it.

`start_logger` then constructs the logger from that config. The helper is the
single mapping surface tests can inspect; the private `start_logger` keeps path
creation, writer readiness and fallback behavior.

Alternative considered: keep the hand-written fields and only remove the
`loaded` checks. Rejected because it keeps a second mapping that drifts from
`apply_to` (poll interval, anti-spam, future fields).

### D4: Resolve the worker spec from the merged structure

`resolve_logger_thread` becomes:

```cpp
core::ThreadSpec resolved = has_thread_request(requested)
                                ? requested
                                : settings.options.worker_thread;
```

The merged `worker_thread` already carries canonical attributes and legacy
`flush_cpu_affinity`/`core_mask` CPUs, and its default is empty. This removes the
`loaded` gate without special-casing legacy fields. A malformed source spec has
already been rejected by the loader and left at its previous value.

### D5: Diagnostics are surfaced, fields are kept

- `suite_supervisor::init_suite_logging` no longer resets `log_settings` on a
  failed status. It emits one warning per diagnostic (or one fallback warning
  when the status is a failure with an empty list), then computes the level as
  `manifest.log_level.value_or(log_settings.options.initial_log_level)`.
- `App::load_or_default_settings` prints every non-empty subsystem diagnostic
  (logging, metrics, tracing, chrono) to standard error before returning the
  loader failure. It still does not initialize; the fail-fast contract in
  `app/application` is unchanged.
- `sanitize_spam_protection_field` always writes the accepted subfields into the
  cleaned document; the `valid` short-circuit is removed. Each helper records
  its own diagnostic and writes only accepted values.

### D6: Tests

- `settings_test`: file/env/absent/invalid/zero `max_file_size_set`; partial
  `spam_protection`; every presence flag in `to_string()`/`to_json()`.
- `execution_manager_logging_test`: empty settings path applies environment
  level/affinity/size; `make_execution_manager_logger_config` carries level,
  worker, poll interval, anti-spam, app/path/file/rotation; no synthesized
  throttle; absent size -> `0`, explicit size/zero -> applied.
- `app_runtime_test`: an invalid logging field makes `App::create` fail while
  stderr contains the diagnostic field name.
- Existing logging/exec/app suites remain green.

## Risks / Trade-offs

- **`Settings` layout changes** -> cold-path ABI break; all consumers are rebuilt
  together, and the struct has no `from_json` or persisted compatibility layer.
- **Execution_manager behavior changes** -> poll interval and anti-spam are now
  applied, and the synthesized throttle disappears. This is the intended
  alignment with `apply_to`; tests pin the new mapping and the article is
  updated.
- **Printing every diagnostic can be verbose** -> the diagnostic count is
  bounded by the known field set per loaded document; each is printed once on a
  cold failure path.
- **App no-settings path still bypasses environment loading** -> documented
  non-goal; it is a separate app-settings change, not a logging status rule.
- **A manually constructed `Settings` with an invalid root directory** -> the
  mapping helper replaces the root with the execution_manager path before
  `apply_to`, so a path the consumer owns cannot reject the mapping.

## Migration Plan

1. Add the presence flag and per-field anti-spam merge with loader tests.
2. Add the execution_manager mapping helper, remove the `loaded` gates, and
   align the suite level/warnings.
3. Print app diagnostics on settings failure.
4. Update specs/docs and run the full matrix.

Rollback is a revert; no file format, ring layout or hot-path contract changes.

## Open Questions

None.
