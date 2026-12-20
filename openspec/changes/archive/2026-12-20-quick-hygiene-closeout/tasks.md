# Tasks

Build/measure/run heavy suites/coverage/matrix sequentially with `-j 64`; never
run two heavy jobs concurrently (AGENTS.md). Do not add headers, `.cpp`,
modules, targets, edges, exclusions, specs, ADRs, packaging rows or threshold
changes. No `NOLINT`/suppression and no widening of the tidy baseline. If a
selected tidy finding is a confirmed false positive, keep its baseline row and
record the site/rationale instead of hiding it.

## 0. Baseline

- [x] 0.1 Confirm clean baseline at `HEAD 149f55f`: 19 modules, 620 headers
  (567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
  1 524 requirements, 4 348 scenarios, 64 ADRs, 343 archived changes; no active
  changes. Record: 177 annotation lines / 173 unique bindings / 4 duplicate
  pairs; 59 ratchet gates with 5 equal-floor dated rows; tidy baseline 164 rows
  / 480 findings and selected slice 31 rows / 70 findings. Stop if the tree
  has overlapping dirty files or another active change.

## 1. Remove duplicate scenario annotations

- [x] 1.1 Remove only the redundant annotation line (keep all surrounding code
  and assertions byte-for-byte) in `tests/synchro/integration_test.cpp`
  (`// @scenario synchro/consumer#Epoch change resynchronizes`, duplicate of
  `tests/synchro/schedule_tracker_test.cpp`).
- [x] 1.2 Remove only the redundant annotation lines in
  `tests/synchro/generator_test.cpp` for:
  - `// @scenario synchro/protocol#Past target is realigned` (kept in
    `tests/synchro/schedule_tracker_test.cpp`);
  - `// @scenario synchro/protocol#Past target is rejected` (kept in
    `tests/synchro/schedule_tracker_test.cpp`);
  - `// @scenario synchro/protocol#Transport failure preserves the transport
    cause` (kept in `tests/synchro/protocol_test.cpp`).
  Do not remove or alter the test assertions themselves and do not touch
  `tests/synchro/schedule_tracker_test.cpp` or `tests/synchro/protocol_test.cpp`.
- [x] 1.3 Regenerate `quality/scenario-map.tsv` with `python3
  cmake/gen_scenario_map.py --root .` and verify:
  - annotation lines in `tests/` = 173, unique bindings = 173 (no duplicates);
  - `quality/scenario-map.tsv` has 173 data rows and the global/module shares
    are unchanged (`173/4348 = 3.98 %`, `core` 8.63, `canopen` 8.10, `exec`
    3.26, `hw` 7.29, `synchro` 100.0);
  - `python3 cmake/gen_scenario_map.py --self-test` and `--root . --check`
    pass; no changes to `cmake/gen_scenario_map.py` or `quality/ratchet.tsv`.

## 2. Ratchet dates and accepted residual floors

- [x] 2.1 In `quality/ratchet.tsv`, set `target_date` to `-` on exactly the
  five achieved rows where `floor == target`: `coverage.total -`,
  `coverage.total com`, `mutation.score core`, `mutation.score chrono`,
  `mutation.score com`. Keep every gate/scope/floor/target/ADR cell and all
  three dated `traceability.scenario` rows unchanged. Run `python3
  cmake/check_ratchet.py --root .` (expect 59 gates accepted; no floor/target
  decrease).
- [x] 2.2 Add an "Accepted residual floors" subsection to
  `docs/agents/quality-gates.md` under the ratchet rules documenting, with
  ADR references: 2 public headers >50 closure (`app/application_events.hpp`
  55, `logging/iceoryx2_logger.hpp` 64; ADR 0065), 8 JSON direct carriers /
  10 reachable public headers / 1.8 % (ADR 0059/0065), measured closures
  `telemetry_core_impl` 74, `application_impl_definitions` 98,
  `application_impl_state` 36, synchro supports 87/76/85, exec supports 17/20
  (ADR 0062/0065), coverage exclusions 7 files / 14 lines and classified
  defensive lines `com` 70 / `app` 48 (ADR 0063), plus the rule not to chase
  100 % coverage/zero closure or widen exclusions and to revisit only with a
  new deterministic seam or stable measured win. Clarify the ratchet rule
  wording: rows whose target equals the floor use `-`. Update the tidy section
  with the post-change baseline counts (target 133 rows / 410 findings;
  **post-archive amendment:** actual honest residual is 143 rows / 450
  findings, see [amendment.md](amendment.md)).
- [x] 2.3 Update residual prose to match the accepted list:
  - `docs/project-overview-rus.md`: replace "тяжёлые support-заголовки для
    будущей волны" with the accepted residual floors and update tidy counts
    (164/480 → 133/410 if the slice lands cleanly; otherwise actual honest
    counts; **post-archive amendment:** actual honest residual is 143/450,
    see [amendment.md](amendment.md)); regenerate `docs/project-overview-rus.doc` with `python3
    scripts/regenerate-rus-docs.py`;
  - `docs/project-brief.md`: rewrite the compile-surface paragraph so wave 3's
    "следующий тяжёлый слой" is not presented as pending; state the current
    measured accepted floors and link/point to quality-gates;
  - `docs/project-overview.md` and `docs/architecture.md`: align any residual
    compile-surface wording with the same accepted list (no new numbers
    beyond measured budgets);
  - update `quality/traceability.tsv` `quality/tidy-baseline` note with the
    quick-slice result if the baseline shrinks; keep all capability tests
    intact.

## 3. Tidy quick slice (31 rows / 70 findings)

- [x] 3.1 Prepare the pinned analyzer without changing the pin: if
  `.venv-tidy/bin/clang-tidy` is absent, create it with
  `python3 -m venv .venv-tidy && .venv-tidy/bin/pip install
  clang-tidy==19.1.0.1` (system `clang-tidy` is 21.1.8 and must not be used for
  write mode). Verify `check_tidy.py --self-test` and
  `tests/quality/tidy_gate_test.py` pass. Do not edit
  `cmake/tidy-toolchain.txt`, `.clang-tidy` or `check_tidy.py`.
- [x] 3.2 Fix `bugprone-use-after-move` (33 findings / 7 rows):
  `include/nexigen/com/event/event.hpp`,
  `include/nexigen/com/pubsub/{publisher,subscriber,variable_publisher,variable_subscriber}.hpp`,
  `tests/tracing/{sinks,trace_daemon}_test.cpp`. Make move/ownership transfer
  explicit, avoid inspecting moved-from objects on error/fallback paths, keep
  public API, move/copy semantics, hot-path allocation-free behavior and
  existing assertions unchanged. Do not add suppressions.
- [x] 3.3 Fix `bugprone-suspicious-stringview-data-usage` (14 / 8):
  `include/nexigen/logging/log_service_shape.hpp`,
  `include/nexigen/phm/recovery.hpp`,
  `include/nexigen/sm/{state_publication,transition_preparation}.hpp`,
  `src/sm/{root_lifecycle,state_manager}.cpp`,
  `tests/recorder/video_drain_test.cpp`, `tools/nexigen-sm/main.cpp`. Use
  range-aware `string_view`/`string` APIs where NUL termination or a
  pointer-only API was assumed; preserve lifetimes, diagnostics text and
  behavior.
- [x] 3.4 Fix `bugprone-integer-division` (10 / 4) in
  `tests/com/latency_test.cpp`, `tests/logging/latency_test.cpp`,
  `tests/tracing/{iceoryx2_trace_sink,latency}_test.cpp`: cast to floating
  point before division where a fractional ratio is intended or make integer
  intent explicit; preserve assertion semantics and coverage of the same
  branches.
- [x] 3.5 Fix `performance-move-const-arg` (9 / 9) in
  `include/nexigen/hw/can/com/can_publisher.hpp`,
  `include/nexigen/phm/recovery.hpp`,
  `include/nexigen/sm/{state_publication,transition_preparation}.hpp`,
  `src/com/schema/schema_publisher.cpp`,
  `src/exec/control/control_host_com.cpp`, `src/sm/state_manager.cpp`,
  `tests/core/core_test.cpp`, `tests/tools/phmd_safety_loop_helper.cpp`: drop
  redundant `std::move` on const/scalar arguments only; no semantic change.
- [x] 3.6 Fix `bugprone-suspicious-memory-comparison` (4 / 3) in
  `tests/tracing/{attributes,span_record,tracer_provider}_test.cpp`: compare
  fields or a deliberately safe byte representation after initialization;
  keep assertion intent and test coverage.
- [x] 3.7 Run the pinned analyzer on a fresh `build-tidy` tree with
  `--scope all` and update the baseline only through
  `python3 cmake/check_tidy.py --build-dir build-tidy --scope all
  --clang-tidy .venv-tidy/bin/clang-tidy --write-baseline`; then run check
  mode. Verify baseline shrinks to **133 rows / 410 findings** (or record the
  exact honest residual if a confirmed false positive stays). **Post-archive
  amendment:** actual honest residual is 143 rows / 450 findings; see
  [amendment.md](amendment.md). Confirm no new
  findings, no expired rows, no NOLINT/suppression and no pin change.

## 4. Verification and archive

- [x] 4.1 Run targeted affected suites in a configured build: `nexigen_com_tests`,
  `nexigen_event_system_tests`, hw/can suites, `nexigen_logging_tests`,
  `nexigen_phm_tests`, `nexigen_sm_tests`, exec suites, `nexigen_recorder_tests`,
  `nexigen_tracing_tests`, `nexigen_core_tests` and affected tool smoke tests;
  verify behavior and allocation/latency contracts unchanged.
- [x] 4.2 Run final static gates: `python3 cmake/check_ratchet.py --root .`
  (59 gates), `python3 cmake/gen_scenario_map.py --root . --check`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_complexity.py --threshold 15`,
  `scripts/run-quality-gates.sh`, `openspec validate quick-hygiene-closeout
  --strict`, and `openspec validate --archived --strict` (343 passed / 0
  failed before this change is archived).
- [x] 4.3 Run canonical coverage tiers sequentially with `-j 64`
  (`scripts/validate.sh --tier coverage`, `--tier coverage-com` with
  `NEXIGEN_ICEORYX2_SOURCE_DIR` as required) and the full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; all pass, zero failures, existing named
  skips only; no floor/exclusion changes. Do not commit generated logs.
- [x] 4.4 Inspect `git diff --name-status` for planned files only (no new
  headers/`.cpp`/modules/targets/edges/specs/ADRs/exclusions; no pin/threshold
  changes). Run `graphify update .`, archive the change, run `python3
  cmake/check_architecture_docs.py --root . --write` twice (second clean) and
  verify facts: modules 19, headers 620 (567+53), `source_cpp` 249, CLI tools
  20, capabilities 198, requirements 1 524, scenarios 4 348, ADRs 64 unchanged;
  archived changes 343 → 344. Run `--check-change-facts` for the archived
  change. Add `## Unreleased — quick-hygiene-closeout` to `CHANGELOG.md`
  recording duplicate-annotation removal, ratchet date cleanup, accepted-floor
  documentation, tidy baseline 164/480 → 133/410 (or actual residual), gate
  and matrix evidence, and final facts. **Post-archive amendment:** actual
  honest residual is 143 rows / 450 findings; see
  [amendment.md](amendment.md). Confirm `openspec list` empty and
  `git status` clean after commit.
