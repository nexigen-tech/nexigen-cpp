# Proposal

## Why

The async loggers expose `flush_diagnostic()`, `startup_diagnostic()` and
`skipped_records()`, but the composition surface has fallen behind:

- `CompositeLogger::flush()` returns the first member failure without exposing
  which member/reason failed;
- `CompositeLogger` does not aggregate member skip counts;
- `CompositeLogger` cannot answer a startup diagnostic;
- `NullLogger` has `dropped()`/`pending()` zero snapshots but no zero
  flush/startup/skipped diagnostics, so it cannot participate in the new folds.

A caller using the generic logger surface cannot treat the composite and async
loggers uniformly.

## What Changes

- `NullLogger` gains empty/zero diagnostic snapshots:
  - `flush_diagnostic()` -> empty;
  - `startup_diagnostic()` -> empty;
  - `skipped_records()` -> 0.
- `CompositeLogger` gains constrained aggregates:
  - `skipped_records()` — sum over members;
  - `flush_diagnostic()` — first non-empty member diagnostic in pack order;
  - `startup_diagnostic()` — first non-empty member diagnostic in pack order.
  Empty composite and `CompositeLogger<NullLogger>` return zero/empty. A member
  without the snapshot keeps the rest of the logger surface but makes that
  aggregate method unavailable at compile time.
- Add composite/null diagnostic tests and static-availability probes.
- Update the composite/null specs and Doxygen; no async logger change.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `logging/composite-logger`: aggregate skipped records and first-failure
  diagnostics.
- `logging/null-logger`: zero/empty diagnostic snapshots.

## Impact

- **Code:** `include/nexigen/logging/composite_logger.hpp`,
  `include/nexigen/logging/null_logger.hpp`, and
  `tests/logging/composite_logger_test.cpp` / null tests.
- **Performance:** cold diagnostics only. `NullLogger` remains stateless; the
  composite folds are `const noexcept` snapshots over its members. No producer
  or worker change.
- **Memory/allocation:** none; the composite stores no new member state. The
  diagnostics are returned as sums or borrowed `string_view`s.
- **APIs:** additive methods; constrained availability matches the existing
  `dropped()`/`pending()` pattern.
- **Dependencies:** none.
- **Docs:** Doxygen and the composite/null logger specs.

## Non-Goals

- Changing `dropped()`/`pending()` semantics.
- Adding per-member diagnostic history or a new diagnostic type.
- Changing async logger flush/startup/skip behavior.
- Changing the `Logger` concept itself.
