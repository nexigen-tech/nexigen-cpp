# Proposal

## Why

The GUI monoliths of `nexigen-canview` and `nexigen-logview` were decomposed into domain-focused private UI modules (ADR 0054 and ADR 0055), and both tools now keep all production functions within the 12-CCN target. That clears the main precondition of the viewer unification checkpoint in `docs/agents/monitor-tool-recipe.md`:

- the three viewers share only generic helpers in `tools/viewer-common/` (theme, splash image, ECO trigger, resource guard and resource mode, ADR 0027);
- `canview` and `logview` each have scripted Xvfb tests with exact output lines, but **no golden pane-list test**, and their fixed pane titles are hardcoded strings in separate draw functions and dock layout builders;
- `PaneSpec` exists only in `nexigen-videoview` (`ui/pane_spec.{hpp,cpp}`, 19 + 23 lines) and drives both its frame loop and `tests/pane_list_test.cpp`;
- `process_cpu_ns()` is duplicated verbatim in all three viewers (`canview_core.cpp`, `logview_controls.cpp`, `videoview_window.cpp`);
- the recipe and architecture sections still name `tools/support/ui/` as the planned shared kit, although the actual shared layer is `tools/viewer-common/` with its GUI-free and GUI-only targets.

Measured baseline on 2026-12-19 (clean tree at `fadcb65`):

| Fact | Value |
|---|---:|
| capabilities / requirements / scenarios | 196 / 1 508 / 4 301 |
| ADRs / archived changes | 54 / 322 |
| installed headers / `src` `.cpp` | 620 (567 public + 53 detail) / 249 |
| `header_ratio` measured / ceiling | 1.435 (567 / 395 `.cpp`) / 1.436 |
| `public_headers` / `json_reach_share` / `json_direct_carriers` / `header_closure_over_50` | 567 / 7.9 % / 16 / 3 |
| viewer tests | 47 CTest entries across `canview`, `logview`, `videoview` and `viewer-common` |

Without golden pane-list coverage, any later UI refactor or shared-mechanism extraction is a blind edit. Without a recorded inventory decision, the duplicated pure helpers and the deferred mechanism groups remain ambiguous. This change pins the pane lists first, extracts **only** the generic mechanisms that are unambiguously safe (the pane descriptor and process CPU-time sampling), and records the item-by-item keep/unify/defer decisions in ADR 0056.

## What Changes

- **Shared pane descriptor (GUI-free core).** Add the header-only
  `tools/viewer-common/include/nexigen/viewer/pane_spec.hpp` with
  `nexigen::viewer::PaneSpec` (`label`, `id`). It is tool-private, has no ImGui/GLFW
  dependency, adds no target or link edge, and adds no `.cpp`.
- **Per-viewer pane tables and golden pane-list tests (all three viewers).** Each viewer keeps its own fixed pane table and exposes `pane_specs()` plus `pane_label(id)` in its private UI directory; fixed pane window titles and default dock-layout names use the table labels, so the golden list cannot drift from the rendered window names. Dynamic per-view windows, modals/popups and conditional auxiliary panels stay outside the fixed table.
  - `nexigen-videoview`: migrate `ui/pane_spec.{hpp,cpp}` to `ui/pane_table.{hpp,cpp}` over the shared type (the rename also avoids a basename collision in `check_viewer_duplication.py`); keep the 4-pane table `Streams → Video → Controls → Stats`, use `pane_label()` in `draw_pane`, and extend `tests/pane_list_test.cpp` with table/label checks.
  - `nexigen-canview`: add `ui/pane_table.{hpp,cpp}` with the fixed panes in draw order — `Toolbar` (`draw_toolbar`), `Channels & CANopen` (`draw_channels`), `Inspector` (`draw_inspector`), `Status` (`draw_status`), `Heatmap` (`draw_heatmap`); use `pane_label()` in the five fixed draw titles and in `build_dock_layout`; add headless `tests/pane_list_test.cpp` to the existing `nexigen_canview_tests` target, compiling `ui/pane_table.cpp` there without linking any GUI stack.
  - `nexigen-logview`: add `ui/pane_table.{hpp,cpp}` with the fixed panes in draw order — `Toolbar` (`draw_global_toolbar`), `Sources` (`draw_sources`), `Workspace` (`draw_workspace`), `Inspector` (`draw_inspector`), `Minimap` (`draw_minimap`), `Status` (`draw_status`); use `pane_label()` in the fixed draw titles and in `draw_default_layout`; add headless `tests/pane_list_test.cpp` to the existing `nexigen_logview_tests` target, compiling `ui/pane_table.cpp` there without linking any GUI stack.
  - Golden tests assert exact labels, ids and order plus `pane_label()` round-trip and unknown-id empty result. No new CTest name, no new CLI flag; all existing scripted UI output lines remain unchanged.
- **Shared process CPU-time sampling.** Add header-only
  `tools/viewer-common/include/nexigen/viewer/process_time.hpp` with
  `nexigen::viewer::process_cpu_ns()` (`CLOCK_PROCESS_CPUTIME_ID`, unchanged body) and
  replace the three duplicate definitions; remove the stale declarations from
  `canview_ui_state.hpp` and `logview_ui_state.hpp`. Monotonic clock sampling stays per
  viewer because `logview` uses `CLOCK_MONOTONIC_RAW` while `canview`/`videoview` use
  `steady_clock`. Extend `viewer_common_test.cpp` with pane-descriptor and process-time
  checks.
