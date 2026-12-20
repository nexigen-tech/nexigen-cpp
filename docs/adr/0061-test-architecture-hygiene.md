# ADR 0061: Test architecture hygiene — COM test split, product-only coverage, flake root causes

- **Status:** Accepted
- **Date:** 2026-12-20
- **Change:** `test-architecture-hygiene`
- **Scope:** `tests/com/*` (split test sources and shared support),
  `tests/CMakeLists.txt` (existing target source lists and the coverage self-test
  entry), `cmake/coverage_report.py`, colocated viewer/tool tests,
  `tests/logging/*` and `tests/synchro/*` synchronization seams (including the
  logging latency benchmark placement), the test-only logging accessor in
  `include/nexigen/logging/async_worker.hpp`, this ADR,
  quality/traceability documentation, architecture/overview prose and generated
  fact regions.
- **Gates:** `coverage_report.py --self-test`, `check_complexity.py
  --threshold 15`, `scripts/run-quality-gates.sh`, `check_ratchet.py --root .`,
  `check_traceability.py`, `check_architecture_docs.py --root .`,
  `check_docs_links.py`, both canonical coverage tiers (`-j 64`),
  `nexigen_configure_equivalence` in COM and non-COM modes, repeated
  logging/synchro stress runs and the full sequential eight-cell test matrix.

## Context

Three coupled test-architecture debts remained after the 2026-12-19
`coverage-debt-wave2` closure:

1. **Two monolithic COM test sources.** `tests/com/com_test.cpp` (3 481 lines)
   and `tests/com/event_system_test.cpp` (2 537 lines) mixed unrelated domains
   in single translation units.
2. **Tool-colocated tests were scored as product code.** Every built source under
   `tools/` entered a product module bucket, so test-only TUs under
   `tools/nexigen-*/tests/`, `tools/nexigen-export/*_test.cpp`,
   `tools/nexigen-em/smoke_test.cpp` and related colocated test paths inflated
   the viewer/tool numerator and denominator. Removing that inflation without
   adding product coverage would drop `canview`, `tools` and the aggregate
   below their existing floors.
3. **Known timing-sensitive suites.** `nexigen_logging_tests` (Release COM) and
   `nexigen_synchro_tests` (ASan COM) had documented intermittent failures
   without a demonstrated root-cause fix or repeated stress evidence.

### Baseline

