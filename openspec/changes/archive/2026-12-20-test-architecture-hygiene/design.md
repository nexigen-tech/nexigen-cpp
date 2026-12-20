# Design

## Context

See `proposal.md` for the baseline and measured product-only coverage table.
The change has three independent but complementary parts; keep the coverage
semantics change explicit and conservative, and do not combine it with a new
feature or a floor adjustment.

### Current test measurements

- `tests/com/com_test.cpp`: 3 481 lines; one `nexigen_com_tests` binary; 50
  `run_suite(...)` entries from `error` through `mutation_event_limits`;
  `TOTAL N checks, 0 failed` output. `tests/com/event_system_test.cpp`: 2 537
  lines; one `nexigen_event_system_tests` binary (compile definition
  `NEXIGEN_EVENT_SYSTEM_TESTING`); `event-system tests: N checks, 0 failed`.
- Tool-colocated test TUs currently scored as product in the viewer-enabled
  COM tree:
  - `canview`: 14 test `.cpp` files plus `tests/support/check.hpp` and
    `tests/...` helpers = 2 787 scored lines (2 650 covered); product-only
    3 591 / 4 069 = 88.25 % vs floor 89.2 %.
  - `logview`: `tools/nexigen-logview/tests/*` = 1 926 scored lines (1 855
    covered); product-only 2 892 / 3 166 = 91.35 % vs floor 88.0 %.
  - `videoview`: `tools/nexigen-videoview/tests/*` = 940 lines (917 covered);
    product-only 1 357 / 1 461 = 92.88 % vs floor 88.0 %.
  - `tools`: export/em/logd/viewer-common test files = 1 777 lines (1 697
    covered); product-only 4 748 / 5 075 = 93.56 % vs floor 94.0 %.
  - viewer-enabled COM aggregate product-only: 46 938 / 49 331 = 95.15 % vs
    floor 95.2 %.
- No test rows are in `cmake/quarantine.tsv`; no gate uses retries. ADR 0058
  documents prior flakes in `nexigen_logging_tests` (release-com) and
  `nexigen_synchro_tests` (asan-com); both passed on the final clean matrix run,
  which is evidence of intermittency, not absence of a race.

## Goals / Non-Goals

**Goals:**

- Shrink the two COM test sources to domain-focused files (each ≤ 1 000 lines)
  without changing test behavior, assertions, internal suite names or CTest
  names.
- Make product coverage honest by excluding test-only tool sources as a
  separately reported class, then restore every existing floor with real product
  tests (no floor decrease, no exclusion-table row, no test relocation needed).
- Eliminate the known logging/synchro timing flakes by root-cause
  synchronization fixes and repeated stress evidence, without retries,
  quarantine, or timeout inflation.
- Keep all structural facts unchanged except ADR/archive/spec scenario counts;
  no public/header/target/module changes.

**Non-Goals:**

- No production behavior/API/hot-path changes except a narrowly proven
  synchronization fix for a reproduced flake; no performance optimization.
- No floor, target, budget ceiling or complexity threshold changes; no new
  coverage exclusions for product code; no quarantine entries.
- Do not move viewer tests out of `tools/` in this change; colocated tool tests
  are an accepted ownership layout and the classifier makes their exclusion
  explicit. (Moving would be a separate repository-layout decision.)
- Do not create new compiled test targets or split binaries. New source/helper
  files under `tests/` do not enter the product coverage denominator.

## Decisions

### D1. Test-only tool source classification (explicit, not exclusion table)

In `cmake/coverage_report.py`:

- Add a pure predicate `is_test_source(path, source_dir) -> bool`:
  - compute path relative to `source_dir` with `/` separators;
  - only paths under `tools/` are candidates;
  - true when any path segment is exactly `tests` (so every file under
    `tools/.../tests/`, including fixtures/support headers, is test-only), or
    when the basename stem ends in `_test` or `_tests` (covering
    `export_cli_test.cpp`, `mcap_output_test.cpp`, `smoke_test.cpp`,
    `session_counters_test.cpp`, `logview_ui_tests.cpp`).
  - Product tool files such as `main.cpp`, `cli.cpp`, `model/*.cpp`,
    `backend/*.cpp`, `ui/*_window.cpp` are false and remain product-scored.
- During `run_report`:
  - collect `test_only_paths` from `counts` and `branches`;
  - remove them from `scored`/`scored_branches` before `summarize`/`evaluate`;
  - remove them from the `compiled` set used by `missing_compiled` so a test
    source without gcov data never becomes an undeclared product exclusion;
  - keep `all_compiled` passed to `collect_line_counts` so test TUs' coverage of
    product headers still contributes to product headers' lines;
  - print `test-only: N file(s), M line(s) (X% of the built source set)` after
    the existing exclusion summary; do not add test patterns to
    `cmake/coverage-exclusions.tsv`.
