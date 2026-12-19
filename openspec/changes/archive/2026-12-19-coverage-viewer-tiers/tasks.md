# Tasks

Build/test locally with `-j 64`; never run two heavy builds or test suites in parallel
(AGENTS.md). Do not mask failures with retries/filters, lower floors/targets, or add
exclusions for executable logic. This change is test/tooling/coverage metadata only:
preserve runtime behavior, CLI/UI output, public headers, module graph and budget rows.

## 0. Preconditions, baseline and prototype

- [x] 0.0 Confirm the working tree is clean at `8fad7fe`
  (`viewer-ui-convergence` archived) and record baseline facts: 19 modules, 32 targets,
  68 edges, 620 headers (567 public + 53 detail), `source_cpp` 249, capabilities 196,
  requirements 1 510, scenarios 4 304, ADRs 55, archived changes 323, CLI tools 20;
  build budget `public_headers` 567, `header_ratio` measured 1.421 (567 / 399) ceiling
  1.422, `json_reach_share` 7.9 %, `json_direct_carriers` 16, `header_closure_over_50` 3.
  Stop and coordinate if other changes are active/dirty.
- [x] 0.1 Measure and record baseline coverage per bucket in ADR 0057 (fresh trees or
  `coverage_report.py` on the existing data):
  `scripts/validate.sh --tier coverage` (non-COM: total 27 711/28 953 = 95.7 %, tools
  2 505/2 789 = 89.8 %, branch 1 423/2 090 = 68.1 %); `--tier coverage-com`
  (stock COM: total 39 827/41 863 = 95.1 %, tools 5 814/6 400 = 90.8 %, `.com` floor
  90.8 %); viewer-enabled COM (`build-coverage-viewers`: total 52 018/55 701 = 93.4 %,
  canview 5 985/6 665 = 89.8 %, logview 4 070/4 733 = 86.0 %, videoview
  1 869/2 167 = 86.2 %, tools 6 077/6 670 = 91.1 %, tools-hw 39/101 = 38.6 %).
  Verify exact numbers with the current `cmake/coverage_report.py` and exclusions.
- [x] 0.2 Prototype and verify scope behavior using scratch/temporary configure trees
  (do not commit build dirs): all three viewers + COM + coverage selects `com-viewers`;
  COM without viewers keeps `com`; non-COM keeps `-`; a partial viewer coverage
  configuration fails naming all three build options; a missing `coverage.total`
  row for the selected scope fails configure. Prototype test additions on scratch
  copies only if needed; confirm no production edits are necessary.

## 1. Canonical COM coverage tier and scope enforcement

- [x] 1.1 Update `cmake/Coverage.cmake`: count enabled
  `NEXIGEN_BUILD_{CANVIEW,LOGVIEW,VIDEOVIEW}` options; fail configure for coverage
  with a non-zero count < 3 naming all three options; select `_nexigen_coverage_total_scope`
  `com-viewers` when COM + all three viewers, `com` when COM + none, `-` otherwise;
  append viewer module scopes as today; track a matching `coverage.total` ratchet row
  and fail configure with a named error if the selected scope has no row instead of
  leaving `NEXIGEN_COVERAGE_FAIL_UNDER` at 0. Preserve existing non-COM/COM module
  gates and `coverage.module.com` overrides.
- [x] 1.2 Create `docs/adr/0057-viewer-coverage-tiers.md` (Status Accepted, Date
  2026-12-19) early with baseline, scope decision and placeholder measurement/evidence
  sections; add `quality/ratchet.tsv` row
  `coverage.total com-viewers <measured baseline floor> 95.0 2027-03-31 0057-viewer-coverage-tiers.md`
  using the current measured 93.4% baseline floor (rounded per one-decimal tolerance;
  update to final measured floor in task 5.2) and keep stock `-`/`com` rows unchanged.
  Verify `python3 cmake/check_ratchet.py --root .`.
- [x] 1.3 Update `scripts/validate.sh --tier coverage-com` configure to add
  `-DNEXIGEN_BUILD_CANVIEW=ON -DNEXIGEN_BUILD_LOGVIEW=ON -DNEXIGEN_BUILD_VIDEOVIEW=ON
  -DNEXIGEN_CANVIEW_GUI=OFF -DNEXIGEN_LOGVIEW_GUI=OFF -DNEXIGEN_VIDEOVIEW_GUI=OFF`
  (keeping coverage/COM/MCAP/fault injection/ratchet/offline iceoryx2 handling and
  fresh-tree cleanup); update usage/header comments if needed. Update the CI
  `coverage-com` job in `.github/workflows/ci.yml` with the same viewer/GUI-off flags
  and adjust timeout only if measured wall time needs it.