- **Inventory ADR and docs.** Add `docs/adr/0056-viewer-ui-convergence.md` with the
  measured baseline, exact unify/keep/defer inventory across all three viewers and
  `viewer-common`, and the revisit triggers. Update
  `docs/agents/monitor-tool-recipe.md` (golden pane list marked implemented, shared
  location corrected to `tools/viewer-common`, unification checkpoint decisions and
  refinement log), `docs/agents/quality-gates.md` (shared layer contents, pane tests,
  `header_ratio` history), `docs/architecture.md` (viewer-common and viewer sections;
  remove the stale `tools/support/ui` deferral note), `CHANGELOG.md`,
  `GLOSSARY.md`/`GLOSSARY_RUS.md` (pane table and golden pane list terms), and the
  `quality/viewer-common` row in `quality/traceability.tsv`.
- **Spec delta.** Add a requirement to the existing `quality/viewer-common` capability
  for the shared GUI-free pane descriptor, per-viewer golden pane lists, and
  title/dock-label coupling (three scenarios). No other capability changes; runtime
  viewer behavior, CLI contracts and headless/CLI outputs are preserved.
- **Reference budget and facts.** Four new `tools/` translation units
  (`canview`/`logview` `ui/pane_table.cpp` and `tests/pane_list_test.cpp`) move the
  denominator 395 → 399; measured `header_ratio` is 567 / 399 = 1.421, so the
  shrink-only ceiling moves 1.436 → 1.422 in `quality/build-budget.tsv` under ADR 0056.
  `public_headers` 567, `json_reach_share` 7.9 %, `json_direct_carriers` 16 and
  `header_closure_over_50` 3 stay unchanged. After archive: capabilities stay 196;
  requirements 1 508 → 1 510; scenarios 4 301 → 4 304; ADRs 54 → 55; archived changes
  322 → 323; headers 620 (567 public + 53 detail), `source_cpp` 249, modules 19,
  cli_tools 20, targets 32 and edges 68 stay unchanged.

## Capabilities

### Modified Capabilities

- `quality/viewer-common`: the shared GUI-free layer owns the `PaneSpec` descriptor and
  the process CPU-time sampling; every GUI viewer owns a fixed pane table in draw order
  and a headless golden pane-list test, and its fixed pane titles/dock names come from
  that table. Duplication gating, headless GUI-free constraints and per-viewer domain
  ownership remain as specified in ADR 0027.

## Impact

- **Files:** new `tools/viewer-common/include/nexigen/viewer/{pane_spec,process_time}.hpp`;
  updated `tools/viewer-common/tests/viewer_common_test.cpp`; new
  `tools/nexigen-canview/ui/pane_table.{hpp,cpp}` and
  `tools/nexigen-canview/tests/pane_list_test.cpp`; updated canview UI titles/dock layout
  (`canview_config_ui.cpp`, `canview_views_ui.cpp`, `canview_window.cpp`,
  `canview_core.cpp`, `canview_ui_state.hpp`), `tests/{suite.hpp,main.cpp}` and
  `tools/nexigen-canview/CMakeLists.txt`; new
  `tools/nexigen-logview/ui/pane_table.{hpp,cpp}` and
  `tools/nexigen-logview/tests/pane_list_test.cpp` (+ test declaration header); updated
  logview UI titles/dock layout (`logview_controls.cpp`, `logview_panels.cpp`,
  `logview_window.cpp`, `logview_ui_state.hpp`), `tests/logview_model_test.cpp` and
  `tools/nexigen-logview/CMakeLists.txt`; renamed videoview
  `ui/pane_spec.{hpp,cpp}` → `ui/pane_table.{hpp,cpp}`, updated
  `ui/videoview_window.cpp`, `tests/pane_list_test.cpp` and
  `tools/nexigen-videoview/CMakeLists.txt`; `quality/build-budget.tsv`,
  `quality/traceability.tsv`, `docs/adr/0056-viewer-ui-convergence.md`,
  `docs/agents/{monitor-tool-recipe.md,quality-gates.md}`, `docs/architecture.md`,
  `GLOSSARY.md`, `GLOSSARY_RUS.md`, `CHANGELOG.md`; `openspec/changes/viewer-ui-convergence/specs/quality/viewer-common/spec.md`.
  No `include/nexigen/`, `src/`, public header, installed file, configure fixture,
  target or edge changes.
- **Performance / latency / memory:** none. `PaneSpec` tables are `constexpr` static
  arrays with `std::string_view`; `process_cpu_ns()` performs the same
  `clock_gettime(CLOCK_PROCESS_CPUTIME_ID)` call; golden pane tests are headless and
  allocation-free; no hot-path, frame-order, rendering or timing change.
- **Observability:** none; no telemetry, log format or user-visible output changes.
- **Gates:** headless `nexigen_viewer_common_tests`, `nexigen_canview_tests`,
  `nexigen_logview_tests`, `nexigen_videoview_tests`; all existing CLI/headless viewer
  tests; GUI COM viewer build with all Xvfb scripted UI tests; `nexigen_configure_equivalence`
  in COM and COM-free modes; `scripts/validate.sh --tier viewers -j 64`; both coverage
  tiers and the viewer-enabled coverage bucket check; complexity hard gate 15 and
  production target ≤ 12; `check_build_budget`, `check_viewer_duplication`,
  `check_traceability`, `check_vocabulary`, all static quality gates;
  `clang-format --dry-run --Werror`; full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; `openspec validate viewer-ui-convergence --strict`.
