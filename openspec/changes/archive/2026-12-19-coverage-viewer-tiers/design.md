# Design

## Context

See `proposal.md` — Why. Measured on 2026-12-19 at clean `HEAD` `8fad7fe`
(`viewer-ui-convergence` archived; no active changes):

- Facts: 19 modules, 32 targets, 68 edges, 620 headers (567 public + 53 detail),
  249 `src/` `.cpp`, 196 capabilities, 1 510 requirements, 4 304 scenarios, 55 ADRs,
  323 archived changes, 20 CLI tools. Build budget: `public_headers` 567,
  `header_ratio` measured 1.421 (567 / 399) ceiling 1.422, `json_reach_share` 7.9 %
  (45 / 567), `json_direct_carriers` 16, `header_closure_over_50` 3,
  `incremental_p95_ms` 1 523.9.
- Coverage infrastructure:
  - `scripts/validate.sh --tier coverage` configures `build-coverage` with
    `NEXIGEN_ENABLE_COVERAGE=ON`, `NEXIGEN_ENABLE_FAULT_INJECTION=ON`,
    `NEXIGEN_ENABLE_COM=OFF`, `NEXIGEN_BUILD_EXAMPLES=OFF` and runs `coverage -j 64`.
  - `scripts/validate.sh --tier coverage-com` configures a fresh
    `build-coverage-com` with COM + MCAP + fault injection + coverage and runs
    `coverage -j 64`; it passes no viewer flags, so the CMake defaults
    `NEXIGEN_BUILD_{CANVIEW,LOGVIEW,VIDEOVIEW}=OFF` leave all viewer targets out.
  - CI `.github/workflows/ci.yml` has the same split: a `coverage` job (seen at
    lines 180-248, default non-COM) and a `coverage-com` job (lines 338-372:
    fresh `build/coverage-com`, rust toolchain, coverage/COM/MCAP/fault injection,
    `cmake --build build/coverage-com --target coverage --parallel 2`). A separate
    `viewers` job (lines 296-336) only runs headless viewer tests with `*_GUI=OFF`.
  - `cmake/Coverage.cmake`: `_nexigen_coverage_scopes` starts with the non-COM
    modules; COM adds `com phm sm tools tools-hw synchro` and sets
    `_nexigen_coverage_total_scope com`; each `NEXIGEN_BUILD_*VIEW=ON` appends the
    viewer bucket. The loop over `quality/ratchet.tsv` sets
    `NEXIGEN_COVERAGE_FAIL_UNDER` only when a `coverage.total` row matches the
    selected scope. With no matching row the fail-under stays 0 and the aggregate
    check is silently disabled. Viewer bucket module floors
    (`coverage.module canview/logview/videoview`) are added when the corresponding
    build option is ON; `coverage.module.com` overrides are added when COM is ON and
    the scope is in the built module list.
  - `cmake/coverage_report.py`: denominator is the compiled source set under
    `include/`, `src/` and `tools/`; GUI window files, splash renderer and assets
    are declared in `cmake/coverage-exclusions.tsv` because they need an OpenGL
    window. Viewer model/backend/CLI/headless/test sources stay scored. Module
    buckets: `tools/nexigen-{canview,logview,videoview}/` → corresponding viewer
    bucket; other `tools/` except `tools-hw` → `tools`.
  - `quality/ratchet.tsv` current relevant rows:
    `coverage.total - 95.0 95.0 2027-03-31 0010...`,
    `coverage.total com 95.0 95.0 2027-03-31 0010...`,
    `coverage.module logview 85.5 88.0 2027-03-31 -`,
    `coverage.module videoview 85.3 88.0 2027-03-31 -`,
    `coverage.module canview 89.2 89.2 - -`,
    `coverage.module tools 89.8 94.0 2027-03-31 0044...`,
    `coverage.module.com tools 90.8 94.0 2027-03-31 0044...`,
    `coverage.module tools-hw 38.6 88.0 2027-03-31 0014...`,
    `coverage.module hw 73.5 88.0 2027-03-31 0044...`,
    `coverage.module.com hw 82.7 88.0 2027-03-31 0045...`.
  - Current measured values (2026-12-19):
    - stock non-COM `build-coverage`: 27 711 / 28 953 = 95.7 % total; `tools`
      2 505 / 2 789 = 89.8 % (branch 1 423/2 090 = 68.1 %); 50/50 tests.
    - stock `build-coverage-com`: 39 827 / 41 863 = 95.1 % total; `tools`
      5 814 / 6 400 = 90.8 %; 129/129 tests.
    - viewer-enabled COM `build-coverage-viewers` (`NEXIGEN_BUILD_*=ON`, all
      `*_GUI=OFF`, coverage + COM): total 52 018 / 55 701 = **93.4 %**; `canview`
      5 985 / 6 665 = 89.8 %; `logview` 4 070 / 4 733 = **86.0 %**; `videoview`
      1 869 / 2 167 = **86.2 %**; `tools` 6 077 / 6 670 = **91.1 %**; `tools-hw`
      39 / 101 = 38.6 %; 154/154 tests (640.19 s ctest), with an earlier unrelated
      `nexigen_synchro_tests` timing flake during that manual run (passes
      standalone, zero matrix failures in ADR 0056).
