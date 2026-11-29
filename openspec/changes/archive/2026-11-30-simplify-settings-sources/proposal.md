# Proposal

## Why

The settings model carries two file layers (global + local) for every subsystem,
and that layering is the source of several asymmetries and bugs:

- `logging`'s console mapping applies `worker_thread` only when the key was present
  while the file mapping applies it unconditionally, so one config yields different
  worker placement per logger;
- legacy `core_mask` / `flush_cpu_affinity` and the canonical `worker_thread`
  compete inside one source, and the environment affinity variable does not set the
  presence flags the console path checks;
- `NEXIGEN_LOG_OVERFLOW_POLICY` is still documented although the field was removed;
- the CLI encodes a system/run split (`--global-settings` absolute,
  `--local-settings` relative) that costs vocabulary (`SettingsPaths`,
  `SettingsSource::Global`, `global_loaded`, four pairs) and buys nothing for the
  common HIL case where one run has one configuration.

A single optional settings file per subsystem plus field-level environment
overrides removes the layer puzzle while keeping environment tuning for bench work.

## What Changes

- Replace the global/local pair with **one optional settings file per subsystem**
  (`core::SettingsPath`), read by every loader.
- Precedence becomes **defaults < settings file < environment**, field by field.
- CLI: `-s/--settings <dir>` replaces `-gs/--global-settings` and
  `-ls/--local-settings`; the directory may be absolute or relative and is
  **optional** (absent means defaults plus environment).
- `SettingsSource` drops `Global`; diagnostics name `local`, `environment`, or
  `computed`. Every subsystem's `Settings` reports a single `loaded` flag.
- `logging` switches to the shared `core::settings_io::load_settings_document`
  instead of its private copy of the load loop.
- **BREAKING**: the old flags, `CommandLineOptions::global_settings_dir` /
  `local_settings_dir`, `SettingsPaths`, `SettingsSource::Global`,
  `global_loaded`/`local_loaded`, and the `global_file`/`local_file` JSON keys are
  removed with no compatibility aliases.
- Docs, examples, and the suite runner scripts switch to `--settings` and a single
  file per subsystem.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `core/settings-vocabulary`: single `SettingsPath`; `SettingsSource` without
  `Global`.
- `app/settings`: four single settings locations instead of four pairs.
- `app/command-line`: one optional `--settings` directory; fixed file names.
- `logging/logging-settings`: single-file source, file-then-environment precedence,
  environment list corrected, single-file example.
- `chrono/chrono-settings`: same source/precedence model; kind and sink wording.
- `metrics/metrics-settings`: same source/precedence model; sink and worker wording.
- `tracing/tracing-settings`: same source/precedence model; sink and worker wording.

## Impact

- **Code:** `core/settings_paths.hpp`, `core/settings_source.hpp`,
  `core/settings_io.hpp`; `app/app_settings_paths.{hpp,cpp}`, `app/command_line.{hpp,cpp}`,
  `src/app/app_settings.cpp`; `src/logging/settings.cpp` (switch to the shared
  loader), `src/chrono/settings.cpp`, `src/metrics/metrics_settings.cpp`,
  `src/tracing/tracing_settings.cpp`; `src/exec/execution_manager*.cpp`;
  `tests/{core,app,logging,chrono,exec}/*`; examples and suite scripts.
- **Performance:** no hot-path change. Loading, validation and diagnostics stay
  cold path; steady-state logging keeps zero allocation and the existing latency
  gates.
- **Memory:** `SettingsPaths` loses one string per subsystem; nothing else changes.
- **APIs:** breaking removal of the second source, the old CLI flags, the pair
  struct, the `Global` enumerator, and the two loaded flags. Diagnostics serialized
  as `global` are no longer produced.
- **Docs:** `docs/architecture.md`, `docs/runner-suite.md`, `docs/articles/logging.md`,
  example scripts and settings samples. The `## Purpose` lines of the affected
  capabilities still describe the removed pair; they are preserved by the sync and
  must be revised in a follow-up docs edit.
