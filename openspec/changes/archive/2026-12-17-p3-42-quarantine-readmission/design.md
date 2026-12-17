# Design

## Context

See `proposal.md`. Facts measured at the start of this change (2026-12-16, clean tree at
`d51989a`):

- `cmake/quarantine.tsv` has exactly two data rows, both deadline `2027-03-31`:
  `can_fault_seed_smoke` (`hw-team`, CAN seed e2e sequence comparison flake once on 2026-12-13)
  and `nexigen_state_client_tests` (`exec-team`, state-client teardown flake and a
  2026-12-13 1000-run loop that leaked detached child processes).
- `cmake/Quarantine.cmake` reads the table into `CTEST_CUSTOM_TESTS_IGNORE`; with
  `NEXIGEN_RUN_QUARANTINE=ON` it executes the set; with an empty table it ignores none.
  `cmake/check_flake_policy.py` only requires the header, dates, owners and reasons; an empty
  table with the header passes. `scripts/run-flake-report.sh` builds its test list from a
  fixed sample plus quarantine rows, so it works with an empty quarantine table.
- `tests/exec/state_client_test.cpp` (COM-gated, linked `nexigen_state_client nexigen_com
  nexigen_sm`, CTest TIMEOUT 600) runs 17 test functions. Several launch real applications
  through `StateClient`/`ExecutionManager` (`/bin/sh -c 'exec sleep 60'`, `/bin/true`,
  `/bin/sh -c "trap '' TERM; exec sleep 60"`, `trap ... while :; do sleep 0.05; done`), use
  hard-coded run directories `/tmp/opencode/state_client_*`, and call `remove_test_dir()` at
  the end of each function without stopping all launched applications first. The branch test
  `state_client_branch_test.cpp` already uses deterministic handlers and no child processes.
- `tests/hw/can/can_fault_seed_smoke.sh` starts `nexigen-canvbus --seed 42 --inject-errors
  --inject-overload --inject-warning --inject-passive --inject-bus-off`, `canrx`, `cantx`,
  `canmon` and `can_test_sender`; it waits for `tracing started`, the monitor's first
  `BusIdle` and fault quiescence, runs the scenario twice, extracts `Error`/`Overload` lines
  into `*.sequence`, and diffs them. On failure it deletes `$root` via EXIT trap. The open
  issue `.scratch/can-fault-seed-determinism/issues/01-fault-seed-sequence-nondeterminism.md`
  records an observed extra `Error|1|2` (bit-error flag 1, channel 2) under load and proposes
  retaining raw artifacts, locating the emitting moment, choosing/fixing the strict or
  active-window contract, and then proving it on repeated runs. (The resolved TSan timeout
  issue already scaled the script timeout via `nexigen_set_script_test_timeout`.)
- `quality/definition-of-done/spec.md` has the quarantine/retry requirement with scenarios
  for retry masking, expired rows and the flake-rate ceiling, but does not yet state the
  1,000-run re-admission rule or that a header-only quarantine table is valid. Current facts:
  modules 19, headers 612 (567/45), `source_cpp` 247, capabilities 196, requirements 1496,
  scenarios 4259, ADRs 45, archived_changes 310; no concurrent/atomic code is touched.
- `.scratch` also holds `can-tsan-fault-seed-flake` as resolved; the open determinism issue is
  the one to close here. `docs/agents/quality-gates.md` has a stale quarantine example row
  (`nexigen_state_client_tests exec-team 2026-12-21`).

## Goals / Non-Goals

**Goals:**

- Eliminate the state-client teardown/leak root cause: every test stops/reaps its launched
  applications in a bounded, RAII-safe way, uses unique run directories, and leaves no
  detached children or directories.
- Eliminate the `can_fault_seed_smoke` nondeterminism root cause: raw artifacts retained on
  failure, deterministic readiness/observation/teardown boundary fixed and documented, two
  runs produce identical expected sequences, and the open `.scratch` issue is resolved.
- Remove both rows from `cmake/quarantine.tsv` in the same change only after each fixed test
  has 1,000 consecutive clean runs on a quiet host (plus 20-run Debug/sanitizer smoke),
  leaving a valid header-only table.
- Formalize the re-admission and empty-table rules in `quality/definition-of-done`, update
  docs/TODO/CHANGELOG and refresh facts after archive.