- Uncovered-line inventory for the three targeted buckets is in `proposal.md`.
  Closest high-value targets:
  - `tools`: `can_tool_options.cpp` (113 missing non-COM / 43 COM),
    `nexigen-export/main.cpp` (50/68), `export_cli_test.cpp` (93/60),
    `mcap_output.cpp` (15 COM), `can_client.hpp` (25 COM), `trace_daemon_session.hpp`
    (29), and daemon/CLI mains (`logd` 54, `phmd` 52, `recd` 51, `sm` 45, `canvbus`
    19, `em` smoke 19, `canrx` 16, `cantx` 16, `metricsd` 14, `exec` 14, etc.).
  - `logview`: `model/log_view_model.cpp` (132), `model/log_view.cpp` (78),
    `headless.cpp` (65), `tests/logview_model_test.cpp` (47), `cli.cpp` (38),
    `backend/capture_thread.cpp` (34), `main.cpp` (33), `model/filter.cpp` (30),
    `model/importer.cpp` (29), `model/export_writer.cpp` (29), `model/record_ring.cpp`
    (27), `model/logview_config.cpp` (18), `model/find_state.cpp` (9),
    `model/app_registry.cpp` (12), `model/minimap.cpp` (14), `model/history_source.cpp`
    (6), plus 0 % small files (`time_context.cpp` 5, `ingress_record.cpp` 3,
    `level_style.cpp` 2, `export_record.cpp` 2) and model helpers.
  - `videoview`: `backend/viewer_controller.cpp` (74), `main.cpp` (49),
    `model/videoview_config.cpp` (45), `model/viewer_telemetry.cpp` (26),
    `backend/live_discovery.cpp` (17), `tests/model_test.cpp` (13),
    `tests/transport_test.cpp` (13), `backend/capture_thread.cpp` (13),
    `model/offline_frame_source.cpp` (12), `model/frame_handoff.cpp` (10),
    `backend/replay_thread.cpp` (7), `model/stream_entry.cpp` (5),
    `model/stream_registry.cpp` (4), `ui_scale.hpp`/`cli.cpp`/`decode.cpp` (small).
- Existing tests and scripts to extend (no new executable targets required):
  `tests/tools/{can_tool_options_test,can_client_test,can_tool_common_test}.cpp`,
  `tests/tools/*_test.sh`, `tools/nexigen-export/{export_cli_test.cpp,mcap_output_test.cpp}`,
  `tools/nexigen-videoview/tests/{model_test.cpp,cli_test.cpp,transport_test.cpp}`,
  `tools/nexigen-logview/tests/{logview_model_test.cpp,logview_transport_test.cpp}`,
  and existing headless/CLI shell scripts (`ui_scale_cli_test.sh`, daemon CLI scripts).
- Existing config fixtures (`tests/quality/fixtures/configure-baseline-*.tsv`) record
  target sources/includes/links; `check_link_graph` counts 32 targets; no new target
  is needed for this change. New test source files under `tests/` (not `tools/`) do
  not enter the coverage denominator.

## Goals / Non-Goals

**Goals:**

- Make the canonical COM coverage tier (`scripts/validate.sh --tier coverage-com`
  and CI `coverage-com`) build all three headless viewers and enforce their module
  floors, so no ad hoc viewer coverage tree is needed.
- Give viewer-enabled COM coverage an honest, separately scoped aggregate floor
  (`coverage.total com-viewers`) while preserving the stock `-` and `com` aggregate
  rows and their 95.0 targets/floors.