- [x] 1.4 Extend `tests/quality/validate_script_test.py` with a `coverage-com` tier
  contract test using the same stub fixture: assert configure receives coverage/COM
  plus all three viewer ON and GUI OFF flags and the ratchet path, and that the build
  step is `cmake --build build-coverage-com --target coverage -j 64` sequentially
  (no overlap). Keep test name `nexigen_validate_script_test`. Verify the test in a
  headless configure/build (`-j 64`).

## 2. Logview coverage debt (target ≥ 88.0 %)

- [x] 2.1 Extend `tools/nexigen-logview/tests/logview_model_test.cpp` (and transport
  test where appropriate) with branch-complete cases for uncovered model/CLI paths:
  `cli.cpp`/`ui_scale.hpp` (all CLI option/error/missing-value/scale branches via
  `parse_cli`), `model/log_view_model.cpp` (filter/find/import/export stepping,
  drain/tick/snapshot, view create/clone/pause/limits/restart), `model/log_view.cpp`,
  `model/filter.cpp`, `model/importer.cpp`, `model/export_writer.cpp`,
  `model/record_ring.cpp`, `model/logview_config.cpp`, `model/app_registry.cpp`,
  `model/minimap.cpp`, `model/find_state.cpp`, `model/history_source.cpp`,
  `model/color_manager.cpp`, `model/json_escape.cpp`, `model/time_formatter.cpp`,
  small zero-coverage files (`time_context.cpp`, `level_style.cpp`,
  `export_record.cpp`, `ingress_record.cpp`), `model/ui_actions.cpp` and headers.
  Preserve existing test names and assertions; keep test functions ≤12/≤15 CCN and
  avoid huge test-line dilution (remember `tools/nexigen-logview/tests/*.cpp` are in
  the logview denominator).
- [x] 2.2 Extend `tools/nexigen-logview/tests/logview_transport_test.cpp` and the
  existing headless/CLI script coverage (extend `ui_scale_cli_test.sh` or add
  deterministic shell cases under the existing `nexigen_logview_*` pattern if needed)
  for `headless.cpp`, `main.cpp`, `backend/capture_thread.cpp`, `cli.cpp` and
  transport skipped/error/stop/overflow/rejected paths. Keep scripts deterministic
  (no fixed sleeps/flaky races; resource locks where heavy). No new executable target
  or production `.cpp` file.
- [x] 2.3 Run the viewer-enabled COM coverage tree (`--tier coverage-com` after task
  1 or a scratch tree) and verify `logview` line coverage reaches ≥ 88.0 % (record
  exact covered/total and branch numbers). If short, add targeted tests for the
  largest remaining files; never edit `cmake/coverage-exclusions.tsv` to hide coverable
  code. Update `quality/ratchet.tsv` logview row to `88.0 88.0 - 0057-viewer-coverage-tiers.md`
  with ADR reference once the target is measured met.

## 3. Videoview coverage debt (target ≥ 88.0 %)

- [x] 3.1 Extend `tools/nexigen-videoview/tests/model_test.cpp`, `cli_test.cpp`,
  `resources_test.cpp` and the existing CLI contract script for uncovered paths:
  `model/videoview_config.cpp` (JSON fields/aliases/hostile inputs, XDG/HOME default
  paths with restored env, load/save success and filesystem failures, validate),
  `model/viewer_telemetry.cpp`, `model/stream_entry.cpp`, `model/stream_registry.cpp`,
  `model/frame_handoff.cpp`, `model/offline_frame_source.cpp`, `backend/viewer_controller.cpp`
  (open live/replay/select/mode/play/pause/seek/step/refresh/error/release/reopen),
  `backend/live_discovery.cpp` expiry/duplicate/removal, backend decode/capture/replay
  error branches, and `main.cpp`/CLI contract option/error exits.
- [x] 3.2 Extend `tools/nexigen-videoview/tests/transport_test.cpp` for capture/
  transport failure/skip/drain/rejected paths. Keep test functions within CCN target
  and avoid test-line dilution. No new executable target or production changes.
- [x] 3.3 Verify `videoview` reaches ≥ 88.0 % in the viewer-enabled COM coverage
  run (record exact covered/total/branch). If short, add focused assertions for the
  remaining files; update `quality/ratchet.tsv` videoview row to
  `88.0 88.0 - 0057-viewer-coverage-tiers.md` once measured met.

## 4. Tools coverage debt (target ≥ 94.0 % non-COM and COM)

