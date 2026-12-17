# Proposal

## Why

`cmake/quarantine.tsv` still ignores two tests until 2027-03-31, and P3-42 requires closing
both entries before their deadline by fixing the causes and removing the rows in the same
change:

- **`nexigen_state_client_tests` (`exec-team`)** — the end-to-end state-client test launches
  `/bin/sh -c 'exec sleep 60'` and `/bin/true` applications through `StateClient` /
  `ExecutionManager`, uses fixed shared `/tmp/opencode/state_client_*` directories and calls
  `remove_test_dir()` at the end of each function without stopping/reaping the launched
  applications. A 1000-run loop therefore leaks detached supervisor/child processes
  (`sleep 60`) instead of completing cleanly, and a fixed run directory can collide with a
  concurrent or previous run. The branch-focused `nexigen_state_client_branch_tests` test
  already avoids real child processes and is not quarantined.
- **`can_fault_seed_smoke` (`hw-team`)** — the virtual-bus e2e script runs two scenarios with
  the same seed and diffs the monitor's `Error`/`Overload` sequence, but a run under load
  produced one extra/missing `Error|1|2` record (`bit_error` on channel 2). The current script
  waits for logs, `BusIdle` and fault quiescence, yet the startup/observation boundary and
  failure diagnostics are not strong enough to prove the sequence deterministic;
  `.scratch/can-fault-seed-determinism/issues/01-fault-seed-sequence-nondeterminism.md` stays
  open, and a failure removes the raw `.mon/.vbus/.rx/.tx` artifacts before diagnosis.

Leaving either row in `cmake/quarantine.tsv` keeps normal CI skipping a test, hides a real
process-leak/determinism defect and risks an expired-quarantine failure at the 2027-03-31
deadline. The repository policy (`quality/definition-of-done`) allows re-admission only after
a root-cause fix and 1,000 consecutive clean runs; it also does not yet state that empty
quarantine table is valid.

## What Changes

- **Fix `nexigen_state_client_tests` teardown.** Introduce a per-test RAII run fixture/helper
  in `tests/exec/state_client_test.cpp`: unique per-process/per-test run directories instead
  of fixed `/tmp/opencode/state_client_*` paths; stop every application launched through the
  `StateClient`/`ExecutionManager` before removing its directory; wait (bounded) until the
  supervisor/child status is no longer running/reaped; run cleanup even when assertions fail;
  and add a teardown check/verification that no detached `sleep 60` children from this test
  remain. Keep the branch test child-free and unchanged.
- **Make `can_fault_seed_smoke` deterministic and diagnosable.** Retain raw artifacts on
  failure (e.g. `KEEP_ON_FAIL`/copying `$root` and printing the path) and reproduce under
  load/sanitizers; identify the source of the extra/missing `Error|1|2` record; fix the
  readiness/observation-boundary/root cause in the harness (including any `canvbus`/script
  startup or teardown race) rather than retrying or masking injected faults; codify the
  deterministic active-window contract in the script and close the open `.scratch` issue.
  Keep the two-run strict sequence diff (or a documented active-window extraction contract
  with equal sequences).
- **Remove both quarantine rows in the same change** after each test has completed 1,000
  consecutive clean runs on a quiet host (record the loop commands/counts in the change, plus
  the required 20-run Debug + sanitizer smoke). Leave `cmake/quarantine.tsv` with its header
  only; verify `check_flake_policy.py`, `Quarantine.cmake` and `scripts/run-flake-report.sh`
  accept the empty table. Update `docs/agents/quality-gates.md`'s stale example row and
  re-admission wording to reflect zero quarantined tests.
- **Close P3-42 and record the policy.** Update `quality/definition-of-done` with the
  re-admission/empty-table contract via a delta spec, mark P3-42 `[x]` in `TODO.md` with the
  outcome, add the `CHANGELOG.md` entry, and refresh generated architecture facts after
  archiving (`scenarios` +2, `requirements` +1, `archived_changes` +1 per archived change;
  measure/verify with `check_architecture_docs.py --write`).

No production runtime behavior or public API changes are intended; only test harnesses,
scripts, quarantine metadata, docs/specs and changelog are touched (a tool fix is allowed only
if diagnosis proves a real `canvbus` race and is covered by the focused e2e test).

## Capabilities

### Modified Capabilities

- `quality/definition-of-done`: re-admission of a quarantined test requires a root-cause fix
  and 1,000 consecutive clean runs recorded in the change, the row is removed in that change,
  and an empty quarantine table (header only) is valid and ignores no tests.

## Impact

- **Files:** `tests/exec/state_client_test.cpp`, `tests/hw/can/can_fault_seed_smoke.sh`,
  `tools/nexigen-canmon/main.cpp` (diagnosed fix: flush each JSON record so logger/sanitizer
  writes cannot split it; no `canvbus` behavior change),
  `cmake/quarantine.tsv`, `quality/definition-of-done` delta/main spec,
  `docs/agents/quality-gates.md`, `TODO.md`, `CHANGELOG.md`,
  `.scratch/can-fault-seed-determinism/issues/01-fault-seed-sequence-nondeterminism.md`,
  `tests/CMakeLists.txt` only if teardown/fixture wiring needs it; generated facts regions
  after archive.
- **Gates:** `nexigen_state_client_tests` and `can_fault_seed_smoke` must pass normally (not
  skipped by quarantine) in Debug, Release, TSan and ASan with `-j 64`;
  `cmake/check_flake_policy.py --self-test` and root check, `check_traceability.py`,
  `check_architecture_docs.py`, `run-quality-gates.sh`, and `openspec validate
  p3-42-quarantine-readmission --strict`.
- **Performance / latency / memory:** none; tests/quarantine only. No retry masking or
  `until-pass` is introduced.
- **Risk:** a 1,000-run loop is slow on a loaded host; run it on a quiet host per the policy,
  parallelize with existing test serialization where safe, and record evidence rather than
  lowering the count. A `can_fault_seed_smoke` fix must not filter out genuinely injected
  fault classes (`Error`/`Overload`) or weaken the determinism claim.