- Raise `logview` and `videoview` to their dated target **88.0 %**, and both
  non-COM and COM `tools` to their dated target **94.0 %**, using tests/scripts
  only; no production behavior/API or exclusion weakening.
- Add contract tests for the tier configuration (`validate_script_test`) and keep
  all static, configure-equivalence, viewer/GUI, sanitizer and matrix gates green.
- Record the canonical scope model, exact measurements and evidence in ADR 0057,
  update `quality/coverage` spec delta and the quality/architecture docs/traceability.

**Non-Goals:**

- Do not work on `tools-hw` (38.6 %), `hw` (73.5 %/82.7 %), `canview` (already
  89.8 % vs floor 89.2), `com` branch (81.2 vs target 85), or other dated coverage
  debts in this change; they stay separate follow-ups.
- Do not lower any floor/target or remove a ratchet row without the ADR-0057
  decision; do not add coverage exclusions for coverable logic.
- Do not change runtime behavior, CLI/UI output, formats, public headers, modules,
  ranks, edges, installed files or build budgets. Do not add new production/test
  executable targets; extend existing test binaries/scripts. Do not add new `.cpp`
  files under `tools/` unless unavoidable (would change `header_ratio` denominator
  and require a budget update).
- Do not change stock non-COM coverage semantics (`-` scope/95.0) or the fast
  `--tier viewers` headless contract tier.

## Decisions

### D1. Canonical COM coverage tier enables all three viewers headless

Change `scripts/validate.sh --tier coverage-com` configure arguments to add:

```
-DNEXIGEN_ENABLE_COM=ON \
-DNEXIGEN_BUILD_CANVIEW=ON \
-DNEXIGEN_BUILD_LOGVIEW=ON \
-DNEXIGEN_BUILD_VIDEOVIEW=ON \
-DNEXIGEN_CANVIEW_GUI=OFF \
-DNEXIGEN_LOGVIEW_GUI=OFF \
-DNEXIGEN_VIDEOVIEW_GUI=OFF
```

(keeping `NEXIGEN_ENABLE_COVERAGE=ON`, `NEXIGEN_ENABLE_FAULT_INJECTION=ON`,
`NEXIGEN_ENABLE_MCAP=ON`, `NEXIGEN_COVERAGE_RATCHET`, fresh `build-coverage-com`
removal/recreation and the existing offline iceoryx2 override). Do the same in
the CI `coverage-com` job configure block (Rust toolchain is already installed
there, as required by COM); update its explanatory comments and timeout only if
the measured job time needs it.

`scripts/validate.sh --tier viewers` remains the fast headless build + filtered
`ctest -R "^nexigen_(canview|logview|videoview)_.*"` smoke without coverage and
needs no flag changes. The canonical coverage tiers are therefore: `coverage`
(non-COM, total `-`), `coverage-com` (COM + viewers headless, total
`com-viewers`), with `viewers` as the cheap contract tier.

Add a contract test in `tests/quality/validate_script_test.py` for
`--tier coverage-com` using the existing stub cmake/ctest fixture: assert
sequential configure then `cmake --build build-coverage-com --target coverage -j 64`,
and assert the configure arguments include `-DNEXIGEN_ENABLE_COM=ON`,
`-DNEXIGEN_ENABLE_COVERAGE=ON`, all three `NEXIGEN_BUILD_*VIEW=ON` and all three
`*_GUI=OFF` plus `-DNEXIGEN_COVERAGE_RATCHET`. Keep the test name
`nexigen_validate_script_test`.

### D2. `Coverage.cmake` selects and validates the aggregate scope

In `cmake/Coverage.cmake`:

1. Count enabled viewer build options:
   `NEXIGEN_BUILD_CANVIEW`, `NEXIGEN_BUILD_LOGVIEW`, `NEXIGEN_BUILD_VIDEOVIEW`.
2. If coverage is enabled and the count is 1 or 2, stop configure with a clear
   error naming all three options (`coverage with viewers requires all three
   NEXIGEN_BUILD_{CANVIEW,LOGVIEW,VIDEOVIEW}=ON`). A viewer build alone still
   requires COM from the top-level CMake checks.
3. Set `_nexigen_coverage_total_scope`:
   - `com-viewers` when `NEXIGEN_ENABLE_COM` and all three viewers are ON;
   - `com` when `NEXIGEN_ENABLE_COM` and no viewers are ON;
   - `-` when COM is OFF.
