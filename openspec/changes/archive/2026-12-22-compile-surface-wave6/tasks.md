# Tasks

Run heavy builds/tests/coverage/matrix sequentially with `-j 64`; never run two
heavy jobs concurrently (AGENTS.md). Production refactor, measurement/records
and docs only: no new headers/`.cpp` files, no module rank/target/link changes,
no definitions-support/public-surface/namespace-exception changes, no
ratchet/coverage/threshold changes, no spec delta (`skip_specs: true`). Baseline
assumes `public-surface-and-definitions-shrink` and
`compile-measurement-calibration` are archived first (post-calibration facts:
77 ADRs, 361 archived changes, 1 528 requirements, 4 363 scenarios, headers
608 = 556 public + 52 detail).

## 0. Baseline and rebase

- [x] 0.1 Confirm the preceding changes are archived and tree facts are:
  19 modules, 608 headers (556 public + 52 detail), 249 `src/` `.cpp`, 20 CLI
  tools, 198 capabilities, 1 528 requirements, 4 363 scenarios, 77 ADRs,
  361 archived changes; no other active changes. If they are still active,
  update `expected-facts.tsv` `before` values after they archive; keep `after`
  at final values (78 ADRs / 362 archived changes, 1 528 requirements,
  4 363 scenarios). Record:
  `header_closure_over_50` 4/4/ADR 0075 (`app/application_events.hpp` 70,
  `logging/iceoryx2_logger.hpp` 63, `hw/can/com/can_receiver.hpp` 55,
  `hw/can/com/can_transmitter.hpp` 53); header-cost sample/artifact 47 rows
  with calibration baseline; `quality/build-budget.tsv` `public_headers` 556,
  `header_ratio` 1.394, `json_reach_share` 1.8, `json_direct_carriers` 8,
  `incremental_p95_ms` from calibration; `check_header_closure` 40 rows.
- [x] 0.2 Record current `CanReceiver`/`CanTransmitter` public behavior and
  tests: `nexigen_hw_can_bridge_tests` covers constructor/start/stop/enqueue/
  enqueue_batch/submitted/dropped/rejected/failed/to_string/formatter/retry/
  drop/validation/status paths; capture `to_string()`/formatter and counter
  assertions as preservation oracle. Confirm existing compiled units
  `src/hw/can/com/can_receiver.cpp` and `src/hw/can/com/can_transmitter.cpp`
  are the only implementation targets and `src/hw/can/com/CMakeLists.txt`
  needs no change.

## 1. Convert CAN bridge headers to declaration surfaces

- [x] 1.1 Refactor `include/nexigen/hw/can/com/can_receiver.hpp` and
  `src/hw/can/com/can_receiver.cpp` per design D1: header keeps public
  constructor/start/stop/on_message/to_string/free to_string/formatter and
  declares `~CanReceiver() noexcept`; private `class Impl` owns Channel,
  publish_loop/flush_batch, driver/channels/workers/counters/schema announcers
  in existing cpp; move private-state includes to cpp and keep only public
  signature includes in header. Preserve API/noexcept/diagnostics/ring/batch/
  status behavior and allocation/lock properties; record measured closure
  (expected ≤50, ~43).
- [x] 1.2 Refactor `include/nexigen/hw/can/com/can_transmitter.hpp` and
  `src/hw/can/com/can_transmitter.cpp` per design D2: header keeps public
  constructor/start/stop/enqueue/enqueue_batch/submitted/dropped/rejected/
  failed/to_string/free to_string/formatter and declares out-of-line
  `~CanTransmitter() noexcept` and `submitted() const noexcept`; private
  `class Impl` owns Channel, TrackingSink, validation, submit/status logic,
  atomics, workers and schema announcer in existing cpp; preserve all-or-
  nothing batch admission, accounting, retry/backpressure, status timing and
  diagnostics; record measured closure (expected ≤50, ~43).
- [x] 1.3 Run targeted tests and probes: `nexigen_hw_can_bridge_tests`,
  `nexigen_hw_can_transport_tests`, `nexigen_can_client_tests` (COM tree);
  `python3 cmake/check_header_closure.py --root . --report` (CAN closures
  below 50); `python3 cmake/check_public_surface.py --root .`;
  `python3 cmake/check_layering.py --root .`; `python3
  cmake/check_link_graph.py --root .`; `python3 cmake/check_complexity.py
  --threshold 15`.

## 2. Budgets, samples and measurements

- [x] 2.1 Add measured rows for `hw/can/com/can_receiver.hpp` and
  `hw/can/com/can_transmitter.hpp` to `cmake/header-closure-budget.tsv`
  (budget = measured closure, ≤50; notes name ADR 0079 and declaration-surface
  split; 40 → 42 rows). Update `quality/build-budget.tsv`
  `header_closure_over_50` from `4 4 - 0075-shrink-module-namespace-exceptions.md`
  to `2 2 - 0079-compile-surface-wave6.md`; keep all other rows unchanged.
  Run `python3 cmake/check_header_closure.py --root . --report` and
  `python3 cmake/check_build_budget.py --root .`.
