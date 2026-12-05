# Tasks

## 1. Baseline and model decomposition

- [x] 1.1 Record the baseline inventory (`python3 cmake/check_complexity.py --threshold 12 tools/nexigen-canview`) and verify the gate is green at threshold 15 before any edit
- [x] 1.2 Split `CanView::copy_state_from` (15 CCN) to <= 12 by repeating logview's clone decomposition; verify `nexigen_canview_tests` (views tests) pass
- [x] 1.3 Split `ResourceGuard::evaluate` (15) into per-resource `check_*` helpers; verify the model tests pass
- [x] 1.4 Split the 14-CCN model functions (`FilterCriteria::text_matches`, `SessionImporter::parse`, `TimePresenter::delta`, `session_record::from_json`) to <= 12; verify model tests pass
- [x] 1.5 Split the 13-CCN model functions (`OverwriteTable::update`, `check_length`, `payload_from_hex`); verify model tests pass

## 2. UI decomposition

- [x] 2.1 Decompose `workspace_loop` (14) into phases (recipe 7.1); verify the `ui_smoke`/`ui_views` scripted tests pass
- [x] 2.2 Split `draw_trace` (15), `draw_view` (14) and `draw_clone_modal` (14) via per-group builders (7.3); verify scripted UI tests pass
- [x] 2.3 Split the 13-CCN draw functions (`draw_find_controls`, `draw_trace_controls`, `draw_overwrite`, `draw_rename_modal`) via per-group builders; verify scripted UI tests pass
- [x] 2.4 Replace `handle_clipboard_hotkeys` (14) with a descriptor table (7.2); verify `ui_focus`/`ui_actions` tests pass
- [x] 2.5 Split `draw_heatmap_plot` (15) into value-collection, missing-warning and hover helpers so no canview production function is above 12; verify the production gate passes at threshold 12 with no allowlist entry

## 3. CanOpen, backend, and CLI

- [x] 3.1 Split `CanOpenReindexer::step` (14), `CanOpenDecoder::render_presented` (14) and the 13-CCN decoders (`convert_signal`, `render_sdo_event`, `render_result_stateless`); verify canview tests pass
- [x] 3.2 Split `CaptureThread::start_channel` (14) into setup phases and `on_message` (13) by frame kind; verify the capture tests pass
- [x] 3.3 Replace `parse_flag` (14) and `parse_run_option` (14) with a flag/value descriptor table (7.2); verify `--help`, unknown-flag and no-arg CLI output is byte-identical

## 4. Verification

- [x] 4.1 Run `check_complexity.py --threshold 15` (0 breaches) and `--threshold 12` on the canview production directories (no production function above 12; test fixtures are out of the production budget per design Risks); verify the headroom report is clean
- [x] 4.2 Confirm the tool mean CCN <= 3.0 over the production directories with `lizard` (measured 2831 CCN / 947 functions = 2.989); the `nexigen_complexity_gate` stays green at its threshold-15 contract (no mean check was added, per the review decision)
- [x] 4.3 Run `clang-format --dry-run --Werror` on every touched file; verify clean
- [x] 4.4 Run `graphify update .`; verify the graph rebuilds without error
- [ ] 4.5 Build and pass 100% of unit tests under Debug, Release (`-O3 -march=native -flto` with latency gates), ThreadSanitizer (`-DNEXIGEN_ENABLE_TSAN=ON`), and AddressSanitizer (`-DNEXIGEN_ENABLE_ASAN=ON`); verify all four configurations are green

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Follow-up (out of scope here): extract the now-clean frame loop / `PaneSpec` / panel builders into `tools/support/ui/` once both tools have golden-pane tests (recipe section 11).