- [x] 4.1 Extend `tests/tools/can_tool_options_test.cpp` and
  `can_tool_common_test.cpp` (tests/ not in coverage denominator) to cover every
  `tools/can-support/src/can_tool_options.cpp` branch: all value options and missing
  values, backend validation, channel parsing errors, config file read/JSON/channels
  errors/invalid channel configs, EDS field/number/overflow/range errors, filters,
  virtual flags, help/usage and unknown options. In COM extend
  `tests/tools/can_client_test.cpp` (`can_client.hpp` branches) and
  `tests/tools/can_tool_cli_test.sh` with deterministic failure/usage cases.
- [x] 4.2 Extend `tools/nexigen-export/export_cli_test.cpp`, `mcap_output_test.cpp`,
  MCAP-related cases and `tools/nexigen-export/cli_errors_test.sh` (existing test
  targets/names) for all subcommands/options, missing/invalid arguments, input
  errors, output/path failures, JSONL/CSV/JSON/Perfetto/verify modes and MCAP
  on/off/error diagnostics. Keep additions compact (the export test TU is inside
  the `tools` bucket).
- [x] 4.3 Extend existing daemon/tool CLI shell/unit tests (`tests/tools/*`,
  `tools/nexigen-{canrx,cantx,canmon,canvbus,logd,metricsd,recd,traced,phmd,sm,em,exec,hub,chronod}/...`
  scripts/tests) with deterministic option-error, missing/invalid-value,
  hostile-config, required-spec, exit-code and helper branches for unexecuted
  `main.cpp`, `trace_daemon_session.hpp`, `smoke_test.cpp`, `cli.hpp`, `canvbus`,
  `canrx`, `cantx`, `metricsd`, `exec`, etc. Do not add flaky sleeps or duplicate
  heavy daemons; reuse existing locks/env isolation and temp dirs. No new production
  targets or files; if a CTest-only shell case is required, register it under an
  existing module test pattern without adding a target, and verify configure
  equivalence fixtures remain unchanged.
- [x] 4.4 Run both coverage tiers (`--tier coverage` non-COM and `--tier coverage-com`
  COM with viewers) and verify `coverage.module tools` and
  `coverage.module.com tools` both reach ≥ 94.0 % (record exact covered/total/branch
  and compare before/after). If one remains short, add targeted tests for the
  remaining files until both meet 94.0 %. Do not lower the 94.0 target or exclude
  executable files; if a branch is genuinely untestable, stop and record the exact
  reason in ADR 0057 before choosing an honest rating. Once both met, update
  `quality/ratchet.tsv` `tools` and `coverage.module.com tools` rows to
  `94.0 94.0 - 0057-viewer-coverage-tiers.md` (ADR 0057 sanctions removing the old
  2027-03-31 target dates while raising floors).

## 5. Ratchet finalization, spec, docs and ADR

- [x] 5.1 Add the `quality/coverage` spec delta at
  `openspec/changes/coverage-viewer-tiers/specs/quality/coverage/spec.md`:
  MODIFIED `Realtime viewer tooling is measured` to name the canonical COM coverage
  tier/job with all three viewers headless and GUI off; ADDED
  `Viewer-enabled COM coverage uses its own aggregate scope` (three scenarios:
  `com-viewers` floor enforced; stock `-`/`com` preserved; partial viewer coverage
  rejected with named options). No other capability deltas. Run
  `openspec validate coverage-viewer-tiers --strict`.
- [x] 5.2 Finalize `quality/ratchet.tsv`: add/update
  `coverage.total com-viewers` floor from final measured viewer-enabled COM total
  (one-decimal tolerance; target 95.0, date 2027-03-31, ADR 0057), set logview and
  videoview rows to `88.0 88.0 - 0057-viewer-coverage-tiers.md`, set `coverage.module
  tools` and `coverage.module.com tools` to `94.0 94.0 - 0057-viewer-coverage-tiers.md`
  only after measured met. Keep all other rows unchanged. Verify
  `python3 cmake/check_ratchet.py --root .`, `check_build_budget.py`,
  `check_architecture_docs.py --root .` (before/after archive as appropriate) and
  confirm `check_ratchet.py` accepts target-date removals via the ADR.