4. Keep appending `canview`, `logview`, `videoview` to
   `_nexigen_coverage_scopes` when their build option is ON, so their
   `coverage.module` floors and existing `.com` overrides continue to apply.
5. After reading `quality/ratchet.tsv`, track whether a `coverage.total` row
   matched the selected scope; if not, fail configure with a named error instead
   of leaving `NEXIGEN_COVERAGE_FAIL_UNDER` at 0. This makes a missing
   `com-viewers` row fail loudly.

Stock behavior is preserved: non-COM coverage uses `-` (95.0 floor/target);
COM coverage without viewers uses `com` (95.0). The viewer-enabled COM tree
selects `com-viewers`, whose floor is honest for its larger denominator.

### D3. Ratchet rows and ADR 0057

`quality/ratchet.tsv` updates (all six-column strict format, no trailing spaces):

| Row | Before | After | Reason |
|---|---|---|---|
| `coverage.total -` | `95.0 95.0 2027-03-31 0010...` | unchanged | Non-COM stock tier unchanged |
| `coverage.total com` | `95.0 95.0 2027-03-31 0010...` | unchanged | COM stock config without viewers unchanged |
| `coverage.total com-viewers` | — | `<measured> 95.0 2027-03-31 0057-viewer-coverage-tiers.md` | New honest scope floor from viewer-enabled COM measurement; target 95.0 remains dated 2027-03-31. Set floor to measured displayed value rounded down to 0.1 with the 0.05 tolerance rule (e.g. if measured is 94.0 %, floor 94.0; record exact fraction in ADR 0057) |
| `coverage.module logview` | `85.5 88.0 2027-03-31 -` | `88.0 88.0 - 0057-viewer-coverage-tiers.md` | Target 88.0 reached; ADR names gate so target-date removal is accepted by `check_ratchet.py` |
| `coverage.module videoview` | `85.3 88.0 2027-03-31 -` | `88.0 88.0 - 0057-viewer-coverage-tiers.md` | Target 88.0 reached |
| `coverage.module tools` | `89.8 94.0 2027-03-31 0044...` | `94.0 94.0 - 0057-viewer-coverage-tiers.md` | Non-COM target 94.0 reached; ADR names gate for target-date removal |
| `coverage.module.com tools` | `90.8 94.0 2027-03-31 0044...` | `94.0 94.0 - 0057-viewer-coverage-tiers.md` | COM target 94.0 reached |
| all other rows | unchanged | unchanged | Out of scope |

If a measured value falls below a target (e.g. `tools` non-COM remains 93.8), do
not claim the target is met: keep the 94.0 target and date, raise the floor only to
the measured value, set the row `adr` to `0057...` if a floor change needs it, and
document the measured gap/reason in ADR 0057. Do not lower any existing floor or
target, and do not alter the stock `com`/`-` rows. Before updating rows, create
`docs/adr/0057-viewer-coverage-tiers.md` so `check_ratchet.py` can find the ADR;
the ADR must mention `coverage.total`, `coverage.module` and
`coverage.module.com` (the gate strings).

The `com-viewers` target remains 95.0 by 2027-03-31 even if the achieved total is
~94 %; the floor protects the gained value while the target records the remaining
viewer-enabled aggregate debt.

### D4. `logview` coverage plan (target ≥ 88.0 %)

Extend existing `nexigen_logview_tests` (`tools/nexigen-logview/tests/logview_model_test.cpp`)
and `nexigen_logview_transport_tests` plus existing CLI/headless scripts; no new
target. Preserve test names and exact UI output contracts.

- **CLI/options (`cli.cpp`, `ui_scale.hpp`, `main.cpp`):** call `parse_cli` from the
  model suite for every option form (`--config`, `--service`, `--offline`,
  `--memory-mb` bounds 0/16385/valid, `--max-records`, `--mock`, `--soak` invalid,
  `--ui-scale` parse/clamp, `--help`, unknown option, missing value); exercise
  binary paths through the existing headless/UI-scale CLI script for successful and
  error exits. Cover `headless.cpp` paths (mock/offline/empty/invalid file, record
  cap, soak loop, config warning) by extending the existing headless shell cases or
  a new shell test registered under the existing `nexigen_logview_*` namespace if a
  fixed CTest command cannot express the cases (does not add a target).
