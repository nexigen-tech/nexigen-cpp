# ADR 0074: Canview default timebase matches the viewer specification

- **Status:** Accepted
- **Date:** 2026-12-21
- **Change:** `canview-default-timebase`
- **Decision:** The default heatmap axis is `HardwareLanes` and shared-timebase
  mode selects `SharedHardware` through the model helper; shared-timebase
  divergence detection moves to `TimeContext` so the existing headless canview
  tests verify the warning condition without a GUI dependency.
- **Spec:** `hw/can/viewer` (`Cross-channel timebase is configurable`, scenarios
  `Default mode` and `Divergent clocks warning`) — implementation aligned to the
  existing requirement, no spec delta.
- **Resolves:** ADR 0072 bounded-evidence caveats for
  `hw/can/viewer#Default mode` and `hw/can/viewer#Divergent clocks warning`
- **Gates:** `openspec validate canview-default-timebase --strict`;
  `python3 cmake/gen_scenario_map.py --self-test` and `--root . --check`;
  `python3 cmake/check_ratchet.py --root .`;
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `scripts/run-quality-gates.sh`;
  `python3 cmake/report_test_cycle.py --self-test`; `nexigen_canview_tests` in
  a canview/viewers build; canonical coverage tiers and the full sequential
  eight-cell `scripts/run-test-matrix.sh -j 64`.

## Context

`hw/can/viewer` (`Cross-channel timebase is configurable`) states that the
viewer defaults to per-channel hardware time, that explicit shared-hardware
mode enables cross-channel deltas, T0 and a shared heatmap axis, that the
heatmap defaults to per-channel lanes (`Default mode`), and that divergent
channel session starts in shared mode display a warning without disabling the
mode (`Divergent clocks warning`).

ADR 0072 recorded two bounded-evidence caveats for that capability because the
implementation did not match the specification:

- `HeatmapWindow` defaulted its `axis_` member and `init()` reset to
  `SharedHardware`; `ui/canview_core.cpp::initialize()` never applied
  `config.shared_timebase`; and `ui/canview_views_ui.cpp::rebuild_heatmap()`
  hardcoded `HeatmapAxis::SharedHardware`, ignoring both the default and the
  explicit axis selector.
- Divergence threshold logic lived only in GUI-only
  `ui/canview_trace_ui.cpp` (`shared_timebase_diverges` and
  `check_shared_timebase`), so the headless `nexigen_canview_tests` target could
  only observe session starts differing by more than one second, not that the
  warning condition was detected while shared mode stayed enabled.

## Decision

### D1. Spec-aligned heatmap default and axis flow

- `HeatmapWindow::axis_` defaults to `HeatmapAxis::HardwareLanes`, and
  `HeatmapWindow::init()` resets it to `HeatmapAxis::HardwareLanes`.
- `default_heatmap_axis(bool shared_timebase)` is a `constexpr` model helper in
  `tools/nexigen-canview/model/heatmap.hpp` returning
  `HeatmapAxis::SharedHardware` when `shared_timebase` is true and
  `HeatmapAxis::HardwareLanes` otherwise.
- `ui/canview_core.cpp::initialize()` sets the initial axis after
  `state.heatmap.init(...)` using `default_heatmap_axis(config.shared_timebase)`.
- `ui/canview_views_ui.cpp::rebuild_heatmap()` passes `state.heatmap.axis()` to
  `HeatmapWindow::rebuild(...)` instead of hardcoding `SharedHardware`, so the
  initial default and the explicit axis selector (`UTC` / `HW lanes` /
  `Shared HW`) both persist. `HeatmapWindow::rebuild()` keeps setting
  `axis_ = axis` and leaves `Utc` / `HardwareLanes` / `SharedHardware` bucket
  math unchanged.

### D2. Model-level divergence detection

- `TimeContext::shared_timebase_diverges(std::uint64_t threshold_ns =
  1'000'000'000ULL) const noexcept` is declared in
  `tools/nexigen-canview/model/time_presenter.hpp` and implemented in
  `time_presenter.cpp`. It returns true only when at least two channels have a
  recorded session start and their maximum minus minimum start exceeds
  `threshold_ns` (strict `>`; exactly one second apart is not divergent). It is
  pure/const and neither inspects nor mutates `assume_shared_timebase`.
