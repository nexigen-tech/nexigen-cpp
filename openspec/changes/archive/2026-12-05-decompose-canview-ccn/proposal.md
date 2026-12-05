# Proposal

## Why

`nexigen-canview` passes the complexity gate (zero functions above the hard limit of 15), but the monitor-tool-recipe's predicted "tail effect" is fully present: ~26 production functions sit at 13–15 CCN, four of them at the hard limit, and the tool mean is 3.29 against a 3.0 target. Until these tails are closed, the canview/logview unification (extracting the shared frame loop, `PaneSpec` and panel builders into `tools/support/ui/`) cannot start cleanly, because the mechanism is still buried inside limit-bound functions.

## What Changes

- Decompose every production function at CCN 14–15 down to <= 12, using the three recipe patterns already paid for in logview (phase orchestrator, descriptor/step table, per-group builder); functions at 13 are split where cheap and otherwise allowed to stay under the target.
- Split the flat 2D heatmap cell renderer as well, so the tool needs no complexity allowlist entry.
- Bring the tool mean CCN from ~3.29 to <= 3.0.
- No behavior change: identical `--help`, CLI parsing, model outputs, pane rendering, test names and golden behavior.

## Capabilities

None. This is a pure internal refactor of an existing tool with no spec-level behavior change; the change opts out of specs (`skip_specs: true`). The complexity discipline is already specified by `quality/code-structure`; this change only moves the tool below the recipe's 12/3.0 targets.

## Impact

- **Code**: `tools/nexigen-canview/` only — `ui/canview_window.cpp` (draw functions, `workspace_loop`), `model/` (`resource_guard`, `can_view`, `filter_criteria`, `session_import`, `time_presenter`, `session_record`, `overwrite_table`), `canopen/` (`pdo_decoder`, `sdo_decoder`, `canopen_decoder`, `canopen_reindex`), `backend/capture_thread.cpp`, `cli.cpp`. No library (`include/nexigen`, `src/`) or other tool is touched.
- **API**: none — no public signature changes; decomposition only introduces file-local helper functions.
- **Performance / latency / memory**: no change. This is a structural refactor of cold-path UI/model/CLI functions; it adds no hot-path work, no allocation, no new thread, and no new concurrent or atomic state. Function boundaries move, but the executed instruction path is equivalent.
- **Tests**: existing test names and expected outputs unchanged; a split is verified by the complexity gate, the CTest suite, and (for the UI) the existing `ui_*` scripted tests.
