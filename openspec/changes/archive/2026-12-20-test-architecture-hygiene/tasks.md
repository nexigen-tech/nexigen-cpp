# Tasks

Build, run heavy tests/coverage/matrix sequentially with `-j 64`; never run two
heavy builds or test suites concurrently. Keep all existing ratchet floors,
budgets, thresholds, exclusions and CTest names; no retries/quarantine and no
new compiled targets. New test helper/source files live under `tests/` (or
remain colocated and are classified test-only), not in product libraries.

## 0. Baseline and guardrails

- [x] 0.1 Confirm the current baseline facts (after `measurement-hardening`):
  19 modules, 620 headers (567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI
  tools, 198 capabilities, 1 524 requirements, 4 345 scenarios, 59 ADRs,
  338 archived changes; `cmake/quarantine.tsv` has zero data rows; `quality/`
  ratchet/build-budget/exclusions tables unchanged. Stop and coordinate if
  active changes or unexpected dirty production files overlap.
- [x] 0.2 Capture test baselines before splitting:
  - record line counts of `tests/com/com_test.cpp` (3 481) and
    `tests/com/event_system_test.cpp` (2 537);
  - run `nexigen_com_tests` and `nexigen_event_system_tests` once in a current
    COM build, save their suite-name lists/order and `TOTAL`/`event-system
    tests` check totals (do not commit logs);
  - record `ctest --test-dir <build> -N` registered test names (only source
    lists may change; CTest names/configs stay identical).
- [x] 0.3 Record the measured reported vs product-only coverage baseline in
  ADR 0061 draft from `proposal.md`/`design.md`: canview 6 241/6 856 = 91.0 %
  reported vs 3 591/4 069 = 88.25 % product-only (floor 89.2); logview 4 747/
  5 092 vs 2 892/3 166 = 91.35 % (floor 88.0); videoview 2 274/2 401 vs
  1 357/1 461 = 92.88 % (floor 88.0); tools COM 6 445/6 852 vs 4 748/5 075 =
  93.56 % (floor 94.0); com-viewers aggregate 54 057/56 761 = 95.2 % vs
  46 938/49 331 = 95.15 % (floor 95.2). Re-measure if current logs differ.

## 1. Split `tests/com` monoliths

- [x] 1.1 Refactor `tests/com/com_test.cpp` (3 481 lines) into:
  - `tests/com/com_test_support.hpp` and `com_test_support.cpp`: shared
    `NX_CHECK` counters/macro, `run_suite`, allocation-trap globals and the
    single definitions of global `operator new/delete` (no duplicate operator
    new across TUs);
  - `tests/com/com_vocabulary_test.cpp` — error, service-name/naming,
    safe-id/video naming, message concept, schema descriptor/publisher/announcer
    and compiled vocabulary suites;
  - `tests/com/com_pubsub_test.cpp` — node, pub/sub roundtrip/overflow/copy/
    type mismatch, variable payload/subscriber/publisher, raw subscriber,
    video frame schema, custom/transport headers, event, waitset, field;
  - `tests/com/com_e2e_test.cpp` — e2e vocabulary/codec/receiver/ports/none
    guard/methods/wrapper errors/config/overhead;
  - `tests/com/com_failures_test.cpp` — partial/empty meter bindings, metered
    publisher/subscriber failures, client/server failures/exhaustion, variable
    publisher failures/move assignment and mutation suites;
  - `tests/com/com_test_main.cpp` — `main()` referencing the same suite names
    in the same order and printing the same `TOTAL ... checks, ... failed`.
  Keep each file ≤ 1 000 lines, no function above CCN 15 (target ≤ 12 for new
  helpers), all assertions byte-for-byte equivalent; do not modify test logic
  while moving.
- [x] 1.2 Refactor `tests/com/event_system_test.cpp` (2 537 lines) into:
  - shared `event_system_test_support.hpp/.cpp` (counters/`NX_CHECK`, allocation
    trap, `unique_name`/`make_name`, CPU-time helper, `FailingActivationConsumer`,
    `Pod`/`Other` fixtures and common helpers);
  - `event_system_vocabulary_test.cpp` — value serialization, enum round-trip,
    sequence trackers and pure vocabulary checks;
  - `event_system_transport_test.cpp` — channel round-trip/multi-publisher,
    empty/hardware payloads, hardware ring/flags, slow-consumer gaps,
    options/limits/validation, history, notify mapping, allocation-free hot
    paths and endpoint/port isolation;
  - `event_system_waitset_test.cpp` — consumer-set delivery/capacity/sixteen,
    event-while-waiting, wait-after-publication, idle/fired waits,
    timeout/text, invalid/drain/process/activation failures, endpoint limits,
    wake/retry and metered loss;
  - `event_system_test_main.cpp` — same test call order and final summary.
  Preserve the target compile definition `NEXIGEN_EVENT_SYSTEM_TESTING`, CTest
  name, timeout and assertion total; each file ≤ 1 000 lines, CCN ≤ 15.
- [x] 1.3 Update `tests/CMakeLists.txt` `add_executable(nexigen_com_tests ...)`
  and `add_executable(nexigen_event_system_tests ...)` source lists only. Do
  not add targets/CTest entries. Verify the two binaries compile and their
  suite names/order and check counts are identical/≥ baseline; run
  `nexigen_configure_equivalence` in both modes and update configure fixture
  rows only if the gate reports changed tracked test-target properties.

## 2. Test-only tool source classification and product-only floors

- [x] 2.1 In `cmake/coverage_report.py` add pure `is_test_source(path,
  source_dir)` per design D1: under `tools/`, true when path has a `tests/`
  segment or basename stem ends `_test`/`_tests` (including `.cpp/.cc/.cxx/.hpp`
  reported by gcov); product tool files remain false. Normalize path
  separators and make matching reuse the existing realpath/source-prefix logic.
- [x] 2.2 In `run_report` classify test-only paths out of `counts`/`branches`
  before `summarize`/`evaluate`; remove them from the product `compiled` set
  used by `missing_compiled` (so missing test counters never trigger
  `--require-exclusion`), keep `all_compiled` for `collect_line_counts` so
  product headers exercised by test TUs still count. Print a separate
  `test-only: N file(s), M line(s) (X% of the built source set)` summary; leave
  `cmake/coverage-exclusions.tsv`, its rows/reasons and `report_exclusions`
  unchanged.
- [x] 2.3 Extend `coverage_report.py --self-test` for: detection of
  `tools/x/tests/y.cpp`, nested test headers, `tools/x/model/foo_test.cpp`,
  `logview_ui_tests.cpp`, rejection of product `tools/x/main.cpp`; test-only
  lines/branches excluded from module totals; separate printed count; product
  header counts from a test object still scored; no missing-file error for a
  test-only compiled source. Register `nexigen_coverage_report_selftest` CTest
  entry (compiler-free `coverage_report.py --self-test`) if not already present;
  update `quality/traceability.tsv` `quality/coverage` tests list/note.
- [x] 2.4 Add focused product tests to existing suites to keep all floors
  without ratchet edits. Use the measured product-only gaps from ADR 0061:
  - canview: cover ≥ 39 additional product lines, prioritizing
    `tools/nexigen-canview/model/session_export.cpp`,
    `model/can_view.cpp`, `model/canview_config.cpp`,
    `model/can_view_model.cpp`, `model/can_record_ring.cpp`,
    `model/time_presenter.cpp`, `model/status_snapshot.cpp`,
    `model/session_import.cpp`, `model/visible_index.cpp`,
    `model/filter_criteria.cpp`, `model/overwrite_table.cpp`; add assertions in
    existing `tools/nexigen-canview/tests/{session,config,views,model,...}_test.cpp`.
  - tools COM: cover ≥ 22 additional product lines, prioritizing
    `tools/nexigen-export/main.cpp` and `mcap_output.cpp`,
    `tools/nexigen-phmd/main.cpp`, `tools/nexigen-logd/main.cpp`,
    existing daemon/CLI tests and `tools/can-support/src/can_tool_options.cpp`;
    extend existing tests/scripts, no new target.
  - Verify `logview` (product-only 91.35 % vs floor 88.0), `videoview` (92.88 %
    vs 88.0), non-COM `tools` and all other rows remain above floors; if any
    product-only bucket is short after D1, add tests for its highest-miss files
    rather than lowering/altering a floor or exclusion.
- [x] 2.5 Run both canonical coverage tiers sequentially with `-j 64`
  (`scripts/validate.sh --tier coverage` and `--tier coverage-com` with
  `NEXIGEN_ICEORYX2_SOURCE_DIR` for COM as required). Verify the report prints
  the test-only summary, product-only `canview ≥ 89.2 %`, `logview ≥ 88.0 %`,
  `videoview ≥ 88.0 %`, `tools ≥ 94.0 %` in both enforcing trees and
  `coverage.total com-viewers ≥ 95.2 %`; `quality/ratchet.tsv` stays
  byte-identical (`check_ratchet.py` 54 gates accepted); record exact
  product-only covered/total/branch values for every bucket and the aggregate
  in ADR 0061.

## 3. Root-cause the known timing-sensitive suites

- [x] 3.1 Reproduce `nexigen_logging_tests` in Release COM and
  `nexigen_synchro_tests` in ASan COM under repeat/load without editing CI:
  use `FLAKE_SAMPLE="nexigen_logging_tests nexigen_synchro_tests"
  scripts/run-flake-report.sh <build> 20` (do not commit the generated report)
  and focused shell loops on the failing cases. Capture first-failure output
  and establish whether the race is in a test synchronization helper or in
  production logging/synchro code.
- [x] 3.2 Audit the relevant test wait patterns (`sleep_for`, `yield`, short
  deadlines, unsynchronized flags) in `tests/logging/*` and `tests/synchro/*`
  and production waits if implicated. Replace fixed sleeps/tight timing
  assumptions with event-driven waits (`condition_variable`, eventfd/poll,
  atomic flag + bounded generous deadline) while preserving intended timing
  semantics and coverage of timeout paths (use injected clocks/test hooks).
- [x] 3.3 If production synchronization is the cause, apply the minimal fix in
  the owning module (logging/synchro source/header support as proven) while
  preserving public API, allocation-free hot paths and latency contracts; add a
  deterministic regression test. Never add retry logic, `--repeat until-pass`,
  quarantine rows or blanket timeout inflation. Keep `cmake/quarantine.tsv`
  header-only.
- [x] 3.4 Verify stability: at least 100 consecutive clean runs of each affected
  suite in the configuration where the flake was observed (Release COM for
  logging, ASan COM for synchro; also run the other canonical cell), plus zero
  failures in the final full matrix. Record before/after failure evidence,
  root cause, changed waits and exact stress commands/results in ADR 0061.

## 4. ADR, spec, docs and traceability

- [x] 4.1 Write/finalize `docs/adr/0061-test-architecture-hygiene.md` (Accepted,
  2026-12-20) with baseline, decisions D1–D4, split file map/suite/check
  preservation, test-only classification and product-only coverage table before/
  after, flake root cause/stress evidence, unchanged floor proofs, and final
  verification matrix evidence. Keep the spec delta at
  `openspec/changes/test-architecture-hygiene/specs/quality/coverage/spec.md`;
  run `openspec validate test-architecture-hygiene --strict`.
- [x] 4.2 Update `docs/agents/quality-gates.md` coverage section (product
  denominator excludes separate test-only tool class; report line; tests remain
  colocated; floors scored on product lines) and flakes section (root-caused
  logging/synchro, stress loop, no retries/quarantine), `docs/agents/architecture-rules.md`
  refinement log, `docs/architecture.md` quality-gates/coverage facts,
  `docs/project-overview*.md` where quality stats changed, `quality/traceability.tsv`
  `quality/coverage` row/tests, and `CHANGELOG.md`. Regenerate paired Russian
  `.doc` with `python3 scripts/regenerate-rus-docs.py` if Russian article
  changed. Run `check_docs_links.py`, `check_architecture_docs.py --root .`,
  `check_vocabulary.py`.
- [x] 4.3 Run final gates sequentially: `coverage_report.py --self-test`,
  `check_complexity.py --threshold 15`, `scripts/run-quality-gates.sh`,
  `check_ratchet.py --root .`, `check_traceability.py`,
  `check_architecture_docs.py`, targeted COM/logging/synchro/coverage tests,
  both canonical coverage tiers (`-j 64`), `nexigen_configure_equivalence` in
  both modes, then full sequential `scripts/run-test-matrix.sh -j 64` (all 8
  cells PASS, zero failures, only existing named skips). Record commands,
  counts, wall times and exact evidence in ADR 0061/design + CHANGELOG; do not
  commit generated logs.
- [x] 4.4 Inspect `git diff --name-status` for planned files only (no new
  headers/modules/targets/edges/CLI; test files only under `tests/` and existing
  tool tests; no ratchet/exclusion/budget changes; no unintended production
  edits). Run `graphify update .`, `openspec validate
  test-architecture-hygiene --strict`, archive the change, then
  `python3 cmake/check_architecture_docs.py --root . --write` and verify a
  clean second `--write`. Confirm facts after archive: requirements 1 524
  unchanged, scenarios 4 345 → 4 347, ADRs 59 → 60, archived changes
  338 → 339; modules 19, headers 620 (567 public + 53 detail), `source_cpp`
  249, CLI tools 20, capabilities 198 unchanged. Run `--check-change-facts` on
  the archived change.

## Workflow follow-up

- After archive, compile-surface wave 4 can proceed using measurement-hardening
  and a clean product coverage baseline. Do not mix further test splits or
  product-backlog work into that wave; any future relocation of colocated tool
  tests is a separate layout decision, not a silent coverage change.

## Amendment reference

See [amendment.md](amendment.md) for the append-only archived-facts correction recorded after successor archives raised the current tree facts.
