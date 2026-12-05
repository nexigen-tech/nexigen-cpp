# Design

## Context

`nexigen-canview` is green on the hard gate (no function above 15) but carries the recipe's "tail effect": the baseline from `python3 cmake/check_complexity.py --threshold 12 tools/nexigen-canview` lists ~26 production functions at 13–15 CCN, four of them at the hard limit. `run_gui` itself is already decomposed (it does not appear above 12); what remains is the headroom cleanup that unlocks the future canview/logview unification. See `proposal.md` for motivation and `docs/agents/monitor-tool-recipe.md` for the discipline.

## Goals / Non-Goals

**Goals:**

- Every production function at CCN 14–15 → <= 12, with no allowlist entry.
- Tool mean CCN <= 3.0 (baseline 3.29).
- Identical behavior: `--help`/CLI output, model outputs, pane rendering, and test names unchanged.

**Non-Goals:**

- No canview/logview unification yet — this change only makes the mechanism *extractable*.
- No changes to `include/nexigen`, `src/`, other tools, or the shared GUI dependency pins.
- No new golden-pane test harness (that is a separate, recipe `[planned]` item).
- Test fixtures at 14–15 CCN are out of scope for the mean-CCN target (see Risks).

## Decisions

### D1 — Split everything to <= 12, no allowlist

The recipe's target is 12 (hard 15). Split every 14–15 production function to <= 12, including `draw_heatmap_plot`: its flat cell-value/hover/render phases split cleanly into helpers, so the tool needs no allowlist entry (review decision: split rather than allowlist). Functions at 13 are split where the split is free and left otherwise; the binding target is the mean, not a uniform <= 12.

### D2 — Function inventory & budget (the contract)

Current CCN measured 2026-12-05. `Current -> Target`; pattern column names the recipe decomposition.

| Area | Function (file:line) | Cur | Target | Pattern |
|---|---|---|---|---|
| model | `CanView::copy_state_from` (can_view.cpp:121) | 15 | 12 | 7.4 — repeat logview's clone split |
| model | `ResourceGuard::evaluate` (resource_guard.cpp:55) | 15 | 12 | per-resource `check_*` helpers |
| model | `FilterCriteria::text_matches` (filter_criteria.cpp:150) | 14 | 12 | split match modes |
| model | `SessionImporter::parse` (session_import.cpp:198) | 14 | 12 | per-section parse helpers |
| model | `TimePresenter::delta` (time_presenter.cpp:151) | 14 | 12 | extract magnitude/unit branch |
| model | `session_record::from_json` (session_record.cpp:192) | 14 | 12 | per-field readers |
| model | `OverwriteTable::update` (overwrite_table.cpp:241) | 13 | 12 | extract entry update |
| model | `check_length` (validate_for_view.cpp:9) | 13 | 12 | — |
| model | `payload_from_hex` (session_record.cpp:48) | 13 | 12 | — |
| ui | `draw_trace` (canview_window.cpp:1764) | 15 | 12 | 7.3 per-group builder |
| ui | `draw_heatmap_plot` (canview_window.cpp:2599) | 15 | 12 | value collect + hover helper |
| ui | `draw_view` (canview_window.cpp:2187) | 14 | 12 | 7.3 per-group builder |
| ui | `draw_clone_modal` (canview_window.cpp:2655) | 14 | 12 | split field groups |
| ui | `handle_clipboard_hotkeys` (canview_window.cpp:2826) | 14 | 12 | 7.2 descriptor table |
| ui | `workspace_loop` (canview_window.cpp:3069) | 14 | 12 | 7.1 phase orchestrator |
| ui | `draw_find_controls` (canview_window.cpp:1245) | 13 | 12 | 7.3 per-group builder |
| ui | `draw_trace_controls` (canview_window.cpp:1718) | 13 | 12 | 7.3 per-group builder |
| ui | `draw_overwrite` (canview_window.cpp:2101) | 13 | 12 | 7.3 per-group builder |
| ui | `draw_rename_modal` (canview_window.cpp:2705) | 13 | 12 | split field groups |
| canopen | `CanOpenReindexer::step` (canopen_reindex.cpp:28) | 14 | 12 | split phases |
| canopen | `CanOpenDecoder::render_presented` (canopen_decoder.cpp:255) | 14 | 12 | 7.2 case table |
| canopen | `convert_signal` (pdo_decoder.cpp:27) | 13 | 12 | — |
| canopen | `render_sdo_event` (sdo_decoder.cpp:60) | 13 | 12 | — |
| canopen | `render_result_stateless` (canopen_decoder.cpp:156) | 13 | 12 | — |
| backend | `CaptureThread::start_channel` (capture_thread.cpp:95) | 14 | 12 | split setup phases |
| backend | `CaptureThread::on_message` (capture_thread.cpp:294) | 13 | 12 | split by frame kind |
| cli | `parse_flag` (cli.cpp:55) | 14 | 12 | 7.2 flag table |
| cli | `parse_run_option` (cli.cpp:295) | 14 | 12 | 7.2 value table |
| cli | `parse_limit_option` (cli.cpp:266) | 13 | 12 | — |

### D3 — Apply the three logview-proven patterns, in area order

1. **Model first** (`copy_state_from`, `ResourceGuard::evaluate`, `SessionImporter::parse`, `TimePresenter::delta`) — pure, individually testable, no UI coupling.
2. **Then UI** (`workspace_loop` phases, per-group builders for the draw/controls, descriptor table for hotkeys).
3. **Then CanOpen/backend/cli** (case/step/flag tables).

The order keeps every commit green: each split is verified by `check_complexity.py --threshold 12`, the CTest suite, and (UI) the existing `ui_*` scripted tests.

### D4 — Mean close-out beyond the D2 inventory

After the D2 budget was split, the measured production mean was 3.10 (2773/895), above the 3.0 goal. Review decision: split the remaining CCN 10–12 production functions rather than re-baseline. Added splits: `run_gui`, `draw_heatmap_controls`, `draw_canopen_tab`, `check_shared_timebase`, `apply_find`, `draw_toolbar_actions`, `apply_import`, `handle_view_hotkeys`, `HeatmapWindow::column_for`, `CanViewConfig::from_json`/`apply_cli_overrides`, `parse_eds`, SDO event grouping, `EdsLibrary::load`, `CanOpenRegistry::bind`, `CanOpenDecoder::feed_frame`, `CaptureThread::start`, and `draw_heatmap_plot`. Final production mean 2831/947 = 2.99; the threshold-15 gate remains the enforcement contract.

### D5 — No new concurrent or atomic state

This change is structural only. `CaptureThread` keeps its existing threading model and memory orders unchanged; no `alignas(64)` cell, shard sizing, or `std::memory_order` choice is introduced or modified. A split that would move code across a thread boundary is out of scope.

## Risks / Trade-offs

- [Allowlist creep] Splitting to <= 12 is mechanical but tempting to allowlist instead of split. -> Mitigation: this change accepts no allowlist entries; every 14–15 splits.
- [Behavioral regression in UI] A draw split can reorder `SameLine`/`PushID` and change layout. -> Mitigation: `ui_smoke`/`ui_views`/`ui_focus` scripted tests assert exact output lines; run after each split.
- [Mean-CCN understatement] Test fixtures at 14–15 CCN are not in the production budget but are inside `tools/`. -> Trade-off: scope the mean-CCN target to production functions and note test fixtures as a follow-up; do not let them block the gate.
- [Future unification] This change deliberately does not extract `tools/support/ui/`; doing so before both tools have golden-output tests would freeze an unproven abstraction. -> Mitigation: keep helpers file-local for now.