Baseline facts at the start of this change (after the untracked
`measurement-hardening` working tree updates): 19 modules, 620 headers (567
public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 524
requirements, 4 345 scenarios, 59 ADRs (including ADR 0060), 338 archived
changes; `cmake/quarantine.tsv` header-only.

Reported vs product-only coverage measured on the COM viewer-enabled tree
before test-only classification:

| Bucket | Reported (tests scored) | Product-only (tests excluded) | Floor |
|---|---:|---:|---:|
| `canview` | 6 241 / 6 856 = 91.0 % | 3 591 / 4 069 = 88.25 % | 89.2 |
| `logview` | 4 747 / 5 092 = 93.2 % | 2 892 / 3 166 = 91.35 % | 88.0 |
| `videoview` | 2 274 / 2 401 = 94.7 % | 1 357 / 1 461 = 92.88 % | 88.0 |
| `tools` (COM) | 6 445 / 6 852 = 94.1 % | 4 748 / 5 075 = 93.56 % | 94.0 |
| `coverage.total com-viewers` | 54 057 / 56 761 = 95.2 % | 46 938 / 49 331 = 95.15 % | 95.2 |

## Decision

### D1. Split `tests/com` monoliths without semantic drift

`tests/com/com_test.cpp` was split into domain-focused translation units while
preserving the existing `nexigen_com_tests` target, CTest name, timeout, suite
registration order, internal suite names and every assertion (baseline
`TOTAL 1385 checks, 0 failed`; after split identical):

- `com_test_support.hpp/.cpp` — shared includes, `NX_CHECK` counters/harness,
  `run_suite`, allocation trap and the single global `operator new/delete`
  definitions, shared payload/method/header fixtures;
- `com_vocabulary_test.cpp` — error, service-name/naming, safe-id/video naming,
  message concept, schema descriptor/publisher/announcer and compiled
  vocabulary suites;
- `com_pubsub_test.cpp` — node, pub/sub round-trip/overflow/send-copy/type
  mismatch, variable payload/subscriber/raw-subscriber, video frame schema,
  custom/transport headers and two-process suites;
- `com_services_test.cpp` — waitset, field/field-event-capacity and method
  suites (split out of the pub/sub file to keep every file ≤ 1 000 lines);
- `com_e2e_test.cpp` — E2E vocabulary/codec/receiver/ports/none guard/methods/
  wrapper errors/config/overhead;
- `com_failures_test.cpp` — meter binding, metered publisher/subscriber failures,
  client/server failures/exhaustion, variable publisher failures/move and all
  mutation suites;
- `com_test_main.cpp` — thin `main()` with the same `run_suite` order and
  `TOTAL %d checks, %d failed` output.

`tests/com/event_system_test.cpp` was split the same way, preserving the
`nexigen_event_system_tests` target, `NEXIGEN_EVENT_SYSTEM_TESTING` compile
definition, timeout, call order and `event-system tests: 785 checks, 0 failed`
baseline:

- `event_system_test_support.hpp/.cpp` — `NX_CHECK` counters, allocation trap,
  `unique_name`/`make_name`, CPU-time helper, consumer/meter/sink fixtures and
  common payload/ChannelPair helpers;
- `event_system_vocabulary_test.cpp` — value serialization, enum round-trip,
  sequence trackers and pure vocabulary checks;
- `event_system_transport_test.cpp` — channel round-trip/multi-publisher,
  empty/hardware payloads, hardware ring/flags, slow-consumer gaps,
  options/limits/validation, history, notify mapping, allocation-free paths and
  endpoint/port isolation;
- `event_system_waitset_test.cpp` — consumer-set delivery/capacity/sixteen,
  event/wait/activation/timeout/process failures, metered loss, wake/retry and
  related waitset paths (kept ≤ 1 000 lines after shared fixtures moved);
- `event_system_test_main.cpp` — thin `main()` with identical call order and
  summary.

Only the two existing CMake target source lists changed; no target, CTest
name, suite name or assertion was added, removed or renamed. Every new file
passes `check_complexity.py --threshold 15`; `nexigen_configure_equivalence`
passes in both COM and non-COM modes without fixture updates.

### D2. Separate test-only tool sources from product coverage

`cmake/coverage_report.py` now defines pure `is_test_source(path, source_dir)`:
only paths under `tools/` are candidates; a path segment exactly equal to
`tests`, or a basename stem ending in `_test`/`_tests` (covers `.cpp/.cc/.cxx/.hpp`
reported by gcov), is test-only. Product tool files (`main.cpp`, `cli.cpp`,
`model/*.cpp`, `backend/*.cpp`, `ui/*_window.cpp`) remain product-scored.

`run_report` collects test-only paths from gcov line and branch counts, removes
them from `scored`/`scored_branches` before `summarize`/`evaluate`, removes
test-only compiled sources from the product `compiled` set used by
`missing_compiled` (so a test source without gcov data never becomes an
undeclared exclusion), while keeping `all_compiled` in `collect_line_counts`
so product headers exercised by test objects still contribute. The report
prints `test-only: N file(s), M line(s) (X% of the built source set)` after the
existing exclusion summary. `cmake/coverage-exclusions.tsv` is unchanged at its
7 COM / 2 non-COM rows; no test pattern was added to it. `--self-test` covers
path detection (including nested test headers and `_test`/`_tests` names),
product rejection, exclusion from module/branch totals, separate printed count,
product-header coverage from a test object and no missing-file failure for a
test-only compiled source. The compiler-free self-test is registered in CTest as
`nexigen_coverage_report_selftest`.

The `quality/coverage` spec delta modifies the denominator requirement and adds
the separate test-only reporting and product-only floor scenarios. No floor,
target, budget ceiling or exclusion-table row was lowered or changed.

### D3. Preserve floors with focused product tests

Product tests were added to existing colocated suites (test files are now
classified test-only, so their own lines do not affect product ratios):

- `tools/nexigen-canview/tests/{config,ring,views}_test.cpp` cover
  `collect_status` capture/export/rejected fields, ring move assignment and
  `set_co_node_index` bounds/back-pointer, and `CanView` aliases/to_string/out-of-
  range selection/bookmark paths, adding 62 covered product lines (includes 2
  header-instantiated lines in `canview`'s denominator) and raising `canview`
  to 3 653 / 4 071 = 89.7 %.
- `tools/nexigen-export/export_cli_test.cpp` adds fields `info`, corrupted
  payload extraction failures for Perfetto/video/MCAP, malformed trailing
  video/gap records, bulk video stream/sidecar failure paths and missing
  time-base/UTC variants, raising `tools` by 23 covered product lines to
  4 771 / 5 075 = 94.0 %.
- Existing tool test/script batteries were extended for `tools` coverage:
  `tests/tools/can_tool_cli_test.sh` (invalid application id across the four CAN
  entry points), `tools/nexigen-traced/smoke_test.sh` (second fixture conflict),
  `tools/nexigen-em/cli_test.sh` (valid machine capacity path),
  `tools/nexigen-logd` daemon/archive-name and published-timebase paths,
  `tests/tools/...` and the `detail/cli.hpp` overflow path; `logview` and
  `videoview` remain above their floors with margin.

Both canonical coverage tiers were run sequentially with `-j 64`:

- non-COM `scripts/validate.sh --tier coverage --j 64`: total **26 917 / 27 846 =
  96.7 %** lines (branch **15 209 / 17 584 = 86.5 %**); `tools` 1 584 / 1 619 =
  97.8 % (branch 947 / 1 062 = 89.2 %), `hw` 197 / 197 = 100.0 %; test-only 1
  file / 1 328 lines (4.6 %); ctest 50/50, 493.60 s (validate step 516 s).
- COM viewer-enabled `scripts/validate.sh --tier coverage-com --j 64`: total
  **47 028 / 49 335 = 95.3 %** lines (branch **25 233 / 30 019 = 84.1 %**);
  `canview` 3 653 / 4 071 = 89.7 % (branch 1 839 / 2 443 = 75.3 %), `logview`
  2 889 / 3 163 = 91.3 % (branch 1 492 / 1 945 = 76.7 %), `videoview`
  1 349 / 1 453 = 92.8 % (branch 681 / 849 = 80.2 %), `tools` 4 771 / 5 075 =
  94.0 % (branch 2 775 / 3 368 = 82.4 %), `tools-hw` 110 / 110 = 100.0 %;
  test-only 29 files / 7 604 lines (13.4 %); ctest 156/156, 716.84 s
  (validate step 770 s).
- `check_ratchet.py --root .` accepts all 54 gates; `quality/ratchet.tsv`,
  `quality/build-budget.tsv`, `quality/header-cost.tsv` and
  `cmake/coverage-exclusions.tsv` retain their existing enforced rows/exclusions.

### D4. Root-cause timing-sensitive suites

Three timing-sensitive test defects were reproduced/audited and fixed without
retries, quarantine entries, timeout inflation or production hot-path changes:

1. **`nexigen_synchro_tests` (ASan COM) `generator faulted restart`.**
   Reproduction on the unmodified tree failed deterministically under ASan in
   `tests/synchro/generator_test.cpp` (`pump_until` timeout at line 537 and
   `epoch_changes == 1` at line 541). Root cause: the test armed
   `SyncFaults::fail_clock` immediately after observing `Running`, before the
   worker had published even one event of the first epoch; when ASan scheduling
   let the fault win the race, the restarted generator's first event was the
   consumer's first-ever event, so the collector did not record an epoch change.
   Fix: the test now drains at least one first-epoch event through the consumer
   set before arming the fault. The runner stop test waits for the runner's
   startup log (`sync runner started`) instead of sleeping 10 ms; the
   multi-channel integration test waits for two runner startup records instead of
   sleeping 20 ms, and the restart test waits for the explicit `Stopped` state
   instead of sleeping 20 ms. On ASan COM, 100/100 consecutive runs of
   `nexigen_synchro_tests` passed; 100/100 consecutive Release COM runs also
   passed.
2. **`nexigen_logging_tests` (Release COM).** Repeated quiet-host runs
   (20/20 repeated runs before the stress loop) passed, so the fixed waits were
   audited as the fragile seams. `test_idle_flush_and_stop_wake` asserted a
   90 ms scheduler-sensitive ceiling for a worker wake; the assertion now uses
   a generous 1 s bounded deadline (still far below the 10 s escape hatch).
   `test_newer_barrier_supersedes_abandoned_target` used a fixed 50 ms sleep to
   guess that a concurrent `flush()` had recorded its request; under load the
   worker could release and publish the abandoned barrier first. The test-only
   `NEXIGEN_LOGGING_TESTING` accessor
   `AsyncWorker::flush_request_count_for_test()` lets the test wait until the
   request sequence is actually recorded before releasing the parked worker.
   No production path or public API is affected. During the repeat loop the
   strict Release-only `latency` suite also failed once at check `metered_ns <=
   20.0` (20.03 ns, line 285) while the pinned accepted/filtered windows passed;
   the benchmark restored the process affinity before the metered/anti-spam and
   suppression windows, so a migration to a cold/frequency-capped core could
   contaminate only those windows. The affinity restore now happens after every
   measurement window; the 20 ns gate, best-of-3 sampling and product code are
   unchanged (also recorded below). On Release COM, 100/100 consecutive runs
   of `nexigen_logging_tests` passed after these fixes.

3. **`nexigen_logging_tests` (Release COM) metered latency placement.** The
   stress loop failed once at `latency_test.cpp:285` (`metered_ns <= 20.0`,
   printed 20.03 ns) while the pinned accepted/filtered windows passed. The
   benchmark restored the process affinity immediately after the consumer
   join, before `measure_metered_accepted` and
   `measure_repeat_suppression_cost`, so those single-thread windows could
   migrate to a cold or frequency-capped core and double the metered median
   while the pinned windows stayed at 10.01 ns. The affinity restore now runs
   after all measurement windows; the 20 ns gate, best-of-3 sampling, warmup
   and product code are unchanged. Subsequent repeated Release COM runs were
   clean (see D5 evidence).

`cmake/quarantine.tsv` stays header-only; no test uses `--repeat until-pass`
or a retry wrapper.

### D5. Documentation and verification

Updated the quality-gates coverage/flake sections, architecture rules
refinement log, architecture quality notes, project overview/project-brief
quality facts, `quality/traceability.tsv` (`quality/coverage` tests and note),
`CHANGELOG.md` and generated fact regions. The Russian paired
`docs/project-overview-rus.doc` was regenerated.

Final verification evidence (sequential, `-j 64`):

- `python3 cmake/coverage_report.py --self-test`; `check_complexity.py
  --threshold 15`; `scripts/run-quality-gates.sh`; `check_ratchet.py --root .`;
  `check_traceability.py`; `check_architecture_docs.py`; `check_docs_links.py`
  green.
- Both canonical coverage tiers green with the exact counts recorded in D3.
- `nexigen_configure_equivalence` green in COM (`build-release-com`) and
  non-COM (`build-coverage`) modes.
- Stress loops (sequential shell loops, one binary at a time; exact commands
  `for i in $(seq 1 100); do ./build-release-com/tests/nexigen_logging_tests ||
  exit 1; done`, the same loop for `./build-asan-com/tests/nexigen_synchro_tests`
  and `./build-release-com/tests/nexigen_synchro_tests`): 100/100 Release COM
  `nexigen_logging_tests` clean (745 s, 3 954 checks each, metered latency
  10.01 ns ≤ 20 ns, idle flush/stop wake 14/25 µs); 100/100 ASan COM
  `nexigen_synchro_tests` clean (190 s); 100/100 Release COM
  `nexigen_synchro_tests` clean (140 s). Before the placement fix the same
  logging loop stopped once at run 45 with `metered_ns <= 20.0` (20.03 ns), the
  only failure observed across the stress runs.
- Full sequential matrix: `NEXIGEN_ICEORYX2_SOURCE_DIR=$PWD/build-release-com/_deps/iceoryx2-src
  scripts/run-test-matrix.sh -j 64` passed all eight cells with zero failures:
  `debug-nocom` 131/133 (2 skipped, 163 s), `debug-com` 239/240 (1 skipped,
  306 s), `release-nocom` 131/133 (2 skipped, 112 s), `release-com` 239/240
  (1 skipped, 301 s), `tsan-nocom` 131/133 (2 skipped, 262 s), `tsan-com`
  239/240 (1 skipped, 521 s), `asan-nocom` 131/133 (2 skipped, 259 s),
  `asan-com` 239/240 (1 skipped, 400 s); only the named pre-existing
  `can_vcan_smoke` and COM-free `nexigen_install_surface_test` skips remain.
  `nexigen_configure_equivalence` passed in the COM (`build-release-com`) and
  non-COM (`build-coverage`) trees; `nexigen_coverage_report_selftest` passed;
  targeted `nexigen_com_tests` (1 385 checks), `nexigen_event_system_tests`
  (785), Release COM `nexigen_logging_tests` (3 954), ASan COM and Release COM
  `nexigen_synchro_tests` all passed.
- Final facts after archive: requirements 1 524 unchanged, scenarios 4 345 →
  4 347, ADRs 59 → 60, archived changes 338 → 339; modules 19, headers 620
  (567 public + 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198
  unchanged.