- **Model/controllers:** add suites/cases in `logview_model_test.cpp` for uncovered
  branches in `model/log_view_model.cpp` (filter rebuild stepping, find stepping,
  import/export stepping, drain/tick/snapshot, view create/clone/pause/limit paths,
  restart/guard branches), `model/log_view.cpp` (selection/bookmark/navigation/
  time/alias/filter/empty paths), `model/filter.cpp` (incremental rebuild and
  predicated filtering), `model/importer.cpp`/`model/export_writer.cpp` (error,
  cancel, partial record, malformed JSONL/CSV, IO failure, overwrite paths),
  `model/record_ring.cpp` (evictions/wrap/duplicate capacity), `model/logview_config.cpp`
  (defaults/invalid/unknown fields/load-save failure), `model/app_registry.cpp`,
  `model/minimap.cpp`, `model/find_state.cpp`, `model/history_source.cpp`,
  `model/color_manager.cpp`, `model/json_escape.cpp`, `model/time_formatter.cpp`,
  `model/time_context.cpp`, `model/level_style.cpp`, `model/export_record.cpp`,
  `model/ingress_record.cpp`, `model/ui_actions.cpp`, model headers. Exercise
  `include_output`? no production edits; cover branches with observable assertions.
- **Transport/backend/tests:** extend `logview_transport_test.cpp` for skipped/
  error/stop/overflow/rejected/ingress-drain branches in `backend/capture_thread.cpp`,
  and test-only helper branches (`logview_model_test.cpp`/transport test) with lean
  additions (remember test `.cpp` lines live in the `logview` bucket denominator).
- **Target math:** with current uncovered 663 of 4 733 lines, reaching 88.0 % needs
  covering roughly ≥ 95 lines of existing production gaps if no test lines are added;
  each added test line requires correspondingly more production coverage. Aim for
  ~+120–180 newly covered existing lines and verify measured value ≥ 88.0 %
  (round displayed to one decimal) before raising the ratchet.

### D5. `videoview` coverage plan (target ≥ 88.0 %)

Extend existing `nexigen_videoview_tests` (`tools/nexigen-videoview/tests/model_test.cpp`,
`cli_test.cpp`, `resources_test.cpp`) and `nexigen_videoview_transport_tests`
(`transport_test.cpp`) plus the existing CLI contract script; no new target.

- **Config/CLI (`model/videoview_config.cpp`, `cli.cpp`, `main.cpp`):** JSON
  round-trip and hostile/missing/non-object fields, alias arrays, XDG_CONFIG/HOME
  default path branches using temporary environment overrides (restore env after),
  `load_config` missing/corrupt/non-object, `save_config` truncation/write/rename
  failure paths using temporary/unwritable paths, `validate` invalid values;
  `parse_cli` all flags/missing values/invalid values/help/version; CLI contract
  script error/missing-argument exits.
- **Controller/backend telemetry:** `ViewerController` open live/replay, select/
  missing, set_mode/play/pause/seek/step/refresh boundaries, open errors/status,
  release/reopen generation changes; `ViewerTelemetry` transitions/counters/string
  formatting; `live_discovery.cpp` expiry/duplicate/announce/removal; `capture_thread`
  and `replay_thread` error/drain/stop/skip branches; `offline_frame_source`/
  `frame_handoff`/`stream_entry`/`stream_registry` remaining branches; transport
  test edge cases.
- **Target math:** current uncovered 298 of 2 167 lines; reaching 88.0 % requires
  roughly ≥ 38 newly covered lines if no test lines are added; aim for ~+60–90
  covered production lines plus lean tests and verify ≥ 88.0 %.

### D6. `tools` coverage plan (target ≥ 94.0 % in both non-COM and COM)

Target math: non-COM baseline 2 505 / 2 789 = 89.8 % (284 uncovered; +117 lines
needed to 94.0); COM stock 5 814 / 6 400 = 90.8 % (586 uncovered; +202 needed);
viewer-enabled COM `tools` 6 077 / 6 670 = 91.1 % (593 uncovered; +193 needed).
New tests under `tests/` do not enter the `tools` bucket; extensions to
`tools/nexigen-export/export_cli_test.cpp` and existing `tools/nexigen-*/` files
do, so cover more existing production lines than added test lines.

