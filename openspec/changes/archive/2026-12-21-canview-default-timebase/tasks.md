# Tasks

Run builds/tests/coverage/matrix sequentially with `-j 64`; never run two
heavy jobs concurrently (AGENTS.md). Scope: canview model/UI production fix,
existing tool-local tests, ADR/CHANGELOG/scenario-map line refresh and docs
facts. No public library header/`include/`/`src/`/CLI/CMake target/ratchet
threshold/coverage exclusion/compile/test-cycle budget changes. Keep test CCN
≤12 target (≤15 hard); no sleeps/retries/quarantine.

## 0. Baseline

- [x] 0.1 Confirm clean baseline at `HEAD 275d47fd`: 19 modules, 620 headers
  (567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
  1 526 requirements, 4 356 scenarios, 72 ADRs, 356 archived changes; no active
  changes. `quality/scenario-map.tsv` = 1 042 data rows at 23.92 %, 64 ratchet
  gates; all 25 archives with `expected-facts.tsv` pass `--check-change-facts`.
  Confirm current `nexigen_canview_tests` baseline and `hw/can/viewer` spec
  scenarios `Default mode`/`Divergent clocks warning`.

## 1. Implement spec-aligned default timebase behavior

- [x] 1.1 In `tools/nexigen-canview/model/heatmap.hpp`/`.cpp` change the
  `HeatmapWindow` default `axis_` initializer and `init()` reset to
  `HeatmapAxis::HardwareLanes`; add
  `constexpr HeatmapAxis default_heatmap_axis(bool shared_timebase) noexcept`
  returning `SharedHardware` when true and `HardwareLanes` when false; keep
  `set_axis`/`axis`/rebuild math and `Utc`/`HardwareLanes`/`SharedHardware`
  bucket behavior unchanged.
- [x] 1.2 In `tools/nexigen-canview/ui/canview_core.cpp::initialize()` set the
  initial heatmap axis from `config.shared_timebase` after
  `state.heatmap.init(...)` (using `default_heatmap_axis`); in
  `tools/nexigen-canview/ui/canview_views_ui.cpp::rebuild_heatmap()` pass
  `state.heatmap.axis()` to `HeatmapWindow::rebuild(...)` instead of
  `HeatmapAxis::SharedHardware`, so the default and the explicit axis selector
  both persist.
- [x] 1.3 In `tools/nexigen-canview/model/time_presenter.hpp`/`.cpp` add
  `TimeContext::shared_timebase_diverges(std::uint64_t threshold_ns =
  1'000'000'000ULL) const noexcept` returning true only when at least two
  channels have session starts and `max - min > threshold_ns` (strict `>`,
  pure/const, no mutation of `assume_shared_timebase`). Update
  `tools/nexigen-canview/ui/canview_trace_ui.cpp::check_shared_timebase()` to
  call this helper while keeping the existing shared-mode guard, warning flag
  and status text; remove the local duplicate divergence helper. Warning must
  not clear `assume_shared_timebase` or disable shared mode.

## 2. Strengthen existing headless canview tests

- [x] 2.1 Update `tools/nexigen-canview/tests/time_test.cpp`:
  - in `test_default_shared_timebase_mode()` add assertions that a default
    `HeatmapWindow`/`init()` reports `HeatmapAxis::HardwareLanes` and that
    `default_heatmap_axis(false)` is `HardwareLanes` while
    `default_heatmap_axis(true)` is `SharedHardware`; keep existing
    `assume_shared_timebase == false` and cross-channel delta/T0 assertions
    beside the `// @scenario hw/can/viewer#Default mode` annotation;
  - in `test_divergent_shared_clocks_warning()` assert
    `context.shared_timebase_diverges() == true` for the divergent starts,
    false for a single-channel context and for starts within the 1 s threshold
    (e.g. 0.5 s apart), and that `context.assume_shared_timebase` remains true;
    keep the `// @scenario hw/can/viewer#Divergent clocks warning` annotation
    adjacent to the checks.
- [x] 2.2 Update `tools/nexigen-canview/tests/heatmap_test.cpp`: assert a
  default-constructed/initialized `HeatmapWindow` axis is `HardwareLanes`;
  assert `set_axis(SharedHardware)` is preserved and reported after
  `rebuild(...)`; keep existing heatmap/axis/load/bit-activity assertions.
  No new test files or targets; keep existing test names/order and
  deterministic behavior.
- [x] 2.3 Regenerate `quality/scenario-map.tsv` with `python3
  cmake/gen_scenario_map.py --root .` if annotation line numbers shift;
  verify **1 042 data rows / 1 042 unique annotations**, global 1 042/4 356 =
  23.92 %, 0 duplicate headings, `--self-test` and `--check` green, 64 ratchet
  gates unchanged.

## 3. ADR, caveat resolution and CHANGELOG

- [x] 3.1 Add `docs/adr/0074-canview-default-timebase.md` (Accepted,
  2026-12-21) recording the spec-aligned default heatmap axis, config-driven
  initial axis, `state.heatmap.axis()` rebuild flow, model-level divergence
  helper, rejected alternatives (change spec to SharedHardware default;
  GUI-only warning detection; hardcoded rebuild; new GUI test target),
  consequences and verification. Add a follow-up note to
  `docs/adr/0072-scenario-traceability-wave4.md` marking only its
  `hw/can/viewer#Default mode` and `hw/can/viewer#Divergent clocks warning`
  bounded-evidence caveats resolved by ADR 0074; keep logging/exec caveats and
  historical text intact.
- [x] 3.2 Add an Unreleased `canview-default-timebase` section to
  `CHANGELOG.md` recording the behavior fix, model seam, test strengthening,
  ADR 0074 and unchanged scenario/ratchet counts; verify no active doc
  contradicts `HardwareLanes` default or the shared-mode axis flow.

## 4. Verification and archive

- [x] 4.1 Run static gates sequentially: `openspec validate
  canview-default-timebase --strict`;
  `python3 cmake/gen_scenario_map.py --self-test` and `--root . --check`;
  `python3 cmake/check_ratchet.py --root .`;
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `scripts/run-quality-gates.sh`; `python3 cmake/report_test_cycle.py
  --self-test`; `openspec validate --archived --strict` (356 passed / 0
  failed before archive).
- [x] 4.2 Build and run `nexigen_canview_tests` in a canview/viewers tree
  (`scripts/validate.sh --tier viewers --j 64` or configured
  `-DNEXIGEN_BUILD_CANVIEW=ON` build); confirm all canview headless tests pass,
  `Default mode`/`Divergent clocks warning` annotations remain truthful and
  no GUI dependency was added to the headless target. Run affected quality
  tests (`check_docs_links`, `check_architecture_docs` self-test if needed).
- [x] 4.3 Run canonical coverage tiers sequentially with `-j 64`
  (`scripts/validate.sh --tier coverage`, `--tier coverage-com` with
  `NEXIGEN_ICEORYX2_SOURCE_DIR` as required; coverage-com builds headless
  canview) and full sequential eight-cell `scripts/run-test-matrix.sh -j 64`;
  all PASS, zero failures, existing named skips only; no floor/exclusion/
  budget changes. Run `report_test_cycle.py --root .` report-only; do not
  tighten budgets. Do not commit generated logs.
- [x] 4.4 Inspect `git diff --name-status` for planned files only (canview
  model/UI/test files, scenario-map line refresh if needed, ADR 0072/0074,
  CHANGELOG, generated facts regions; no public library header/`include/`/
  `src/`/CLI/CMake target/ratchet threshold/budget edits). Run
  `graphify update .`, archive the change, run
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean), verify facts: modules 19, headers 620 (567+53), `source_cpp` 249,
  CLI tools 20, capabilities 198, requirements 1 526, scenarios 4 356
  unchanged; ADRs 72 → 73, archived changes 356 → 357. Run
  `--check-change-facts` on the new archive and all 25 predecessor archives
  with `expected-facts.tsv`; append `adrs: 73` / `archived_changes: 357`
  corrections to their `amendment.md` files (and exact references where
  missing) in the same commit; verify `scripts/run-quality-gates.sh` green,
  `openspec list` empty and `git status` clean after commit.
