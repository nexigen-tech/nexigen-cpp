# Tasks

Build and test with `-j 64`. No retry masking (`--repeat until-pass`) or lowered thresholds
are allowed. Update Doxygen comments where a touched test helper/header has them.

## 1. Diagnose and fix `nexigen_state_client_tests`

- [x] 1.1 Audit every test function in `tests/exec/state_client_test.cpp` that launches an
  application through `StateClient`/`ExecutionManager` (including `/bin/sh -c 'exec sleep 60'`,
  `/bin/true`, stubborn/termination and reverse-order scripts) and every fixed
  `/tmp/opencode/state_client_*` directory; confirm which paths only remove the directory
  without stopping/reaping launched applications.
- [x] 1.2 Add a per-test RAII run fixture/helper with unique run directories and a bounded
  teardown that stops every started application via `StateClient` `Off`/`ExecutionManager::stop`,
  waits for status/child reaping, and only then removes the directory. Use it in every
  spawning test; preserve coverage/assertions and leave `nexigen_state_client_branch_tests`
  child-free. Add a bounded post-test/loop check that no launched state-client children
  remain.
- [x] 1.3 Run `nexigen_state_client_tests` 20 times in Debug COM and at least 20 times in
  ASan or TSan (quiet host), verify no `/tmp/opencode/state_client_*` directories or detached
  `sleep 60` children remain; record the commands and results. (The 1,000-run loop is in 3.3.)

## 2. Diagnose and fix `can_fault_seed_smoke`

- [x] 2.1 Update `tests/hw/can/can_fault_seed_smoke.sh` to retain raw artifacts on failure
  (e.g. `NEXIGEN_CAN_SEED_KEEP=1` or copying `$root` to a persistent `/tmp/opencode/...` path
  and printing it) while keeping success cleanup. Reproduce the `Error|1|2` sequence
  difference under concurrent load and at least one sanitizer configuration; inspect
  `.mon/.vbus/.rx/.tx/.sender/.sequence` to identify the exact emitting process/moment.
- [x] 2.2 Fix the root cause of the sequence nondeterminism in the script/harness (or minimal
  `tools/nexigen-canvbus` bug if proven): establish a deterministic readiness/active-window
  boundary so both runs produce identical injected `Error`/`Overload` sequences for seed 42
  without dropping injected fault classes; document the contract in the script header and
  close `.scratch/can-fault-seed-determinism/issues/01-fault-seed-sequence-nondeterminism.md`
  with diagnostic evidence.
- [x] 2.3 Run `can_fault_seed_smoke` 20 consecutive times in Debug COM and 20 times in ASan
  or TSan; run full sanitizer `ctest` at least 3 times in ASan and 3 in TSan without a #22
  failure; record commands/results. (The 1,000-run loop is in 3.3.)

## 3. Re-admit and close quarantine

- [x] 3.1 Update the spec delta/requirement and docs: add the `quality/definition-of-done`
  re-admission/empty-table requirement, update `docs/agents/quality-gates.md` (remove stale
  `nexigen_state_client_tests 2026-12-21` example row, state header-only table is valid and
  1,000 clean runs are required before removing a row).
- [x] 3.2 Only after the fixes in 1 and 2 are in place, run the recorded 1,000-consecutive
  clean-run loops on a quiet host for `nexigen_state_client_tests` (Debug COM) and
  `can_fault_seed_smoke` (normal/debug e2e as applicable), verifying zero failures and no
  leaked children/directories; record commands, date, run counts and results in the change
  record. Do not lower the count or use retry helpers.
- [x] 3.3 Remove both data rows from `cmake/quarantine.tsv` (leave the four-column header),
  in the same change as the fixes. Verify `python3 cmake/check_flake_policy.py --root .` and
  `--self-test` pass, `Quarantine.cmake` generates an empty ignore list with
  `NEXIGEN_RUN_QUARANTINE=OFF/ON`, and `scripts/run-flake-report.sh` still handles the
  header-only table and fixed sample. Re-run `nexigen_state_client_tests` and
  `can_fault_seed_smoke` normally (no quarantine) in Debug/Release/TSan/ASan with `-j 64`
  and verify they pass.
- [x] 3.4 Update `TODO.md` P3-42 to `[x]` with the outcome (both tests fixed, 1,000 clean
  runs each, empty quarantine table, flake policy/rate ceiling remains), update
  `CHANGELOG.md` with the entry, and check the `.scratch` issue is resolved. Run
  `check_traceability.py`, `check_architecture_docs.py --root .`,
  `check_ratchet.py`, `check_vocabulary.py`, and `scripts/run-quality-gates.sh`; all green.
- [x] 3.5 Run `openspec validate p3-42-quarantine-readmission --strict`, `graphify update .`,
  and inspect `git diff --name-status` for only the planned test/harness/quarantine/spec/doc
  files. After archiving this change (and the separate `fix-todo-exec-followup-note` if
  archived first), run `python3 cmake/check_architecture_docs.py --root . --write`, verify
  the generated facts reflect the new requirement/scenario and archived-change counts
  (`requirements 1496 -> 1497`, `scenarios 4259 -> 4261`, one archive directory per archived
  change) and check mode plus a second `--write` are clean; then `openspec archive
  p3-42-quarantine-readmission` if not already done.

## Workflow follow-up

- Keep this change separate from `fix-todo-exec-followup-note` (docs-only TODO sentence);
  apply that change first if both are in flight so this change sees the corrected follow-up
  note, then run this change's fixes, 1,000-run evidence and quarantine removal together.
- After both changes are archived, `quality/traceability.tsv` and generated facts should
  remain valid with no active OpenSpec changes; the only quarantine behavior left is the
  no-retry/expired-date/flake-rate policy.