- **`can-support` (both COM and non-COM):** extend
  `tests/tools/can_tool_options_test.cpp` (unconditional target) and
  `can_tool_common_test.cpp` to cover all parser branches in
  `tools/can-support/src/can_tool_options.cpp`: valid/invalid `--backend`,
  `--channel` forms (missing separator/empty name/empty driver/invalid config),
  `--config` (missing file, malformed/non-object, missing/non-array `channels`,
  invalid channel entries), `--eds` (malformed fields/non-numeric/overflow/range),
  `--filter-*` values, `--seed`/`--duration-ms`/`--latency-ns`/`--jitter-ns`,
  virtual flag matrix (`--external`, `--inject-*`), help/unknown/missing-value
  diagnostics, `can_tool_usage()`; in COM extend `nexigen_can_client_tests`
  (`can_client_test.cpp`) for `can_client.hpp` error/result branches and extend
  `tests/tools/can_tool_cli_test.sh` for CLI failure cases (no new target).
- **`nexigen-export` (both trees; MCAP paths COM+MCAP):** extend
  `tools/nexigen-export/export_cli_test.cpp` and `mcap_output_test.cpp`/MCAP
  tests and `cli_errors_test.sh` for every subcommand/flag combination, missing/
  invalid arguments, corrupted/empty inputs, output path failures, JSONL/CSV/JSON/
  Perfetto modes, verify failures, MCAP on/off diagnostics; keep tests compact so
  net coverage increases (test `.cpp` inside `tools/` is scored).
- **Daemon/tool entry points (COM unless noted):** extend existing shell/unit
  tests (`tests/tools/*_test.sh`, `tools/nexigen-logd/*`, `phmd`, `sm`, `em`,
  `recd`, `traced`, `metricsd`, `chronod`, `exec`, `hub`, CAN tools and
  `canvbus`/`canrx`/`cantx` scripts) with deterministic cases for argument/
  option errors, missing/invalid values, unknown flags, hostile/malformed/
  unwritable config paths, required-spec failures, signal/shutdown exit codes,
  and helper branches (`trace_daemon_session.hpp`, `smoke_test.cpp`, `cli.hpp`).
  Do not add sleeps/timeouts that make tests flaky; keep `RUN_SERIAL`/resource
  locks on heavy COM tests where already required.
- Re-measure the non-COM `coverage` tier and COM `coverage-com` tier separately;
  both `coverage.module tools` and `coverage.module.com tools` must reach ≥ 94.0 %
  before changing their floors to 94.0/94.0 with ADR 0057.

### D7. Spec delta, docs, traceability, facts and archive

Add `openspec/changes/coverage-viewer-tiers/specs/quality/coverage/spec.md`:

- MODIFIED `Realtime viewer tooling is measured`: the canonical COM coverage tier
  (`scripts/validate.sh --tier coverage-com` and CI `coverage-com`) configures COM,
  coverage and all three viewer builds with GUI layers disabled, runs the
  `coverage` target, scores the three viewer buckets against their floors and
  includes headless/transport tests; GUI exclusions remain declared. Keep the
  existing scenario names/behavior.
- ADDED `Viewer-enabled COM coverage uses its own aggregate scope` with three
  scenarios: `com-viewers` floor enforced with viewer module floors; stock `-`/
  `com` scopes preserved for non-viewer configurations; partial viewer coverage
  configuration fails naming the three options.

Expected facts after archive: requirements 1 510 → 1 511, scenarios 4 304 →
4 307, ADRs 55 → 56, archived changes 323 → 324; capabilities 196, headers 620
(567 public + 53 detail), `source_cpp` 249, modules 19, CLI tools 20, targets 32,
edges 68 and all build-budget rows unchanged (no new production `.cpp`/header).
`quality/traceability.tsv` `quality/coverage` row adds `nexigen_validate_script_test`
and a note for the canonical viewer tier and `com-viewers` scope. Update
`docs/agents/quality-gates.md` (coverage section, scope table incl. `com-viewers`,
`coverage-com` configuration, viewer section claiming it is scored by the coverage
run), `docs/architecture.md` quality-gates paragraph, `docs/project-brief.md`
coverage/CI summary if touched, `CHANGELOG.md`; run `check_architecture_docs.py
--root . --write` twice after archive for idempotence. ADR 0057 records exact
commands, measured values, per-file test map, ratchet changes (incl. target-date
removals sanctioned by ADR), matrix/test-count changes and remaining coverage debt
(`tools-hw`, `hw`, `canview`, `com` branch, etc.).

