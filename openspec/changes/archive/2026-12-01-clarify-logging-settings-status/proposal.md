# Proposal

## Why

The logging settings loader is already best-effort, but its status is used as a
permission gate:

- `exec` applies worker affinity, maximum file size and anti-spam only when
  `settings.loaded` is true, so environment-only `NEXIGEN_LOG_*` values are
  silently ignored when no `logging.json` exists;
- the suite resets every valid field as soon as one diagnostic is recorded;
- `exec` rebuilds `FileLoggerConfig` by hand instead of using `apply_to`, and
  synthesizes a file throttle from `spam_protection`;
- one invalid `spam_protection` subfield discards its valid siblings;
- app and suite operators see only an error code, not the recorded diagnostics.

The result is that valid configuration can be lost, environment overrides can be
invisible, and a single bad field can discard an otherwise correct file.

## What Changes

- Define `Settings::loaded` as file-presence only. Consumers that initialize a
  logger from merged settings SHALL use the populated options even when the load
  status is a failure, and SHALL surface the diagnostics.
- Add the `Settings::max_file_size_set` presence flag so a consumer can
  distinguish "no source supplied a size limit" from the `LoggerOptions`
  default. This preserves the execution_manager's unlimited default while
  honoring file and environment values.
- Make `spam_protection` merge per field: a valid quota survives an invalid
  `bypass_min_level` and vice versa.
- Route execution_manager logging through the shared `apply_to` mapping, with a
  small testable config builder; remove the `loaded` gates and the synthesized
  file throttle; apply `worker_poll_interval_us` and `spam_protection`.
- Keep valid settings after a diagnostic, emit one warning per diagnostic in the
  suite, and print every recorded subsystem diagnostic before the app returns a
  settings failure. The app's fail-fast policy is unchanged.
- Update the logging settings, execution_manager and app runtime specifications,
  the logging article, and the affected tests.

**BREAKING** (ABI/layout): `logging::Settings` gains one cold-path boolean
(`max_file_size_set`). The struct is configuration/diagnostic data, never used on
a producer or worker hot path.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `logging/logging-settings`: best-effort status versus `loaded`, per-field
  anti-spam merge, explicit maximum-file-size presence, and complete presence-flag
  serialization.
- `exec/logging`: merged settings and environment-only values apply, shared
  mapping replaces the hand-written config and throttle synthesis, and invalid
  fields keep valid siblings.
- `app/runtime`: settings-loading failures report their recorded diagnostics
  before returning.

## Impact

- **Code:** `include/nexigen/logging/settings.hpp`,
  `src/logging/settings.cpp`, `src/exec/execution_manager_logging.cpp`,
  `include/nexigen/exec/control/execution_manager_logging.hpp`,
  `src/exec/suite_supervisor.cpp`, `include/nexigen/app/app.hpp`, and the
  logging/exec/app tests.
- **Performance:** cold path only. Producer/worker instructions, ring sizing and
  flush behavior are untouched; no new hot-path allocation or synchronization.
  `Settings` grows by one `bool` (likely absorbed by padding); the execution
  manager mapper copies existing strings during initialization.
- **Latency/throughput:** no change to the measured 10 ns producer path or the
  file throughput path; latency and throughput gates remain as they are.
- **Dependencies:** none.
- **Docs:** `docs/articles/logging.md` presence flags, `loaded` semantics and the
  anti-spam mapping; Doxygen on the touched settings and execution-manager
  surfaces.

## Non-Goals

- Changing `load_logging_settings` status codes: `InvalidArgument` for field
  diagnostics and `SystemError` for an unreadable supplied file stay.
- Changing the app's fail-fast policy or the execution_manager's best-effort
  policy.
- Resolving the `FileLoggerConfig::max_file_size_bytes = 0` versus
  `LoggerOptions = 100 MiB` default mismatch.
- Flush control-plane latency, error attribution or throughput batching.
- Loading environment overrides in the `App::create` path that has no settings
  directory at all; this change covers consumers that load logging settings.