- `ui/canview_trace_ui.cpp::check_shared_timebase()` keeps its existing gate
  (`assume_shared_timebase` enabled and no warning already set), calls
  `state.time.shared_timebase_diverges()`, and on true sets
  `state.shared_time_warning` and the warning status text. The local duplicate
  threshold helper is removed; the warning never clears `assume_shared_timebase`
  or disables shared mode.

### D3. Tests in the existing headless target

- `tools/nexigen-canview/tests/time_test.cpp`:
  - `test_default_shared_timebase_mode()` keeps the default
    `assume_shared_timebase == false` and unavailable cross-channel delta/T0
    assertions beside `// @scenario hw/can/viewer#Default mode`, and adds the
    default-constructed/initialized `HeatmapWindow` `HardwareLanes` checks plus
    the `default_heatmap_axis(false/true)` mapping.
  - `test_divergent_shared_clocks_warning()` keeps the divergent starts and
    asserts `shared_timebase_diverges()` true (including the strict threshold
    boundary), false for a single-channel context and for starts within one
    second, and that shared mode remains enabled in every context.
- `tools/nexigen-canview/tests/heatmap_test.cpp` asserts the default and
  initialized `HeatmapWindow` axis is `HardwareLanes`, that
  `set_axis(SharedHardware)` is preserved and reported through `rebuild(...)`,
  and keeps the existing heatmap/axis/load/bit-activity checks.
- No new test files or targets; test cyclomatic complexity stays within the
  existing budget (target ≤ 12, hard ≤ 15).

### Rejected alternatives

- **Change the spec to default to `SharedHardware`:** rejected; per-channel
  hardware time is the documented, safer default and the mode should be an
  explicit opt-in (`--shared-timebase` / `shared_timebase`).
- **Keep divergence detection GUI-only:** rejected; the warning condition would
  stay untestable in the headless suite and could drift from the contract.
- **Keep hardcoded `SharedHardware` in `rebuild_heatmap()`:** rejected; it
  silently breaks the default lanes view and makes the axis selector useless on
  every rebuild.
- **Add a GUI-driven test target or ImGui dependency to the headless tests:**
  rejected; the detection condition belongs in the model, while rendering stays
  in the UI and the existing target remains lightweight.

## Consequences

- Production tool behavior now matches `hw/can/viewer`: per-channel lanes are
  the default heatmap axis, shared-timebase mode selects the shared axis
  initially, and the explicit axis selector persists across rebuilds.
- The divergent-clocks warning condition is model-level and covered by the
  existing headless canview test binary; the UI only owns the warning flag and
  status text.
- No public library header, `include/`, `src/`, CLI surface, CMake target,
  ratchet threshold, coverage exclusion or compile/test-cycle budget changes.
- No OpenSpec requirement or scenario text changes (`.openspec.yaml` keeps
  `skip_specs: true`); `quality/scenario-map.tsv` stays at 1 042 data rows /
  1 042 unique annotations (1 042 / 4 356 = 23.92 %) with 64 ratchet gates.
- After archive: modules 19, headers 620 (567 public + 53 detail),
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 526 and
  scenarios 4 356 unchanged; ADRs 72 → 73; archived changes 356 → 357.

## Verification

- Static gates: `openspec validate canview-default-timebase --strict`,
  `gen_scenario_map.py --self-test/--check`, `check_ratchet.py`,
  `check_traceability.py`, `check_architecture_docs.py`, `check_docs_links.py`,
  `check_vocabulary.py`, `check_complexity.py --threshold 15`,
  `scripts/run-quality-gates.sh`, `report_test_cycle.py --self-test`, and
  archived validation were run after implementation.
- Build/tests: `nexigen_canview_tests` in a canview/viewers configuration
  passed; canonical coverage tiers (`--tier coverage` 207 s, report 179.70 s ≤
  192 s; `--tier coverage-com` 341 s, report 282.30 s ≤ 309 s) and the full
  sequential eight-cell `scripts/run-test-matrix.sh -j 64` passed with only
  existing named skips and no budget/floor/exclusion changes; report-only
  `report_test_cycle.py --root .` warns only for debug-nocom (102 s > 101 s
  budget) with no budget tightened.
- Archive facts: verified with `expected-facts.tsv` and append-only
  `amendment.md` facts corrections on all 25 predecessor archives; all 26
  archives pass `--check-change-facts` and `openspec validate --archived
  --strict` passes 357 / 0 after archive.