### D8. Verification plan

- Build/test canonical tiers sequentially, `-j 64`:
  - `scripts/validate.sh --tier coverage --j 64` (non-COM stock; total `-` ≥95.0,
    `tools` ≥ 94.0, all other floors);
  - `scripts/validate.sh --tier coverage-com --j 64` (COM + viewers headless;
    `com-viewers` aggregate floor, `canview`/`logview`/`videoview`/`tools`/`.com`
    floors and all COM modules);
  - `scripts/validate.sh --tier viewers --j 64` (fast headless viewer tests); and
    `nexigen_validate_script_test` plus coverage_report/self-tests.
- Configure checks (fresh temporary build dirs, remove after): all-three-viewer
  coverage selects `com-viewers`; partial viewer coverage fails with named options;
  missing `com-viewers` row fails configure; stock COM no-viewers still selects
  `com`; non-COM selects `-`.
- Targeted viewer GUI COM Debug build with all three viewers GUI ON (`build-viewers-gui`
  fresh or existing pattern) and all `nexigen_canview_*`/`nexigen_logview_*`/
  `nexigen_videoview_*` tests including 22 Xvfb scripts to prove test changes did
  not alter production/UI contracts (even though no production source changes).
- Static gates: `scripts/run-quality-gates.sh`, `check_ratchet.py`,
  `check_complexity.py --threshold 15` (and production scan ≤12), `check_traceability.py`,
  `check_architecture_docs.py`, `check_build_budget.py`, `check_viewer_duplication.py`
  (3 exceptions), `check_layering.py`, `check_link_graph.py` (32 targets/19 modules/
  68 edges), `clang-format --dry-run --Werror` on touched C++ files,
  `nexigen_configure_equivalence` COM and COM-free.
- Full sequential eight-cell matrix `scripts/run-test-matrix.sh -j 64` on final tree
  (Debug, Release `-O3 -march=native -flto` with latency gates, TSan
  `-DNEXIGEN_ENABLE_TSAN=ON`, ASan `-DNEXIGEN_ENABLE_ASAN=ON`; COM/COM-free). Record
  revision/date/host, exact commands/environment, per-cell wall times/totals/skips,
  all eight `PASS` and zero failures in `design.md` "Recorded evidence" and
  `CHANGELOG.md`; no generated logs committed. Canonical matrix cells keep optional
  viewers off; the GUI targeted run above supplies UI-script evidence.
- Archive: inspect `git diff --name-status` for planned files only; `openspec
  validate coverage-viewer-tiers --strict`; `graphify update .`; archive; run
  `check_architecture_docs.py --root . --write`; verify expected facts and
  idempotence; `openspec validate --archived --strict` for the new archive; leave
  older frozen archives untouched.

## Risks / Trade-offs

- **Canonical `coverage-com` runtime increases** because it now runs 154 tests and
  builds the three viewers with coverage. Mitigate sequentially with `-j 64` local
  and CI's existing `--parallel 2`; increase the CI `coverage-com` timeout only if
  measured wall time warrants it (record in ADR).
- **Scope mis-selection can silently skip aggregate gate** if a new configuration
  is not in `Coverage.cmake`. Mitigate with the explicit missing-total-row fatal
  check and configure checks for all four configurations; add unit coverage via
  `validate_script_test` for the `coverage-com` tier arguments.
- **`tools` target may be harder than viewer buckets** because `tools` includes
  daemon/platform-specific paths; measure after adding non-flaky tests. Do not
  weaken floors, add exclusions for executable code, or substitute artificial
  `--coverage` lines; if unavoidable, record precisely which branch is genuinely
  untestable and update ADR/spec rather than silently changing targets.
- **Coverage flakiness/parallel test timing**: new shell cases must be
  deterministic and avoid fixed sleeps; use existing resource locks for heavy COM
  tests. Pin `nexigen_validate_script_test` stubs only for command contract.
- **Test source additions in `tools/` change denominators**; keep additions small,
  put standalone unit tests under `tests/` where possible, and never add new
  `.cpp` under `tools/` production scope. If a new source is needed, re-measure
  `header_ratio` and update budget/ADR honestly.

## Recorded evidence

Final measurements (2026-12-19, `-j 64`, sequential; see ADR 0057 for details):

