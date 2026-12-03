# Proposal

## Why

`nexigen-chronod` carries dead machinery and duplicated code that add no
behavior: a full `Provider<64>` instantiated only to call one free function, a
private re-implementation of the boot-identity reader that duplicates the
chrono module's own API, and a `fit_window` configuration field that is parsed,
validated and serialized but never consumed by the estimator. Removing them
shrinks the daemon and removes drift risk between duplicated implementations.

## What Changes

- Remove the `Provider<NullSink>` from `nexigen-chronod` and call
  `chrono::sample_utc_offset` directly (the provider was never `prepare`d or
  `acquire`d; its only use was the UTC-offset cold path).
- Replace the local `read_boot_uuid()` + `boot_token_from_uuid()` with
  `chrono::read_boot_identity()`, so the daemon and the module share one
  boot-identity implementation.
- Remove the unused `TimeBaseDaemonConfig::fit_window` field and its
  parse/validate/serialize/test surface.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None. These are dead-code and duplication removals with no spec-level behavior
change (`skip_specs: true`).

## Impact

- `tools/nexigen-chronod/main.cpp` — drops `Provider`/`NullSink`, uses
  `sample_utc_offset` and `read_boot_identity`.
- `include/nexigen/chrono/time_base_daemon_config.hpp`,
  `src/chrono/time_base_daemon_config.cpp` — drop `fit_window`.
- `tests/chrono/time_base_test.cpp` — drop the `fit_window` assertions.

Performance and allocation: no hot path is touched. Startup drops a never-used
64-slot stamper bank; the publish loop behavior is byte-for-byte unchanged.
