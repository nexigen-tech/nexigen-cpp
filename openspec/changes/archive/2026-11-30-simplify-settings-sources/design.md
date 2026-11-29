# Design

## Context

See `proposal.md` — Why. Today every subsystem reads a global file, then a local
file, then environment overrides (`core::settings_io::load_settings_document` for
chrono/metrics/tracing; a private copy in `src/logging/settings.cpp`). Paths are
carried by `core::SettingsPaths{global_file, local_file}`; `app::AppSettingsPaths`
holds four such pairs; the CLI builds them from `--global-settings` (absolute) and
`--local-settings` (relative) and requires at least one.

## Goals / Non-Goals

**Goals:**

- One optional settings file per subsystem; environment remains a field-level
  override channel.
- One vocabulary for all four loaders, one presence flag, one diagnostics source
  name for the file.
- Remove the duplicate load loop in logging.

**Non-Goals:**

- Changing any settings **field** or its validation rules.
- Introducing a schema version or strict completeness (separate change).
- Keeping backward compatibility with the removed flags and JSON keys.

## Decisions

### D1: `SettingsPath` names one file

`core::SettingsPath` carries a single `file` string; an empty value disables the
file source. `AppSettingsPaths` keeps four members (`logging`, `metrics`,
`tracing`, `chrono`), each a `SettingsPath`. JSON keys become per-subsystem
objects with a single `file` member; the legacy `global_file`/`local_file` keys are
ignored by `from_json` (strict-unknown-key handling is a separate change).

### D2: `SettingsSource` keeps `Local`, drops `Global`

The single file is still the local machine's settings file, so the enumerator stays
`Local` with the canonical name `local`; `Environment` and `Computed` keep their
spellings. Dropping `Global` changes the serialized vocabulary, which is why this
is marked breaking. `to_string`/`from_string`/JSON/formatter tables are updated
together.

### D3: Precedence is defaults → file → environment

The loader applies the file once, then environment overrides field by field. The
`*_set` presence flags (`ring_capacity_set`, `max_threads_set`,
`message_capacity_set`, `worker_thread_set`, `worker_cpus_set`) stay: they still
distinguish "explicitly requested" from "default", which `check_capacity` and the
console affinity rule depend on. There is no `global_loaded`; each `Settings` has
one `loaded` flag reporting whether the file existed and parsed.

### D4: CLI takes one optional directory

`-s/--settings <dir>` replaces both old flags. The directory may be absolute or
relative; an empty or missing value is `InvalidArgument`, and the old flags are
rejected as unknown options. `--settings` is optional: without it every file source
is empty, and the run uses defaults plus environment overrides. Fixed file names
stay `logging.json`, `metrics.json`, `tracing.json`, `chrono.json`; a trailing slash
is normalized by `join_path`.

### D5: All four loaders share one loop

`logging` replaces its private load loop with
`core::settings_io::load_settings_document(path, out, merge, apply_env)`, where its
merge callback sets the presence flags and writes the sanitized document. That
deletes the duplicated file-presence/diagnostic/status code and guarantees the four
subsystems report identical status semantics (`SystemError` for an unreadable file,
`InvalidArgument` for any diagnostic, else OK).

### D6: Migration is a clean break

No deprecated aliases. `--global-settings`/`-gs` and `--local-settings`/`-ls` become
unknown options; `SettingsPaths`, `SettingsSource::Global`, `global_loaded`,
`local_loaded`, and the pair JSON keys are removed. Configurations that used two
files must merge the global values into the single file; the suite scripts and
examples are updated in the same change.

## Risks / Trade-offs

- **Loss of a system-wide base layer** -> accepted by the product decision; the
  environment remains available for per-run overrides, and a base layer can return
  later as an explicit feature rather than an implicit second file.
- **Diagnostics vocabulary change** (`global`/`local` -> `local`) -> any consumer
  parsing diagnostic JSON must adapt; covered by the `core/settings-vocabulary`
  delta.
- **Scripts and examples pass the old flags** -> updated in the same change; the
  suite demos are the most visible break.
- **Ordering with the strict-schema change** -> this change lands first; the strict
  schema is then designed against one file per subsystem.
- **Stale `## Purpose` paragraphs** in the affected specs still mention the pair;
  the sync preserves Purpose, so a follow-up docs edit is required.

## Migration Plan

1. Land the core vocabulary and the shared loader; run the four subsystem suites.
2. Switch app/CLI and exec plumbing; update the loader tests.
3. Update examples, scripts and docs.
4. Rollback is a revert: the removed flags/paths are not persisted anywhere, and a
   previously global file can be used as the single file unchanged.

## Open Questions

None. A schema version, strict completeness and unknown-key rejection belong to the
follow-up config-schema change.