- Non-COM canonical `coverage`: 50/50 tests passed; total 27 970 / 29 003 = 96.4 %;
  `tools` 2 744 / 2 840 = 96.6 % (branch 1 611 / 2 158 = 74.7 %) (target 94.0 met).
- COM canonical `coverage-com` with all three headless viewers:
  154/154 tests passed; aggregate 53 481 / 56 466 = 94.7 % (`coverage.total
  com-viewers` floor 94.7, target 95.0 remains dated); `logview`
  4 744 / 5 089 = 93.2 % (branch 1 887 / 2 549 = 74.0 %) (≥88.0), `videoview` 2 266 / 2 393 = 94.7 % (branch 1 152 / 1 715 = 67.2 %) (≥88.0), `canview`
  5 986 / 6 665 = 89.8 % (branch 2 251 / 3 193 = 70.5 %), `tools` 6 445 / 6 852 = 94.1 % (branch 3 635 / 4 842 = 75.1 %) (≥94.0).
- Ratchet rows updated to measured targets: logview/videoview `88.0 88.0 -`,
  tools and `.com tools` `94.0 94.0 -`, new `com-viewers` floor
  94.7/target 95.0; all other rows unchanged.
- `scripts/validate.sh --tier viewers --j 64`: 24/24 tests passed (1.36 s).
- Targeted viewer GUI COM Debug build: 47/47 tests passed including 22 Xvfb
  scripts; headless-only assertions are skipped there via OpenGL-linkage
  detection and output contracts remain unchanged.
- Static gates passed: `scripts/run-quality-gates.sh`, complexity CCN ≤15
  (after splitting touched test helpers), `check_ratchet.py` 54 gates,
  `check_traceability.py` 196 capabilities, architecture docs, build budget,
  layering, link graph (32 targets / 19 modules / 68 edges), viewer
  duplication, `clang-format --dry-run --Werror`, `nexigen_configure_equivalence`
  in both modes, plus configure probes for scope selection, partial viewer
  rejection and missing-row failure. `tools/CMakeLists.txt` compile-gates
  MCAP-only test code on `NEXIGEN_HAS_MCAP` for the non-COM denominator and
  gives the exception-enabled MCAP adapter the build-mode RTTI flag so the
  RTTI gate passes in MCAP-enabled trees.
- Full sequential eight-cell matrix `NEXIGEN_ICEORYX2_SOURCE_DIR=... scripts/run-test-matrix.sh -j 64`
  on the final tree (GCC 15.2, Ninja/ccache, 32 cores / 64 threads,
  122 GiB RAM; canonical cells keep optional viewers off):

| Cell | Tests (total/pass/fail/skip) | configure / build / ctest / wall | Named skips |
|---|---:|---:|---|
| debug-nocom | 126 / 124 / 0 / 2 | 0.2 / 3.0 / 99.7 / 103 s | `can_vcan_smoke`, `nexigen_install_surface_test` |
| debug-com | 233 / 232 / 0 / 1 | 0.3 / 5.7 / 413.0 / 419 s | `can_vcan_smoke` |
| release-nocom | 126 / 124 / 0 / 2 | 0.3 / 3.2 / 95.0 / 98 s | `can_vcan_smoke`, `nexigen_install_surface_test` |
| release-com | 233 / 232 / 0 / 1 | 0.4 / 4.9 / 278.1 / 283 s | `can_vcan_smoke` |
| tsan-nocom | 126 / 124 / 0 / 2 | 0.3 / 4.4 / 240.4 / 245 s | `can_vcan_smoke`, `nexigen_install_surface_test` |
| tsan-com | 233 / 232 / 0 / 1 | 0.4 / 6.6 / 423.1 / 430 s | `can_vcan_smoke` |
| asan-nocom | 126 / 124 / 0 / 2 | 0.2 / 5.1 / 109.5 / 115 s | `can_vcan_smoke`, `nexigen_install_surface_test` |
| asan-com | 233 / 232 / 0 / 1 | 0.3 / 10.2 / 300.3 / 311 s | `can_vcan_smoke` |

  All eight cells PASS with zero failures; the named skips are expected.
- Post-archive facts: requirements 1510 → 1511, scenarios 4304 → 4307,
  ADRs 55 → 56, archived changes 323 → 324; capabilities 196, headers 620
  (567 public + 53 detail), `source_cpp` 249, modules 19, CLI tools 20,
  targets 32, edges 68 and build budget unchanged. No generated logs or
  summaries are committed.
