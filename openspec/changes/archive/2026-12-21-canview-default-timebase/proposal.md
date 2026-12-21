# Proposal

## Why

`scenario-traceability-wave4` honestly recorded two bounded-evidence caveats
for `hw/can/viewer` in ADR 0072:

- **`Default mode`:** the spec says the viewer defaults to per-channel
  hardware time and, when `shared_timebase` is false, the heatmap defaults to
  per-channel lanes (`HardwareLanes`). The headless test currently verifies
  only `assume_shared_timebase == false` and unavailable cross-channel
  delta/T0, while production `HeatmapWindow::init()` and its member default
  use `SharedHardware`, and `rebuild_heatmap()` in the UI always passes
  `HeatmapAxis::SharedHardware` (also ignoring the axis selector).
- **`Divergent clocks warning`:** the divergence threshold logic lives only in
  GUI-only `ui/canview_trace_ui.cpp` (`shared_timebase_diverges` /
  `check_shared_timebase`), so the headless test can only observe that session
  starts differ by >1 s, not that the warning condition is detected while
  shared mode stays enabled.

This is a real spec/implementation mismatch plus an untestable contract in the
canview model. The change fixes the implementation to match the existing
`hw/can/viewer` specification, moves divergence detection into the model,
strengthens the existing headless tests and records the decision in ADR 0074.
No OpenSpec requirement or scenario text changes.

Baseline on clean `HEAD 275d47fd` (2026-12-21): 19 modules, 620 headers
(567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
1 526 requirements, 4 356 scenarios, 72 ADRs, 356 archived changes; no active
changes. All 25 archived changes with `expected-facts.tsv` pass
`--check-change-facts`; scenario map is 1 042 / 4 356 = 23.92 % with 64
ratchet gates.

## What Changes

- **Default heatmap axis follows the shared-timebase mode:**
  - `HeatmapWindow` default member and `init()` use `HeatmapAxis::HardwareLanes`;
  - add a model-level `default_heatmap_axis(bool shared_timebase)` helper
    returning `SharedHardware` only when shared timebase is enabled;
  - `canview_core.cpp::initialize()` sets the initial heatmap axis from
    `config.shared_timebase`;
  - `canview_views_ui.cpp::rebuild_heatmap()` passes the window's current
    `state.heatmap.axis()` instead of hardcoding `SharedHardware`, so both the
    default and the explicit axis selector take effect.
- **Divergence detection moves to the model:** add a `TimeContext` helper
  (`shared_timebase_diverges(threshold_ns = 1'000'000'000ULL)`) in
  `time_presenter.hpp/.cpp` that reports whether session starts diverge beyond
  the threshold; `ui/canview_trace_ui.cpp::check_shared_timebase()` calls it
  and still sets the warning/status without disabling shared mode. Remove the
  duplicate GUI-only threshold function.
- **Strengthen existing headless tests (no new test files/targets):**
  - `tools/nexigen-canview/tests/time_test.cpp`: `Default mode` asserts the
    default `HardwareLanes` axis and the `default_heatmap_axis(false/true)`
    mapping in addition to unavailable cross-channel delta/T0;
    `Divergent clocks warning` asserts the model divergence helper (above and
    below threshold, single-channel false, shared mode remains enabled).
  - `tools/nexigen-canview/tests/heatmap_test.cpp`: assert `HeatmapWindow`
    default/init axis is `HardwareLanes` and `set_axis(SharedHardware)` is
    preserved through `rebuild`.
- **ADR 0074 and documentation:** add
  `docs/adr/0074-canview-default-timebase.md` (Accepted, 2026-12-21) recording
  the spec-aligned default, the model seam for divergence detection, rejected
  alternatives and verification; add a follow-up note to ADR 0072 marking its
  two `hw/can/viewer` bounded-evidence caveats resolved; add an Unreleased
  `canview-default-timebase` CHANGELOG section. Regenerate
  `quality/scenario-map.tsv` if test line numbers shift (row count/share
  unchanged: 1 042 rows / 23.92 %); update active facts regions after archive.

## Capabilities

### Modified Capabilities

None. The change makes the existing `hw/can/viewer` specification true in
production and strengthens existing annotations; no requirement or scenario
text changes (`.openspec.yaml` sets `skip_specs: true`).

## Impact

- **Production tool code:** `tools/nexigen-canview/model/heatmap.hpp`,
  `tools/nexigen-canview/model/heatmap.cpp`,
  `tools/nexigen-canview/model/time_presenter.hpp`,
  `tools/nexigen-canview/model/time_presenter.cpp`,
  `tools/nexigen-canview/ui/canview_core.cpp`,
  `tools/nexigen-canview/ui/canview_views_ui.cpp`,
  `tools/nexigen-canview/ui/canview_trace_ui.cpp`. No public library header,
  `include/`, `src/`, CLI surface or CMake target changes.
- **Tests:** `tools/nexigen-canview/tests/time_test.cpp` and
  `tools/nexigen-canview/tests/heatmap_test.cpp` (existing
  `nexigen_canview_tests` target; no new test file/target).
- **Quality metadata:** `quality/scenario-map.tsv` line numbers only if tests
  shift annotations (1 042 data rows / 1 042 unique annotations, 23.92 %,
  ratchet 64 gates unchanged); no `quality/ratchet.tsv` threshold change.
- **Docs/records:** `docs/adr/0074-canview-default-timebase.md`,
  `docs/adr/0072-scenario-traceability-wave4.md` follow-up note,
  `CHANGELOG.md`, generated facts regions after archive.
- **Gates:** `openspec validate canview-default-timebase --strict`;
  `python3 cmake/gen_scenario_map.py --root . --check`;
  `scripts/run-quality-gates.sh`; `nexigen_canview_tests` in a canview/viewers
  build (`scripts/validate.sh --tier viewers --j 64` or configured
  `-DNEXIGEN_BUILD_CANVIEW=ON` tree); canonical coverage tiers sequentially
  with `-j 64`; full sequential eight-cell `scripts/run-test-matrix.sh -j 64`.
- **Expected facts after archive:** modules 19, headers 620 (567 public + 53
  detail), `source_cpp` 249, CLI tools 20, capabilities 198, requirements
  1 526, scenarios 4 356 unchanged; ADRs **72 → 73**, archived changes
  **356 → 357**.