- `--self-test` covers: detection on `tools/x/tests/y.cpp`,
  `tools/x/model/foo_test.cpp`, `tools/x/main.cpp`; removal from scored module
  totals and branch totals; separate test-only line count; product header
  coverage from a test object still counted; no stale missing-file failure for
  a test-only compiled source. Register the existing self-test if it is not
  already a CTest entry (compiler-free `coverage_report.py --self-test`).
- This is a coverage contract change; add the spec delta modifying the
  `quality/coverage` denominator requirement (same requirement name, six
  scenarios: original four + test-only separate reporting + product-only
  floors). No change to `quality/code-structure` or flake policy specs.

### D2. Preserve floors with product tests, not denominator tweaks

- Keep `quality/ratchet.tsv` byte-identical in this change. After D1, measure
  both canonical tiers; the COM product-only scores above need at least:
  - `canview`: ≥ 39 additional covered product lines (target the largest
    uncovered product files: `model/session_export.cpp`, `model/can_view.cpp`,
    `model/canview_config.cpp`, `model/can_view_model.cpp`,
    `model/can_record_ring.cpp`, `model/time_presenter.cpp`,
    `model/status_snapshot.cpp`);
  - `tools` COM: ≥ 22 additional covered product lines (target
    `nexigen-export/main.cpp`, `nexigen-export/mcap_output.cpp`,
    `nexigen-phmd/main.cpp`, `nexigen-logd/main.cpp`, daemon/CLI error paths,
    `can-support/src/can_tool_options.cpp`);
  - `com-viewers` aggregate: ≥ 26 additional product lines; the canview gain
    above covers this, but verify the actual aggregate after both trees.
  - `logview` and `videoview` already have product-only margin above 88.0 %;
    non-COM `tools` is measured separately and must stay ≥ 94.0 %.
- Add assertions in existing test files/scripts; tests remain colocated, so
  after D1 their own lines are test-only and no longer change product ratios.
  If a floor is still missed, add more product tests for the remaining
  highest-miss files — never lower a floor, edit an exclusion, or count a test
  helper as product.
- Record exact product-only covered/total, line/branch and aggregate before/after
  in ADR 0061 and verify all existing ratchet rows pass in both coverage tiers.

### D3. Split `tests/com` monoliths without test semantic drift

- `tests/com/com_test.cpp` (3 481 lines) →:
  - `tests/com/com_test_support.hpp` — shared includes? Prefer minimal support:
    declarations for `g_checks`, `g_failures`, `run_suite`, allocation-trap
    globals and `NX_CHECK`; `tests/com/com_test_support.cpp` defines the
    globals, global `operator new/delete` trap and `run_suite` once;
  - `tests/com/com_vocabulary_test.cpp` — error, service_name, service_naming,
    safe_id/video naming, message_concept, schema descriptor/publisher/announcer
    and compiled vocabulary suites;
  - `tests/com/com_pubsub_test.cpp` — node, pub/sub roundtrip/overflow/copy/
    type-mismatch, variable payload/subscriber/publisher, raw subscriber,
    video frame schema, custom/transport headers, event, waitset, field;
  - `tests/com/com_e2e_test.cpp` — e2e vocabulary/codec/receiver/ports/none/
    guard/methods/wrapper errors/config/overhead;
  - `tests/com/com_failures_test.cpp` — partial/empty meter bindings, metered
    publisher/subscriber failures, client/server failures and exhaustion,
    variable publisher failures/move assignment, mutation test suites;
  - `tests/com/com_test_main.cpp` — only `main()` with the same `run_suite`
    name/order list and final `TOTAL` printf.
  Preserve every suite name and assertion; each file ≤ 1 000 lines; no test
  function over CCN 15. If a helper genuinely belongs to one domain, keep it
  private there; do not make a new shared blob that recreates the monolith.
- `tests/com/event_system_test.cpp` (2 537 lines) →:
  - `event_system_test_support.hpp/.cpp` — shared `NX_CHECK`/counters,
    allocation trap, `unique_name`/`make_name`, `thread_cpu_time_ns`,
    `FailingActivationConsumer`, `Pod` fixtures and similar common helpers;
  - `event_system_vocabulary_test.cpp` — value serialization, enum round-trip,
    sequence trackers and pure vocabulary/formatting checks;
  - `event_system_transport_test.cpp` — channel round-trip/multi-publisher,
    empty/hardware payloads, hardware ring/flags, gap from slow consumer,
    options/limits/validation, history, notify mapping, allocation-free paths,
    endpoint/port isolation;
  - `event_system_waitset_test.cpp` — consumer set delivery/capacity/sixteen,
    event-while-waiting, wait-after-publication, idle/fired waits, timeout/text,
    invalid/drain/process/activation failures, wake/retry/metered loss;
  - `event_system_test_main.cpp` — `main()` with the same test call order and
    final `event-system tests: N checks, N failed` output.
  Preserve the target compile definition `NEXIGEN_EVENT_SYSTEM_TESTING`, CTest
  name, timeout and all assertion counts.
