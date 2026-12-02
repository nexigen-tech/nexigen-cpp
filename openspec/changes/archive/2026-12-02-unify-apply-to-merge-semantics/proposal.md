# Proposal

## Why

The three `apply_to` settings mappers disagree on contract. `FileLoggerConfig::apply_to`
starts with `out = FileLoggerConfig{}` (full reset, then fills the mapped fields),
while `ConsoleLoggerConfig::apply_to` and `Iceoryx2LoggerConfig::apply_to` merge
over the passed config. The reset is dead code: every caller passes a fresh
config, so it never changes the result. The iceoryx2 merge is load-bearing: the
iceoryx2 policy sets `config.app_id` before `apply_to` and relies on the merge to
preserve it. One uniform "merge" contract removes the inconsistency and lets a
future file policy set `app_name` before `apply_to` exactly as the iceoryx2 policy
sets `app_id`.

## What Changes

- Remove `out = FileLoggerConfig{};` from `FileLoggerConfig::apply_to`, so all
  three mappers fill the fields they map from settings and preserve the rest.

No spec-level behavior change: no caller pre-populates `FileLoggerConfig` before
`apply_to`, so the reset never changed an observable result.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None.

Pure refactor: opts out of specs (`skip_specs: true`).

## Impact

- **Code:** `src/logging/file_logger_config.cpp` (one line removed).
- **Performance/latency/memory:** none.
- **APIs:** none.
- **Dependencies:** none.
