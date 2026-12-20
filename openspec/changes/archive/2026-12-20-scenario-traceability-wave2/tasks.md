# Tasks

Run heavy builds/tests/coverage/matrix sequentially with `-j 64`; never run two
heavy jobs concurrently (AGENTS.md). Tests/annotations, ratchet and docs only:
no production behavior/API changes, no lowering/removing existing bindings,
no comment-only false annotations, no new compiled targets unless strictly
unavoidable (prefer existing suites). Keep test functions CCN ≤12 target
(≤15 hard). Do not add NOLINT/suppressions or change coverage/compile
budgets.

## 0. Baseline and mapping

- [x] 0.1 Confirm clean baseline at `HEAD d7819fe`: 19 modules, 620 headers
  (567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
  1 524 requirements, 4 348 scenarios, 64 ADRs, 344 archived changes; no
  active changes. Record `quality/scenario-map.tsv` = 173 data rows / 173
  unique annotations (3.98 %), ratchet scenario rows global 3.97; `core` 8.63,
  `canopen` 8.10, `exec` 3.26, `hw` 7.29, `synchro` 100.0; module totals `app`
  267, `com` 197, `exec` 459 (15 bound). Stop if the tree has overlapping dirty
  files or another active change.
- [x] 0.2 Capture exact scenario headings from `openspec/specs/<capability>/spec.md`
  for the four wave-2 capabilities: `com/publish-subscribe` (73),
  `app/application` (72), `exec/process-supervision` (78), `app/runtime` (37)
  = 260. Build a mapping table `capability#scenario -> test file/test
  function or assertion` and save it in ADR 0066/evidence (not generated
  logs). For each heading decide either (a) an existing assertion verifies it,
  or (b) add a deterministic assertion/test in an existing suite before
  annotating. For meta/verification headings, map to the actual deterministic
  check that proves the claim; never annotate a comment alone.

## 1. Add truthful wave-2 scenario bindings

- [x] 1.1 Bind all 73 `com/publish-subscribe` scenarios in existing
  `tests/com/` suites (`com_pubsub_test.cpp`, `com_vocabulary_test.cpp`,
  `com_e2e_test.cpp`, `com_failures_test.cpp`, `com_services_test.cpp`,
  `com_test_main.cpp`, `latency_test.cpp`, and metric-counter tests where
  exact): loan/send/release/custom header/POD/aliasing, subscriber/gap/
  identity/schema, options/limits/JSON round-trip, overflow/loss, telemetry/
  counters, variable payloads/service naming. Add focused deterministic
  assertions where a scenario lacks one; place exact
  `// @scenario com/publish-subscribe#<exact heading>` beside the checking
  assertion/test. Preserve all existing assertions/names and keep test CCN
  ≤15.
- [x] 1.2 Bind all 72 `app/application` scenarios in existing `tests/app/`
  suites (`main.cpp`, `app_settings_test.cpp`, `command_line_test.cpp`,
  `policies_test.cpp`, `policies_com_test.cpp`, `self_metrics_test.cpp`,
  `stop_reason_test.cpp`, `supervision_channels_test.cpp`,
  `telemetry_core_test.cpp`, `telemetry_layout_test.cpp`,
  `time_base_e2e_test.cpp`, compile-surface/quickstart contract checks where
  exact): initialization/rollback, signals/masks/shutdown, policy/factory/
  infrastructure handles, settings/CLI, examples/telemetry/layout/counters.
  Add focused deterministic assertions where missing; place exact
  `// @scenario app/application#<exact heading>` beside real checks.
- [x] 1.3 Bind all 78 `exec/process-supervision` scenarios in existing
  `tests/exec/` suites (`child_process_test.cpp`, `child_setup_test.cpp`,
  `execution_manager_test.cpp`, `execution_manager_logging_test.cpp`,
  `instance_io_test.cpp`, `instance_stop_test.cpp`, `app_suite_test.cpp`,
  `em_orchestration_test.cpp`, `suite_control_test.cpp`,
  `suite_supervisor_control_test.cpp`, `registry_test.cpp`,
  `state_client_test.cpp`, `sys_helpers_test.cpp`, `cli_test.sh`,
  time-budget/control tests where exact): session/environment/argv/affinity/
  stdout-stderr/truncation, SIGTERM/SIGKILL/timeout, PID identity/anchors/
  handshake/zombies, dependencies/restart/recovery, trust/UID/GID/capability
  gates, protocol answers and budget accounting. Add focused deterministic
  assertions where missing (temp dirs/fakes/event-driven waits; no sleeps);
  place exact `// @scenario exec/process-supervision#<exact heading>` beside
  real checks.
- [x] 1.4 Bind all 37 `app/runtime` scenarios in existing `tests/app/` suites
  (`app_runtime_test.cpp`, `app_settings_test.cpp`, `command_line_test.cpp`,
  `stop_reason_test.cpp`, `supervision_channels_test.cpp`, `main.cpp`,
  quickstart/runtime contract checks and compile-surface probes where exact):
  shutdown drain/second App/settings failures, identity/external base/embedded
  mode, counters/subscriptions/limits/output/stop callbacks, SIGHUP/SIGPIPE/
  exit codes, mode vocabulary/state/diagnostics, cyclic tick, supervision env
  and thread pool placement. Add focused deterministic assertions where
  missing; place exact `// @scenario app/runtime#<exact heading>` beside real
  checks.
- [x] 1.5 Run `python3 cmake/gen_scenario_map.py --root .` and verify
  `quality/scenario-map.tsv` has exactly **433 data rows**: all 260 new
  bindings recognized with zero unknown scenario/capability errors, source
  paths under `tests/`, no duplicate `(capability, scenario)` pairs; existing
  173 bindings preserved; module counts `app` 109, `com` 73, `exec` 93,
  `core` 24, `canopen` 9, `hw` 27, `synchro` 98. Confirm annotated tests pass
  in appropriate COM/COM-free builds. *(Post-archive amendment: actual
  closure had 431 data rows / module counts `com` 72 and `exec` 92;
  follow-up `disambiguate-scenario-headings` reaches 433 with `com` 73 and
  `exec` 93; see [amendment.md](amendment.md).)*

## 2. Ratchet, ADR and documentation

- [x] 2.1 Update `quality/ratchet.tsv` `traceability.scenario` rows only
  (keep all other rows, format, targets and dates unchanged):
  - global `-` floor `3.97 → 9.95`, target 100.0 dated 2027-03-31, adr
    `0066-scenario-traceability-wave2.md`; *(Post-archive amendment: actual
    closure floor was 9.91; follow-up restores 9.95; see
    [amendment.md](amendment.md).)*
  - add `app` floor `40.82`, target 100.0 dated 2027-03-31, adr 0066;
  - add `com` floor `37.05`, target 100.0 dated 2027-03-31, adr 0066; *(Post-archive amendment: actual closure floor 36.54; follow-up restores 37.05; see [amendment.md](amendment.md).)*
  - raise `exec` floor `3.26 → 20.26`, target 100.0 dated 2027-03-31, adr
    0066; *(Post-archive amendment: actual closure floor 20.04; follow-up
    restores 20.26; see [amendment.md](amendment.md).)*
  - keep `core` 8.63, `canopen` 8.10, `hw` 7.29, `synchro` 100.0 (dateless)
    rows byte-identical. If final measured counts differ, set floor to actual
    share truncated down to two decimals and record it in ADR 0066; never
    lower/remove a row. Run `python3 cmake/check_ratchet.py --root .` (59
    gates accepted) and `python3 cmake/gen_scenario_map.py --root . --check`
    (global 9.96 % / floor 9.95; app 40.82/40.82; com 37.06/37.05; exec
    20.26/20.26; core/canopen/hw/synchro unchanged). *(Post-archive
    amendment: actual closure output was 431 / 4 348 = 9.91 %, floor 9.91;
    app 40.82/40.82; com 36.55/36.54; exec 20.04/20.04; follow-up restores
    the as-planned output above; see [amendment.md](amendment.md).)*
- [x] 2.2 Write/finalize `docs/adr/0066-scenario-traceability-wave2.md`
  (Accepted, 2026-12-20): baseline 173/4348, capability/wave table (260
  additions, 433 total), exact annotation-to-test mapping/evidence,
  no-false-binding rule, ratchet rows, residual 3 915 unbound scenarios and
  next-wave candidates (remaining `logging`, `metrics`, `hw/can/viewer`,
  `exec/app-suite`, `chrono`, etc.), rejected alternatives (bulk annotation,
  false bindings, lowering floors), and verification evidence. Keep
  `.openspec.yaml` `skip_specs: true`; no spec delta (main
  `quality/definition-of-done` requirement already covers global + module
  floors from wave 1). *(Post-archive amendment: actual closure bound 431 /
  residual 3 917; follow-up reaches 433 / 3 915; see
  [amendment.md](amendment.md).)*
- [x] 2.3 Update `docs/agents/quality-gates.md` scenario-binding section
  (wave 2: 433 / 4 348 = 9.96 %, floor 9.95; module floors `app` 40.82,
  `com` 37.05, `exec` 20.26, plus unchanged `core` 8.63, `canopen` 8.10,
  `hw` 7.29, `synchro` 100.0; residual 3 915), `docs/architecture.md`
  traceability row, `docs/project-brief.md`, `docs/project-overview.md` and
  paired `docs/project-overview-rus.md` (+ regenerate
  `docs/project-overview-rus.doc` with `python3 scripts/regenerate-rus-docs.py`
  when Russian changed), `quality/traceability.tsv` scenario-map note/tests,
  and `CHANGELOG.md`. *(Post-archive amendment: actual closure stats were
  431 / 4 348 = 9.91 %, floor 9.91; module floors app 40.82, com 36.54, exec
  20.04; residual 3 917; follow-up reaches the as-planned stats above; see
  [amendment.md](amendment.md).)* Run `check_docs_links.py`,
  `check_architecture_docs.py --root .`, `check_traceability.py`,
  `check_vocabulary.py`.

## 3. Verification and archive

- [x] 3.1 Run final static gates sequentially: `python3
  cmake/gen_scenario_map.py --self-test`,
  `python3 cmake/gen_scenario_map.py --root . --check`,
  `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_complexity.py --threshold 15`,
  `scripts/run-quality-gates.sh`, `openspec validate
  scenario-traceability-wave2 --strict`, and `openspec validate --archived
  --strict` (344 passed / 0 failed before this change is archived).
- [x] 3.2 Run affected test suites sequentially in COM and COM-free builds
  (com/event/pubsub/metrics, app/app-runtime/app-suite/policies/command-line,
  exec/supervision/child/restart/recovery/time-budget, related probes/scripts),
  confirming all existing assertions and CTest names unchanged and new
  assertions deterministic. Confirm no production/header/source/tool edits
  and no coverage-ratchet/exclusion/compile-budget changes.
- [x] 3.3 Run canonical coverage tiers sequentially with `-j 64`
  (`scripts/validate.sh --tier coverage`, `--tier coverage-com` with
  `NEXIGEN_ICEORYX2_SOURCE_DIR` as required) to verify all product/existing
  floors remain green after test annotations/assertions; then run full
  sequential eight-cell `scripts/run-test-matrix.sh -j 64`: all eight cells
  PASS, zero failures, only existing named skips; record counts/times in ADR
  0066/CHANGELOG. Do not commit generated logs/reports.
- [x] 3.4 Inspect `git diff --name-status` for planned files only (tests/
  annotations, `quality/{scenario-map.tsv,ratchet.tsv,traceability.tsv}`,
  ADR/docs/changelog; no `include/`, `src/`, `tools/`, spec delta, coverage
  exclusions or compile budgets). Run `graphify update .`, archive the
  change, run `python3 cmake/check_architecture_docs.py --root . --write`
  twice (second clean), verify facts: modules 19, headers 620 (567+53),
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 524,
  scenarios 4 348 unchanged; ADRs 64 → 65, archived changes 344 → 345. Run
  `--check-change-facts` on the archived change. Confirm `openspec list`
  empty and `git status` clean after commit.

## Workflow follow-up

- Residual after wave 2: 3 915 unbound scenarios. *(Post-archive amendment: actual closure residual was 3 917; follow-up reaches 3 915; see [amendment.md](amendment.md).)* Next-wave candidates
  (separate changes, same truthful mechanism): remaining `logging`, `metrics`,
  `hw/can/viewer`, `exec/app-suite`, `chrono`, `tracing`, `recorder`, `sm`,
  `phm`, `hub` and `quality` capabilities. Do not bulk-annotate in one wave;
  reuse the staged module-floor ratchet and keep one canonical annotation per
  scenario.