**Non-Goals:**

- No retry/rerun masking (`--repeat until-pass` remains forbidden), no raising the
  `flake.rate` ceiling, no lowering coverage/ratchet floors.
- No production behavior or public API change unless diagnosis proves a real `canvbus`/
  harness race; any such fix stays minimal and covered by `can_fault_seed_smoke`.
- No change to the five latency scenarios, the can line-up tools' CLI, or
  `nexigen_state_client_branch_tests`; no broad rewrite of the state client.
- Do not touch P3-42's unrelated neighboring TODO items or the P3-40/latency artifacts.

## Decisions

### D1. State-client teardown: RAII `TestRun` fixture with unique dirs and full stop/reap

In `tests/exec/state_client_test.cpp` replace the per-test fixed directory pattern with a
small RAII fixture/helper (for example `StateClientTestRun`):
- allocate a unique run directory per test invocation (mkdtemp/pid+test-name under
  `/tmp/opencode`), never fixed `/tmp/opencode/state_client_*` names, so concurrent or
  repeated runs cannot collide;
- hold the manifest/registry/manager/identity and an explicit list/closure of every started
  application identity or Function Group; in `teardown()` (destructor, so assertion failures
  still clean up) stop all still-running apps via the same `StateClient` `Off` transition or
  `ExecutionManager::stop(instance_dir, grace)`, wait with a bounded timeout until the
  manager no longer reports them running and the supervisor/child has been reaped, then
  remove the unique run directory; never remove a directory while a live child owns files;
- update every test that launches `/bin/sh -c 'exec sleep 60'` or `/bin/true` to use the
  fixture and stop its apps (including `test_state_client`, `test_run_confirmation`,
  `test_state_transitions`, `test_dependency_order`, `test_readiness_dependency`,
  `test_termination_timeout`, `test_transition_cancellation`, `test_reverse_termination_order`,
  `test_request_ids`, `test_update_state`, `test_instance_directory_uses_manifest_instance`,
  and any other spawning test); handler-only tests stay child-free;
- add a bounded teardown assertion/check (and a loop helper/verification command) that after
  the suite exits no descendant `sleep 60`/state-client child remains; keep CTest timeout and
  COM gating unchanged unless a needed timeout correction is measured.

Acceptance: 1,000 consecutive clean runs of `nexigen_state_client_tests` on a quiet host
(Debug COM; plus 20-run ASan/TSan smoke), no leaked children/processes, no leftover
`/tmp/opencode/state_client_*` directories, and `nexigen_state_client_branch_tests` stays
green.

### D2. `can_fault_seed_smoke`: diagnose with retained artifacts, fix the boundary, keep the strict claim

First make failure diagnosable: retain `$root` on failure (e.g. `NEXIGEN_CAN_SEED_KEEP=1` or
copy to a persistent `/tmp/opencode/can-seed-fail-*` path and print the directory) while
keeping normal success cleanup. Reproduce the `Error|1|2` difference under concurrent load
and at least one sanitizer configuration. Then fix the root cause, choosing the contract
based on the raw logs:
- If the extra record comes from a startup/discovery/teardown race (e.g. a participant
  subscribing or shutting down after the observation window), add an explicit deterministic
  readiness/teardown barrier: wait for every participant's subscription/BusIdle/sender
  completion and a defined active-window start/stop marker before extracting monitor records,
  or filter only records outside that documented active injected-fault window. Do not drop
  injected fault classes inside the window; the two runs must diff exactly and still require
  all injected `Error`/`Overload` flags from seed 42.
- If the raw logs show a real `canvbus`/loopback race (for example duplicate injection or a
  startup fault), fix that minimal bug in the tool/harness and keep the strict sequence
  comparison.

Diagnosed cause (2026-12-16): the retained artifacts showed a JSON monitor line split by a
`ConsoleLogger`/metrics raw `::write` to the same stdout fd, and sanitizer diagnostics merged
through `2>&1`. `tools/nexigen-canmon/main.cpp` now flushes each JSON record (`std::fflush`)
so every record leaves as one write, and the script separates stdout from stderr; no
`canvbus` behavior changed and the strict sequence claim is unchanged.
- Codify the chosen contract in the script header comment and record the diagnosis in the
  `.scratch` issue; mark it resolved with the evidence. Keep failure artifacts on failure and
  fixed sleeps out of the readiness path.