- Update only `add_executable(nexigen_com_tests ...)` and
  `add_executable(nexigen_event_system_tests ...)` source lists in
  `tests/CMakeLists.txt`; no new target/CTest name. Verify
  `nexigen_configure_equivalence` in both modes (update configure fixture only
  if the gate reports a changed tracked property).
- Baseline capture before editing: run both binaries and record internal suite
  names/check totals; after split require same suite names in same order,
  checks ≥ baseline, identical pass verdict; `check_complexity.py --threshold 15`
  passes.

### D4. Stabilize logging/synchro flakes at the root cause

- Reproduce without altering CI: build/use Release COM and ASan COM trees and
  run `FLAKE_SAMPLE="nexigen_logging_tests nexigen_synchro_tests"
  scripts/run-flake-report.sh <build> 20` plus focused shell loops on the
  affected tests under controllable parallel load. Capture failure output,
  CLI/log text, and whether failure occurs in production code or a test wait.
- Inspect the test support and implementation paths around the failing cases:
  - logging: `tests/logging/{async_worker,console_logger,file_logger,log_daemon,
    quiescence,worker,stress}_test.cpp`, `tests/logging/logging_test_support.*`,
    test-only hooks in `include/nexigen/logging/detail/` / `src/logging/`;
  - synchro: `tests/synchro/{consumer,generator,integration,runner}_test.cpp`,
    `tests/synchro/synchro_test_support.*`, `src/synchro/` and the synchro
    implementation support headers.
- Fix the actual cause: replace fixed sleeps/tight deadlines or unsynchronized
  test flags with event-driven waits/condition variables/atomic fences; where
  the wait must be bounded, use a generous documented deadline and make
  completion observable. If production synchronization is at fault, make the
  minimal lock/atomic/ordering fix that preserves public API, hot-path
  allocation-free behavior and documented latency; add a deterministic
  regression test. Do not add retries, `--repeat until-pass`, quarantine rows,
  or blind timeout inflation.
- Add nothing to `cmake/quarantine.tsv`; leave `quality/flake-report.tsv`
  uncommitted. Evidence: 100/100 clean runs of each affected test in the
  failing configuration (Release COM for logging, ASan COM for synchro, plus
  normal build seed), failing reproducer before fix if captured, and eight-cell
  matrix after.

### D5. Documentation and verification

- ADR 0061 (`docs/adr/0061-test-architecture-hygiene.md`) records baseline,
  decisions D1–D4, test split file map, test-only classification + product-only
  before/after coverage tables, flake root causes and stress counts, unchanged
  floors/budgets/facts, and full sequential matrix/coverage evidence.
- Update `docs/agents/quality-gates.md` coverage denominator/test-only section
  and flake section; `docs/agents/architecture-rules.md` refinement log;
  `docs/architecture.md` quality-gate/fact notes; project overview docs if
  numbers changed; `quality/traceability.tsv` `quality/coverage` row/tests;
  `CHANGELOG.md`; regenerate Russian paired `.doc` if the Russian article
  changes. No changes to `cmake/coverage-exclusions.tsv`, `quality/ratchet.tsv`,
  `quality/build-budget.tsv`, `quality/header-cost.tsv`, or compile-surface
  budgets.
- Verification: `openspec validate test-architecture-hygiene --strict`;
  `coverage_report.py --self-test`; `check_ratchet.py` 54 gates; both canonical
  coverage tiers sequentially with `-j 64` (record product-only tables and
  branch values); flake stress loops; full sequential
  `scripts/run-test-matrix.sh -j 64` (all eight PASS, zero failures, only the
  existing named skips); `scripts/run-quality-gates.sh`,
  `nexigen_configure_equivalence` both modes, `check_complexity.py --threshold 15`,
  `check_traceability.py`, `check_architecture_docs.py`, `check_docs_links.py`,
  `check_vocabulary.py`. Archive only after all evidence and docs are consistent;
  facts after archive: requirements 1 524 unchanged, scenarios 4 345 → 4 347,
  ADRs 59 → 60, archived changes 338 → 339; all structural facts unchanged.