- [x] 2.2 Append `hw/can/com/can_receiver.hpp` and
  `hw/can/com/can_transmitter.hpp` to `cmake/header-cost-sample.txt` with
  reasons (wave-6 public >50 closure audit: declaration surface over compiled
  Impl), 47 → 49 rows. Run `python3 cmake/measure_header_cost.py --build-dir
  build-release-com --runs 5 --warmup 1` sequentially on a quiet host after
  the code change; update `quality/header-cost.tsv` (49 rows, protocol v1,
  date 2026-12-21). Compare unchanged controls against the calibration
  baseline under ADR 0060 (≤15 % median drift and stable spread required to
  cite timing; otherwise record inconclusive and re-run). Record before/after
  closures, timings, control drift and verdict.
- [x] 2.3 Add `docs/adr/0079-compile-surface-wave6.md` (Accepted, 2026-12-21)
  recording the CAN bridge declaration-surface refactor, closures 55/53 →
  measured, `header_closure_over_50` 4 → 2 lowering, 40 → 42 closure-budget
  rows, 47 → 49 header-cost sample and calibrated after timings/verdict,
  public API/behavior preservation and cold-allocation delta, rejected
  alternatives (splitting `application_events.hpp`/`iceoryx2_logger.hpp`,
  demoting CAN headers to detail, adding support headers, widening
  budgets/gates) and verification. Update
  `docs/agents/architecture-rules.md` rule 7.3 (2/2 met after ADR 0079;
  history ADR 0065/0075) and Refinement log; `docs/agents/quality-gates.md`
  build-budget row/closure-budget section/header-cost sample 49/current
  values/accepted residual floors (2 public headers >50: `application_events.hpp`
  70, `iceoryx2_logger.hpp` 63; other measured floors retained);
  `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md` compile-surface
  summaries; `quality/traceability.tsv` notes; `CHANGELOG.md`.

## 3. Verification and archive

- [x] 3.1 Run static gates sequentially: `openspec validate
  compile-surface-wave6 --strict`; `python3
  cmake/check_header_closure.py --root . --report`; `python3
  cmake/check_build_budget.py --root .`; `python3
  cmake/check_public_surface.py --root .`; `python3
  cmake/check_layering.py --root .`; `python3 cmake/check_link_graph.py
  --root .`; `python3 cmake/check_detail_privacy.py --root .`; `python3
  cmake/check_definitions_support.py --root .`; `python3
  cmake/check_json_free.py --root .`; `python3
  cmake/check_com_dependencies.py --root .`; `python3
  cmake/check_header_prints.py --root .`; `python3
  cmake/check_architecture_docs.py --root .`; `python3
  cmake/check_docs_links.py --root .`; `python3 cmake/check_vocabulary.py
  --root .`; `python3 cmake/check_complexity.py --threshold 15`; `python3
  cmake/check_traceability.py --root .`; `python3 cmake/check_ratchet.py
  --root .`; `scripts/run-quality-gates.sh`; `python3
  cmake/report_test_cycle.py --self-test`; `openspec validate --archived
  --strict` (361 passed / 0 failed before archive after calibration closeout).
- [x] 3.2 Run targeted CAN/quality tests, configure equivalence both modes,
  install surface/packaging smoke in COM and COM-free modes, then
  `scripts/validate.sh --tier ci --j 64` (or canonical tiers), canonical
  coverage tiers and the full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; all PASS, zero failures, existing named
  skips only; no floors/exclusions/budgets changed beyond approved shrink
  rows; do not commit generated logs.
- [x] 3.3 Inspect `git diff --name-status` for planned files only (two CAN
  headers and two existing CAN cpp files, `cmake/header-closure-budget.tsv`,
  `quality/build-budget.tsv`, `cmake/header-cost-sample.txt`,
  `quality/header-cost.tsv`, `quality/traceability.tsv`, ADR 0079,
  `docs/agents/{architecture-rules,quality-gates}.md`,
  `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview*.md`, `CHANGELOG.md`, generated facts regions;
  no other production/CMake/ratchet changes). Run `graphify update .`, archive
  the change, run `python3 cmake/check_architecture_docs.py --root . --write`
  twice (second clean), verify facts: modules 19, headers 608 (556+52),
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 528,
  scenarios 4 363, ADRs 77 → 78, archived changes 361 → 362. Run
  `--check-change-facts` on the new archive and all predecessor archives with
  `expected-facts.tsv`; append `requirements: 1528`, `scenarios: 4363`,
  `adrs: 78`, `archived_changes: 362` corrections to their `amendment.md`
  files (exact references where missing) in the same commit.
- [x] 3.4 Run `scripts/run-quality-gates.sh` and `openspec validate --archived
  --strict`; verify green with `header_closure_over_50` 2/2,
  `header-closure: ok (42 header(s))`, header-cost sample 49, `openspec list`
  empty and `git status` clean after commit.