Acceptance: 20 consecutive clean runs of `can_fault_seed_smoke` in Debug and in ASan or TSan
(the scratch issue criterion), full sanitizer `ctest` runs without #22 failure (at least 3 in
each of ASan/TSan as in the issue), and 1,000 consecutive clean runs on a quiet host before
removing the quarantine row.

### D3. Remove both rows in the same change and make the empty table first-class

Only after D1/D2 achieve the recorded 1,000-run clean evidence (fix causes and evidence land
together), delete the two data rows from `cmake/quarantine.tsv`, leaving the four-column
header. Verify:
- `cmake/check_flake_policy.py --root .` passes with header-only quarantine; `--self-test`
  still passes (it tests expiry/owner/rate independently of live rows);
- CMake configuration with `Quarantine.cmake` writes an empty
  `CTEST_CUSTOM_TESTS_IGNORE` and normal `ctest` no longer ignores either test;
  `NEXIGEN_RUN_QUARANTINE=ON` still runs the fixed sample through
  `scripts/run-flake-report.sh` without breaking;
- update `docs/agents/quality-gates.md` quarantine example/prose to remove the stale
  `2026-12-21` row and document the header-only table and 1,000-run re-admission loop.

Update `TODO.md` P3-42 to `[x]` with the outcome (both tests fixed, 1,000 clean runs each,
quarantine empty, remaining flake policy/rate ceiling) and add the `CHANGELOG.md` entry. No ADR
is required for a test/quarantine fix, but the policy delta is recorded in
`quality/definition-of-done` and the change design.

### D4. Spec delta: formalize re-admission and the empty quarantine table

Add to `specs/quality/definition-of-done/spec.md` (ADDED requirement, keeping existing scenarios
untouched):
- `Quarantine re-admission requires a clean 1,000-run loop`: a quarantined test is removed from
  `cmake/quarantine.tsv` only after its root cause is fixed and 1,000 consecutive clean runs on
  a quiet host are recorded in the change; the row is removed in that same change and the
  normal test run no longer ignores it. Scenario: re-admission requires a fixed test and a
  recorded 1,000-run clean loop.
- The requirement also states a header-only quarantine table with zero rows is valid and
  ignores no tests; scenario: `check_flake_policy.py` passes and CMake generates an empty
  ignore list.
Keep requirement text ≤ 500 chars and each scenario WHEN/THEN so `openspec validate
p3-42-quarantine-readmission --strict` passes.

### D5. Facts, archive and verification

Applying this change archives one new change directory and adds the new spec requirement
(one requirement, two scenarios; capabilities unchanged): relative to the pre-change tree,
facts after archive move `archived_changes` by +1 per archived change (including the separate
`fix-todo-exec-followup-note` change), `requirements 1496 -> 1497`, `scenarios 4259 -> 4261`.
Run `python3 cmake/check_architecture_docs.py --root . --write` after applying/archiving,
verify only the expected generated fact cells change, run `--write` again (no changes) and
check mode. Run the full static gate ladder, `check_flake_policy.py --self-test`/root,
`check_traceability.py`, `check_architecture_docs.py`, `openspec validate
p3-42-quarantine-readmission --strict`, then `graphify update .` and archive.

## Recorded evidence

Host: quiet local Linux host (32 cores / 64 threads), all loops run sequentially with no
other test/build load.

- `nexigen_state_client_tests` (Debug COM, `build-coverage-com`):
  - 20-run loop on 2026-12-16: `for i in $(seq 1 20); do ./build-coverage-com/tests/nexigen_state_client_tests; done`
    — 20/20 passed (`TOTAL 292 checks, 0 failed`), zero `/tmp/opencode/state_client_*`
    directories, zero detached `sleep 60` children.
  - 1000-run loop on 2026-12-17 (00:42:41–01:36:14, 53 m 33 s): same command with
    `seq 1 1000`, log `/tmp/opencode/p3-42-state-1000.log` — 1000/1000 passed, zero leftover
    directories and children.
- `nexigen_state_client_tests` (ASan, `build-asan-com`): 20-run loop on 2026-12-16 — 20/20
  passed, zero leftover directories/children.
