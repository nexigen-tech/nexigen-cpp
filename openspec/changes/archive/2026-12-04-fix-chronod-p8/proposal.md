# Proposal

## Why

Two consistency and robustness cleanups close out the `nexigen::chrono` audit:
`TimeSyncStatus` is the only enum in the module whose wire names are PascalCase
instead of snake_case, and `ConsoleSink::from_json` truncates an out-of-range
descriptor instead of rejecting it. Neither changes a documented contract.

## What Changes

- `TimeSyncStatus` wire names become snake_case (`ok`, `stepped`,
  `going_backwards`, `rate_exceeded`), matching every other chrono enum; the
  `to_string` doc and the one test asserting the old spelling are updated.
- `ConsoleSink::from_json` rejects an `fd` outside the `int` range instead of
  truncating through `static_cast<int>`.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None. These are consistency and robustness cleanups with no spec-level behavior
change (`skip_specs: true`).

## Impact

- `include/nexigen/chrono/time_sync_status.hpp` — snake_case vocabulary.
- `src/chrono/console_sink.cpp` — ranged `fd` deserialization.
- `tests/chrono/chrono_test.cpp` — updated status-spelling assertion.

Performance and allocation: none; both paths are cold-path diagnostics.