- [x] 5.3 Update `quality/traceability.tsv` `quality/coverage` row to add
  `nexigen_validate_script_test` and note the canonical viewer coverage tier and
  `com-viewers` scope; keep capability binding valid (`check_traceability.py`).
  Update `docs/agents/quality-gates.md` (coverage section: `coverage-com` now
  configures all three viewers GUI-off; `coverage.total` scopes `-`/`com`/`com-viewers`;
  new `com-viewers` row/target; viewer section no longer claims the coverage job
  doesn't score viewers; `coverage-com` CI wording and target outcome), `docs/architecture.md`
  quality-gates paragraph (canonical COM viewer coverage and aggregate scope) and
  `docs/project-brief.md` coverage/CI summary where it names coverage tiers/jobs.
  Update `CHANGELOG.md` with the change, coverage measurements and ratchet/doc notes.
  Update `docs/adr/0057-viewer-coverage-tiers.md` with the canonical-tier decision,
  exact measured before/after per bucket (line/branch), tests/files map, ratchet
  rows including sanctioned target-date removals, evidence and deferred debts
  (`tools-hw`, `hw`, `canview`, `com` branch, etc.). No glossary/Mermaid change is
  expected; verify architecture docs and `check_vocabulary.py`.

## 6. Verification, evidence and archive

- [x] 6.1 Static and contract gates: `scripts/run-quality-gates.sh`;
  `python3 cmake/check_ratchet.py --root .` (54 gates incl. new total row);
  `python3 cmake/check_complexity.py --threshold 15` global green and production
  scan `tools/...` ≤12; `check_traceability.py`; `check_architecture_docs.py`;
  `check_build_budget.py`; `check_viewer_duplication.py` (3 exceptions);
  `check_layering.py`; `check_link_graph.py` (32 targets / 19 modules / 68 edges);
  `clang-format --dry-run --Werror` on touched C++ files; `nexigen_configure_equivalence`
  in COM and COM-free configured trees; coverage-report/self-tests; and configure
  probes for scope selection/partial rejection/missing-row failure.
- [x] 6.2 Run canonical coverage tiers sequentially with `-j 64`:
  `scripts/validate.sh --tier coverage --j 64` and
  `scripts/validate.sh --tier coverage-com --j 64`; verify all floors (including
  new `com-viewers`, `canview` 89.2, logview/videoview 88.0, tools 94.0 both,
  tools-hw/hw unchanged), and `scripts/validate.sh --tier viewers --j 64`
  (headless viewer suite). Record exact totals/bucket/branch numbers, test counts and
  wall times in ADR 0057 and `design.md` Recorded evidence. If any new test changes
  test counts, record actual counts.
- [x] 6.3 Targeted GUI viewer regression run (since this change adds tests only, verify
  no behavior/test contract drift): build a COM Debug tree with all three viewers GUI
  ON (`build-viewers-gui` fresh recommended) with `-j 64` and run the viewer/
  viewer-common CTest set including all Xvfb scripts; record results unchanged.
- [x] 6.4 Full sequential eight-cell matrix `scripts/run-test-matrix.sh -j 64` on the
  final tree (Debug, Release `-O3 -march=native -flto` with latency gates, TSan
  `-DNEXIGEN_ENABLE_TSAN=ON`, ASan `-DNEXIGEN_ENABLE_ASAN=ON`; COM/COM-free), no
  concurrent heavy jobs. Record tested revision/date/host, exact commands/environment,
  per-cell configure/build/ctest wall times, passed/failed/skipped totals and named
  skips, all eight `PASS` and zero failures in `design.md` Recorded evidence and
  `CHANGELOG.md`; do not commit generated logs/summaries. Canonical cells keep optional
  viewers off; task 6.3 supplies UI-script evidence.
- [x] 6.5 Final integrity and archive: inspect `git diff --name-status` for planned
  files only (no `include/nexigen/`, `src/`, unexpected fixtures or generated logs);
  run `openspec validate coverage-viewer-tiers --strict`, `graphify update .`,
  archive the change, then `python3 cmake/check_architecture_docs.py --root . --write`.
  Verify facts: capabilities 196 unchanged; requirements 1 510 → 1 511; scenarios
  4 304 → 4 307; ADRs 55 → 56; archived changes 323 → 324; headers_total 620
  (567 public + 53 detail), `source_cpp` 249, modules 19, cli_tools 20, targets 32,
  edges 68 unchanged; build budget unchanged (`public_headers` 567, `header_ratio`
  1.421 measured/1.422 ceiling, `json_reach_share` 7.9 %, `json_direct_carriers` 16,
  `header_closure_over_50` 3). Re-run `--write`/check idempotently and confirm
  `openspec validate --archived --strict` marks
  `2026-12-19-coverage-viewer-tiers` valid while older frozen archives stay untouched.

## Workflow follow-up

- Remaining coverage debt after this change is `tools-hw` (38.6 → 88), `hw`
  (73.5/82.7 → 88), `canview` (89.8 vs floor 89.2), `com` branch (81.2 → 85) and
  other dated rows; treat them in separate changes/ADRs, not by lowering floors.
- Keep the fast `--tier viewers` headless contract tier and the canonical
  `coverage`/`coverage-com` coverage tiers distinct; do not reintroduce an ad hoc
  viewer coverage tree. Update docs/recipe if a future viewer or coverage tier
  changes the scope selection.