- `can_fault_seed_smoke` (Debug COM, `build-coverage-com`): 20-run loop on 2026-12-16 passing
  the five `build-coverage-com` tool/sender paths — 20/20 passed, each reporting
  `identical 100 fault records for seed 42`.
  - 1000-run loop on 2026-12-17 (01:36:21–04:42:00, 3 h 05 m 39 s): same five paths with
    `seq 1 1000`, log `/tmp/opencode/p3-42-can-1000.log` — 1000/1000 passed, every run
    reported `identical 100 fault records for seed 42`, no `can-seed.*` directory and no
    participant process remained after the loop (three `can-seed-fail.*` directories from
    the 2026-12-16 diagnosis predated the loop and were removed afterwards).
- `can_fault_seed_smoke` (ASan, `build-asan-com`): 20-run loop on 2026-12-16 — 20/20 passed
  with the same 100-record report.
- Full sanitizer `ctest -j 64 --output-on-failure` on 2026-12-16/17: ASan 3/3 runs passed
  (258 tests; 280.56 s, 335.75 s, 291.53 s; only #21 `can_vcan_smoke` skipped), TSan 3/3 runs
  passed (243 tests; 462.19 s, 388.44 s, 390.22 s); no #22 (`nexigen_hw_can_tests`) failure.
- Header-only quarantine checks on 2026-12-17: `python3 cmake/check_flake_policy.py --root .`
  and `--self-test` pass; `cmake -S . -B build-coverage-com -DNEXIGEN_RUN_QUARANTINE=ON` and
  `OFF` both generate an empty `CTEST_CUSTOM_TESTS_IGNORE`; `FLAKE_REPORT=... scripts/run-flake-report.sh build-coverage-com 1`
  runs only the three fixed sample tests, all 0/1 failed.
- Normal (no quarantine) `ctest -j 64 -R '^(nexigen_state_client_tests|can_fault_seed_smoke)$'`
  passed in Debug COM, Release COM, TSan and ASan (2/2 tests each).

## Risks / Trade-offs

- **Teardown fix makes tests slower or flaky under load.** → Use bounded waits on
  `ExecutionManager::status`/process reaping (not fixed sleeps); unique dirs avoid collisions;
  verify 1,000 clean runs on a quiet host; keep the suite's existing timeout/gating.
- **StateClient tests still leak through a path not using `ExecutionManager::stop` (e.g.
  handler tests or shutdown_machine).** → Audit every spawn call and test function; add a
  bounded leak check/loop verification; branch test remains child-free.
- **`can_fault_seed_smoke` fix accidentally hides real nondeterminism.** → Retain raw
  artifacts and diagnose the exact emitter first; reject blanket filters; keep all injected
  fault classes and require two strict runs plus repeated load/sanitizer runs.
- **Empty quarantine table breaks a script expecting a row.** → Verify `parse_quarantine`,
  `Quarantine.cmake`, and `run-flake-report.sh` with header-only table in unit/config/script
  checks; update docs example.
- **1,000-run loop is time-consuming.** → Run the long loop on a quiet host as required;
  document commands/counts; do not lower the count, add retries or relax the policy.
- **Facts/docs drift after archiving two changes.** → Refresh with `--write` after each
  archive; verify exact counts; never hand-edit generated cells.

## Verification

- `nexigen_state_client_tests`: 1,000 consecutive clean runs (Debug COM, quiet host) plus
  20-run sanitizer smoke; no leftover detached children/directories; branch test green.
- `can_fault_seed_smoke`: 20 consecutive clean runs Debug + ASan/TSan; full sanitizer ctest
  runs without #22 failure; 1,000 clean runs on quiet host; sequence/strict contract
  documented and `.scratch` issue resolved.
- `cmake/quarantine.tsv` header-only; `python3 cmake/check_flake_policy.py --root .` and
  `--self-test` pass; `Quarantine.cmake` ignores no tests; `run-flake-report.sh` works.
- Full static gates `scripts/run-quality-gates.sh`, `check_traceability.py`,
  `check_architecture_docs.py --root .`, `openspec validate p3-42-quarantine-readmission
  --strict`, and Debug/Release/TSan/ASan test matrices pass with `-j 64`.
- After archive, `--write` shows only expected `requirements/scenarios/archived_changes`
  deltas and check mode passes.
