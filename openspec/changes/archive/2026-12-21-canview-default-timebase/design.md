# Design

## Context

Baseline is clean `HEAD 275d47fd` (2026-12-21): 19 modules, 620 headers
(567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
1 526 requirements, 4 356 scenarios, 72 ADRs, 356 archived changes; no active
changes. `quality/scenario-map.tsv` holds 1 042 data rows at 23.92 % with 64
ratchet gates; all 25 archived changes with `expected-facts.tsv` pass
`--check-change-facts`.

Current implementation gaps:

- `HeatmapWindow` declares `axis_{HeatmapAxis::SharedHardware}` and
  `HeatmapWindow::init()` resets to `SharedHardware`;
- `ui/canview_core.cpp::initialize()` calls `state.heatmap.init(...)` without
  applying `config.shared_timebase`;
- `ui/canview_views_ui.cpp::rebuild_heatmap()` hardcodes
  `HeatmapAxis::SharedHardware`, so the axis selector (`draw_heatmap_axis_controls`)
  is overwritten on every rebuild;
- `ui/canview_trace_ui.cpp` owns `shared_timebase_diverges` and
  `check_shared_timebase`, so the warning condition is not reachable from
  `nexigen_canview_tests` (headless target does not link GUI UI sources).

The existing spec `hw/can/viewer` (`Cross-channel timebase is configurable`)
requires: default per-channel hardware time; explicit shared-hardware mode
enabling cross-channel deltas, T0 and a shared heatmap axis; Default mode
heatmap defaults to per-channel lanes; Divergent clocks warning when shared
mode is enabled and channel session starts diverge beyond threshold, without
disabling the mode.

## Goals / Non-Goals

**Goals:**

- Make the default heatmap axis `HardwareLanes` and make shared-timebase mode
  select `SharedHardware` as the initial axis, while preserving the explicit
  axis control through `rebuild()`.
- Move shared-timebase divergence detection into the model (`TimeContext`) so
  headless tests verify the warning condition and that shared mode remains
  enabled.
- Strengthen the existing `Default mode` and `Divergent clocks warning`
  annotations/tests without adding scenarios, changing specs or adding test
  targets; record the decision in ADR 0074 and mark ADR 0072 caveats resolved.

**Non-Goals:**

- No OpenSpec requirement/scenario changes; no new `hw/can/viewer` scenarios;
  no scenario-map row count/share change.
- No changes to public library headers, `include/`, `src/`, CLI/config schema,
  CMake targets, other viewers, latency gates, ratchet thresholds, coverage
  exclusions or budgets.
- No GUI-driven test target or ImGui dependency added to headless tests; the
  warning rendering itself stays in UI, but the detection condition is
  model-level and tested.

## Decisions

### D1. Spec-aligned heatmap default and axis flow

- `HeatmapWindow::axis_` default initializer and `init()` reset to
  `HeatmapAxis::HardwareLanes`.
- Add `constexpr HeatmapAxis default_heatmap_axis(bool shared_timebase) noexcept`
  in `model/heatmap.hpp`: returns `SharedHardware` when `shared_timebase` is
  true, otherwise `HardwareLanes`.
- `canview_core.cpp::initialize()` sets the initial axis after
  `state.heatmap.init(...)`:
  `state.heatmap.set_axis(default_heatmap_axis(config.shared_timebase))`.
- `canview_views_ui.cpp::rebuild_heatmap()` passes
  `state.heatmap.axis()` to `HeatmapWindow::rebuild(...)` instead of
  `HeatmapAxis::SharedHardware`; the existing axis combo (`UTC` / `HW lanes` /
  `Shared HW`) then actually controls subsequent rebuilds.
- `HeatmapWindow::rebuild()` keeps setting `axis_ = axis` so
  `axis()`/`to_string()` report the effective axis; no behavior change to
  `Utc`/`HardwareLanes`/`SharedHardware` bucket math.

### D2. Model-level divergence detection

Add to `TimeContext` in `model/time_presenter.hpp` (implementation in
`model/time_presenter.cpp`):

```cpp
[[nodiscard]] bool
shared_timebase_diverges(std::uint64_t threshold_ns = 1'000'000'000ULL) const noexcept;
```

It returns `true` only when at least two channels have `session_started`, and
`maximum - minimum > threshold_ns` (strict `>` as before; exactly 1 s apart is
not divergent). It is pure/const and does not inspect or mutate
`assume_shared_timebase`; the UI decides whether shared mode is active.

Update `ui/canview_trace_ui.cpp::check_shared_timebase()` to keep the existing
gate (`if (!state.time.assume_shared_timebase || state.shared_time_warning)
return;`), call `state.time.shared_timebase_diverges()`, and on true set
`state.shared_time_warning = true` and the existing status text. Remove the
local `shared_timebase_diverges` helper; no warning display or shared-mode
disable behavior changes (warning does not clear `assume_shared_timebase`).

### D3. Tests (existing headless canview target only)

- `tools/nexigen-canview/tests/time_test.cpp`:
  - `test_default_shared_timebase_mode()`: keep existing cross-channel
    delta/T0 unavailability assertions; add `HeatmapWindow` default/init axis
    `HardwareLanes` and `default_heatmap_axis(false) == HardwareLanes`,
    `default_heatmap_axis(true) == SharedHardware`; keep annotation
    `// @scenario hw/can/viewer#Default mode` adjacent to the checks.
  - `test_divergent_shared_clocks_warning()`: keep existing divergent starts
    and `assume_shared_timebase == true`; add
    `context.shared_timebase_diverges() == true`, below-threshold/single-channel
    false checks (e.g. a context with one channel or starts 0.5 s apart) and
    assert `context.assume_shared_timebase` remains true; keep annotation
    `// @scenario hw/can/viewer#Divergent clocks warning`.
- `tools/nexigen-canview/tests/heatmap_test.cpp`: assert `HeatmapWindow`
  default/init axis is `HardwareLanes`; `set_axis(SharedHardware)` then
  `rebuild(...)` preserves/reports `SharedHardware`; existing `HardwareLanes`
  rebuild checks stay.
- No new test files/targets; keep test CCN ≤15 (≤12 target); deterministic,
  no sleeps/retries.

### D4. ADR and records

Add `docs/adr/0074-canview-default-timebase.md` (Accepted, 2026-12-21)
recording: context (ADR 0072 bounded-evidence caveats, spec requirement),
decision (HardwareLanes default, `default_heatmap_axis`, config-driven initial
axis, `state.heatmap.axis()` rebuild, model divergence helper), rejected
alternatives (change spec to SharedHardware default; keep GUI-only detection;
keep hardcoded SharedHardware; add GUI test target), consequences and
verification. Add an append-only follow-up note to ADR 0072 (not rewriting its
historical mapping) that ADR 0074 resolves the `Default mode` and
`Divergent clocks warning` bounded-evidence caveats; leave logging/exec
caveats untouched. Add an Unreleased `canview-default-timebase` section to
`CHANGELOG.md`. Regenerate `quality/scenario-map.tsv` if test line numbers
shift (same 1 042 rows / 23.92 %, 64 ratchet gates). After archive,
`--write` updates generated facts regions; ADRs 72 → 73, archived changes
356 → 357.

### D5. Verification and archive

- `openspec validate canview-default-timebase --strict`;
  `python3 cmake/gen_scenario_map.py --root . --check` (1 042 rows / 23.92 %,
  0 duplicate headings); `check_ratchet.py --root .` (64 gates);
  `check_architecture_docs.py --root .`; `check_docs_links.py`;
  `check_vocabulary.py`; `check_complexity.py --threshold 15`;
  `scripts/run-quality-gates.sh`; `report_test_cycle.py --self-test`.
- Build and run `nexigen_canview_tests` in a canview/viewers configuration
  (`scripts/validate.sh --tier viewers --j 64` or existing
  `build-canview` with `-DNEXIGEN_BUILD_CANVIEW=ON`), plus affected suites and
  canonical coverage tiers sequentially with `-j 64` (coverage-com builds the
  headless canview target) and full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; all pass, existing named skips only; no
  budgets/exclusions changed.
- Archive: `graphify update .`, archive, `--write` twice clean, verify facts:
  modules 19, headers 620 (567+53), `source_cpp` 249, CLI 20, capabilities
  198, requirements 1 526, scenarios 4 356 unchanged; ADRs 72 → 73,
  archived changes 356 → 357. Run `--check-change-facts` on the new archive
  and all 25 predecessor archives with `expected-facts.tsv`; append
  `adrs: 73` / `archived_changes: 357` corrections to their `amendment.md`
  files (with exact references where missing) in the same commit; verify
  `scripts/run-quality-gates.sh` green and `openspec list` empty / `git status`
  clean.
