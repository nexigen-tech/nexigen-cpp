# Tasks

## 1. NullLogger diagnostics

- [x] 1.1 Add `flush_diagnostic()` returning empty, `startup_diagnostic()`
      returning empty and `skipped_records()` returning zero to `NullLogger`;
      include `<string_view>` and update Doxygen.
- [x] 1.2 Extend the null logger tests to assert all three zero/empty snapshots.

## 2. Composite aggregates

- [x] 2.1 Add constrained `skipped_records()` (sum), `flush_diagnostic()` and
      `startup_diagnostic()` (first non-empty in pack order) to
      `CompositeLogger`; update Doxygen with the availability and borrow rules.
- [x] 2.2 Extend `SnapshotProbe` with skipped/flush/startup values and hide the
      three methods in `SnapshotlessLogger`.
- [x] 2.3 Add availability probes and static assertions: empty/Null composites
      expose all three, a snapshotless member makes the corresponding aggregate
      unavailable, and the rest of the logger surface still compiles.
- [x] 2.4 Add runtime checks for the skip sum, first-non-empty diagnostics,
      both-set pack order, and the empty/Null zero-or-empty results.

## 3. Documentation

- [x] 3.1 Update the composite/null logger specs and Doxygen for the new
      diagnostic folds and borrowed-view lifetime.

## 4. Integration verification

- [x] 4.1 Build and run Debug/Release with
      `scripts/build.sh build-debug build-release`; run logging/core suites and
      verify 0 failures.
- [x] 4.2 Build and run TSan/ASan
      (`-DNEXIGEN_ENABLE_TSAN=ON` / `-DNEXIGEN_ENABLE_ASAN=ON`); verify 0
      failures.
- [x] 4.3 Run `clang-format` and `clang-tidy` on the changed sources (or
      `scripts/validate.sh`) and verify the gates are clean.
- [x] 4.4 Run `openspec validate --strict complete-composite-diagnostics` and
      verify the change is valid.
- [x] 4.5 Run `graphify update .` after the code changes and verify the graph
      refresh completes.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived specs and the graph output.
