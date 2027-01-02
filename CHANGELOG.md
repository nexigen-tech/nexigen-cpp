## Unreleased — close-low-tier-quality-traceability

- **Quality low-tier traceability closure (ADR 0147):** bound all 371 residual
  scenarios of the 20 quality low-tier capabilities (434/434 = 100.00 %
  pre-archive, 436/436 after the guardrail scenarios archive) with an
  assertion-level semantic audit (167 existing-test annotations, 204 focused
  test scenarios); raised all 20 risk rows to floor `100.0` with current `N/N`
  reasons and ratcheted global floors to 91.48 % (5 446 / 5 953), decreasing
  the remaining low residual to 507 without changing `tier:low` target-100
  rejection.
- **Owner resolution and minimal gate fixes:** `cmake/gen_scenario_map.py`
  scans registered gate/script/benchmark tests; `cmake/Coverage.cmake` fails
  closed on a missing active `coverage.module` row; `check_build_budget.py`
  reports header/cpp counts in `header_ratio` violations; no-Python skip entries
  cover the layering gate; explicit MODIFIED deltas correct confirmed drift in
  `quality/target-ownership`, `quality/coverage`, `quality/json-out-of-line`,
  `quality/code-structure` and `quality/definition-of-done`, and
  `quality/standard-residual-traceability` removes stale `2 154/2 154` wording.
- **Shared guardrail and records:** added `quality/low-tier-traceability`
  (5 requirements / 20 scenarios), `quality/definition-of-done` low-tier delta
  (1 / 2) and `tests/quality/low_tier_traceability_test.py` (22 annotations,
  both Python CTest branches, `LABELS "quality"`, timeout 300,
  `SKIP_RETURN_CODE 77`); refreshed ADR 0147/index, active docs, generated
  facts/summary, paired Russian docs and sequential verification evidence.
- **Archive closeout:** synced all seven delta specs to the main specs and
  archived the change as `2027-01-02-close-low-tier-quality-traceability`;
  added the `quality/low-tier-traceability` `standard`/`100.0` (20/20) risk
  and traceability rows, updated `quality/definition-of-done` to 89/89, and
  ratcheted post-archive floors to global `91.51 %` (5 468 / 5 975),
  `tier:standard` `100.0/100.0` (2 174 / 2 174), `tier:low` `53.99`
  (595 / 1 102) and critical `100.0/100.0/2027-12-31`; recorded 110
  archive-closeout ledger snapshots (3 462 → 3 572), refreshed facts to
  18/534/480/54/276/22/253/1 940/5 975/146/442 and regenerated paired docs.

## Unreleased — close-standard-residual-traceability

- **Standard residual traceability closure (ADR 0146):** bound all 250 residual
  unbound scenarios of the 14 partially bound standard capabilities
  (`app/settings`, `app/policies`, `logging/composite-logger`,
  `logging/console-logger`, `logging/com-logger`, `logging/logger-options`,
  `logging/config-json`, `metrics/snapshot-format`, `metrics/metrics-settings`,
  `metrics/com-metric-sink`, `metrics/policy-enums`, `metrics/metrics-daemon`,
  `tracing/com-trace-sink`, `tracing/tracing-settings`) with an
  assertion-level semantic audit, 147 existing-test annotations and 103
  focused-test scenarios, and explicit MODIFIED spec deltas for
  `app/settings`, `logging/logger-options`, `metrics/snapshot-format` and
  `tracing/tracing-settings`; fixed the unknown-kind
  `MetricRecord::from_json` payload guard in `src/metrics/snapshot_format.cpp`.
- **Closed standard target and floors:** `cmake/gen_scenario_map.py` accepts
  `tier:standard` target 100.0 only when the standard tier is fully bound at
  floor 100.0/measured 100.00 % (incomplete standard and `tier:low` still
  reject target 100.0); raised the 14 risk rows to floor `100.0` with current
  N/N reasons (ADR 0146), ratcheted global/module/`tier:standard` floors
  (global 85.19/85.20 %, standard 100.0/100.0/- closed, low 20.03/20.03/-,
  critical 100.0/100.0/2027-12-31), no floor lowered.
- **Guardrails and docs:** added `quality/standard-residual-traceability`
  (5 requirements / 20 scenarios), `quality/definition-of-done` delta (1
  requirement / 2 scenarios) and
  `tests/quality/standard_residual_traceability_test.py` (22 annotations,
  both Python CTest branches); refreshed ADR 0146/README index, active docs,
  risk/ratchet registries, generated facts/summary and blocked-policy
  fixtures.
- **Archive closeout:** synced all seven delta specs to the main specs,
  archived the change as `2027-01-02-close-standard-residual-traceability`,
  added the `quality/standard-residual-traceability` risk/traceability rows
  and 109 archive-fact correction snapshots (3 243 → 3 352), and ratcheted
  post-archive floors to global `85.25 %` (5 075 / 5 953), closed standard
  `100.0/100.0` (2 154 / 2 154 = 100.00 %), low `20.18 %` (222 / 1 100) and
  `quality/definition-of-done` `36.78`; facts are 18/534/480/54/276/22/
  252/1 934/5 953/145/441. Post-archive verification is green: 252 specs
  and 441 archived changes, both coverage tiers, and the sequential
  eight-cell matrix 8/8 (wall sum 1 579 s).

## Unreleased — decompose-tool-monoliths-wave2

- **Tool monolith decomposition wave 2 (ADR 0145):** split the eight remaining
  ≥850-line non-generated production tool translation units into
  behavior-preserving private seams: `probe_types.cpp` into util/control/metrics/
  offline units; `probe_cli.cpp` into `probe_cli_options`/`probe_cli_commands`/
  `probe_cli_offline`; `nexigen-sm/main.cpp` into thin `main.cpp` plus
  `sm_options`/`sm_state`/`sm_transitions`/`sm_channels`/`sm_runtime` and the
  tool-private `nexigen_sm_runtime` static target; `nexigen-export/main.cpp`
  into thin `main.cpp` plus `export_options`/`export_jsonl`/`export_formats`/
  `export_commands`; `host_parsers_proc.cpp` into CPU/IO/IRQ/RT units;
  `bridge_runtime.cpp` into internal/collectors/session/control units;
  `log_view_model.cpp` into views/ingest/query units; and `nexigen-logd/main.cpp`
  into thin `main.cpp` plus `logd_storage`/`logd_session`. Updated
  configure-baseline fixtures, SM internal test includes/link lists, the export
  source-inspection scan and traceability/quality source maps without changing
  public/tool headers, CLI/wire/JSON/log/host-fact contracts, test names,
  assertions/`@scenario` bindings or privileged-probe guarantees.
- **Budgets and evidence:** lowered the shrink-only `header_ratio` ceiling
  0.8955 → 0.8618 (0.8617594254937163; 480 headers / 557 `.cpp`) and remapped
  the logd/sm tidy baseline rows onto the split units without increasing the
  baseline; kept both coverage tiers and every floor green including
  `coverage.file tools/nexigen-phmd/main.cpp` 85.0; public/tool surface,
  modules, schemas, contracts, CLI count and `source_cpp` 276 unchanged.

## Unreleased — split-phmd-supervision

- **phmd supervision split (ADR 0144):** removed the 931-line
  `tools/nexigen-phmd/phmd_supervision.cpp` and moved its bodies verbatim into
  private `phmd_status.cpp` (285), `phmd_recovery.cpp` (322),
  `phmd_claims.cpp` (176) and `phmd_fault_recovery.cpp` (170) units in the
  existing `nexigen_phmd_runtime` target; `phmd_state.hpp`, public/tool
  headers, target graph, behavior, layouts, atomics and WaitSet ordering are
  unchanged. Updated the `nexigen_phmd_runtime` CMake source list and
  configure-baseline fixture, the traceability phmd source group, and one
  behavior-equivalent optional-sample guard in `drain_claims`.
- **Budgets and evidence:** lowered the shrink-only `header_ratio` ceiling
  0.9006 → 0.8955 (480 headers / 536 `.cpp`) and remapped the phmd
  `bugprone-unchecked-optional-access` baseline row onto `phmd_recovery.cpp`
  (3 findings; the claims finding is eliminated), keeping 79 baseline rows /
  236 findings and 20 production findings; kept both coverage tiers and every
  floor green including `coverage.file tools/nexigen-phmd/main.cpp` 85.0.

## Unreleased — decompose-tool-monoliths

- **Tool monolith decomposition (ADR 0143):** split the six non-generated
  production tool translation units over 1,300 lines into behavior-preserving
  private seams: `tools/probe-protocol/src/probe_codec.cpp` into
  `probe_codec_util.hpp` + frame/protocol/metrics/offline units;
  `tools/nexigen-probe/src/probe_service.cpp` into private
  `probe_service_impl.hpp` + endpoint/dispatch/lifecycle units;
  `tools/nexigen-observe/src/live/live_model.cpp` into
  `live_model_proc`/`live_model_offline`/`live_model_views`;
  `tools/nexigen-observe/src/http/http_server.cpp` into
  `observe_http_router`/`observe_http_sse`/`observe_http_transport`;
  `tools/nexigen-phmd/main.cpp` into `phmd_options`/`phmd_state`/
  `phmd_telemetry`/`phmd_supervision`/`phmd_runtime`; and
  `tools/nexigen-recd/main.cpp` into `recd_options`/`recd_recorder`/
  `recd_transport`. Added tool-private `STATIC` runtime targets
  `nexigen_phmd_runtime` and `nexigen_recd_runtime` linked `PRIVATE` by the
  tools and their internal tests; internal tests now include private headers
  instead of textually including `main.cpp`, and
  `tests/recorder/recorder_telemetry_test.cpp` scans the deterministic split
  recorder source set preserving every marker, slice assertion and `@scenario`
  binding.
- **Budgets and evidence:** lowered the shrink-only `header_ratio` ceiling
  0.9339 → 0.9006 (480 headers / 533 `.cpp`), refreshed configure-baseline
  fixtures for the split units and runtime targets, kept both coverage tiers
  and floors green (tools line 94.2 % non-COM / 94.0 % COM; the
  `coverage.file tools/nexigen-phmd/main.cpp` 85.0 floor stays active at
  100 % measured), and remapped the phmd/recd tidy rows to the private files
  (77 rows / 241 findings → 79 rows / 237 findings; per-check totals identical
  or lower). Public/tool headers, wire/JSON/HTTP/SSE bytes, CLI contracts,
  test names, privileged-probe capability set and module boundaries are
  unchanged.

## Unreleased — refresh-header-efficiency-evidence

- **Point-in-time header-cost and release-bar evidence refreshed on current
  `HEAD`:** reconfigured and built the cached Release/COM/iceoryx2 Ninja
  `build-release-com` tree, then sequentially re-measured
  `quality/header-cost.tsv` (`--runs 5 --warmup 1`, 48 headers, 288 compiles,
  2027-01-01) and refreshed `quality/release-bar.tsv` with `python3
  cmake/release_bar.py --root . --skip-heavy`: 8 PASS / 0 FAIL / 4 SKIP and a
  live `header-cost PASS 48 header(s): median 477 ms, p95 3039 ms, worst
  spread 16.5% on logging/log_daemon_config.hpp (135.6s)` row. The `--runs 5`
  artifact records max median 3 178.0 ms
  (`synchro/detail/sync_generator_impl.hpp`), max p95/max 3 321.6 ms
  (`synchro/detail/sync_consumer_impl.hpp`) and worst spread 20.9 %
  (`hw/can/com/can_transmitter.hpp`); protocol, 48-header sample,
  runs/warmup, nine-column schema, 5 000 ms hard bound and gate order/verdict
  semantics are unchanged.
- **Docs and records:** synchronized current-state prose in
  `docs/agents/quality-gates.md`, `docs/architecture.md`,
  `docs/project-brief.md`, `docs/project-overview.md` and
  `docs/project-overview-rus.md`, regenerated the paired
  `docs/project-overview-rus.doc` export, added the architecture-rules
  refinement log entry, and recorded `expected-facts.tsv` with only
  `archived_changes 436 -> 437` changing on archive. No code, script, gate,
  schema, configuration, budget, spec or ADR change; the only test edit
  refreshes the hardcoded header-cost date expectation in
  `tests/quality/wide_header_closure_test.py` to `2027-01-01`.

## Unreleased — test-matrix-live-progress

- **Live matrix progress:** `cmake/run_test_matrix.py` now flushes live console
  progress during sequential matrix runs: a matrix header, each `[i/8]` cell
  header, configure/build/ctest started and PASS/FAIL lines with elapsed
  seconds, and periodic `still running (Ns)` heartbeats controlled by
  `--progress-interval SECONDS` (default 10, positive finite number). Heartbeats
  use a polling `subprocess.Popen` wait and clean up the child on interrupt;
  fail-fast `NOT RUN` cells keep their headers/results and the summary TSV is
  unchanged. `tests/quality/test_matrix_runner_test.py` covers progress output,
  heartbeat lines, fail-fast `NOT RUN` reporting and invalid intervals;
  `docs/agents/quality-gates.md` matrix prose documents the live output.

## Unreleased — close-standard-scenario-traceability

- **Standard traceability closure (ADR 0142):** bound all 658 previously
  unbound scenarios of the 39 baseline standard zero-floor capabilities
  (`app/telemetry-layout`, `chrono/*`, `core/*`, `diagnostics/*`, `exec/*`,
  `hw/can/virtual-bus`, `logging/*`, `metrics/*`, `recorder/*`,
  `tools/can-support`, `tracing/*`) with assertion-level `@scenario`
  annotations in existing tests first and focused tests only for real gaps;
  `quality/traceability-risk.tsv` records floor `100.0` with current `N/N`
  reasons for all 39 rows (ADR 0142), and `--update-floors` raises the global
  (80.91), `tier:standard` (88.17) and affected module floors to truncated
  measured shares without lowering any floor; `tier:critical`
  (`100.0/100.0/2027-12-31`) and `tier:low` (19.89) stay unchanged. Added
  capability `quality/standard-scenario-traceability` (5 requirements / 20
  scenarios), the standard zero-bound closure requirement to
  `quality/definition-of-done` (1 requirement / 2 scenarios),
  `tests/quality/standard_scenario_traceability_test.py` (22 annotations,
  registered as `nexigen_standard_scenario_traceability_test` in both Python
  CTest branches) and the corrected MODIFIED `app/telemetry-layout` spec delta
  (`NEXIGEN_EXEC_DIR`, metrics/traces resolution, launch-time derivation).
- **CMake-indexed tool-local annotation scanning:** `cmake/gen_scenario_map.py`
  now scans CMake-indexed tool-local test sources outside `tests/` and
  `tools/*/tests/` that resolve to a registered CTest owner, failing closed on
  ambiguous owners and never scanning non-test or unregistered tool sources;
  `quality/traceability.tsv` lists the `recorder/export` export CLI test
  owners (`nexigen_export_cli`, `nexigen_export_cli_errors`,
  `nexigen_export_mcap` as annotated) and `cmake/check_traceability.py`
  recognizes `tools/CMakeLists.txt` registrations. Bound `recorder/export`
  47/47 through those owners with self-test and end-to-end fixture coverage.
- **Docs and records:** ADR 0142 and its index row, `docs/agents/quality-gates.md`
  scanner/closure prose and generated numeric summary, refreshed active facts
  regions and the paired Russian overview export; no new public header, schema,
  platform contract or build budget changed. The extreme-bound
  `chrono/time-format` assertion exposed a signed `int64` overflow in
  `civil_from_utc_ns` at `INT64_MIN`; fixed minimally with floor-adjusted
  remainder arithmetic in `src/chrono/civil_time.cpp`. Verification follow-up
  also fixed trailing-slash launch/suite instance-directory derivation, made
  `nexigen-canvbus --external` periodic with repeated-frame e2e coverage,
  named capability/scenario in unresolved/ambiguous scanner diagnostics, and
  added the shared production `parse_trace_line` canonical/legacy classifier
  used by `SpanRecord::from_json` and trace-sink tests.

## Unreleased — platform-support-and-build-profiles

- **Platform contract (ADR 0141):** documented Linux x86-64 as the sole Tier 1
  platform (Ubuntu 24.04 runner / `gcc:15` CI baseline, Ubuntu 26.04 LTS
  production target, GCC 15.2+ / Clang 18+, CMake 3.28+, Python 3), Linux
  ARM64 as Tier 2 experimental without CI/latency/ABI/package guarantees, and
  non-Linux platforms as unsupported; added canonical
  `docs/platform-support.md` (tiers, toolchain, Base/Full/Stub profiles,
  producer-vs-consumer Rust/iceoryx2 distinction, orthogonal options and
  runtime prerequisites), linked from README, architecture/overview/brief
  docs, AGENTS, `openspec/config.yaml` and `mkdocs.yml`, and corrected stale
  ARM64, COM-free `nexigen-chronod` and fixed CTest-count prose.
- **Fail-closed configure and config gate:** root `CMakeLists.txt` now rejects
  non-Linux `CMAKE_SYSTEM_NAME` immediately after `project(...)` naming Linux-
  only support and the Tier 1/Tier 2 split. `openspec/config.yaml` carries the
  Tier/Profile context and exact 18-module map preserving all existing ADR and
  registry markers. `cmake/check_architecture_docs.py` gains compiler-free
  `check_platform_config` (exact module-set equality with
  `cmake/layering.tsv`, `include/nexigen/<module>/` path validation, missing/
  extra/duplicate/malformed row rejection and forbidden platform-claim
  rejection) with self-test and fixture coverage. New capability
  `quality/platform-support` binds twelve scenarios in
  `tests/quality/platform_support_test.py` (registered in both Python CTest
  branches, `<=500` lines) with traceability/risk rows. No production C++
  code, public header, API, schema, runtime, hot path or latency/allocation
  change.
- **Archive closeout:** archived to
  `openspec/changes/archive/2026-12-31-platform-support-and-build-profiles`;
  active facts regions record `archived_changes 434` with final facts
  `18/534/480/54/276/22/250/1922/5909/140/434`, and the append-only
  `quality/archive-fact-corrections.tsv` ledger holds 2 076 rows (two 102-row
  `platform-support-and-build-profiles` closeout sweeps, zero preflight).

## Unreleased — refresh-quality-evidence-hygiene

- **Archive closeout:** archived to
  `openspec/changes/archive/2026-12-31-refresh-quality-evidence-hygiene`; the
  final facts regions record `archived_changes 435`, and the append-only
  `quality/archive-fact-corrections.tsv` ledger holds 2 179 rows (103
  `refresh-quality-evidence-hygiene` closeout snapshots, zero preflight).

- **Point-in-time quality evidence refreshed on current `HEAD`:** reconfigured
  and built the cached Release/COM/iceoryx2 Ninja `build-release-com` tree
  after ADR 0140, then sequentially re-measured `quality/header-cost.tsv`
  (`--runs 5 --warmup 1`, 48 headers, 288 compiles) and refreshed
  `quality/release-bar.tsv` with `python3 cmake/release_bar.py --root .
  --skip-heavy`: 8 PASS / 0 FAIL / 4 SKIP, and a live `header-cost PASS 48
  header(s): median 475 ms, p95 2953 ms, worst spread 17.8% on
  app/supervision_settings.hpp (134.3s)` row. The `--runs 5` artifact records
  `2026-12-31` with max median 2 989.2 ms
  (`synchro/detail/sync_runner_impl.hpp`), max p95/max 3 255.8 ms
  (`synchro/detail/sync_generator_impl.hpp`) and worst spread 17.1 %
  (`exec/suite/detail/suite_runtime_state.hpp`); protocol, 48-header sample,
  runs/warmup, nine-column schema, 5 000 ms hard bound and gate order/verdict
  semantics are unchanged.
- **Docs and records:** synchronized current-state prose in
  `docs/agents/quality-gates.md`, `docs/architecture.md`,
  `docs/project-brief.md`, `docs/project-overview.md` and
  `docs/project-overview-rus.md`, added the architecture-rules refinement log
  entry, and recorded `expected-facts.tsv` with only
  `archived_changes 433 -> 434` (final archive closeout `434 -> 435`) changing on archive. No code, test, script,
  gate, schema, configuration, budget, spec or ADR change.

## Unreleased — optimize-quality-test-cycle

- **Test-only quality-suite performance refactor (no production change):**
  added the stdlib-only `tests/quality/quality_test_support.py` helper for
  repository-root read-only gate/process memoization and in-process test-suite
  reuse, converted `architecture_facts_integration_test.py` from seven full
  repository copies to one reusable fixture with explicit file reset (plus a
  trimmed validate-tier fixture), shrank `config_api_gate_test.py` fixtures to
  registry-referenced headers/ADRs, and memoized/consolidated repeated
  read-only gate invocations across the slow quality tests while retaining
  real CLI/subprocess paths and all negative fixtures. CTest names/counts stay
  191 COM-free / 341 COM with unchanged named skips, labels, timeouts, scenario
  annotations, assertions, coverage/traceability floors and quality-gate
  semantics; `README`/`docs`/`AGENTS` facts regions recorded the archived
  `architecture-quality-rubric` change and this archive (`archived_changes`
  433, 1 872-row ledger with 101 additional closeout snapshots).
- **Clean post-optimization evidence:** cleared stale iceoryx2 state and ran
  the canonical sequential eight-cell matrix `-j 64`: 8/8 PASS with walls
  `debug-nocom` 53/66, `debug-com` 236/270, `release-nocom` 52/64,
  `release-com` 229/262, `tsan-nocom` 74/90, `tsan-com` 271/309,
  `asan-nocom` 58/68, `asan-com` 274/312 s (sum 1 247 s vs pre-optimization
  1 611 s); Debug soak repeats 53 s COM-free and 236/232 s COM; both coverage
  tiers PASS at CTest real 159.78/185 and 395.47/456 s. Top quality-test
  savings: `retire_nexigen_hub` 37→18 s, `quick_architecture_hygiene` 30→16 s,
  `config_api_gate_selftest` 21→3.5 s, `documentation_integrity` 21→17 s.
  `report_test_cycle.py` reports 10/10 `within` the existing ADR 0138
  report-only ceilings, so `quality/test-cycle-budget.tsv`, gates and
  warning-only overrun semantics stay unchanged (no new ADR).

## Unreleased — bundle-iceoryx2-private-config

- **Self-contained bundled iceoryx2 COM package (ADR 0140):** raised the CMake
  minimum to 3.28 in the root and packaging CMake projects and declared
  `FetchContent_Declare(iceoryx2 ... EXCLUDE_FROM_ALL)` so iceoryx2 headers,
  shared libraries, CMake configs and `iceoryx2-cmake-modules` are no longer
  installed into the nexigen prefix. `cmake/Iceoryx2Backend.cmake` defines the
  build-tree wrapper `nexigen::_com_backend_iceoryx2` over
  `iceoryx2-cxx::static-lib-cxx` (linked `PRIVATE` by `nexigen_com`), resolves
  the Rust FFI archive from the iceoryx2 build interface, installs
  `libiceoryx2_cxx.a` and `libiceoryx2_ffi_c.a` under
  `<libdir>/nexigen/private/` plus root/c/cxx `LICENSE-APACHE`, `LICENSE-MIT`
  and `NOTICE.md` under `share/doc/nexigen/third-party/iceoryx2/`, and generates
  the installed `nexigen::_com_backend_iceoryx2` block with `PATH_VARS
  CMAKE_INSTALL_LIBDIR` before `nexigenTargets.cmake`. `nexigenConfig.cmake` no
  longer calls `find_dependency(iceoryx2-cxx)`; the stub package emits an empty
  block and installs no iceoryx2 artifacts.
- **Packaging, quality tests and records:** `tests/packaging/smoke_test.sh`
  asserts bundled archives/licenses, absence of public iceoryx2 artifacts,
  consumer configure/link/run with `iceoryx2-cxx` disabled, stub isolation and
  byte-identical installed COM headers across backends, with annotations for
  the new `packaging` and `com/transport-backend` scenarios;
  `tests/quality/com_transport_backend_test.py` and the COM configure baseline
  record the nexigen-owned wrapper link. Updated the packaging/COM specs, ADR
  0140/index, architecture rules, architecture/brief/overview docs, README,
  AGENTS, quality-gates prose, `openspec/config.yaml` and archive-fact ledger
  (1 473 → 1 671 rows, 198 snapshots, zero preflight). No public header/API,
  wire format, schema, backend ABI, runtime behavior or hot-path change.

## Unreleased — com-telemetry-neutral-names

- **Backend-neutral COM telemetry API (ADR 0139):** renamed the public
  telemetry surface with a clean break and no aliases: `ComLogger`,
  `ValidatedComLoggerConfig`, `detail::ComSink`, `ComSinkSettings`,
  `ComMetricSink`, `ValidatedComMetricSinkConfig`, `ComMetricSinkSettings`,
  `ComTraceSink`, `ValidatedComTraceSinkConfig`, `ComTraceSinkSettings`,
  `ComPolicy`, `BuiltInComPolicy` and `com_shared_node()`, together with the
  `com_logger.hpp`/`com_sink*.hpp`/`com_metric_sink*.hpp`/
  `com_trace_sink*.hpp`/`com_policy.hpp`/`com_policy_impl.hpp` headers and
  matching compiled/JSON units. Wire frames, layouts, service names,
  `wire_type_name<T>()`, `IOX2_TYPE_NAME`, the private
  `src/com/backend/iceoryx2/` implementation, `NEXIGEN_COM_BACKEND=iceoryx2`
  and packaging remain unchanged.
- **Settings dialect v2 (`sinks.com`):** logging/metrics/tracing loaders read
  `sinks.com`, emit only `sinks.com` in serializers and generated suite
  profiles, and reject retired `sinks.iceoryx2` with an actionable diagnostic
  naming `sinks.com` while still applying valid fields (including canonical
  `sinks.com` when both keys are present). `logging-config`, `metrics-config`
  and `tracing-config` bump to `x-nexigen-schema` `@2`; the frozen
  `iceoryx2-logger-config`/`iceoryx2-metric-sink-config`/
  `iceoryx2-trace-sink-config` IDs keep their historical contract identity
  with neutral titles/descriptions.
- **Registries, docs and evidence:** updated config-api/schema catalogs,
  profiles, field coverage, examples, parity/conformance fixtures, install and
  packaging metadata, header-cost/public-surface samples, active telemetry
  docs/glossaries/architecture diagrams, spec deltas and archive fact
  records; `public_headers` stays 480/534/54, `source_cpp` 276, capabilities
  249, with 28 capability deltas adding the three retired-key rejection
  requirements.

## Unreleased — test-cycle-budget-triage

- **Clean baseline and triage (ADR 0138):** reproduced a clean all-PASS
  sequential eight-cell matrix (wall sum 1 323 s) after clearing stale
  iceoryx2 service state; isolated ~20–24 s seam overhead per COM cell
  (`nexigen_packaging_tests` lock ~16–17 s plus `nexigen_com_tests` ~3 s and
  `nexigen_com_transport_backend_test` ~3 s) from legitimate suite growth
  (141/248 → 191/341 tests per mode) and host noise.
- **Scheduling optimization without weakening tests:** removed
  `nexigen_packaging_tests` from the shared `nexigen-heavy-com` RESOURCE_LOCK
  (its temporary-dir configure/stub-build has no raw COM usage; kept
  `nexigen_com_tests` locked), bounded the nested stub build to the
  `nexigen_com` target with `-j 4`, nice 19 and CTest `PROCESSORS 32`, reserved
  `PROCESSORS 64` for the CPU-bound `nexigen_com_dependencies_gate_selftest`,
  and fixed the reproducible `asan-com` `nexigen_can_client_tests`
  BufferFull race with `PROCESSOR_AFFINITY TRUE` (test-local main/worker ring
  scheduling; no assertion, timeout, skip, test name or contract change).
  Three consecutive clean Debug COM (234/233/234 s) and COM-free
  (56/56/56 s) `-j 64` soak runs passed.
- **Report-only ceilings refreshed:** final clean matrix wall sum 1 249 s
  (`debug-nocom` 57/66, `debug-com` 234/270, `release-nocom` 55/64,
  `release-com` 227/262, `tsan-nocom` 78/90, `tsan-com` 268/309,
  `asan-nocom` 59/68, `asan-com` 271/312) and coverage CTest real
  160.21/185 and 396.13/456 are 10/10 `within` using
  `ceil(measured_s × 1.15)`; all ten rows in
  `quality/test-cycle-budget.tsv` point at ADR 0138, and semantics stay
  warning-only with exit 0 (no helper/gate/release-bar change).
- **Records and docs:** ADR 0138/index, `docs/agents/quality-gates.md` budget
  table/evidence/scheduling prose, `docs/project-overview.md`/`-rus` (and
  regenerated `.doc`), `docs/project-brief.md`, `docs/architecture.md`,
  `README.md`, `TODO.md` (item closed, 0 unchecked residual items),
  `AGENTS.md`, `openspec/config.yaml`, `GLOSSARY.md`/`GLOSSARY_RUS.md`,
  `docs/agents/architecture-rules.md`, `quality/traceability*.tsv` notes and
  pinned active tests synchronized to final facts
  18/534/480/54/276/22/249/1913/5880/137/429 with the 1 277-row ledger
  (97 final snapshots, zero preflight). No production header/source/target/
  API/schema/coverage-floor/ratchet change.

## Unreleased — refresh-release-bar-evidence

- **Fresh tracked release-bar report (ADR 0137):** `quality/release-bar.tsv`
  is now tracked and refreshed on current `HEAD` with
  `python3 cmake/release_bar.py --root . --skip-heavy` against a configured
  `build-release-com` tree: header plus twelve gates in canonical order,
  8 PASS / 0 FAIL / 4 SKIP, and a live
  `header-cost PASS 48 header(s): median 472 ms, p95 2898 ms, worst spread
  19.2% on sm/sm_manifest.hpp (135.4s)` row. Existing gate names, order,
  thresholds, verdict semantics and hard bound are unchanged; the values are
  the unedited fresh measurement.
- **Compiler-free report calibration guard:** `measurement_calibration_test.py`
  now loads `cmake/release_bar.py` by path and validates the report header,
  canonical twelve-gate order from `gates(root, True)`, three columns per
  row, PASS/SKIP-only verdicts and one PASS `header-cost` row whose reported
  sample count equals the 48-row `cmake/header-cost-sample.txt`. Fixtures
  reject the stale 30-header report, missing/extra/duplicate/reordered gates,
  malformed rows, FAIL verdicts, wrong sample counts and malformed details;
  timings, spread thresholds and elapsed time are never asserted.
- **Spec, docs and records:** `quality/header-cost` calibration requirement
  updated (same 3 scenarios), ADR 0137/index, `docs/agents/quality-gates.md`,
  `TODO.md` (release-bar item closed), quick-hygiene TODO count 2 → 1,
  traceability header-cost notes and docs-drift runtime allowlist for nightly
  mutation artifacts synchronized. Final facts are
  18/534/480/54/276/22/249/1913/5880/136/428 with 1 180 ledger rows (96
  final snapshots, zero preflight); no production source/header, target,
  schema, budget, floor or coverage change.

## Unreleased — com-transport-backend-seam

- **Transport-free COM facade (ADR 0136):** installed COM headers and
  `logging/iceoryx2_logger.hpp` no longer include or name `iox2`; public
  `Node`/`ServiceName`/samples/ports/event/WaitSet/field types use opaque
  handles and raw byte views, public `.handle()` accessors are removed,
  `com/variable_payload_type.hpp` retires in favor of
  `com/transport_backend.hpp`, and the 27 error mappings move privately under
  `src/com/backend/iceoryx2/` (`error.hpp` pure vocabulary, namespace
  exceptions 12 → 11).
- **Private compile-time backend seam:** `NEXIGEN_COM_BACKEND` selects
  `iceoryx2` (default; private/link-only `iceoryx2-cxx`, no public include
  paths/defines, package `find_dependency` only for iceoryx2) or
  non-production `stub` (no iceoryx2 fetch/build, structured fail-closed
  `com::Error`). `src/com/backend/` adds two compiled units
  (`source_cpp` 274 → 276); `wire_type_name<T>()` preserves
  `IOX2_TYPE_NAME`/`void -> "()"`/`__cxx__abi__` under the reviewed
  `// NX_ALLOW_RTTI COM wire identity` marker and ADR 0048 RTTI modes stay
  unchanged. Public headers remain transport-free and identical for both
  backends.
- **Gates, tests and records:** zero-baseline installed-header encapsulation
  scan covers all 534 headers (direct/transitive `iox2` includes, `namespace
  iox2`, non-comment tokens with file/line diagnostics), all 64
  `com-groups.tsv` rows are vocabulary, packaging probes compile all public
  headers/consumers without iceoryx2 include paths and smoke-test the stub,
  and capability `com/transport-backend` binds 5 requirements / 20 scenarios
  (standard/100.0). `header_ratio` lowers to 0.9339 (480/514) without raising
  any ceiling; final facts are 18/534/480/54/276/22/249/1913/5880/135/427
  with the final ledger closeout 989 → 1 084 data rows (95 snapshots, zero
  preflight).

## Unreleased — fix-record-integrity-closeout

- **Archived baseline repair (ADR 0135):** restored the `before` column of
  `openspec/changes/archive/2026-12-29-docs-record-integrity/expected-facts.tsv`
  to `18/534/480/54/274/22/247/1903/5840/132/424` while keeping its `after`
  values `18/534/480/54/274/22/248/1908/5860/133/425`; all other archived
  records stay byte-identical.
- **Post-archive guard and records:** `documentation_integrity_test.py` now
  uses `git diff --name-only --diff-filter=M b2fba659 -- openspec/changes/archive`
  (newly added archives ignored, unauthorized modifications/deletions fail),
  asserts both repaired baseline tables, and synchronizes facts to 134 ADRs,
  426 archived changes and 989 ledger data rows (895 + 94 final closeout
  snapshots: 92 `retire-nexigen-hub`, 93 `docs-record-integrity`, 94
  `fix-record-integrity-closeout`, zero preflight) with ≤500 lines and exactly
  20 scenario annotations. Fresh sequential matrix/coverage evidence updates
  the residual test-cycle values (wall sum 1211 s; `debug-com` 228/166,
  `release-com` 221/163, `tsan-com` 262/203, `asan-com` 265/195,
  `coverage-com` 382.88/327). ADR 0135/index, quality-gates prose, main spec,
  config, glossary and generated facts regions are updated; no production
  header/source, target, schema, contract, budget or floor changes.

## Unreleased — docs-record-integrity

- **Archived baseline repair (ADR 0134):** restored the `before` column of
  `openspec/changes/archive/2026-12-29-retire-nexigen-hub/expected-facts.tsv`
  to the creation-commit (`676b5ea0`) baseline
  (`19/548/494/54/283/23/250/1942/5956/131/423`) while keeping its actual
  `after` values (`18/534/480/54/274/22/247/1903/5840/132/424`); every other
  archived record stays byte-identical.
- **Ledger cleanup and successor validation:** removed the 92 superseded
  `retire-nexigen-hub-preflight` rows from
  `quality/archive-fact-corrections.tsv` (`894 → 802` data rows, retaining the
  final 92 `retire-nexigen-hub` snapshots) and made
  `archive_fact_corrections.py`/`record_archive_fact_corrections.py` resolve
  every successor to an active change directory or archived change
  name/suffix, rejecting unknown/preflight successors with path/line/successor
  diagnostics and `--self-test` coverage.
- **Active prose truth sync:** `TODO.md` now states `5 из 10` scopes `OVER`
  with matrix wall sum `1213 s` and the five current over-budget scopes;
  `quality/traceability-risk.tsv` and `quality/traceability.tsv` use current
  480 public / 534 total headers and `at-most-480`; active docs/glossaries
  record the 802-row ledger and successor policy.
- **Records and verification:** added capability
  `quality/documentation-integrity` (5 requirements/20 scenarios,
  standard/100.0), `tests/quality/documentation_integrity_test.py` and
  `nexigen_documentation_integrity_test` in both Python CTest branches plus
  ADR 0134/index. Expected post-archive facts: modules 18, headers 534
  (480 public + 54 detail), `source_cpp` 274, CLI 22, capabilities 247 -> 248,
  requirements 1 903 -> 1 908, scenarios 5 840 -> 5 860, ADRs 132 -> 133,
  archived changes 424 -> 425; risk rows 248 (critical 103 / standard 95 /
  low 50) and one final ledger closeout wave (802 + 93 = 895 data rows).

## Unreleased — retire-nexigen-hub

- **Hub retirement (ADR 0133):** deleted `include/nexigen/hub/**`,
  `src/hub/**`, `tools/nexigen-hub/**`, `tests/hub/**`, packaging hub probes
  and the four `hub/*` capability specs; removed `nexigen_hub`/`nexigen::hub`
  export/install rules, hub layering/link/coverage/tidy/JSON-free/header-cost
  registrations, and retired orphan `core/http_parse.hpp` with its fuzz
  target/corpus (fuzz contract six -> five targets). `nexigen-observe` remains
  the sole observability console; hub-only raw file streams, multi-root
  `--run-dir` discovery and COM-free console behavior are accepted losses
  without shims.
- **Budgets, ratchet and records:** `quality/build-budget.tsv` lowers
  `public_headers` 494 -> **480**, `header_ratio` 0.946360153256705 ->
  **0.9375** (480/512) and records `json_reach_share` **1.5 %** (7/480)
  citing ADR 0133; `json_direct_carriers` stays 6 and
  `header_closure_over_50` stays 0. `cmake/check_ratchet.py` accepts removed
  `coverage.module hub` and `traceability.scenario hub` rows only through an
  Accepted ADR naming the exact gate/scope pair; risk rows 250 -> 247
  (critical 103/standard 94/low 50), ratchet 70 -> 68, scenario map
  regenerated with floors raised by script, JSON-free 219 -> 209,
  header-cost 49 -> 48, tidy 79/244 -> 77/241, configure fixtures refreshed.
  Added mutual-exclusion scheduling for `nexigen_phmd_internal_tests` and
  `nexigen_sm_observability_tests` so shared COM service fixtures do not race
  with the other heavy COM tests under ASan.
  Added capability `quality/retire-nexigen-hub` (5 requirements/20 scenarios,
  standard/100.0), `tests/quality/retire_nexigen_hub_test.py` and CTest in both
  Python branches, ADR 0133/index, frozen historical records and refreshed
  active docs/facts. Expected post-archive facts: modules 18, headers 534
  (480 public + 54 detail), `source_cpp` 274, CLI 22, capabilities 247,
  requirements 1 903, scenarios 5 840, ADRs 132, archived changes 424.

## Unreleased — refresh-todo-roadmap

- **Roadmap truth refresh:** `TODO.md` records the three post-ADR 0131/0132
  residual items (stale `quality/release-bar.tsv`, report-only test-cycle
  overruns, 12th module-namespace exception), aligns the stale P3-30/P3-42
  status text, turns the JSON audit reproduction checkbox into an informational
  note and marks historical counters as close-date snapshots.

## Unreleased — verify-close-wide-header-closures follow-up

- **Verification follow-up:** reconciled the archived ADR 0132 proposal/design/
  task wording with the implemented opaque metric policy enum forward
  declarations, and converted the two inherited `app/compile-surface`
  standalone-inclusion timing scenarios to advisory notes (corroborating
  evidence only; current timing lives in `quality/header-cost.tsv` under ADR
  0060), updating scenario facts to 5 956, floors/map and archive-fact
  corrections while leaving the scenario-to-test bindings and rollup test
  unchanged.

## Unreleased — close-wide-header-closures

- **Wide header closure wave (ADR 0132):** closed the last two public headers
  above transitive closure 50 with no budget increase and no new header, source
  unit, target, module edge or namespace exception.
  `app/application_events.hpp` drops 63 -> 49 and `app/application.hpp`
  37 -> 24 by forwarding `tracing::Tracer` and the metric instrument templates
  from `app/telemetry_identity.hpp` (opaque policy enum declarations keep the
  policy declaration headers at 7/7/9/7), replacing `tracing/tracer.hpp`,
  `metrics/meter.hpp` and `core/settings_diagnostic.hpp` with
  `telemetry_identity.hpp`/`settings_source.hpp`, and making
  `application_templates.hpp`/`settings_diagnostic.hpp` explicit consumer
  includes. `logging/iceoryx2_logger.hpp` drops 61 -> 49 by moving
  `ValidatedIceoryx2LoggerConfig`/`Builder` storage behind compiled `Impl`/
  `State` pointers, moving `Builder()` and the shared capacity rule into
  existing compiled units, explicit compiled policy-view helpers, dropping the
  settings/cold/concept/run-scope includes and moving the `Logger` concept pin
  to the COM test.
- **Zero ceiling, records and verification:** `quality/build-budget.tsv` lowers
  `header_closure_over_50` 2 -> 0 citing ADR 0132 and
  `cmake/header-closure-budget.tsv` registers both facades at 49 (40 -> 42
  rows, no budget raised); `quality/header-cost.tsv` refreshed on
  `build-release-com` (49 rows, protocol v1, 2026-12-29: max median 3 242.1 ms /
  max p95/max 3 458.3 ms < 5 000 ms, worst spread 15.4 % on
  `tracing/tracer.hpp`, timing corroborating only per ADR 0060). Added
  capability `quality/wide-header-closure` (5 requirements/20 scenarios,
  standard/100.0), `tests/quality/wide_header_closure_test.py` and
  `nexigen_wide_header_closure_test` in both Python branches, ADR 0132/index,
  active spec/docs/tests/traceability updates and generated facts/quality
  summary. Expected post-archive facts: capabilities 249 -> 250, requirements
  1 937 -> 1 942, scenarios 5 938 -> 5 958, ADRs 130 -> 131, archived changes
  422 -> 423; modules 19, headers 548 (494 public + 54 detail), `source_cpp`
  283 and CLI 23.

## Unreleased — close-public-surface-exceptions

- **Public-surface exception closure (ADR 0131):** retired the three remaining
  structural rows. `com/error_mapping.hpp` declarations (27 `map_error`
  overloads and forward-declared `iox2` error enums) fold into
  `com/pubsub/error.hpp` with definitions staying in
  `src/com/pubsub/error_mapping.cpp`; `core/int128.hpp` and
  `chrono/domain_map.hpp` consolidate into `chrono/domain_coefficient.hpp`
  (portable helpers in `nexigen::chrono::detail`, map functions in
  `nexigen::chrono`); `core/json_field.hpp` promotes field readers to
  `nexigen::core::json_field` and the shared validation runtime to
  `nexigen::core::json_schema` with generator/owner outputs regenerated.
  `cmake/public-surface.tsv` becomes header-only (3 -> 0 rows),
  `cmake/com-groups.tsv` drops to 64 rows (33 vocabulary, 31 transport), and
  `quality/build-budget.tsv` lowers `public_headers` to 494 and
  `header_ratio` to 0.946360153256705 (494/522); JSON reach stays 1.4 %
  (7/494), direct carriers 6, closure >50 = 2, JSON-free 219,
  definitions-support 12 and closure/header-size budgets unchanged.
- **Records and verification:** added capability
  `quality/public-surface-exception-closure` (5 requirements/20 scenarios,
  standard/100.0), `tests/quality/public_surface_exception_closure_test.py` and
  the `nexigen_public_surface_exception_closure_test` CTest in both Python
  branches, plus ADR 0131/index and updated specs/docs/tests/facts. Expected
  post-archive facts: capabilities 248 -> 249, requirements 1 932 -> 1 937,
  scenarios 5 918 -> 5 938, ADRs 129 -> 130, archived changes 421 -> 422;
  modules 19, headers 548 (494 public + 54 detail), `source_cpp` 283 and
  CLI 23.

## Unreleased — retire-low-risk-public-surface

- **Low-risk public-surface retirement (ADR 0130):** folded
  `com/event_time_source.hpp` declarations into
  `com/event/event_header.hpp` and `com/event_sequence_tracker.hpp` into
  `com/event/event_consumer.hpp` (compiled definitions stay in their existing
  source units), and moved `synchro/sync_faults.hpp` to
  `synchro/detail/sync_faults.hpp` as a COM-only definitions-support header.
  `cmake/public-surface.tsv` drops from six to three rows and
  `cmake/com-groups.tsv` from 67 to 65; `definitions-support.tsv` grows from
  eleven to twelve rows (4 `both`, 8 `com_only`). `quality/build-budget.tsv`
  lowers `public_headers` to 497 and `header_ratio` to
  0.9521072796934866 (497/522); JSON reach stays 1.4 % (7/497), direct
  carriers 6, closure >50 = 2, JSON-free 219 and closure/header-size budgets
  unchanged.
- **Records and verification:** added capability
  `quality/public-surface-retirement` (5 requirements/20 scenarios,
  standard/100.0), `tests/quality/public_surface_retirement_test.py` and the
  `nexigen_public_surface_retirement_test` CTest in both Python branches, plus
  ADR 0130/index and updated specs/docs/tests/facts. Expected post-archive
  facts: capabilities 247 -> 248, requirements 1 927 -> 1 932, scenarios
  5 898 -> 5 918, ADRs 128 -> 129, archived changes 420 -> 421; modules 19,
  headers 551 (497 public + 54 detail), `source_cpp` 283 and CLI 23.

## Unreleased — quick-architecture-hygiene

- **Generator helper deduplication (ADR 0129):** `cmake/json_contract_render.py`
  now imports the single `_ident` implementation from
  `cmake/json_contract_model.py` instead of defining a duplicate; generated
  headers, units, manifest v3 and reports stay byte-identical (24 validators,
  26 profiles, 1 normalizer, 9 owners, `engine_copies=0`, lines
  390/5426/5816).
- **Unified chrono fault injection:** `include/nexigen/chrono/timestamp.hpp`
  now consults the shared
  `core::fault_injection::fault(FaultPoint::Chrono_clock_gettime)` hook before
  `clock_gettime` and no longer exposes the public test-only
  `g_clock_fault_for_test` global; chrono tests use only
  `chrono_fault_hook`/`g_clock_fault` via `set_fault_hook`. Forward-declared
  `metrics::Gauge` in `synchro/detail/sync_consumer_impl.hpp` and moved the
  single locked-gauge update to an out-of-line helper in
  `src/synchro/endpoint_stats.cpp` so the unchanged header-closure budgets stay
  respected.
- **Risk and factual text refresh:** rewrote the 21 stale positive-floor
  reasons in `quality/traceability-risk.tsv` with actual bound/total coverage
  (floors/tiers unchanged), corrected ADR 0128's no-change summary and the
  372 -> 368 ownership-test line count in ADR 0127/CHANGELOG, and replaced the
  stale 2026-12-25 baseline-failure block at the top of `TODO.md` with a
  historical/superseded status pointer while preserving open hub work.
- **Records and verification:** added capability
  `quality/quick-architecture-hygiene` (5 requirements/20 scenarios,
  standard/100.0), `tests/quality/quick_architecture_hygiene_test.py` and the
  `nexigen_quick_architecture_hygiene_test` CTest in both Python branches, plus
  ADR 0129/index. Expected post-archive facts: capabilities 246 -> 247,
  requirements 1 922 -> 1 927, scenarios 5 878 -> 5 898, ADRs 127 -> 128,
  archived changes 419 -> 420; modules 19, headers 553 (500 public + 53
  detail), `source_cpp` 283 and CLI 23 unchanged.

## Unreleased — close-critical-traceability

- **Critical traceability closure (ADR 0128):** closed all 941 unbound critical
  scenarios to `tier:critical` **2 699 / 2 699 = 100.00 %** across all 103
  critical capabilities, including the 49 zero-floor capabilities (731
  scenarios) and the 17 partially bound capabilities (210 scenarios). Every
  scenario was bound with an assertion-level `@scenario` annotation on an
  existing test first, with focused tests added only for real coverage gaps and
  no critical requirement/scenario removed or renamed, no existing assertion,
  skip, CTest name/command/timeout/label or test order weakened, and no
  production API/header/schema/contract/behavior change apart from the one
  minimal diagnostic defect fix recorded in ADR 0128 (`Gauge::to_string()`
  now includes `value_type=int64`/`value_type=double`).
- **Permanent critical policy:** `quality/traceability-risk.tsv` now sets floor
  `100.0` on every critical capability with refreshed closure reasons, and
  `quality/ratchet.tsv` locks `traceability.scenario tier:critical` at floor
  `100.0`, target `100.0` dated `2027-12-31` while all stale global/module/
  tier floors were raised to truncated measured shares (never lowered).
  `cmake/gen_scenario_map.py` rejects critical floors below 100 % and unbound
  critical scenarios immediately, requires new critical capabilities to start
  fully bound, and raises stale critical floors with `--update-floors` only at
  100 % measured; `cmake/check_ratchet.py` forbids ADR-overridden lowering of
  critical floors while preserving standard/low ADR decreases.
- **Evidence and records:** added capability
  `quality/critical-scenario-traceability` (5 requirements/20 scenarios,
  standard/100.0) and `tests/quality/critical_scenario_traceability_test.py`
  (20 capability annotations plus the 2 new `quality/definition-of-done`
  scenarios, registered as `nexigen_critical_scenario_traceability_test` in
  both Python CTest branches), ADR 0128/index, updated quality-gates/
  architecture/overview/brief/Russian docs, CHANGELOG and the generated quality
  summary. Post-archive expected facts: capabilities 245 -> 246, requirements
  1 916 -> 1 922, scenarios 5 856 -> 5 878, ADRs 126 -> 127, archived changes
  418 -> 419; modules 19, headers 553 (500 public + 53 detail), `source_cpp`
  283 and CLI 23 unchanged. Verification covers strict OpenSpec validation,
  static gates, closure/risk/floor/soundness tests, CI tier, both coverage
  tiers and the canonical sequential eight-cell Debug/Release/TSan/ASan
  COM/COM-free matrix.

## Unreleased — streamline-schema-tooling-closeout

- **Bounded JSON-contract tooling (ADR 0127):** split
  `cmake/generate_json_schema_contracts.py` (1 576 -> 111 lines) into private
  model/compiler/render/guard modules (190/428/518/439 lines, helper <=600,
  facade <=200, acyclic DAG) while keeping generated bytes, manifest v3,
  reports, ceilings and guards identical; gates import module boundaries
  directly. Split `tests/quality/json_schema_compiled_data_test.py` (789 -> 323
  lines) into a shared 197-line support module plus the surface (323 lines,
  12 scenarios) and ownership (368 lines, 8 scenarios) suites, preserving all
  20 `@scenario` bindings and registering the ownership CTest in both Python
  branches.
- **Archive-fact corrections ledger and closeout helper:** added
  `quality/archive-fact-corrections.tsv` (`# archive_fact_corrections 1`,
  16-column metadata + 11 canonical facts), strict
  `cmake/archive_fact_corrections.py` (203 lines) with latest-row-wins
  matching, and deterministic `cmake/record_archive_fact_corrections.py`
  (191 lines) check/write helper. `check_architecture_docs.py` accepts a
  valid matching latest ledger row as an alternative to legacy
  `amendment.md`, keeps malformed/stale/missing corrections fail-closed and
  `--write` refusal, and leaves every historical archived file byte-identical
  (expected closeout churn drops from 85 amended files/177 files to one
  ledger file).
- **Records and verification:** added capability
  `quality/tooling-closeout-efficiency` (5 requirements/20 scenarios,
  standard/100.0), `tests/quality/tooling_closeout_efficiency_test.py`
  (428 lines) and `tests/quality/archive_fact_corrections_test.py` (481
  lines), ADR 0127/index, active JSON-schema/quality-gates/architecture-rules/
  AGENTS/config/glossary docs and refreshed facts after archive: capabilities
  244 -> 245, requirements 1 911 -> 1 916, scenarios 5 836 -> 5 856,
  ADRs 125 -> 126, archived changes 417 -> 418, while modules 19, headers
  553 (500 public + 53 detail), `source_cpp` 283 and CLI 23 stay unchanged.

## Unreleased — compile-generated-schema-data

- **Compiled generated schema data (ADR 0126):** paired every generated
  production owner header with a private compiled unit:
  `generated/json_schema_validation.hpp` now declares only the shared-runtime
  include/alias, schema markers and `validate_*`/`normalize_*` symbols, while
  sibling `generated/json_schema_validation.cpp` owns the `constexpr` descriptor
  tables and out-of-line definitions delegating to
  `nexigen::core::json_schema`. Ten pairs cover app, chrono, com, exec,
  logging, metrics, recorder mirror, tracing, observe and probe; measured
  generated lines are 390 headers (ceiling 800, down from 6 000) plus 5 426
  compiled unit lines (ceiling 8 000, combined 5 816). The production manifest
  is `# production_descriptors 3` with a 12-column `source` field and unchanged
  26 profile `sha256` values; `check_json_contract_generated.py` reports
  `production_header_lines=390; production_unit_lines=5426;
  production_lines=5816`, `production_engine_copies=0` and 24 validators /
  26 profiles / 1 normalizer / 9 owners.
- **Ownership, budget and behavior:** generated `.cpp` units compile in
  existing owner targets with no new target/module/CLI/link edge/install
  artifact; conformance targets resolve com/observe/probe units in COM-free and
  tools-off builds, configure-baseline fixtures record the source rows and
  coverage exclusions switch to generated `.cpp` globs. `source_cpp` 275 -> 283
  (total `.cpp` 512 -> 522) and `header_ratio` lowers from 0.9765625 to
  **0.9578544061302682** (500/522, reported 0.958) with ADR 0126. Schemas,
  examples, profiles, parser acceptance/diagnostics, `ValidationFailure` layout,
  public headers 500/553/53, modules 19, CLI 23 and 14 platform contracts stay
  unchanged; no hot-path or runtime dependency is added.
- **Tests and records:** updated generator/gate and enforcement fixture tests
  for paired outputs, manifest v3, negative table/body/engine/ceiling/missing
  source/drift fixtures and no-partial-write; added
  `tests/quality/json_schema_compiled_data_test.py` (20 scenarios, capability
  `quality/json-schema-compiled-data`, standard/100.0), ADR 0126/index,
  CHANGELOG, AGENTS/config, JSON-schema/quality-gates/config-api/architecture
  docs, glossaries and generated facts. Post-archive expected facts:
  capabilities 244, requirements 1 911, scenarios 5 836, ADRs 125, archived
  changes 417, `source_cpp` 283, 553 headers (500 public + 53 detail),
  14 platform contracts and 28 schemas. Verification runs strict OpenSpec,
  static gates, targeted/full schema and parser suites, CI tier, both coverage
  tiers and the canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`.

## Unreleased — sync-stale-docs

- **Quality-gates numeric summary parity (ADR 0125):** added the single
  generated `quality-gates-summary` region in
  `docs/agents/quality-gates.md` with fields derived from
  `quality/ratchet.tsv`, `quality/traceability-risk.tsv`,
  `quality/scenario-map.tsv`, `openspec/specs/**/spec.md`,
  `cmake/header-closure-budget.tsv` and `cmake/test-size-budget.tsv`; added the
  offline stdlib-only `cmake/check_quality_gates_docs.py` gate (read-only check,
  deterministic region-only `--write`, fail-closed authorities/markers,
  diagnostics with line/field/documented/computed), its 20-scenario fixture and
  repository test `tests/quality/quality_gates_docs_gate_test.py`, bounded
  runner manifest entry, CI static-check step and both-branch CTest
  registrations (`nexigen_quality_gates_docs_gate` plus
  `nexigen_quality_gates_docs_gate_selftest`). Synchronized stale active prose
  summaries: `TODO.md` parser block now records `6` direct carriers, `1.4 %`
  reach (`7 / 500`), the six carrier paths and the reachable
  `core/integrity/verified_file.hpp`; duplicated traceability/static-depth/
  coverage snapshots in `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview.md` and `docs/project-overview-rus.md` point to the
  generated summary region/authorities while preserving ADR references;
  corrected risk-registry prose counts and header-closure `40`. Added explicit
  historical-status banners to `docs/project-analysis.md` and
  `docs/code-analysis-2026-11-03.md` (dated bodies and allowlist rows remain);
  removed tracked `initial_spec/` (38 files, recoverable at baseline commit
  `c64bf57e`) and updated active references in `docs/em-deferred.md` and
  `docs/platform-ideas/suite-platform-orchestration/`. Added capability
  `quality/quality-gates-doc-parity` (5 requirements, 20 scenarios,
  standard/100.0), ADR 0125/index row and refreshed facts after archive
  (capabilities `242 -> 243`, requirements `1901 -> 1906`, scenarios
  `5796 -> 5816`, ADRs `123 -> 124`, archived changes `415 -> 416`); no
  production C++/header/API/schema/contract or threshold changed.

## Unreleased — split-test-suites-wave3

- **Final nine test suites split below 1 500 lines (ADR 0124):**
  `tests/sm/sm_test.cpp` → `sm_test.cpp` + `sm_root_ucm_test.cpp` +
  `sm_lsm_test.cpp` + `sm_lsm_runtime_json_test.cpp`; `tools/nexigen-logview/tests/logview_model_test.cpp`
  → `logview_model_test.cpp` + `logview_model_basic_test.cpp` +
  `logview_model_model_test.cpp` + `logview_model_views_test.cpp`;
  `tests/com/com_failures_test.cpp` → `com_failures_test.cpp` +
  `com_failures_wave1_test.cpp` + `com_failures_wave1_events_test.cpp`;
  `tests/exec/execution_manager_test.cpp` → `execution_manager_test.cpp` +
  `execution_manager_process_test.cpp` +
  `execution_manager_privilege_test.cpp`; `tests/app/app_runtime_test.cpp` →
  `app_runtime_test.cpp` + `app_runtime_ports_test.cpp` +
  `app_runtime_supervision_test.cpp`; `tests/phm/phm_test.cpp` →
  `phm_test.cpp` + `phm_manifest_watchdog_test.cpp` +
  `phm_identity_entity_test.cpp`; `tests/app/telemetry_core_test.cpp` →
  `telemetry_core_test.cpp` + `telemetry_core_lifecycle_test.cpp` +
  `telemetry_core_contract_test.cpp`; `tests/exec/state_client_test.cpp` →
  `state_client_test.cpp` + `state_client_rootfg_test.cpp` +
  `state_client_foundation_test.cpp`; `tests/logging/log_daemon_test.cpp` →
  `log_daemon_test.cpp` + `log_daemon_real_test.cpp`, each with a local
  `*_test_support.hpp` header and added only to its existing executable.
  Assertions/check counts, suite order, CLI handling, CTest names/commands,
  timeouts and all 198 existing `@scenario` bindings are preserved.
- **Registry retired to zero rows:** `cmake/test-size-budget.tsv` is exactly
  its header plus `# ceiling 0` with no data rows; `check_test_size.py
  --report` prints `test-size: ok (0 budget row(s))`; the gate and its
  six-scenario self-test stay active and fail closed for future
  over-threshold sources or budget-row drift. New
  `tests/quality/test_suite_retirement_test.py` (`nexigen_test_suite_retirement_test`,
  20 scenarios) covers the splits, CMake/CTest preservation, zero-row
  registry, traceability/facts, docs and temp-copy negative fixtures.
- **Traceability, facts and docs:** new capability
  `quality/test-suite-size-retirement` (5 requirements, 20 scenarios,
  standard/100.0), ADR 0124 and index row, updated quality-gates/rules/
  AGENTS/glossaries/CHANGELOG, generated architecture facts and project
  overview/brief/Russian `.md`/`.doc`/README; scenario map 2 976 / 5 796 =
  51.34 % (70 gates, 242 floors) and archived amendments refreshed. The three
  new tool-local logview test TUs raise the build-budget denominator to 512,
  so `header_ratio` ceiling lowers from 0.9823182711198428 to **0.9765625**
  (500/512; `public_headers` 500, JSON reach 1.4 %, direct carriers 6 and
  closure >50 = 2 unchanged). Facts after
  archive: 19 modules, 553 headers (500 public + 53 detail), 275 `source_cpp`,
  23 CLI tools, **242 capabilities**, **1 901 requirements**, **5 796
  scenarios**, **123 ADRs**, **415 archived changes**. Verification runs strict
  OpenSpec validations, static gates, targeted/full suites, sequential CI tier,
  both coverage tiers and the canonical eight-cell
  `scripts/run-test-matrix.sh -j 64`.

## Unreleased — consolidate-json-schema-runtime

- **Shared private JSON-schema validation runtime (ADR 0123):** extracted the
  duplicated 596-line inline engine from all ten owner-generated production
  headers into `nexigen::core::json_schema` declared in existing
  `include/nexigen/core/json_field.hpp` and compiled once in new
  `src/core/json_field.cpp` (`source_cpp` 274 -> 275; `nexigen_core` already
  linked by every owner, no new target/module edge/public header). Generated
  headers now carry only descriptor tables, aliases and thin
  `validate_*`/`normalize_*` wrappers: combined lines 11 136 -> 5 446 (ceiling
  6 000, `engine_copies=0`), refreshed deterministic outputs and manifest.
- **Versioned profile contract and baseline ratchet:** registered
  `quality/json-schema-profiles.tsv` as the `json-schema-profiles` platform
  contract (owner `tools/nexigen-observe`, kind `json-schema-profiles`,
  version 1, marker `schema_profiles 1`, ADR 0123; contracts 13 -> 14),
  added the kind to `check_contract_compatibility.py`, made `parse_profiles`
  accept any positive `# schema_profiles N`, and extended
  `check_json_schema_enforcement.py` with contract/version/source/marker/ADR
  sync plus `--baseline`/`--git-ref` semantic compatibility (version decrease,
  removal, marker drift and malformed headers fail closed); the 26 profile
  rows stay at version 1 with unchanged semantics.
- **Surface, behavior and verification:** public headers stay 500 (553 total,
  53 detail), `public_headers` 500, `header_ratio` lowered to
  0.9823182711198428 (500/509) with ADR 0123, `source_cpp` 275, 14 platform
  contracts; no schema/example/profile-row/parser behavior, diagnostics,
  `ValidationFailure` layout or hot-path change. `include/nexigen/core/json_field.hpp`
  hosts the declarations; `src/core/json_field.cpp` compiles once. Guard/tests:
  `check_json_contract_generated.py` requires the shared include/alias, rejects
  engine tokens and enforces ≤6 000 generated lines; fixture/gate tests updated,
  new `tests/quality/json_schema_runtime_test.py` (20 scenarios, capability
  `quality/json-schema-runtime`), ADR 0123, docs/rules/AGENTS/glossaries/specs/
  facts updated; final wave runs strict OpenSpec, static gates, targeted
  suites, CI tier, both coverage tiers and the canonical eight-cell
  `scripts/run-test-matrix.sh -j 64`.

## Unreleased — compress-public-surface

- **Public include paths compressed 577 -> 500 (BREAKING source API, ADR 0122):**
  removed exactly 77 public headers with no compatibility shims and no new
  public header, moving helper/umbrella/frozen-value/concept declarations into
  their existing owning headers across app, canopen, chrono, com, core,
  diagnostics, exec, hub, hw, logging, metrics, phm, recorder, runtime,
  synchro, tracing and wire. Namespaces, signatures, layouts, diagnostics,
  `to_string`, `std::format` and JSON output are unchanged; consumers update
  only `#include` paths to the destination header (ADR 0122 migration table).
  Total headers 630 -> 553 (public 577 -> 500, detail 53 unchanged), 19 modules,
  274 `source_cpp` and 23 CLI tools unchanged.
- **PCH prelude demoted:** `include/nexigen/core/pch.hpp` moved byte-identically
  to private `src/core/pch.hpp`; `cmake/Pch.cmake`, module header ownership and
  configure-baseline fixtures updated, and the PCH path is no longer installed.
- **Surface budget and JSON reach lowered:** `quality/build-budget.tsv` now
  records `public_headers` 500, `header_ratio` 0.984251968503937 (500/508),
  `json_reach_share` 1.4 % (7/500), `json_direct_carriers` 6 and
  `header_closure_over_50` 2; `cmake/json-free-headers.txt` pruned 241 -> 219,
  `cmake/header-closure-budget.tsv` 42 -> 40 rows and `cmake/com-groups.tsv`
  75 -> 67 rows; `cmake/public-surface.tsv` stays at its six unchanged rows.
  ADR 0122 narrows the file-per-entity rule (behavior-bearing classes and
  config-api types stay one-per-header; small frozen value/vocabulary records
  and per-module concepts may group into existing owners) and makes
  net-zero-or-smaller public surface the standing rule.
- **Capability and docs:** added `quality/public-surface-compression`
  (5 requirements, 20 scenarios), ADR 0122, traceability/risk rows (standard,
  floor 100.0), and updated quality specs, architecture rules, AGENTS.md,
  quality-gates/config-api docs, architecture/overview/brief/README/glossaries,
  active include-path references and archived-change fact amendments; 28 JSON
  schemas, 13 platform contracts, 23 config-api headers (72 types/258 rows),
  11 definitions-support headers and 49 header-cost samples stay unchanged.
  Verification runs static gates, targeted suites, sequential CI tier, both
  coverage tiers and the canonical eight-cell `scripts/run-test-matrix.sh -j 64`.

## Unreleased — encapsulate-loader-policy-configs

- **Immutable policy values and loader snapshots (BREAKING source API):**
  converted `LoggerPolicyConfig`, `FileLogPolicy`, `RotationConfig`,
  `ThrottleConfig`, `SpamProtectionConfig`, `MetricCapacityConfig`,
  `HardwareDomainConfig` and the fourteen loader result type records
  (`logging::{Settings,Sinks,LoggerOptions}`, `metrics::{Settings,Settings::Options,Sinks}`,
  `tracing::{Settings,Settings::Options,Sinks}`, `chrono::{Settings,Settings::Options}`,
  `app::{Settings,SupervisionSettings,SupervisionSettings::Claim}`) to immutable
  classes in existing headers with private storage, read-only accessors,
  nested builders, static JSON factories/`to_json` and immutable `with_*`
  helpers (ADR 0121). JSON dialects, defaults, error tokens and best-effort
  partial/diagnostics semantics stay unchanged.
- **Private staging and module-owned mutation:** added module-private
  `src/<module>/settings_staging.hpp` friend helpers so best-effort loaders
  commit immutable snapshots without public fields; CLI/startup/
  execution-manager/TelemetryCore/policies/tools/tests use owning-module
  builders, `with_*` updates or apply helpers; `app::Settings` keeps shared
  tracing storage through `with_tracing` and public `set_tracing` is removed.
- **Guardrail v3 and contracts:** `quality/config-api.tsv` bumps to
  `# config_api 3` with `validated-policy`/`validated-loader` types and builder
  method rows (72 types, 258 rows, 0 raw members, 36 builders, 222 methods);
  `cmake/check_config_api.py` enforces zero public fields/mutable storage,
  qualified nested builder extraction and rejects old `policy-option`/
  `loader-dto` rows and raw/shims; 28 JSON schemas (24 config), 13 platform
  contracts, 577/630 headers, 274 `source_cpp`, 23 CLI and 19 modules stay
  unchanged. Capability `quality/config-api-immutability` (5 requirements,
  20 scenarios), ADR 0121, docs/rules/AGENTS/glossaries/specs/facts updated;
  final wave runs the full eight-cell matrix sequentially.

## Unreleased — retire-raw-config-api

- **Raw construction config API retired (BREAKING source API):** removed
  `FileLoggerConfig`, `ConsoleLoggerConfig`, `Iceoryx2LoggerConfig`,
  `LogDaemonConfig`, `MetricProviderConfig`, `MetricDaemonConfig`,
  `Iceoryx2MetricSinkConfig`, `TracerProviderConfig`, `TraceDaemonConfig`,
  `Iceoryx2TraceSinkConfig`, `ProviderConfig`, `TimeBaseDaemonConfig` and
  `TelemetrySpoolConfig` plus raw `initialize`/constructor/`open`/`apply_to`/
  `config_error`/parser/`resolve_supervision_channels` compatibility overloads
  and shims (ADR 0120). Every validated config/settings type now exposes a
  nested `Builder`, static validated `from_json`/`to_json` and validated
  settings/loader factories preserving defaults, error tokens, JSON dialects
  and atomic rejection.
- **Loader-DTO exception and guardrail v2:** best-effort loader result DTOs
  (`logging::Settings`, `metrics::Settings`, `tracing::Settings`,
  `chrono::Settings`, `app::Settings`, `SupervisionSettings`) remain
  explicitly documented `loader-dto` rows; `quality/config-api.tsv` bumps to
  `# config_api 2` (validated/builder/policy-option/loader-dto rows) and
  `cmake/check_config_api.py` extracts builder methods and rejects raw
  types/overloads/shims and public field drift.
- **Migration, docs and facts:** callers, tools, examples and tests use
  builders/validated JSON/settings factories; capability
  `quality/config-api-retirement` (5 requirements, 20 scenarios), ADR 0120,
  docs/rules/AGENTS/glossaries/specs updated; 28 JSON schemas, 13 platform
  contracts, 577/630 headers, 274 `source_cpp`, 23 CLI and 19 modules stay
  unchanged.

## Unreleased — app-settings-validation

- **App and supervision validated settings:** immutable
  `ValidatedSupervisionSettings` and `ValidatedAppSettings` values with
  `make_validated_supervision_settings`/`make_validated_app_settings`
  factories and strict fail-closed `load_validated_supervision_settings`/
  `load_validated_app_settings` wrappers in the existing owning headers;
  `validate_app_settings` rejects subsystem diagnostics/supervision invariant
  failures without partial validated output while existing best-effort loaders
  stay unchanged (`app/validated-settings`, ADR 0119).
- **Validated resolution and startup:** `resolve_supervision_channels` gains a
  validated overload preserving raw semantics; `settings_bootstrap`,
  `Application`, `TelemetryCore` command-line initialization and
  `ApplicationSupervision` consume validated settings before policies while raw
  overloads stay compatible and error codes/diagnostic text are preserved;
  `execution_manager` validates snapshots and `suite_telemetry_profile` keeps
  its documented best-effort exception.
- **Guardrail, docs and facts:** `quality/config-api.tsv` and
  `cmake/check_config_api.py` register module `app` raw/nested/validated rows
  and qualified nested type extraction; `application-config`/
  `supervision-config` schemas stay unchanged; ADR 0119,
  `docs/agents/app-settings-validation.md`, app/subsystem settings specs/docs,
  architecture rules/AGENTS, quality-gates, architecture, glossaries,
  traceability/risk, scenario map and generated facts updated; final wave runs
  the full eight-cell matrix once.

## Unreleased — com-spool-config-validation

- **COM spool validated config:** immutable `ValidatedTelemetrySpoolConfig`
  with `make_validated_telemetry_spool_config` factory backed by the private
  `src/com/telemetry_spool_config_validation.hpp` invariant unit;
  `TelemetrySpool::open` gains a validated overload while the raw overload
  delegates through the factory and preserves errors/degraded behavior;
  execution-manager telemetry, logging/metrics sinks, metrics bridge,
  `nexigen-chronod`, `nexigen-phmd`, `nexigen-sm` and tests migrate to
  validated factory/open paths (`com/spool-config-api`, ADR 0118).
- **Registered spool schema:** `telemetry-spool-config` added to
  `quality/json-schemas.tsv` with golden examples, partial profile, generated
  validator in `src/com/generated/json_schema_validation.hpp`, consumed
  parser validation, field coverage, conformance/parity fixtures and preserved
  lenient JSON behavior while semantic path/budget checks stay in factory/open.
- **Guardrail, docs and facts:** `quality/config-api.tsv` and
  `cmake/check_config_api.py` cover module `com` raw/validated rows and
  `MODULE_RULES["com"]`, ADR 0118, `docs/agents/com-spool-config-api.md`,
  updated com/logging/metrics/tracing/bridge docs/specs, glossaries,
  traceability/risk and generated facts.

## Unreleased — chrono-config-validation

- **Chrono validated configs:** immutable `ValidatedProviderConfig` and
  `ValidatedTimeBaseDaemonConfig` with `make_validated_provider_config` /
  `make_validated_time_base_daemon_config` factories backed by the private
  `src/chrono/chrono_config_validation.hpp` invariant unit and explicit
  `ProviderConfig::validate()` / `TimeBaseDaemonConfig::validate()`;
  `chrono::Provider`, `TimeBasePublisher`, `chronod_telemetry` and
  `nexigen-chronod` consume validated configs while raw overloads delegate
  compatibly and settings/CLI error codes stay unchanged (`chrono/config-api`,
  ADR 0117).
- **Registered chrono schemas:** `chrono-provider-config` and
  `time-base-daemon-config` added to `quality/json-schemas.tsv` with golden
  examples (including legacy provider `core_mask`), partial profiles, generated
  validators in `src/chrono/generated/json_schema_validation.hpp`, field
  coverage, conformance/parity fixtures and consumed parser/loader validation;
  `chrono-config` (`chrono.json`) unchanged.
- **Guardrail, docs and facts:** `quality/config-api.tsv` and
  `cmake/check_config_api.py` cover module `chrono` raw/nested/validated rows
  and `MODULE_RULES["chrono"]`, ADR 0117,
  `docs/agents/chrono-config-api.md`, updated chrono specs/docs, glossaries,
  traceability/risk and generated facts.

## Unreleased — tracing-config-validation

- **Tracing validated configs:** immutable `ValidatedTracerProviderConfig`,
  `ValidatedTraceDaemonConfig` and `ValidatedIceoryx2TraceSinkConfig` with
  `make_validated_*_config` factories backed by the private
  `src/tracing/tracing_config_validation.hpp` invariant unit and explicit
  `TracerProviderConfig::validate()`; `TracerProvider`, `Iceoryx2TraceSink`
  and `nexigen-traced` consume validated configs while raw overloads delegate
  compatibly; `JsonFileTraceSinkConfig`/`ChromeTraceSinkConfig` remain DTOs
  (`tracing/config-api`, ADR 0116).
- **Registered tracing schemas:** `tracer-provider-config`,
  `trace-daemon-config` and `iceoryx2-trace-sink-config` added to
  `quality/json-schemas.tsv` with golden examples, partial profiles, generated
  validators in `src/tracing/generated/json_schema_validation.hpp`, field
  coverage, conformance/parity fixtures and consumed parser validation;
  `tracing-config` (`tracing.json`) unchanged.
- **Guardrail, docs and facts:** `quality/config-api.tsv` and
  `cmake/check_config_api.py` cover module `tracing` raw/validated rows and
  placement-flat rules, ADR 0116, `docs/agents/tracing-config-api.md`, updated
  tracing specs/docs, glossaries, traceability/risk and generated facts.

## Unreleased — metrics-config-validation

- **Metrics validated configs:** immutable `ValidatedMetricProviderConfig`,
  `ValidatedMetricDaemonConfig` and `ValidatedIceoryx2MetricSinkConfig` with
  `make_validated_*_config` factories backed by the private
  `src/metrics/metric_config_validation.hpp` invariant unit; provider capacity
  fields group into `MetricCapacityConfig capacity` with flat JSON keys/defaults
  preserved; `MetricProvider`, `Iceoryx2MetricSink` and `nexigen-metricsd`
  consume validated configs while raw overloads delegate compatibly
  (`metrics/config-api`, ADR 0115).
- **Registered metrics schemas:** `metric-provider-config`,
  `metric-daemon-config` and `iceoryx2-metric-sink-config` added to
  `quality/json-schemas.tsv` with golden examples, partial profiles, generated
  validators in `src/metrics/generated/json_schema_validation.hpp`, field
  coverage, conformance/parity fixtures and consumed parser validation;
  `metrics-config` (`metrics.json`) unchanged.
- **Guardrail, docs and facts:** `quality/config-api.tsv` and
  `cmake/check_config_api.py` cover module `metrics` raw/validated rows
  (nested capacity required, flat capacity fields forbidden), ADR 0115,
  `docs/agents/metrics-config-api.md`, updated metrics specs/docs, glossaries,
  traceability/risk and generated facts/overviews.

## Unreleased — config-api-guardrail

Generalize the logging construction-config guardrail into one unified
multi-module registry and data-driven gate without runtime, public-header,
`source_cpp`, CLI, JSON schema or platform-contract changes (spec
`quality/config-api`, ADR 0114).

- **Unified registry:** new `quality/config-api.tsv` (`# config_api 1`,
  columns `module`, `header`, `type`, `member`, `role`, `adr`) carries all 34
  migrated logging rows unchanged (6 types, 30 raw members, 4 validated types,
  6 headers) and accepts future module rows.
- **Data-driven gate:** new `cmake/check_config_api.py` keeps all logging
  nested-policy, flattened-duplicate, removed-header and validated-type/
  factory checks while driving module policy from the `MODULE_RULES` table;
  reports modules, types, raw members, validated types, headers and per-module
  counts. Deleted `quality/logging-config-api.tsv`,
  `cmake/check_logging_config_api.py` and
  `tests/quality/logging_config_api_gate_test.py` without wrappers; replaced
  with `tests/quality/config_api_gate_test.py`,
  `nexigen_config_api_gate`/`nexigen_config_api_gate_selftest` in both Python
  branches of `tests/CMakeLists.txt`, and `check_config_api` in
  `cmake/quality_gate_runner.py`.
- **Traceability/records/docs:** new `quality/config-api` capability (4
  requirements, 16 scenarios), traceability/risk rows (`standard`, floor
  `100.0`, 16/16), updated `logging/config-api` and `logging/validated-config`
  test ids, ADR **0114**, `docs/agents/config-api.md`, rule 7.9 + AGENTS
  pointer, updated logging/quality-gates/architecture docs, glossaries,
  CHANGELOG, generated facts/overviews and Russian amendments.
- **Verification:** `openspec validate config-api-guardrail --strict`,
  `openspec validate --specs --strict`, `openspec validate --archived
  --strict`, config API gate/fixture, ratchet/scenario-map/traceability/
  architecture-docs/docs-links gates, `scripts/run-quality-gates.sh`,
  sequential `scripts/validate.sh --tier ci --j 64` and both coverage tiers
  (`-j 64`); full eight-cell matrix deferred to the final
  `app-settings-validation` wave.

## Unreleased — validated-logger-config

Apply parse-don't-validate to logger construction and register the four
logger-config JSON dialects without changing runtime behavior, defaults,
error tokens, public header counts (577/630), `source_cpp` (274), CLI tools,
`logging.json` (`logging-config`) or platform contracts (spec
`logging/validated-config`, ADR 0113).

- **Validated types and factories:** immutable
  `ValidatedFileLoggerConfig`/`ValidatedConsoleLoggerConfig`/
  `ValidatedIceoryx2LoggerConfig`/`ValidatedLogDaemonConfig` in existing
  owning headers with private storage, read-only accessors and
  `make_validated_*_config` factories returning
  `core::Result<Validated*Config>` plus canonical field tokens.
- **Single invariant unit and initializers:** private
  `src/logging/logger_config_validation.hpp` centralizes bounds/throttle/
  rotation/ThreadSpec/service/daemon rules; loggers/daemon accept validated
  configs directly, raw overloads and `config_error`/`validate()` delegate
  compatibly, settings mapping validates through the factory, and
  `nexigen-logd` obtains `ValidatedLogDaemonConfig` before applying
  `main_thread`.
- **Registered logger-config JSON schemas:** `file-logger-config`,
  `console-logger-config`, `iceoryx2-logger-config` and `log-daemon-config`
  in `quality/json-schemas.tsv` (15 -> 19, config 11 -> 15) with schema files,
  golden examples, partial profiles (13 -> 17), generated validators
  consumed by config `from_json`/the daemon parser, and field coverage/probes
  for valid/invalid/legacy/partial fixtures.
- **Guardrail v2:** `quality/logging-config-api.tsv` `# logging_config_api 2`
  keeps 30 raw member rows, adds 4 validated-type rows (`member = -`, role
  `validated-config`), and extends `cmake/check_logging_config_api.py` plus
  fixture tests to require private immutable storage, zero public data/
  setters and matching factory declarations.
- **Traceability/records/docs:** new `logging/validated-config` capability (5
  requirements, 22 scenarios), traceability/risk rows (`standard`, floor
  100.0, 22/22), ADR **0113**, rule 7.9/8.7 + AGENTS pointer,
  `docs/agents/validated-logger-config.md`, updated config/schema/logging/
  observe/exec/thread docs, glossaries, generated facts/overviews and
  Russian `.doc`; caller migration to validated paths where natural.
- **Verification:** `openspec validate validated-logger-config --strict`,
  logging config API/JSON schema gates and fixture tests, targeted logging/
  app/exec/tools/conformance suites, `scripts/run-quality-gates.sh`,
  sequential `scripts/validate.sh --tier ci --j 64`, both coverage tiers and
  the canonical eight-cell test matrix.

# Changelog

## Unreleased — logging-config-encapsulation

Encapsulate the public logger construction configuration API without changing
logger runtime behavior, defaults, diagnostics, rotation/retention, worker
placement semantics, the `logging.json` (`logging-config`) schema, platform
contracts or the JSON schema catalog (spec `logging/config-api`, ADR 0112).

- **Nested policies in existing headers:** `LoggerPolicyConfig` in
  `logger_options.hpp` groups `initial_level`, `worker_poll_interval_us` and
  `spam_protection`; `FileLogPolicy` in `rotation_config.hpp` groups
  `rotation`, `max_file_size_bytes`, `max_files` and `max_total_bytes`.
  `FileLoggerConfig` carries `policy`/`throttle`/`file`, `ConsoleLoggerConfig`
  carries `policy`, and `Iceoryx2LoggerConfig` carries `policy`/`throttle`.
- **Canonical placement:** the three async configs expose only
  `runtime::ThreadSpec worker_thread`; `LogDaemonConfig` exposes only
  `main_thread`. Removed `background_cpus`, `bg_cpu_affinity`,
  `effective_worker_thread`, `background_thread_spec` and
  `effective_main_thread_spec`; app/exec/tools/examples/tests migrated to
  CPU-only specs. `to_json` emits canonical `worker_thread`/`main_thread` and
  existing policy/file keys; `from_json`/daemon parser accept legacy
  `background_cpus`/`bg_cpu_affinity` when no explicit canonical CPUs are
  requested, with malformed docs rejected atomically.
- **Header merge and plumbing:** moved `FileLoggerConfig`,
  `ConsoleLoggerConfig` and `Iceoryx2LoggerConfig` into `file_logger.hpp`,
  `console_logger.hpp` and `iceoryx2_logger.hpp`; deleted
  `file_logger_config.hpp`, `console_logger_config.hpp` and
  `iceoryx2_logger_config.hpp` without aliases; moved cold-path
  `to_string`/`validate`/`apply_to`/JSON bodies into existing
  `src/logging/*_config.cpp`, `logger_options.cpp` and `rotation.cpp`; slimmed
  `logger_cold_path.hpp` to `throttle_error`/`map_settings`.
- **Surface lowering:** public headers 580 → **577**, total 633 → **630**;
  `quality/build-budget.tsv` `public_headers` 580 → **577** and
  `header_ratio` 1.141732283464567 → **1.1358267716535433** (577/508);
  `quality/public-surface` ceiling wording lowered.
- **Guardrail:** new `quality/logging-config-api.tsv` (`# logging_config_api 1`,
  30 rows / 6 types / 6 headers), strict
  `cmake/check_logging_config_api.py` (`--root`, `--registry`, `--report`),
  fixture suite `tests/quality/logging_config_api_gate_test.py`, both CTests in
  both Python branches of `tests/CMakeLists.txt`, and
  `cmake/quality_gate_runner.py` integration.
- **Traceability/records/docs:** new `logging/config-api` capability (5
  requirements, 22 scenarios), traceability/risk rows (`standard`, floor
  `100.0`, 22/22 scenarios), ADR **0112**, rule 7.9 + AGENTS pointer,
  `docs/agents/logging-config-api.md`, updated logging specs/docs, glossaries,
  quality-gates/architecture/observe/exec-manifest/thread docs, generated
  facts/overviews and Russian `.doc`.
- **Verification:** `openspec validate logging-config-encapsulation --strict`,
  `openspec validate --specs --strict`, `openspec validate --archived --strict`,
  config API gate/fixture, public-surface/build-budget/header-size/closure/
  layering/detail-privacy gates, logging/app/exec/tools/bridge/observe test
  suites, `scripts/run-quality-gates.sh`, sequential `scripts/validate.sh
  --tier ci --j 64`, both coverage tiers and the eight-cell test matrix.

## Unreleased — json-schema-enforcement

Complete the schema-first enforcement model without changing schemas,
contracts, public headers, targets, CLI, modules or `source_cpp` counts
(spec `quality/json-schema-enforcement`, ADR 0111). Declared validation
profiles and generated normalizers, consumed validation results with
structured diagnostics, `parser-partial` coverage/probes and a static
enforcement gate.

- **Profile registry and generator:** new `quality/json-schema-profiles.tsv`
  (`# schema_profiles 1`, 13 profiles: partial for all 11 config schemas,
  `suite-manifest` full with lowercase dependency-state normalization,
  `recorder-config` manifest with allow-empty `session_root`);
  `cmake/generate_json_schema_contracts.py` emits profile validators
  `validate_<schema>_<profile>`, normalizers
  `normalize_<schema>_<profile>` and production manifest
  `# production_descriptors 2` (one row per schema/profile with validator/
  normalizer symbols, counts and hash); invalid profile declarations fail
  before outputs are rewritten.
- **Consumed validation and diagnostics:** logging/metrics/tracing/chrono/
  supervision best-effort loaders call the generated partial validator and
  record bounded `failure.path`/`"schema: " + failure.keyword` diagnostics
  through `SettingsDiagnostics` without duplicating same-path legacy
  diagnostics; strict parsers keep full validation and error paths;
  `suite_manifest.cpp`/`manifest_accessor.cpp` call
  `normalize_suite_manifest_full` instead of local lowercase loops;
  `RecorderConfig::from_json` uses `validate_recorder_config_manifest` while
  the recorder daemon keeps full minLength validation.
- **Coverage, parity and enforcement gate:** `quality/json-schema-field-coverage.tsv`
  adds 435 `parser-partial` rows (1 834 rows total) for every config schema
  property; probe registry adds 11 partial probes (37 total) and
  `<schema>_parse_partial.json` fixtures; parity corpus adds 11 fixtures (86
  files / 87 rows) for partial/normalization/manifest modes; new
  `cmake/check_json_schema_enforcement.py` and
  `tests/quality/json_schema_enforcement_gate_test.py` reject ignored
  validator results, missing normalizers/validators, legacy helpers and
  coverage gaps, registered in `cmake/quality_gate_runner.py` and both Python
  branches of `tests/CMakeLists.txt`.
- **Traceability/docs:** `quality/json-schema-enforcement` traceability/risk
  rows (`standard`, 100.0, 23/23 scenarios); ADR 0111, rule 8.7/AGENTS, new
  `docs/agents/json-schema-enforcement.md`, updates to json-schema/
  production-validation/conformance/platform-contracts/quality-gates/
  architecture/observe/exec-manifest docs, CHANGELOG, glossaries, generated
  facts/overviews and Russian `.doc`.
- **Verification:** `openspec validate json-schema-enforcement --strict`,
  schema compatibility/generated/field-coverage/enforcement gates, conformance
  and config/parser suites, `scripts/run-quality-gates.sh`, sequential CI tier,
  both coverage tiers and the eight-cell matrix.

## Unreleased — json-schema-production-validation

Bring the registered JSON schemas into production inbound parsing without a
public surface or runtime schema dependency (spec
`quality/json-schema-production-validation`, ADR 0110). Private generated
validators, field-coverage manifest/gate, conformance parity and docs only: no
schema/catalog version or field change, no public header/target/CLI/module
change, no `source_cpp` addition, no accept/default/diagnostic change.

- **Private production validators:** `cmake/generate_json_schema_contracts.py`
  now emits deterministic owner-local header-only validators for the 11
  `config` schemas (`src/{exec,logging,metrics,tracing,recorder,chrono,app}/generated/json_schema_validation.hpp`,
  `tools/{nexigen-observe,nexigen-probe}/src/generated/json_schema_validation.hpp`)
  and `tools/json-contracts/generated/json_schema_production_descriptors.tsv`
  (`# production_descriptors 1`); `--check` and
  `cmake/check_json_contract_generated.py` verify both test-support and
  production outputs and report per-owner validator counts.
- **Parser integration:** observe/probe strict configs, exec
  suite-manifest/metrics-bridge/recorder configs, logging/metrics/tracing/
  chrono/supervision/application settings loaders and `recd.json` call their
  generated validator before projection while preserving acceptance, defaults,
  redaction, lenient unknown keys and diagnostics; no public headers, cross-module
  private includes or link dependencies added.
- **Field coverage:** new `quality/json-schema-field-coverage.tsv` (15 schemas,
  964 paths, 1399 rows), `tests/contracts/fixtures/field-coverage-probes.tsv`
  (26 probes) + fixture documents,
  `cmake/check_json_schema_field_coverage.py` and
  `tests/quality/json_schema_field_coverage_gate_test.py`; config schemas
  require emitter+parser coverage and outbound schemas emitter coverage. Both
  conformance CTests consume the manifest/registry, run production validators
  over the 75 parity fixtures and verify covered paths in fixtures; gate
  registered in `cmake/quality_gate_runner.py` and both Python branches of
  `tests/CMakeLists.txt` (`nexigen_json_schema_field_coverage_gate` and
  `_selftest`, skip-return-77).
- **Traceability/docs:** `quality/json-schema-production-validation` traceability/
  risk rows (`standard`, 100.0, 24/24 scenarios), regenerated scenario map/floors;
  ADR 0110, rule 8.7/AGENTS, new
  `docs/agents/json-schema-production-validation.md`, updates to json-schema/
  platform-contracts/quality-gates/architecture/observe/exec-manifest docs,
  glossaries, generated facts/overviews and Russian `.doc`.
- **Verification:** `openspec validate json-schema-production-validation
  --strict`, schema compatibility/contract/host gates, generated drift and
  field-coverage gates, conformance/config suites, `scripts/run-quality-gates.sh`,
  sequential CI tier, coverage tiers and eight-cell matrix.

## Unreleased — json-schema-conformance

Make the registered JSON schemas executable against real C++ emitters and
parsers without adding a runtime schema dependency (spec
`quality/json-schema-conformance`, ADR 0109). Tooling, generated build-tree
descriptors and conformance tests only: no runtime payload, parser acceptance,
config default, public header, target, CLI, module or threshold change.

- **Shared engine and generator:** extracted stdlib-only
  `cmake/json_schema_engine.py` (catalog/schema metadata, keyed subset
  validator, examples, platform-contract sync, compatibility diff) and
  refactored `cmake/check_json_schema_compatibility.py` to import it; added
  `cmake/generate_json_schema_contracts.py` (`--root`, `--write`, `--check`,
  `--report`) emitting deterministic build-tree-only
  `tools/json-contracts/include/nexigen/tools/contracts/generated_json_schema_descriptors.hpp`
  and `tools/json-contracts/generated/json_schema_descriptors.tsv`, plus
  `cmake/check_json_contract_generated.py` drift/report gate.
- **Tool-only validator and conformance tests:** new `tools/json-contracts/`
  (`nexigen_json_contract_support`, alias `nexigen::tools::contracts`, links
  only `nexigen_core`/`nlohmann_json`, never installed/ranked/in production);
  shared parity corpus `tests/contracts/fixtures/parity/` (75 fixtures) and
  `tests/quality/json_schema_engine_test.py`; new
  `nexigen_json_schema_conformance_tests` (COM-free configs/manifests/parity)
  and `nexigen_observe_json_schema_conformance_tests` (observe API/SSE/host/UI/
  config/probe as available), all calling real production emitters/parsers.
- **Schemas and contract migration:** added `chrono-config`,
  `supervision-config`, `application-config` and `probe-config` at version 1
  with 41 valid / 68 invalid examples (catalog 11 -> 15, config=11);
  migrated `metrics-bridge-config` platform-contract row to version 2, schema
  source `schemas/config/metrics-bridge-config.schema.json`, marker
  `"x-nexigen-schema": "metrics-bridge-config@2"` and ADR 0109 (payload stays
  v1-compatible; contracts remain 13, `migration_candidates=0`).
- **Gates, traceability and docs:** added `nexigen_json_contract_generated_gate`
  and `_selftest` plus `nexigen_json_schema_engine_test` in both Python CTest
  branches and `check_json_contract_generated` in
  `cmake/quality_gate_runner.py`; added `tests/quality/json_contract_generated_gate_test.py`
  and probe core schema conformance checks; `quality/json-schema-conformance`
  traceability/risk rows (standard/100.0, 24/24 scenarios) and regenerated
  scenario map/floors; ADR 0109, rule 8.7/AGENTS, new
  `docs/agents/json-schema-conformance.md`, updates to json-schemas/
  platform-contracts/quality-gates/architecture/observe/exec-manifest docs,
  glossaries, generated facts/overviews and Russian `.doc`.
- **Verification:** `openspec validate json-schema-conformance --strict`,
  `openspec validate --specs --strict` and `--archived --strict`;
  `check_json_schema_compatibility.py --root . --report` (15 schemas,
  `migration_candidates=0`); `check_json_contract_generated.py --root .
  --report`; both Python selftests; `check_contract_compatibility.py --root .
  --report` (13 contracts, metrics-bridge-config v2); host metric/fact,
  ratchet, scenario map, traceability, architecture docs, layering, public
  surface, build budget and docs-link gates; `scripts/run-quality-gates.sh`,
  `scripts/validate.sh --tier ci --j 64`, both coverage tiers and the canonical
  eight-cell test matrix.

## Unreleased — coverage-debt-wave5

Close the coverage-floor debt that surfaced while verifying the archived
`json-schema-contracts` change, without lowering any floor or adding an
exclusion. Deterministic behavior tests in existing suites cover application
lifecycle/supervision, exec helpers, PHM snapshots and supervised entity, SM
publication/reporter/LSM/recovery, observe/metrics-bridge/host-facts/probe/
recorder edge paths and contract JSON/status paths; `SupervisedEntity` listener
opening moved to a compiled helper to remove unreachable header branches and
bring `include/nexigen/phm/supervised_entity.hpp` to 100.0 %.

- **Measured canonical tiers:** non-COM **31 660 / 32 756 = 96.7 %** lines
  (branch **18 687 / 21 673 = 86.2 %**; 55/55 tests); COM viewer-enabled
  **67 750 / 71 016 = 95.4 %** lines (branch **39 112 / 47 020 = 83.2 %**;
  202/202 tests). Floors in `quality/ratchet.tsv` are raised only to truncated
  measured tenths for rows that rose; existing higher floors are retained.
- **Records:** ADR **0108** + `docs/adr/README.md` row, ADR 0107/CHANGELOG
  coverage wording reconciled, `quality/traceability.tsv` coverage note,
  quality-gates/README/overview coverage notes, generated facts (274
  `source_cpp`, 107 ADRs, 399 archived changes after archive) and append-only
  archive amendments. Facts after archive: 19 modules, 633 headers (580 public
  + 53 detail), 274 `src/` `.cpp`, 23 CLI tools, 226 capabilities, 1 823
  requirements, 5 469 scenarios, 107 ADRs, 399 archived changes, 13 contracts.
- **Verification:** `scripts/validate.sh --tier coverage --j 64` and
  `NEXIGEN_ICEORYX2_SOURCE_DIR=... scripts/validate.sh --tier coverage-com
  --j 64`, `check_ratchet.py --root .` and `--self-test`, `check_architecture_docs.py`,
  `scripts/run-quality-gates.sh`, `openspec validate --specs --strict` and
  `openspec validate --archived --strict` pass; the archived
  `json-schema-contracts` coverage-pass claim is now true.

## Unreleased — json-schema-contracts

Add the versioned external JSON schema contract layer: one strict catalog
`quality/json-schemas.tsv` (`# schemas_version 1`) with 11 initial schemas
under `schemas/observe/` and `schemas/config/`, golden valid/invalid examples
under `schemas/examples/`, a compiler-free compatibility gate
`cmake/check_json_schema_compatibility.py`, the `json-schema-catalog` platform
contract row and golden example bindings in existing observe/exec/logging/
metrics/tracing/recorder tests (spec `quality/json-schema-contracts`, ADR
0107). Tooling/governance only: no runtime payload, parser acceptance,
route/event, config default, public header, target, CLI or module change.

- **Catalog and schemas:** new `quality/json-schemas.tsv` with
  `# schemas_version 1` listing `observe-http-api`, `observe-sse-events`,
  `observe-host-snapshot`, `observe-ui-preferences`, `observe-config`,
  `metrics-bridge-config`, `suite-manifest`, `logging-config`,
  `metrics-config`, `tracing-config` and `recorder-config`; draft 2020-12
  schema files with `$id`, `type: object`, exact `x-nexigen-schema`, local
  `$defs`/`$ref`s and strictness matching current parsers; golden
  valid/invalid examples including expected-error metadata.
- **Compatibility gate and contract:** `cmake/check_json_schema_compatibility.py`
  (`--root`, `--registry`, `--baseline`, `--git-ref`, `--report`) validates
  catalog/schema metadata, examples via a stdlib-only subset validator,
  platform-contract sync (`json-schema-catalog` plus shared `json-schema` row
  version agreement and migration-candidate reporting) and baseline structural
  compatibility (breaking changes require version bump + new ADR; additive
  changes pass; removal/version decrease fail); new `json-schema-catalog` row
  in `quality/platform-contracts.tsv` (v1, marker `schemas_version 1`, ADR
  `0107-json-schema-contracts.md`, contracts 12 -> 13) and allowed kind in
  `cmake/check_contract_compatibility.py`; gate registered in
  `cmake/quality_gate_runner.py` and both Python branches of
  `tests/CMakeLists.txt` (`nexigen_json_schema_compatibility_gate`,
  `nexigen_json_schema_compatibility_gate_selftest`).
- **Golden bindings and traceability:** new
  `tests/quality/json_schema_compatibility_gate_test.py` fixture scenarios;
  golden example assertions in `nexigen_observe_model_tests`,
  `nexigen_observe_host_tests`, `nexigen_observe_live_tests`,
  `nexigen_observe_http_tests`, `nexigen_observe_ui_static_test`,
  `nexigen_app_suite_tests`, `nexigen_exec_telemetry_tests`,
  `nexigen_metrics_bridge_suite_tests`, `nexigen_logging_tests`,
  `nexigen_metrics_tests`, `nexigen_tracing_tests` and
  `nexigen_recorder_tests`; `quality/json-schema-contracts` traceability and
  `standard`/`100.0` risk rows.
- **Rules/docs/records:** rule 8.7 extended for `quality/json-schemas.tsv` and
  `schemas/*.schema.json`, AGENTS pointer, new `docs/agents/json-schemas.md`,
  ADR **0107** + `docs/adr/README.md` row, updates to
  `docs/agents/platform-contracts.md`, `docs/agents/quality-gates.md`,
  `docs/architecture.md`, `docs/observe.md`, `docs/exec-manifest.md`,
  `GLOSSARY.md`/`GLOSSARY_RUS.md`, generated facts/overviews and Russian
  `.doc`. Facts after archive: 19 modules, 633 headers (580 public + 53
  detail), 273 `src/` `.cpp`, 23 CLI tools, **226 capabilities**, **1 823
  requirements**, **5 469 scenarios**, **106 ADRs**, **398 archived changes**;
  contracts **13**.
- **Verification:** `openspec validate json-schema-contracts --strict`,
  `openspec validate --specs --strict` (226/0 after archive),
  `openspec validate --archived --strict`,
  `check_json_schema_compatibility.py --root . --report` (11 schemas),
  `json_schema_compatibility_gate_test.py`,
  `check_contract_compatibility.py --root . --report` (13 contracts),
  `check_host_metrics_catalog.py --root . --report` (87 metrics at v1),
  `check_host_facts.py --root . --report` (71 facts at v1),
  `check_ratchet.py`, `gen_scenario_map.py --check`,
  `check_traceability.py`, `check_architecture_docs.py`, `check_layering.py`,
  `check_public_surface.py`, `check_build_budget.py` and
  `scripts/run-quality-gates.sh` pass; sequential `scripts/validate.sh
  --tier ci --j 64`, targeted CTests, both coverage tiers with `-j 64` and
  the canonical eight-cell `scripts/run-test-matrix.sh -j 64` pass; coverage-tier
  verification was completed by `coverage-debt-wave5` (ADR 0108), which closed
  pre-existing floor debt.

## Unreleased — host-facts-layer

Extract one shared build-tree-only read-only host/hardware collection layer
`tools/host-facts/` (`nexigen_host_facts`, namespace
`nexigen::tools::host`) with one canonical host-fact registry, shared parsers,
source statuses, slow-source caches, warning evaluator, fixtures and gate; make
`nexigen-metrics-bridge` and `nexigen-observe` thin adapters preserving every
existing metric, label, snapshot field, warning and API output (spec
`tools/host-facts`, ADR 0106). No metric/name/unit/label/catalog version
change, no HostSnapshot/HTTP/UI schema change, no public header/target/CLI/
module change and no threshold/floor lowering.

- **Shared layer:** new `tools/host-facts/` static target `nexigen_host_facts`
  with headers under `tools/host-facts/include/nexigen/tools/host/`
  (`host_fact_types.hpp`, `host_source_registry.hpp`,
  `host_facts_collector.hpp`, `host_facts_warnings.hpp`), sources under
  `tools/host-facts/src/`, `kHostSources` 28-descriptor read-only registry,
  bounded allocation-free snapshot/parsers, `O_RDONLY | O_CLOEXEC` opens only,
  per-source statuses/error classes, slow-source caching and shared warning
  thresholds/evaluator; added from top-level CMake before tools/tests when
  tools and bridge, observe or tests are enabled (COM-free test trees expose
  the shared tests); links only `nexigen_core`/`nexigen_runtime`,
  no installed headers/rank/COM/JSON/metrics/probe dependencies.
- **Adapters:** `tools/nexigen-metrics-bridge/src/l1_collector.cpp` and
  `tools/nexigen-observe/src/host/host_collector.cpp` reduced to adapters over
  `nexigen_host_facts`; both tool CMake targets link it; `L1Collector` keeps
  its public API/masks/detail caps/`kMaxSamples` and 37 metric mappings;
  `HostCollector` keeps `HostCollectorOptions`, `HostSnapshot` JSON sections/
  fields, source ids/statuses, warnings and HTTP/SSE/UI/offline output.
- **Registry, gate and contract:** new `quality/host-facts.tsv`
  (`# facts_version 1`, 71 facts: 37 bridge mappings, 46 observe mappings, 34
  observe-only facts) and `cmake/check_host_facts.py` (`--root`, `--registry`,
  `--baseline`, `--git-ref`, `--report`; exit 0/1/2) validating schema/sources,
  one-to-one bridge coverage, observe paths, adapter ownership/read-only
  sources, baseline bumps and contract sync; new `host-facts` row in
  `quality/platform-contracts.tsv` (`host-fact-model`, version 1, marker
  `facts_version 1`, ADR `0106-host-facts-layer.md`); allowed kind added to
  `cmake/check_contract_compatibility.py`; gate wired into
  `cmake/quality_gate_runner.py` and both Python branches of
  `tests/CMakeLists.txt` (`nexigen_host_facts_gate`,
  `nexigen_host_facts_gate_selftest`).
- **Fixtures, tests and traceability:** shared fixture corpus
  `tools/host-facts/tests/fixtures/` (`full`, `missing`, `malformed`,
  `permission`, `cpu_partial`, `rt_overlap`) consumed by
  `nexigen_host_facts_tests`, `nexigen_metrics_bridge_l1_tests` and
  `nexigen_observe_host_tests` via `fixture_paths.hpp`;
  `tests/quality/host_facts_gate_test.py` fixture scenarios; `tools/host-facts`
  traceability row and `critical`/`100.0` risk row (24/24 scenarios bound).
- **Rules/docs/records:** rule 3.7 extended for `tools/host-facts/`, AGENTS
  pointer, new `docs/agents/host-facts.md`, ADR **0106** +
  `docs/adr/README.md` row, updates to `docs/agents/host-metrics-catalog.md`,
  `docs/agents/platform-contracts.md`, `docs/agents/quality-gates.md`,
  `docs/architecture.md`, `docs/observe.md`, `docs/metrics-bridge.md`,
  `GLOSSARY.md`/`GLOSSARY_RUS.md`, generated facts/overviews and Russian
  `.doc`. Facts after archive: 19 modules, 633 headers (580 public + 53
  detail), 273 `src/` `.cpp`, 23 CLI tools, **225 capabilities**, **1 818
  requirements**, **5 446 scenarios**, **105 ADRs**, **397 archived changes**;
  contracts **12**; host metrics remain 87 at `catalog_version 1`.
- **Verification:** `openspec validate --specs --strict` (225/225),
  `openspec validate --archived --strict`, `check_host_facts.py --report`
  (71 facts / 37 bridge / 46 observe / 28 sources at `facts_version 1`),
  `host_facts_gate_test.py`, `check_contract_compatibility.py` (12),
  `check_host_metrics_catalog.py` (87 at v1), `check_ratchet.py`,
  `gen_scenario_map.py --check`, `check_traceability.py`,
  `check_architecture_docs.py`, `check_layering.py`,
  `check_public_surface.py`, `check_build_budget.py` and
  `scripts/run-quality-gates.sh` pass; `scripts/validate.sh --tier ci --j 64`
  and the eight-cell `scripts/run-test-matrix.sh -j 64` pass (Debug/Release/
  TSan/ASan x COM/COM-free, only existing named skips). Both sequential
  coverage tiers were run with `-j 64` and hit pre-existing baseline floor
  debt outside this tooling-only change (`chrono`/`exec`/`contracts`/`recorder`
  in `coverage`; `app`/`contracts`/`recorder`/`exec`/`tools`/`phm`/`sm` and
  `supervised_entity.hpp` in `coverage-com`), with no floors lowered;
  re-run both coverage tiers after the separate baseline-debt closure.

## Unreleased — host-metric-catalog-contract

Add the versioned host-metric catalog contract: strict registry,
deterministic baseline-aware gate, rule 8.7 extension, ADR 0105, policy doc
and fixture tests for all host-observable metrics (spec
`observe/host-metric-catalog`). Tooling/governance only: no production
behavior, metric rename/kind/unit/label, API, header, compiled target,
threshold or floor lowering.

- **Registry and gate:** new `quality/host-metrics.tsv` with
  `# catalog_version 1`, strict seven-column schema
  `# metric<TAB>kind<TAB>unit<TAB>source<TAB>labels<TAB>status<TAB>owner` and
  87 initial rows (`l1=37`, `l2=29`, `self=19`, `probe=2`); new
  `cmake/check_host_metrics_catalog.py` (`--root`, `--registry`, `--baseline`,
  `--git-ref`, `--report`; exit 0/1/2) validating schema/labels/status/owner,
  extracting `kL1Catalog`/`kSelfNames`/`kSelfSuffixes`/probe-state names and
  probe L2 literals, comparing emitted metrics two-way with L1 kind/unit
  equality, enforcing `catalog_version` bumps for breaking row changes and
  synchronizing the `host-metric-catalog` platform-contract row. Wired into
  `cmake/quality_gate_runner.py`, both Python branches of
  `tests/CMakeLists.txt` (`nexigen_host_metric_catalog_gate`,
  `nexigen_host_metric_catalog_gate_selftest`) and traceability/risk rows
  (`standard`, floor `100.0`).
- **Platform contract:** new
  `host-metric-catalog` row in `quality/platform-contracts.tsv`
  (`tools/nexigen-metrics-bridge`, kind `metric-catalog`, version 1, marker
  `catalog_version 1`, ADR `0105-host-metric-catalog.md`); allowed kinds and
  `docs/agents/platform-contracts.md` include `metric-catalog`.
- **Tests/spec:** new fixture suite
  `tests/quality/host_metric_catalog_gate_test.py` binding all 7
  `observe/host-metric-catalog` scenarios with fixture trees and baselines;
  the new capability adds one requirement / 7 scenarios.
- **Rules/docs/records:** rule 8.7 in
  `docs/agents/architecture-rules.md`, `AGENTS.md` pointer, new
  `docs/agents/host-metrics-catalog.md`, ADR **0105** +
  `docs/adr/README.md` row, `docs/agents/quality-gates.md` gate
  table/section, `docs/metrics-bridge.md`/`docs/architecture.md` catalog
  notes, regenerated facts/overviews and archive amendments. Facts after
  archive: 19 modules, 633 headers (580 public + 53 detail), 273 `src/` `.cpp`,
  22 CLI tools, **219 capabilities**, **1 759 requirements**, **5 196
  scenarios**, **104 ADRs**, **395 archived changes**.
- **Verification:** `python3 cmake/check_host_metrics_catalog.py --root .
  --report` (87 metrics), fixture suite, `check_contract_compatibility.py`
  (11 contracts), `check_ratchet.py`, `gen_scenario_map.py --check`,
  `check_traceability.py`, `check_architecture_docs.py`,
  `check_docs_links.py`, `scripts/run-quality-gates.sh`, `scripts/validate.sh
  --tier ci --j 64`, targeted quality CTests
  (`nexigen_host_metric_catalog_gate`,
  `nexigen_host_metric_catalog_gate_selftest`,
  `nexigen_contract_compatibility_gate`) and the canonical eight-cell
  `scripts/run-test-matrix.sh -j 64` all passed (zero failures; only existing
  `can_vcan_smoke`/`nexigen_install_surface_test` skips). Both coverage tiers
  were run sequentially with `-j 64` and hit pre-existing baseline floor debt
  outside this tooling-only change (`chrono`/`exec`/`contracts`/`recorder` in
  `coverage`; `app`/`contracts`/`recorder`/`exec`/`tools`/`phm`/`sm` and
  `supervised_entity.hpp` in `coverage-com`), with no floors lowered.

## Unreleased — platform-contracts-compatibility

Add the platform-contracts compatibility contract: a strict registry,
deterministic baseline-aware gate, rule 8.7, ADR 0104, policy doc and fixture
tests for the existing externally visible platform contracts (spec
`quality/platform-contracts`). Tooling/governance only: no production behavior,
API, header, compiled target, threshold or floor lowering.

- **Registry and gate:** new `quality/platform-contracts.tsv` with the strict
  seven-column schema
  `# contract<TAB>owner<TAB>kind<TAB>version<TAB>source<TAB>marker<TAB>adr`
  and ten initial rows (`suite-channels`, `suite-status-snapshot`,
  `phm-status-snapshot`, `sm-status-snapshot`, `recorder-status`,
  `recorder-format`, `telemetry-spool-format`, `probe-ipc-protocol`,
  `probe-offline-format`, `metrics-bridge-config`), all referencing
  `0104-platform-contracts-compatibility.md`; new
  `cmake/check_contract_compatibility.py` (`--root`, `--registry`,
  `--baseline`, `--git-ref`, `--report`, `--self-test`; exit 0/1/2) checking
  strict registry/ADR rows, exact source markers, baseline removal/version/ADR
  policy and version decreases. Wired into `cmake/quality_gate_runner.py`, both
  Python branches of `tests/CMakeLists.txt`
  (`nexigen_contract_compatibility_gate` and
  `nexigen_contract_compatibility_gate_selftest`) and the traceability/risk
  rows (`standard`, floor `100.0`).
- **Tests/spec:** new fixture suite
  `tests/quality/platform_contracts_gate_test.py` binding all 7
  `quality/platform-contracts` scenarios with fixture trees and baseline
  files; the new capability adds one requirement / 7 scenarios.
- **Rules/docs/records:** rule 8.7 in
  `docs/agents/architecture-rules.md`, `AGENTS.md` pointer, new
  `docs/agents/platform-contracts.md`, ADR **0104** + `docs/adr/README.md` row,
  `docs/agents/quality-gates.md` gate table/section, `docs/architecture.md`
  compatibility section, regenerated facts/overviews and archive amendments.
  Facts after archive: 19 modules, 633 headers (580 public + 53 detail),
  273 `src/` `.cpp`, 22 CLI tools, **218 capabilities**, **1 755 requirements**,
  **5 171 scenarios**, **103 ADRs**, **393 archived changes**.
- **Verification:** static gates, targeted quality CTests
  (`nexigen_contract_compatibility_gate`,
  `nexigen_contract_compatibility_gate_selftest`,
  `nexigen_packaging_tests`) and `scripts/validate.sh --tier ci --j 64`
  passed. Both coverage tiers and the canonical eight-cell matrix were run
  sequentially; pre-existing baseline failures outside this tooling-only
  change remain: coverage-floor debt in both coverage tiers; a TSan data race
  in `include/nexigen/metrics/iceoryx2_metric_sink.hpp` and
  `nexigen_metrics_bridge_runtime_tests` in `tsan-com`; and flaky timing /
  timeout tests (`nexigen_com_tests`, `nexigen_metrics_tests`, `ex_stopwatch`,
  `nexigen_tracing_com_tests`) that passed on standalone rerun; tracked
  separately in `TODO.md`.
- **Gate hardening:** the gate now requires the ADR `Status: Accepted`,
  treats an ADR-only row change as a changed row requiring a version bump,
  and exits `2` for an explicitly supplied unreadable or malformed
  `--baseline` file.

## Unreleased — nexigen-metrics-bridge

Add the suite-managed, unprivileged `nexigen-metrics-bridge` tool and its
manifest/EM/PHM/logging/spool integration.

- **New tool:** `tools/nexigen-metrics-bridge/` with tool-local model/L1/L2/
  publisher libraries and executable `nexigen-metrics-bridge` behind
  `NEXIGEN_BUILD_BRIDGE` (Linux/COM-only, default ON; off in COM-free/tools-off
  builds). It reads bounded `/proc`/`/sys` L1 data, consumes probe L2 batches
  through `nexigen_probe_protocol` without spawning/elevating the probe, and
  publishes typed `MetricFrame`s/StateGauges and fixed `bridge.*` self-metrics
  with `F_kind`-derived `MetricProviderConfig` capacities and startup memory
  plan checks.
- **Suite/EM/PHM:** optional public `MetricsBridgeConfig`/`MetricsBridgeThreadsConfig`
  (`include/nexigen/exec/suite/metrics_bridge_config.hpp`,
  `src/exec/suite/metrics_bridge_config.cpp`), strict manifest validation,
  generated `<instance_dir>/settings/metrics_bridge.json` with run-scoped
  `Metrics`/`Log`/`EM/State`/PHM channels and launch flags, recorder-gated
  non-gating RootFG launch, and EM phase draining.
- **Worker specs:** additive `worker_thread` (`runtime::ThreadSpec`) fields on
  `com::TelemetrySpoolConfig` and `logging::Iceoryx2LoggerConfig` with
  background-pool fallback and `Required`/`BestEffort` failure semantics.
- **Tests/docs/budgets:** tool-local config/L1/L2/publisher/runtime integration
  tests, suite generation and EM gating tests, ADR **0103** (`public_headers`
  **580**, `header_ratio` **1.2237** (measured 1.22362869)), regenerated configure baseline fixtures,
  new `docs/metrics-bridge.md`, `docs/architecture.md` tool/Mermaid entries,
  `GLOSSARY.md`/`GLOSSARY_RUS.md` bridge terms, and scenario bindings for all
  64 added scenarios. Facts after archive: 19 modules, 633 headers (580
  public + 53 detail), 273 `src/` `.cpp`, 22 CLI tools, 217 capabilities,
  1 754 requirements, 5 164 scenarios, 102 ADRs, 392 archived changes.

## Unreleased — privileged-tools-contract

Add the privileged-tool boundary contract: a strict registry, deterministic
gate, rule 12.1, ADR 0102, security-review policy and fixture tests for the
existing read-only `nexigen-probe` exception (spec `quality/privileged-tools`).
Tooling/governance only: no production behavior, API, header, compiled target,
threshold or floor lowering.

- **Registry and gate:** new `cmake/privileged-tools.tsv` with one row
  (`tools/nexigen-probe`, `NEXIGEN_BUILD_PROBE`, `CAP_BPF,CAP_PERFMON,CAP_SYS_ADMIN,CAP_SYS_PTRACE`,
  `read_only=true`, `0102-privileged-tool-boundary.md`) and
  `cmake/check_privileged_tools.py` (`--root`, `--registry`, `--report`,
  `--self-test`; exit 0/1/2) checking strict registry/ADR rows, opt-in `OFF`
  option, unregistered-tool failure and exact capability-set matching across
  all `tools/*` production sources (ignoring `CAP_AMBIENT*`, `CAP_LAST_CAP`,
  `CAP_IPC_LOCK`, `CAP_UNKNOWN`), banned control/actuation tokens, header/
  directory/`FILE_SET HEADERS` install rejection and required tests. Wired into
  `cmake/quality_gate_runner.py`, both Python branches of
  `tests/CMakeLists.txt` (`nexigen_privileged_tools_gate` and
  `nexigen_privileged_tools_gate_selftest`) and the traceability/risk rows
  (`standard`, floor `100.0`).
- **Tests/spec:** new fixture suite `tests/quality/privileged_tools_gate_test.py`
  binding all 8 `quality/privileged-tools` scenarios plus the initial probe row
  and ignored ambient constants; the new capability adds one requirement /
  8 scenarios.
- **Rules/docs/records:** rule 12.1 and refinement log in
  `docs/agents/architecture-rules.md`, `AGENTS.md` pointer, new
  `docs/agents/privileged-tools.md`, ADR **0102** + `docs/adr/README.md` row,
  `docs/agents/quality-gates.md` gate table/section, `docs/architecture.md`
  privileged-tool note, regenerated facts/overviews and archive amendments.
  Facts after archive: 19 modules, 632 headers (579 public + 53 detail),
  272 `src/` `.cpp`, 21 CLI tools, **216 capabilities**, **1 733 requirements**,
  **5 100 scenarios**, **101 ADRs**, **391 archived changes**.
- **Verification:** static gates and targeted quality CTests passed. The
  recorded heavy runs surfaced pre-existing baseline failures outside this
  tooling-only change: a TSan data race in
  `include/nexigen/metrics/iceoryx2_metric_sink.hpp` in `tsan-com`, existing
  coverage-floor debt in both coverage tiers, and a flaky
  `nexigen_app_phase_tests` failure in `release-com` that passed on standalone
  rerun; these are tracked separately.

## Unreleased — retire-prometheus-exposition

Retire Prometheus/OpenMetrics exposition and the metrics daemon HTTP front; keep
`nexigen-metricsd` as a history-only daemon (ADR 0100). No producer hot-path
change, no new public header, no threshold or floor lowering.

- **Metrics library/daemon:** deleted `prometheus_render.{hpp,cpp}`,
  `exposition_buffer.hpp`, `metric_http_server.hpp`, `http_front.hpp` and the
  dead `metric_aggregator.hpp`; removed their CMake entries. `MetricDaemonConfig`
  drops `bind_address`, `port`, `endpoint`, `enable_http` and `http_thread`
  (retired JSON keys are ignored on input and never serialized) and validates
  `bg_cpu_affinity`. `nexigen-metricsd` keeps `--config`, subscription/WaitSet
  drain, `max_metrics` window capacity, quota-bounded JSONL history and clean
  SIGTERM flush; it opens no network listener. `core::http_parse` stays for
  `nexigen-hub`.
- **Tests/scripts/quality:** deleted `prometheus_render_test.cpp`; trimmed the
  metrics daemon/config/component/serialization tests and metricsd shell tests
  to history/config coverage with no scrape or port checks; refreshed COM and
  COM-free configure fixtures, removed the stale tidy-baseline row, replaced the
  `prometheus_render` build-budget sample with `metric_daemon_config`, and moved
  `header_ratio` 1.363 → **1.366** with `public_headers` 575 unchanged.
- **Specs/docs/observer:** applied the `metrics/metrics-daemon` and
  `examples/suite-2-apps` spec deltas (capability 4 requirements / 11 scenarios),
  updated active metrics/architecture/thread/guide/README/glossary docs and
  removed the observer's `/metrics` exporter planning surface. Historical ADRs,
  archived changes and explorations stay untouched.
- **Records:** added **ADR 0100**; facts after archive: 19 modules, 628 headers
  (575 public + 53 detail), 271 `src/` `.cpp`, 20 CLI tools, 210 capabilities,
  1 684 requirements, 4 948 scenarios, **99 ADRs**, **388 archived changes**.

## Unreleased — stale-traceability-floor-gate

Make the risk-tiered traceability floor ratchet symmetric: fail `--check` on
stale global/module/tier/per-capability floors and add deterministic
`--update-floors`, then raise the currently stale floors (ADR 0099). Tooling,
tests, spec/docs and records only: no production code, API, header, compiled
target, threshold or floor lowering.

- **Gate and update:** `cmake/gen_scenario_map.py` computes truncated measured
  shares with exact integer arithmetic `(bound * 10000 // total) / 100.0` and
  `--check` fails naming the scope or capability, recorded floor, truncated
  measured share and `bound/total` when a validated floor is below it
  (existing below-floor/malformed/unknown-scope diagnostics and read-only
  `--check` behavior preserved). `--update-floors` validates inputs, ignores
  only stale-floor diagnostics for the write gate, refuses any other
  validation error or a floor above the truncated measured share without
  writing, raises both `quality/ratchet.tsv` `traceability.scenario` floors
  and all `quality/traceability-risk.tsv` floors to truncated measured shares,
  keeps floor-only rows at `target = floor`/date `-` and `tier:critical`
  target `100.0` dated `2027-12-31`, preserves ADR/reason/tier columns, writes
  atomically, never rewrites `quality/scenario-map.tsv`, reports changed
  counts and is idempotent on a second run. `--self-test` covers stale
  global/module/tier/capability floors, update raising both registries, target
  rules, preserved columns, no-write refusal, no-lower refusal and idempotence.
- **Raised floors:** global 36.16 → **39.77**; modules `app` 66.99, `recorder`
  62.32, `hub` 40.0, `tracing` 26.66, `com` 72.6, `core` 8.63, `canopen` 50.45,
  `exec` 68.37, `metrics` 28.81, `logging` 46.02, `chrono` 26.05, `hw` 45.13,
  `synchro` 100.0; tiers `tier:critical` 57.33 (target 100.0 / `2027-12-31`),
  `tier:standard` 30.43, `tier:low` 17.18; all 206 risk floors at truncated
  measured shares (17 stale rows raised). Map stays **1 897 / 4 769 = 39.78 %**
  (residual 2 872), 70 gates and 206 risk floors.
- **Spec/tests/records:** MODIFIED `quality/definition-of-done` requirement
  `Scenario-binding floors are mechanically ratcheted` (489-char body, 4
  scenarios; requirement/scenario counts stay 1 634 / 4 769); updated
  `tests/quality/traceability_floor_ratchet_test.py` fixtures and assertions
  (4 existing `@scenario` bindings kept), fixture floors in
  `gen_scenario_map.py --self-test`, `traceability_risk_test.py` and
  `scenario_map_soundness_test.py`; added
  `docs/adr/0099-stale-traceability-floor-gate.md` and its
  `docs/adr/README.md` row; updated `docs/agents/quality-gates.md`,
  `docs/architecture.md`, `docs/project-brief.md`, project overviews
  (including regenerated `docs/project-overview-rus.doc`), generated facts and
  append-only archive `amendment.md` entries. Facts after archive: 19 modules,
  633 headers (575 public + 58 detail), 272 `src/` `.cpp`, 20 CLI tools, 206
  capabilities, 1 634 requirements, 4 769 scenarios, **98 ADRs**, **386
  archived changes**.
- **Verification:** strict OpenSpec validations (change, specs 206/0, our
  archive), `gen_scenario_map.py --self-test` and `--check`,
  `traceability_floor_ratchet_test.py`, `check_ratchet.py`,
  `check_traceability.py`, `check_architecture_docs.py`,
  `check_docs_links.py`, `check_build_budget.py`, `check_public_surface.py`,
  and `scripts/run-quality-gates.sh` pass. Both coverage tiers and the
  canonical eight-cell matrix were attempted; they hit pre-existing baseline
  coverage debt and an external hung process/unrelated active-change facts
  drift outside this tooling-only change, with no threshold lowering or
  out-of-scope production/test edit.

## Unreleased — public-surface-wave3

Consolidate the installed public surface back to one canonical `contracts`
path per shared payload, demote internal-only `exec` helpers to
`detail/`, lower the shrink-only ceilings and require a value-named ADR to
raise a ceiling (ADR 0098). Tooling, API-surface consolidation and records
only: no production behavior, hot path, target, threshold or floor change.

- **Installed surface:** deleted the four module alias headers over
  `contracts` (`app/application_phase.hpp`,
  `app/application_lifecycle_event.hpp`, `sm/sm_group_status.hpp`,
  `sm/sm_status_snapshot.hpp`) and replaced every include with the canonical
  `nexigen/contracts/...` path; demoted
  `exec/resource/cgroup_accounting.hpp` to
  `include/nexigen/exec/detail/cgroup_accounting.hpp` and
  `exec/suite/suite_telemetry_profile.hpp` to
  `include/nexigen/exec/detail/suite_telemetry_profile.hpp` in
  `nexigen::exec::detail` (private CMake sources). `contracts/application_phase.hpp`
  includes `<format>` so the canonical installed header compiles standalone.
  Public headers 581 → **575**,
  detail 56 → **58**, total 637 → **633**; `recorder_config.hpp`, the
  `SessionTail*` types and `suspendable_logger_concept.hpp` stay public.
- **Ceilings/gates:** `quality/build-budget.tsv` lowers `public_headers` to
  **575** and `header_ratio` to **1.363** (575/422) with ADR 0098; re-measured
  `json_reach_share` 1.7 % (10/575), `json_direct_carriers` 8 and
  `header_closure_over_50` 2; `cmake/header-closure-budget.tsv` lowers the
  `app/detail` closures to 111/59/81 and both `app/compile-surface` specs match.
  `cmake/check_build_budget.py` now requires a value-increase ADR to name the
  new value as a number-bounded token, with `--self-test` fixtures for
  metric-only, embedded-number and metric+value ADRs.
- **Rules/docs/records:** added rule **7.8** and its `AGENTS.md` pointer;
  added `docs/adr/0098-public-surface-wave3.md` and its `docs/adr/README.md`
  row; updated `docs/agents/quality-gates.md`, `docs/architecture.md`,
  `docs/exec.md`, project brief/overviews (including regenerated
  `docs/project-overview-rus.doc`), generated facts, `quality/scenario-map.tsv`
  (line shifts only; 1 897 / 4 769 = 39.78 %, 70 gates + 206 risk floors
  unchanged) and append-only archive `amendment.md` entries. Both modified
  specs preserve 206 capabilities, 1 634 requirements and 4 769 scenarios.
  Facts after archive: 19 modules, 633 headers (575 public + 58 detail), 272
  `src/` `.cpp`, 20 CLI tools, 206 capabilities, 1 634 requirements, 4 769
  scenarios, **97 ADRs**, **385 archived changes**.
- **Verification:** strict OpenSpec validations, static gates and
  `scripts/run-quality-gates.sh` pass; targeted app/sm/exec suites,
  `nexigen_install_surface_test`, packaging smoke, both coverage tiers and the
  canonical sequential eight-cell `scripts/run-test-matrix.sh -j 64` pass.

## Unreleased — retire-legacy-sink-aliases

Retire the legacy JSON sink aliases from the logging, metrics and tracing
settings loaders so the canonical nested `sinks.iceoryx2` / `sinks.file`
schema is the only input schema (ADR 0097). Settings-contract simplification
only: no production hot path, `include/` addition, API/ABI, compiled target,
test removal, threshold or floor lowering.

- **Loaders:** `src/logging/settings.cpp`,
  `src/metrics/metrics_settings.cpp` and `src/tracing/tracing_settings.cpp`
  remove `merge_legacy_flat_file_fields`, `read_legacy_sink` and
  `merge_legacy_sink_*`. Retired top-level `log_root_directory`,
  `max_file_size_bytes` and `sink` (`sink.path`, `sink.append`,
  `sink.rotation`, `sink.max_spans_per_window`, `sink.window_ns`) now produce
  diagnostics naming the matching `sinks.file.*` / `sinks.file` replacement,
  ignore their values, keep `max_file_size_set` false for a retired flat size,
  and return failure status while applying remaining valid fields. Nested
  `sinks.file` wins when both are present; canonical `sinks` serialization and
  narrow `NEXIGEN_*` environment overrides are unchanged.
- **Specs/tests/docs:** `logging/logging-settings`,
  `metrics/metrics-settings` and `tracing/tracing-settings` swap seven
  scenarios one-for-one (requirements stay **1 566**, scenarios stay
  **4 513**); updated settings tests and `@scenario` bindings in
  `tests/logging/settings_test.cpp`, `tests/metrics/metric_provider_test.cpp`,
  `tests/tracing/tracing_settings_test.cpp` and
  `tests/app/app_settings_test.cpp`; moved `docs/metrics.md`,
  `docs/metrics-rus.md`, `docs/tracing-guide.md` and
  `docs/tracing-guide-rus.md` snippets to nested `sinks.file` with a
  retirement note; header Doxygen notes updated. `quality/scenario-map.tsv`
  stays **1 632 / 4 513 = 36.16 %** with line shifts only; 70 gates and 198
  risk floors unchanged.
- **Docs/records:** added `docs/adr/0097-retire-legacy-sink-aliases.md` and
  its `docs/adr/README.md` row; updated `docs/agents/architecture-rules.md`
  refinement log, generated facts and `docs/project-overview-rus.doc`. Facts
  after archive: 19 modules, 608 headers (553 public + 55 detail), 253 `src/`
  `.cpp`, 20 CLI tools, 198 capabilities, 1 566 requirements, 4 513 scenarios,
  **96 ADRs**, **381 archived changes**.
- **Verification:** strict OpenSpec validations, static gates and
  `scripts/run-quality-gates.sh` pass; targeted logging/metrics/tracing
  settings tests, both coverage tiers with `-j 64` and the canonical
  sequential eight-cell `scripts/run-test-matrix.sh -j 64` pass.

## Unreleased — split-test-suites-wave2

Split the next four over-threshold test suites along their existing seams,
lower the test-size registry ceiling and close the `tier:low` traceability
floor gap (ADR 0096). Test organization, registry, docs and records only; no
production `include/`/`src/`/`tools/` code, API/ABI, header, compiled target,
test removal, threshold or floor lowering, and no spec delta (`skip_specs:
true`).

- **Test splits:** `tests/chrono/time_base_test.cpp` (3 581 lines) →
  `time_base_test.cpp` + `time_base_client_test.cpp` +
  `time_base_contract_test.cpp`; `tests/core/core_test.cpp` (3 460) →
  `core_test.cpp` + `core_runtime_test.cpp` + `core_contract_test.cpp`;
  `tests/chrono/chrono_test.cpp` (2 847) → `chrono_test.cpp` +
  `chrono_provider_test.cpp` + `chrono_wave1_test.cpp`;
  `tests/metrics/metric_provider_test.cpp` (2 681) →
  `metric_provider_test.cpp` + `metric_provider_harvester_test.cpp` +
  `metric_provider_wave3_test.cpp`. Each split keeps one `main`/allocation trap
  per executable, every CTest name and every `@scenario` annotation, and adds
  local support headers; sources were added to the existing binaries in
  `tests/CMakeLists.txt`.
- **Registry:** `cmake/test-size-budget.tsv` drops the four rows and lowers
  `# ceiling` 13 → **9**; the remaining nine rows keep their ceilings and
  `2027-03-31` deadlines.
- **Ratchet:** `quality/ratchet.tsv` `traceability.scenario` scope `tier:low`
  floor/floor-only target 16.89 → **17.18** (measured 17.19 %) with ADR
  `0096-test-suites-wave2.md`; other rows, 70 gates and 198 risk floors stay
  unchanged. `quality/scenario-map.tsv` remains 1 632 / 4 513 = 36.16 % with
  only source line shifts.
- **Docs/records:** added `docs/adr/0096-test-suites-wave2.md` and its
  `docs/adr/README.md` row; updated `docs/agents/architecture-rules.md`
  refinement log, `docs/agents/quality-gates.md`, `docs/architecture.md`,
  project brief/overview docs (including regenerated
  `docs/project-overview-rus.doc`), generated facts and append-only
  `amendment.md` entries. Facts after archive: 19 modules, 608 headers (553
  public + 55 detail), 253 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
  1 566 requirements, 4 513 scenarios, **95 ADRs**, **380 archived changes**.
- **Verification:** targeted `nexigen_chrono_time_base_tests`,
  `nexigen_core_tests`, `nexigen_chrono_tests`, `nexigen_metrics_tests`, both
  coverage tiers with `-j 64`, `scripts/run-quality-gates.sh` and the canonical
  sequential eight-cell `scripts/run-test-matrix.sh -j 64` pass with zero
  failures and only existing named skips; strict OpenSpec validations and
  archived change-facts checks pass.

## Unreleased — test-size-budget

Introduce the shrink-only test-source size budget, split the two largest test
suites, and add architecture rule 7.7 (ADR 0095). Tooling, test organization,
spec/docs and generated artifacts only; no production `include/`/`src/`/`tools/`
code, API/ABI, header, compiled target, threshold or existing floor lowering.

- **Gate and registry:** added `cmake/test-size-budget.tsv` (`# ceiling 15`:
  all 15 test files over 1 500 lines, 40 543 lines combined, deadline
  `2027-03-31`; after the split `# ceiling 13`) and the deterministic build-free
  `cmake/check_test_size.py` enforcing missing rows, growth, shrink-without-
  lowering, stale/expired rows, row-count ceiling and malformed/duplicate/
  out-of-scope rows. Wired into `cmake/quality_gate_runner.py` and registered
  `nexigen_test_size_gate` / `nexigen_test_size_gate_selftest` in both Python
  CMake branches.
- **Test splits:** split `tests/recorder/recorder_test.cpp` (5 195 lines) and
  `tests/exec/app_suite_test.cpp` (5 125 lines) along suite seams into files at
  or below 1 500 lines with local support headers; kept one `main` and one
  allocation trap per executable, all CTest names and all `@scenario`
  annotations (3 930 recorder checks and 1 232 app-suite checks unchanged).
- **Rule and tests:** added rule 7.7 plus `AGENTS.md` pointer and fixture test
  `tests/quality/test_size_gate_test.py` covering the 6 new
  `quality/code-structure` scenarios; added the ADDED requirement with 6
  scenarios.
- **Traceability and docs:** after archive `quality/scenario-map.tsv` is
  **1 632 / 4 513 = 36.16 %** (global floor 36.16, residual 2 881, 70 gates,
  198 risk floors; `tier:low` 16.89, `quality/code-structure` floor 26.08);
  added ADR 0095 and its index row, updated `docs/agents/quality-gates.md`,
  project docs and archive facts. After archive: 19 modules, 608 headers
  (553 public + 55 detail), 253 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
  1 566 requirements, 4 513 scenarios, 94 ADRs, 379 archived changes.
- **Verification:** targeted recorder/app-suite suites pass in Debug and
  Release, quality-gate script and strict OpenSpec validations are green, both
  coverage tiers with `-j 64` pass, and the canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64` passes all cells with zero failures and
  only existing named skips.

## Unreleased — coverage-debt-wave4

Restore both canonical coverage tiers and lock the measured results with
tests in existing suites only (ADR 0094). No production code, public API/ABI,
header, `src/`, `tools/`, compiled target, exclusion, test removal or floor
lowering.

- **Tests:** added edge assertions to existing
  `tests/core/core_test.cpp` (`settings_io` edges),
  `tests/logging/settings_test.cpp` + `tests/logging/main.cpp` (malformed
  settings/legacy/capacity paths), `tests/metrics/metric_provider_test.cpp`
  (typed metric sink JSON and malformed sink sections),
  `tests/tracing/tracing_settings_test.cpp` (typed trace sink JSON and
  malformed settings/legacy branches) and `tests/sm/sm_test.cpp` (manifest /
  LSM JSON validation).
- **Coverage:** `scripts/validate.sh --tier coverage --j 64` is green
  (`core` 97.7 %, `logging` 97.4 %, `metrics` 96.7 %, `tracing` 95.9 %; total
  27 600 / 28 501 = 96.8 %); `NEXIGEN_ICEORYX2_SOURCE_DIR=... scripts/validate.sh
  --tier coverage-com --j 64` is green (`core` 97.7 %, `logging` 96.9 %,
  `metrics` 96.9 %, `tracing` 97.2 %, `sm` 97.5 %; total 48 327 / 50 530 =
  95.6 %).
- **Ratchet:** raised nine measured floors in `quality/ratchet.tsv` to
  truncated tenths with `target = floor`, date `-`, ADR
  `0094-coverage-debt-wave4.md`: non-COM `core` 97.6, branch `core` 89.3,
  `logging` 97.3, `metrics` 96.6, `tracing` 95.8; COM `logging` 96.9,
  `metrics` 96.8, `tracing` 97.1, `sm` 97.5. No row lowered, no exclusion
  added.
- **Docs/records:** added `docs/adr/0094-coverage-debt-wave4.md` and ADR index
  row; updated `quality/traceability.tsv`, `docs/agents/quality-gates.md`,
  `docs/architecture.md`, overview/brief stats and archive facts. Facts after
  archive: 93 ADRs, 378 archived changes.
- **Verification:** both canonical coverage tiers green with the new floors,
  targeted suites pass, `quality/scenario-map.tsv` line numbers refreshed
  (1 626 / 4 507 unchanged), `scripts/run-quality-gates.sh` and
  `openspec validate --specs --strict` green, and the canonical sequential
  eight-cell `scripts/run-test-matrix.sh -j 64` passed all eight cells with
  zero failures and only existing named skips.

## Unreleased — ratchet-traceability-floors

Close the two risk-tiered traceability ratchets opened by ADR 0091 (ADR 0093):
raise every measured floor in `quality/ratchet.tsv` and
`quality/traceability-risk.tsv` after archive, and make per-capability floors
mechanically shrink-only against the `HEAD` baseline. Tooling, spec, docs and
ratchet artifacts only; no production code, API/ABI, header, compiled target,
threshold, coverage exclusion, test removal or floor lowering.

- **Risk baseline ratchet.** Extended `cmake/check_ratchet.py` with
  `RISK_FILE`, `--risk-file`/`--risk-baseline`, a strict risk-registry parser
  (four columns plus optional fifth `adr`, validating header, whitespace,
  capability, tier, floor range, reason, duplicates and ADR file name),
  baseline comparison by capability (`git show <git-ref>:...` or an explicit
  fixture baseline) and an optional ADR override: a lowered floor or removed
  row for a capability whose spec still exists fails naming the capability,
  baseline floor and new floor unless the fifth-column ADR exists under
  `docs/adr/` and mentions both `traceability.risk` and the capability path;
  raised floors are accepted; a gone capability allows stale-row cleanup. On
  success the gate reports gate and risk-floor counts. Extended `--self-test`
  with malformed/missing/duplicate/ADR fixtures; `gen_scenario_map.py`
  accepts the optional fifth risk column and rejects malformed ADR names.
- **Raised floors after archive.** Regenerated `quality/scenario-map.tsv` to
  1 626 / 4 507 = **36.08 %** (measured 36.0772 %, floor **36.07**, residual
  2 881); raised all 17 `traceability.scenario` rows in `quality/ratchet.tsv`
  (global 36.07; modules `app` 62.63, `recorder` 56.45, `hub` 40.0, `tracing`
  26.14, `com` 68.02, `core` 8.63, `canopen` 50.45, `exec` 63.80, `metrics`
  28.40, `logging` 45.63, `chrono` 24.46, `hw` 45.13, `synchro` 100.0; tiers
  `tier:critical` 51.50 targeting 100.0 dated `2027-12-31`, `tier:standard`
  29.99, `tier:low` 16.74), floor-only rows keeping `target = floor` and date
  `-`, all referencing `0093-traceability-floor-ratchet.md`, 70 gates; raised
  all 198 per-capability floors in `quality/traceability-risk.tsv` to the
  truncated measured share with no row lowered.
- **Tests, spec and records.** Added `quality/definition-of-done` requirement
  `Scenario-binding floors are mechanically ratcheted` (4 scenarios) and
  `tests/quality/traceability_floor_ratchet_test.py` with one annotation per
  scenario, registered as `nexigen_traceability_floor_ratchet_test` in both
  `tests/CMakeLists.txt` Python branches. Added
  `docs/adr/0093-traceability-floor-ratchet.md` and its ADR index row; updated
  `docs/agents/quality-gates.md`, `docs/architecture.md`, project brief and
  overviews, generated facts regions and Russian overview `.doc`, and
  append-only archive amendments. After archive: requirements 1 564 -> **1 565**,
  scenarios 4 503 -> **4 507**, ADRs 91 -> **92**, archived changes 376 ->
  **377**; modules, headers, `source_cpp`, CLI tools and capabilities unchanged.
- **Verification.** `openspec validate` strict passed; `check_ratchet.py`
  (70 gates and 198 risk floors), `gen_scenario_map.py --check` (post-archive
  1 626 / 4 507 = 36.08 %), `check_traceability.py`, new and existing quality
  tests, `scripts/run-quality-gates.sh`, targeted quality CTests, both
  coverage tiers with `-j 64` and the canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64` passed; archive-fact checks clean.

## Unreleased — risk-based-traceability

Replace the blanket 100 % scenario-binding target with an explicit
risk-tiered policy per capability (ADR 0091): `quality/traceability-risk.tsv`
records one `critical`, `standard` or `low` tier, a shrink-only floor and a
reason for each of the 198 capabilities, and `cmake/gen_scenario_map.py`
enforces tiers, per-capability floors, tier floors and dated targets. No
production code, public API/ABI, header, compiled target, threshold, floor
lowering, coverage exclusion or test removal.

- **Risk registry and policy.** Added `quality/traceability-risk.tsv` (198
  rows: 85 `critical`, 62 `standard`, 51 `low`) with strict validation
  (missing/duplicate/stale/unknown-tier/malformed-floor/empty-reason failures).
  Floors are the truncated measured baseline shares: 28 rows at 100.0, 166 at
  0.0, and partial rows `quality/architecture-facts` 20.51,
  `quality/definition-of-done` 21.42, `quality/header-cost` 36.0 and
  `quality/module-layering` 12.9. Critical capabilities target 100 % dated
  `2027-12-31`; standard and low capabilities are floor-only with no 100 %
  target (a standard/low row targeting 100 % is rejected).
- **Scenario-map gate and ratchet.** Extended `cmake/gen_scenario_map.py` to
  validate the risk registry, compute global/module/tier/per-capability shares,
  enforce per-capability floors, recognize `tier:critical`/`tier:standard`/
  `tier:low` scopes, apply general `target >= floor` / dated-target rules (with
  deterministic `--today YYYY-MM-DD`), require 100 % for `tier:critical`,
  reject 100 % for standard/low tiers, and fail critical capabilities missing
  any scenario at/after the critical target date; summary reports tier shares
  and `capabilities_below_floor`; `--check` remains read-only. Updated
  `quality/ratchet.tsv`: all 14 existing `traceability.scenario` floors stay
  byte-identical, global/module rows become floor-only with ADR 0091, and three
  tier rows are added (`tier:critical` floor 50.05 target 100.0 dated
  2027-12-31, `tier:standard` 25.34 floor-only, `tier:low` 15.91 floor-only);
  gates 67 → **70**. After archive the global floor rises 33.69 → **33.79** and
  the map moves 1 478 / 4 387 = 33.69 % → **1 485 / 4 394 = 33.80 %** (residual
  2 909).
- **Tests, spec and records.** Modified the `quality/definition-of-done`
  requirement `Capabilities are bound to tests and scenario binding ratchets`
  (13 scenarios: 6 existing + 7 added; net +7 scenarios at archive, requirements
  1 534 unchanged), added `tests/quality/traceability_risk_test.py` with the
  seven new scenario annotations and registered
  `nexigen_traceability_risk_test` in both `tests/CMakeLists.txt` Python
  branches; extended `gen_scenario_map.py --self-test` and updated
  `tests/quality/scenario_map_soundness_test.py` fixture risk registries.
  Added `docs/adr/0091-risk-based-traceability.md` and its ADR index row;
  updated `docs/agents/quality-gates.md` Scenario binding section (tier policy,
  registry, gate rules, current state), `quality/traceability.tsv` note for
  `quality/definition-of-done`, active architecture/project overviews,
  generated facts regions, Russian overview `.doc`, and append-only archive
  amendments. At closeout ADRs 89 → **90**, archived changes 373 → **374**,
  scenarios 4 387 → **4 394**, requirements 1 534 unchanged.
- **Verification.** Static gates and `scripts/run-quality-gates.sh` green;
  `gen_scenario_map.py` self-test and read-only check pass (70 gates,
  1 485 / 4 394 = 33.80 %, `capabilities_below_floor 0`);
  `check_traceability.py` and `--self-test`, `check_ratchet.py` (70 gates),
  `check_architecture_docs.py` and `--self-test`, `traceability_risk_test.py`
  and `scenario_map_soundness_test.py` pass; targeted quality CTests, both
  coverage tiers with `-j 64`, the canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`, and archive-fact checks pass.

## Unreleased — zero-header-size-budget

Retire the two temporary oversized-header rows from ADR 0089 by splitting
`tracing/tracer_provider.hpp` and `metrics/exponential_histogram.hpp` along
existing declaration/definitions seams, bringing `cmake/header-size-budget.tsv`
to `# ceiling 0` with no data rows (ADR 0090). No production behavior, public
API/ABI, latency, public header count, compiled target, threshold, release-bar
gate or floor lowering; no spec delta.

- **TracerProvider split.** Moved the out-of-line cold member definitions
  (constructor, `initialize`, diagnostics helpers, destructor, `get_tracer`,
  `deliver_batch`, `answer_flush`, `shutdown_drain`, `consume_loop`,
  `publish_sync`, `flush`, `quiesce`, `to_string`) verbatim from
  `include/nexigen/tracing/tracer_provider.hpp` (1 157 → **823 lines**) into
  the new installed COM-free definitions-support header
  `include/nexigen/tracing/detail/tracer_provider_impl.hpp` (**361 lines**).
  The public header keeps the class declaration, inline hot methods and
  `std::formatter`; `extern template class TracerProvider<1024, 32>;` was
  added beside the class, `src/tracing/provider.cpp` includes the support
  header and keeps the explicit instantiation, and `src/tracing/CMakeLists.txt`
  lists the support header in `PRIVATE` sources. Registered the header in
  `cmake/definitions-support.tsv` (10 → **11** rows: **4 `both`**, 7
  `com_only`); updated tracing tests/support, the app `TelemetryCore`
  definitions-support header for its `TracerProvider<256, 8>` instantiation,
  the source-text checks in `tracer_provider_test.cpp`,
  `tests/quality/definitions_support_test.py` and the packaging header-list
  comment.
- **ExponentialHistogram split.** Moved the `nexigen::metrics::detail` bucket
  helpers (constants, `floor_div_pow2`, `boundary_master`,
  `bucket_lower_edge`, `exponential_index`, `ExponentialBank`,
  `ExponentialSlot`, `ExponentialMerge`, `merge_view`) from
  `include/nexigen/metrics/exponential_histogram.hpp` (1 146 → **643 lines**)
  into the existing parser-free public helper
  `include/nexigen/metrics/instrument_helpers.hpp` (128 → **632 lines**),
  adding the required standard/metric headers and pruning unused includes from
  `exponential_histogram.hpp`. No new header; public class, record/read/
  snapshot/reset/serialization behavior unchanged; JSON-free list stays 241.
- **Budgets and records.** `cmake/header-size-budget.tsv` now has `# ceiling 0`
  and no data rows; `cmake/header-closure-budget.tsv` removed the two
  temporary oversized-header rows (44 → **42** budgeted headers; closure > 50
  stays 2) and records the measured `metrics/instrument_helpers.hpp` closure
  20 (was 18). Public headers 549, total 603 → **604** (detail 54 → **55**),
  `header_ratio` 1.376, JSON-free 241 unchanged. Regenerated both configure
  baseline fixtures via `NEXIGEN_CONFIGURE_BASELINE`. Added
  `docs/adr/0090-header-size-budget-zero.md` and its `docs/adr/README.md` row;
  updated `docs/agents/quality-gates.md`, `docs/agents/architecture-rules.md`
  (rule 3.6/7.2 and refinement log), active project docs, generated facts,
  the Russian overview `.doc` and archive fact amendments. At closeout ADRs
  88 → **89**, archived changes 372 → **373**, requirements 1 534 and
  scenarios 4 387 unchanged.
- **Verification.** Static gates and `scripts/run-quality-gates.sh` green;
  `header-size` 0 rows / 0 violations, `header-closure` 42 headers,
  `definitions-support` 11 headers, `public-surface` 549/6, `json-free` 241,
  `build-budget` closure > 50 2, scenario map 1 478 / 4 387 = 33.69 % with 67
  ratchet gates; targeted tracing/metrics tests, packaging smoke/install
  surface and configure equivalence in both COM modes; both coverage tiers
  and the sequential eight-cell `scripts/run-test-matrix.sh -j 64` pass;
  archive-fact checks and amendments verify.

## Unreleased — header-size-cost-budget

Enforce rule 7.2's ~1 000-line review threshold mechanically with a
deterministic, build-free shrink-only header-size budget and closure rows for
the two existing oversized headers (ADR 0089). No production behavior, API,
header, CMake target, threshold, release-bar gate or floor lowering.

- **Registry and gate.** Added `cmake/header-size-budget.tsv` (`# ceiling 2`)
  recording `tracing/tracer_provider.hpp` (1 157 lines) and
  `metrics/exponential_histogram.hpp` (1 146 lines), both deadline
  `2027-03-31`, and `cmake/check_header_size.py`, which scans every `*.hpp`
  under `include/nexigen/` (public and `detail/`), fails on missing, growth,
  shrink-without-lowering, stale, expired, malformed, duplicate and
  row-count-over-ceiling rows, and requires a closure-budget row for every
  listed header. Supports `--root`, `--budget`, `--closure-budget`, `--report`
  and `--today`; no compiler, build tree or PyYAML.
- **Cost side and wiring.** Added closure budget rows for
  `tracing/tracer_provider.hpp` (budget 34) and
  `metrics/exponential_histogram.hpp` (budget 23) to
  `cmake/header-closure-budget.tsv` (42 → **44** budgeted headers, closure > 50
  stays **2**). Added `check_header_size` to `cmake/quality_gate_runner.py`
  near `check_header_closure` (release bar's twelve gates unchanged) and
  registered `nexigen_header_size_gate` and
  `nexigen_header_size_gate_selftest` in both Python branches of
  `tests/CMakeLists.txt`; added `tests/quality/header_size_gate_test.py`
  covering six spec scenarios with temporary fixture trees.
- **Spec, records and docs.** Added ADDED requirement `Header source size is
  budgeted and shrink-only` with 6 scenarios to `quality/header-cost`; added
  `docs/adr/0089-header-size-cost-budget.md` and its `docs/adr/README.md` rows;
  updated `docs/agents/quality-gates.md` (gate row, header-size budget section,
  44 closure rows/two size rows), `docs/agents/architecture-rules.md`
  refinement log and rule 7.2, generated facts and this changelog. After
  archive: requirements 1 533 → **1 534**, scenarios 4 381 → **4 387**, map
  1 472 → **1 478 / 4 387 = 33.69 %** (global floor 33.59 → **33.69**,
  residual 2 909, 67 gates unchanged), ADRs 87 → **88**, archived changes
  371 → **372**, and the Russian overview `.doc` is regenerated.
- **Verification.** Static gates and `scripts/run-quality-gates.sh` green;
  targeted `nexigen_header_size_gate`,
  `nexigen_header_size_gate_selftest` and `nexigen_header_closure_gate` pass;
  both coverage tiers sequentially with `-j 64`, the canonical sequential
  eight-cell `scripts/run-test-matrix.sh -j 64`, and archive-fact
  amendments/checks pass.

## Unreleased — split-logging-producer-header

Move the anti-spam controller and message hash out of `logging/producer.hpp`
into the existing installed `logging/spam_shard_state.hpp` to bring the hot-path
producer header below the ~1 000-line review threshold with no behavior, API,
ABI, performance, public-surface or threshold change (ADR 0088).

- **Header move.** Relocated `detail::SpamProtection`, its free `to_string`
  overload, `detail::message_hash` and their comments verbatim from
  `include/nexigen/logging/producer.hpp` to
  `include/nexigen/logging/spam_shard_state.hpp` after `SpamShardState` in
  `nexigen::logging::detail`. `producer.hpp` stays the consumer include point
  and keeps its `spam_shard_state.hpp`/`spam_protection_config.hpp` includes;
  only the now-unused `<string>` include was pruned. The destination adds
  `<string>`, `<cstring>` and `spam_protection_config.hpp` alongside the
  existing `<atomic>`/`<cstdint>`. `producer.hpp` 1 198 → **935 lines**;
  `spam_shard_state.hpp` 49 → **315 lines**.
- **Budgets and records.** Public headers 549 (603 total: 549 public + 54
  detail), `header_ratio` 1.376, JSON-free 241, closure > 50 2, budgeted closure
  headers 42, public-surface rows 6, definitions-support 10 and namespace
  exceptions 11 stay unchanged; no new header, CMake target/file-set, test
  change, threshold, ratchet, coverage or scenario-map change. Added
  `docs/adr/0088-logging-producer-header-split.md` and its `docs/adr/README.md`
  rows; updated `docs/agents/architecture-rules.md` refinement log and this
  changelog. No spec delta; ADRs 86 → **87** and archived changes 370 → **371**
  at closeout.
- **Verification.** Static gates and `scripts/run-quality-gates.sh` green;
  targeted logging tests in COM-free and COM builds pass; canonical coverage
  tiers sequentially with `-j 64`: `coverage` TOTAL 27 089 / 28 004 = 96.7 %
  (branches 15 335 / 17 685 = 86.7 %, 51 tests), `coverage-com` TOTAL 47 503 /
  49 713 = 95.6 % (branches 25 531 / 30 269 = 84.3 %, 157 tests); sequential
  eight-cell `scripts/run-test-matrix.sh -j 64` all eight PASS, zero failures,
  only existing named skips (`can_vcan_smoke`, COM-free
  `nexigen_install_surface_test`), 145/252 tests in COM-free/COM cells.

## Unreleased — scenario-traceability-soundness

Make every scenario binding name real, verified evidence without changing
production code, headers, CMake targets, thresholds, floors or scanner roots
(ADR 0087). Re-own the existing map, validate non-CTest CI evidence explicitly,
make the map gate fail closed and read-only, and reconcile traceability.

- **Static owner resolution and CI evidence.** `cmake/gen_scenario_map.py`
  builds a build-free CMake index over tests/tools/benchmarks CMake files
  (balanced scanner, variable expansion, `add_executable`/`add_test` owner
  resolution, union of duplicate `if/else` definitions, script/nested
  `bash -c`/negative-compile path arguments and shared-header quoted-include
  closure). Added `cmake/ci_evidence.py` and `quality/ci-evidence.tsv` mapping
  `ci:packaging-smoke` to the `clang` and `com` workflow steps running
  `tests/packaging/smoke_test.sh`; `tests/packaging/packaging_contract_test.py`
  keeps CTest owner `nexigen_packaging_tests`. Measured 111 annotated sources:
  110 unique CTest owners, 1 `ci:` source, 0 unresolved, 0 ambiguous; 647
  existing `test` cells re-owned (9 to `ci:packaging-smoke`). Duplicate
  annotations, ambiguous/unresolved owners and owners absent from the
  capability traceability row fail closed; active-delta annotations resolve an
  owner but stay provisional until archive. `--check` is read-only and fails
  on stale/missing map naming the changed row count; write mode refuses to
  write while errors exist. `check_traceability.py` accepts validated `ci:<id>`
  identifiers and rejects absent/invalid ones with identifier/workflow/job
  diagnostics.
- **Artifacts, spec and ratchet.** Reconciled `quality/traceability.tsv`
  (44 owner-capability entries across 17 rows, including `ci:packaging-smoke`
  and `nexigen_scenario_map_soundness_test`); map schema and 1 465 pre-archive
  rows preserved. Added ADDED requirement `Scenario annotations resolve to
  verified evidence` with 7 scenarios under `quality/definition-of-done`
  (main spec counts become 1 533 requirements / 4 381 scenarios at archive) and
  `tests/quality/scenario_map_soundness_test.py` registered as
  `nexigen_scenario_map_soundness_test` in both Python branches. Archive
  closeout raises only the global `traceability.scenario` floor 33.49 →
  **33.59** with ADR reference `0087-scenario-traceability-soundness.md`;
  67 gates and all 12 module floors stay byte-identical. Map after archive:
  **1 472 / 4 381 = 33.60 %** (measured 33.5996 %, residual 2 909).
- **ADR/docs.** Added `docs/adr/0087-scenario-traceability-soundness.md` and
  its `docs/adr/README.md` rows; updated `docs/agents/quality-gates.md`
  Scenario binding section, `quality/traceability.tsv` notes,
  `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md` (+ regenerated
  `docs/project-overview-rus.doc`), generated facts and this changelog.
- **Verification.** Static gates, both self-tests, the soundness fixture test
  and `scripts/run-quality-gates.sh` green; targeted quality CTests
  (`nexigen_scenario_map_selftest`, `nexigen_scenario_map_soundness_test`,
  `nexigen_packaging_tests`) pass; `scripts/validate.sh --tier ci --j 64`
  green (Debug 145 tests 0 failed); both coverage tiers sequentially with
  `-j 64`: `coverage` TOTAL 27 088 / 28 004 = 96.7 % (branches 15 334 / 17 685
  = 86.7 %), `coverage-com` TOTAL 47 504 / 49 712 = 95.6 % (branches 25 530 /
  30 268 = 84.3 %); canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64` all eight PASS, zero failures, only
  existing named skips (`can_vcan_smoke`, COM-free
  `nexigen_install_surface_test`), cell wall times 60/187/58/204/87/246/70/219
  s (145/252 tests in COM-free/COM cells); archive facts refreshed twice
  (second clean), `--check-change-facts` passed for the new archive and every
  predecessor archive with `expected-facts.tsv`.
- **Facts after archive.** 19 modules, 603 headers (549 public + 54 detail),
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements
  1 532 → **1 533**, scenarios 4 374 → **4 381**, ADRs 85 → **86**, archived
  changes 369 → **370**.

## Unreleased — public-surface-wave2

Retire six `cmake/public-surface.tsv` helper rows by real header moves/merges
with no shim, no API expansion and no production behavior change (ADR 0086),
lower the public-header ceiling, and sync specs, docs and facts.

- **Header moves/merges (six rows → six remaining).** Moved
  `exec/control/start_report.hpp` to private `exec/control/detail/`; merged
  `logging/fixed_text.hpp` into `logging/logger_core.hpp`,
  `logging/spam_protection.hpp` into `logging/producer.hpp`,
  `metrics/thread_slot.hpp` into `metrics/sharded_scalar.hpp`,
  `tracing/id_generator.hpp` into `tracing/span_context.hpp`, and
  `chrono/time_base_seqlock.hpp` into `chrono/time_base_block.hpp`. Updated all
  in-repo consumers, module CMake file sets and both configure-baseline fixtures
  through `NEXIGEN_CONFIGURE_BASELINE` (never hand-edited). The remaining six
  rows are the structural floors `com/error_mapping.hpp`,
  `com/event_sequence_tracker.hpp`, `com/event_time_source.hpp`,
  `core/int128.hpp`, `core/json_field.hpp`, `synchro/sync_faults.hpp`.
- **Budgets and specs.** `cmake/public-surface.tsv` 12 → **6** rows;
  `quality/build-budget.tsv` `public_headers` 555 → **549**, `header_ratio`
  ceiling 1.391 → **1.376** (549/399); JSON reach 1.8 % (10/549), direct
  carriers 8, closure > 50 2 and JSON-free 241 stay unchanged; public headers
  555 → 549, detail 53 → 54, total 608 → 603. `quality/public-surface`
  (`at most 555` → `at most 549`) and `app/compile-surface` (`ceiling (555)` →
  `ceiling (549)`) main specs and MODIFIED deltas updated; requirement/scenario
  counts stay 1 532 / 4 374.
- **ADR/docs.** Added `docs/adr/0086-public-surface-wave2.md` and its
  `docs/adr/README.md` area/index rows; updated
  `docs/agents/quality-gates.md`, `docs/agents/architecture-rules.md` rule 7.4
  and refinement log, `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md` (+ regenerated
  `docs/project-overview-rus.doc`) and this changelog. Accepted floors remain
  6 public-surface rows, 10 definitions-support rows, 11 namespace exceptions
  and 2 closure > 50 headers; scenario map/ratchet stay unchanged (1 465 /
  33.49 %, 67 gates).
- **Verification.** Static gates and `scripts/run-quality-gates.sh` green;
  affected logging/metrics/tracing/chrono/exec tests in COM (37 tests) and
  COM-free (26 tests) builds pass; canonical coverage tiers sequentially with
  `-j 64`: `coverage` TOTAL 27 088 / 28 004 = 96.7 % (branches 15 336 / 17 685
  = 86.7 %), `coverage-com` TOTAL 47 505 / 49 713 = 95.6 % (branches 25 532 /
  30 269 = 84.4 %); full sequential eight-cell matrix all eight PASS, zero
  failures, existing named skips only (`can_vcan_smoke`, COM-free
  `nexigen_install_surface_test`), cell wall times 60/147/80/181/116/232/92/213
  s; configure equivalence, install-surface and packaging smoke pass in both
  COM modes.
- **Facts after archive.** 19 modules, 603 headers (549 public + 54 detail),
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 532,
  scenarios 4 374, ADRs 84 → **85**, archived changes 368 → **369**.

## Unreleased — scenario-traceability-wave6

Bind the complete scenario sets of four more capabilities with truthful
`@scenario` annotations in existing tests only, raise the scenario ratchet
global and four existing module floors (ADR 0085), and sync active docs with no
production, CMake, coverage-exclusion, compile-budget or test-cycle-budget
changes.

- **Bindings.** Bound all 185 scenarios of `recorder/telemetry-capture` (47),
  `logging/logging-settings` (47), `canopen/core` (47) and
  `hw/can/canopen-viewer` (44) with focused deterministic assertions added where
  existing verifiers were missing. `quality/scenario-map.tsv` regenerates to
  **1 465 data rows / 1 465 unique annotations** at **1 465 / 4 374 = 33.49 %**
  (measured 33.4934 %), residual **2 909** unbound scenarios; 0 duplicate
  annotation pairs/headings; existing 1 280 rows preserved. Evidence and
  bounded-evidence notes live in ADR 0085.
- **Ratchet (ADR 0085).** Updated only `traceability.scenario` rows in
  `quality/ratchet.tsv` (67 gates unchanged): global `-` 29.26 → **33.49**,
  `recorder` 29.67 → **55.49**, `logging` 30.22 → **42.06**, `canopen`
  8.10 → **50.45**, `hw` 33.24 → **45.13**; all other rows and unchanged
  module rows stay byte-identical.
- **ADR/docs.** Added `docs/adr/0085-scenario-traceability-wave6.md` and its
  `docs/adr/README.md` rows; updated `docs/agents/quality-gates.md`,
  `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md` (+ regenerated
  `docs/project-overview-rus.doc`), `quality/traceability.tsv` notes and this
  changelog. `.openspec.yaml` keeps `skip_specs: true` (no spec delta).
- **Verification.** Static gates and `scripts/run-quality-gates.sh` green;
  affected suites green in COM-free (recorder 3 921 / logging 4 679 /
  canopen core 0 failures / decode 446 + 190 checks + golden) and COM
  (same plus canview all checks); canonical coverage tiers sequentially with
  `-j 64`: `coverage` 213 s, TOTAL 27 088 / 28 003 = 96.7 %, branches 15 340 /
  17 684 = 86.7 %; `coverage-com` 347 s, TOTAL 47 503 / 49 712 = 95.6 %,
  branches 25 529 / 30 267 = 84.3 %; full sequential eight-cell matrix
  `scripts/run-test-matrix.sh -j 64` all eight PASS, zero failures, only
  existing named skips (`can_vcan_smoke`, COM-free
  `nexigen_install_surface_test`), cell wall times 59/147/58/143/94/187/80/182
  s; `graphify update .`; archive; facts refresh twice (second clean);
  `docs/project-overview-rus.doc` regeneration; `--check-change-facts` passed
  for the new archive and every predecessor archive with `expected-facts.tsv`;
  `openspec list` empty; no commit requested, tree left uncommitted.
- **Facts after archive.** 19 modules, 608 headers (555 public + 53 detail),
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 532,
  scenarios 4 374 unchanged; ADRs 83 → **84**, archived changes 367 → **368**.

## Unreleased — specs-and-requirements-closeout

Close the specifications and requirements axis: correct authoritative spec
statements that drifted from their recorded authorities and add a compiler-free
consistency test so the drift cannot return silently (ADR 0084). No production
code, header, CMake target, threshold, ratchet, coverage or scenario-map
change.

- **Spec truth.** `quality/definition-of-done` now names the twelve release-bar
  gates from `cmake/release_bar.py::gates()` in order (Purpose, requirement
  heading/body and `All gates green`; stale ten-gate/`9.5 quality bar` wording
  removed) and bounds the header-to-`.cpp` ratio by the recorded shrink-only
  `header_ratio` ceiling in `quality/build-budget.tsv` with no dated target.
  `app/compile-surface` uses the recorded public-header ceiling 555, closure
  budgets 53/99/76 (facade ≤ 50, measured 38), `json_direct_carriers` 8 and
  `header_closure_over_50` 2. Requirement/scenario headings and counts stay
  unchanged (1 532 / 4 374); main specs and change deltas match exactly.
- **Spec consistency test (ADR 0084).** Added
  `tests/quality/spec_consistency_test.py` (stdlib only, compiler-free,
  `--root` and synthetic-fixture `--self-test`) and CTest
  `nexigen_spec_consistency_test` with the Python-absent exit-77 `Skipped`
  fallback; it compares `quality/definition-of-done`, `app/compile-surface`
  and `quality/public-surface` with `cmake/release_bar.py::gates()`,
  `cmake/header-closure-budget.tsv` and `quality/build-budget.tsv`, naming the
  spec path and authority on mismatch. Added the test to
  `quality/traceability.tsv` rows `quality/definition-of-done` and
  `quality/public-surface`; no scenario annotations, scenario map or ratchet
  rows changed.
- **ADR/docs.** Added `docs/adr/0084-specifications-and-requirements-closeout.md`
  and its `docs/adr/README.md` area/index rows; updated
  `docs/agents/quality-gates.md` (spec consistency test and twelve-gate
  release bar), `docs/agents/architecture-rules.md` refinement log,
  `quality/traceability.tsv` notes and this changelog; refreshed generated
  facts regions and `docs/project-overview-rus.doc` after archive.
- **Verification.** `openspec validate specs-and-requirements-closeout
  --strict`, `openspec validate --specs --strict` (198/0),
  `openspec validate --archived --strict`, `python3
  tests/quality/spec_consistency_test.py` and `--self-test`, CTest
  `nexigen_spec_consistency_test`, `check_architecture_docs.py --root .` and
  `--self-test`, `gen_scenario_map.py --self-test` and `--root . --check`
  (unchanged 1 280 / 4 374 = 29.26 %, 67 gates), `check_traceability.py`
  (198 capabilities bound), `check_ratchet.py`, `check_docs_links.py`,
  `check_vocabulary.py`, `check_complexity.py --threshold 15`,
  `scripts/run-quality-gates.sh`, and `--check-change-facts` over the new and
  predecessor archives.
- **Facts after archive.** 19 modules, 608 headers (555 public + 53 detail),
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 532,
  scenarios 4 374 unchanged; ADRs 82 → **83**, archived changes 366 → **367**.

## Unreleased — scenario-traceability-wave5

Bind the complete scenario sets of four more capabilities with truthful
`@scenario` annotations in existing tests only, raise/add the scenario ratchet
global and module floors (ADR 0083), and sync the active documentation with no
production, CMake, coverage-exclusion, compile-budget or test-cycle-budget
changes.

- **Bindings.** Bound all 210 scenarios of `recorder/raw-storage` (54),
  `hub/http-api` (54), `tracing/tracer-provider` (53) and `app/command-line`
  (49) in existing suites under `tests/recorder/`, `tests/hub/`,
  `tests/tracing/` and `tests/app/` (plus existing test support headers);
  focused deterministic assertions were added where an existing test lacked an
  explicit verifier. No production/header/`src/`/`tools/` implementation,
  CMake target, coverage-exclusion or test-cycle-budget edits. Bounded-evidence
  notes (source/structural checks and the provider `Required` worker seam) are
  recorded in ADR 0083. `quality/scenario-map.tsv` regenerates to **1 280 data
  rows / 1 280 unique annotations** at **1 280 / 4 374 = 29.26 %** (measured
  29.2638 %), residual **3 094** unbound scenarios; all headings unique, 0
  duplicate annotations; existing 1 070 rows preserved.
- **Ratchet (ADR 0083).** Updated only `traceability.scenario` rows in
  `quality/ratchet.tsv` (64 → **67 gates**): global `-` 23.92 → **29.26**,
  `app` 40.82 → **59.17**, added `recorder` **29.67**, `hub` **40.0**, `tracing`
  **19.55**; all other rows and unchanged module rows stay byte-identical.
- **ADR/docs.** Added `docs/adr/0083-scenario-traceability-wave5.md` with
  baseline, capability table, annotation-to-test mapping/evidence, new floors,
  residual 3 094, next candidates, rejected alternatives and verification, plus
  its `docs/adr/README.md` rows; updated
  `docs/agents/quality-gates.md`, `docs/architecture.md`,
  `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md` (+ regenerated `docs/project-overview-rus.doc`
  via `scripts/regenerate-rus-docs.py`), `quality/traceability.tsv` notes and
  this changelog. `.openspec.yaml` keeps `skip_specs: true` (no spec delta).
- **Verification.** `gen_scenario_map.py --self-test` and `--root . --check`
  (1 280 bound, 29.26 %, 67 gates, zero duplicates), `check_ratchet.py --root .`
  (67 gates), `check_traceability.py`, `check_architecture_docs.py`,
  `check_docs_links.py`, `check_vocabulary.py`, `check_complexity.py
  --threshold 15`, `report_test_cycle.py --self-test`,
  `scripts/run-quality-gates.sh`, `openspec validate
  scenario-traceability-wave5 --strict`, affected suites in COM and COM-free
  builds (recorder 2 793 / hub 1 230 / tracing 74 810 COM-free and 74 812 COM /
  app 1 367 checks, all zero failures; hub CLI smoke passed), canonical
  coverage tiers sequentially with `-j 64` (`coverage` 208 s, TOTAL 27 085 /
  28 004 = 96.7 %, branches 15 334 / 17 685 = 86.7 %; `coverage-com` 346 s,
  TOTAL 47 498 / 49 712 = 95.5 %, branches 25 521 / 30 268 = 84.3 %), and the
  full sequential eight-cell matrix with all eight PASS (cell wall times
  65/149/64/145/92/183/70/181 s; only existing named skips `can_vcan_smoke` and
  COM-free `nexigen_install_surface_test`; no logs committed).
- **Facts after archive.** 19 modules, 608 headers (555 public + 53 detail),
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 532,
  scenarios 4 374 unchanged; ADRs 81 → **82**, archived changes 365 → **366**.
  Archive closeout passed `graphify update .`, `openspec archive
  scenario-traceability-wave5 --yes --skip-specs`, map regeneration, generated
  facts refresh (second run clean), `docs/project-overview-rus.doc`
  regeneration, `openspec validate --specs --strict` (198), `openspec validate
  --archived --strict` (366) and `--check-change-facts` over every archive with
  `expected-facts.tsv` after append-only `amendment.md` corrections. No commit
  was requested; the tree remains uncommitted, and the unrelated active
  `specs-and-requirements-closeout` change remains in `openspec list` (its
  expected-facts were rebased to 82/366).

## Unreleased — public-installable-closeout

Close the public/installable surface axis: retire the two accidental public
surface rows, verify the remaining packaging scenarios, and record accepted
residual floors with precise reasons (ADR 0082).

- **Hub/exec decoupling.** `src/hub/http_server.cpp`,
  `src/hub/http_sse_hub.cpp` and `tests/hub/http_sse_hub_test.cpp` use a
  private `chrono::Timestamp::now()` helper instead of
  `exec::monotonic_now_ns`; `include/nexigen/exec/process/sys_helpers.hpp`
  moved to `include/nexigen/exec/detail/sys_helpers.hpp` as a private
  `nexigen_exec_manifest` source (no shim), all `src/exec`, `tests/exec` and
  benchmark includes updated, and both configure-baseline fixtures regenerated
  through `NEXIGEN_CONFIGURE_BASELINE`. Public headers 556 → 555 (detail
  52 → 53, total 608), `quality/build-budget.tsv` `public_headers` 556 → 555,
  `header_ratio` ceiling 1.394 → 1.391, JSON-free list 242 → 241;
  `exec/control/start_report.hpp` joins `cmake/public-surface.tsv` with a
  structural reason.
- **VideoDrain warning hook.** `warn_video_drain` moves out of nested
  `namespace detail` into `nexigen::recorder` (documented `@internal`), with
  the compiled definition and direct test call updated; the public
  `VideoDrain` class, path and behavior are unchanged and its
  `public-surface.tsv` row is removed. Four remaining generic reasons are
  replaced with precise structural reasons.
- **Packaging contract tests.** `tests/packaging/smoke_test.sh` checks
  `bin/nexigen-exec`/`bin/nexigen-hub` install/skip from `NEXIGEN_BUILD_TOOLS`,
  rejects `find_package(nexigen 0.2 CONFIG REQUIRED)` with a version
  diagnostic through `tests/packaging/version_check`, checks the required
  public header modules and links/runs `nexigen_consumer` in both modes. Added
  stdlib configure-only `tests/packaging/packaging_contract_test.py` (CTest
  `nexigen_packaging_tests`) proving tools ON/OFF install rules and targets;
  ten packaging scenarios are annotated and `cmake/gen_scenario_map.py`
  accepts top-level capabilities. Scenario map 1 060 → 1 070 / 4 374 =
  24.46 % (floor 23.92 unchanged, residual 3 304).
- **Specs/docs/records.** `quality/public-surface` MODIFIED delta removes the
  stale dated 1.4 ratio target; added ADR 0082 and its ADR index row; updated
  quality-gates/architecture-rules active values and accepted residual floors
  (12 public-surface rows, 10 definitions-support rows, 11 namespace
  exceptions, 2 closure > 50); current-state docs, generated facts and the
  Russian `.doc` refreshed.
- **Verification.** Strict spec/change/archive validation, static gates,
  packaging tests, targeted exec/hub/recorder/quality tests, full sequential
  eight-cell matrix and both coverage tiers (all with `-j 64`, never in
  parallel); after archive: 19 modules, 608 headers (555 + 53), `source_cpp`
  249, CLI tools 20, capabilities 198, requirements 1 532, scenarios 4 374,
  ADRs 81, archived changes 365.

## Unreleased — docs-truth-and-adr-index

Align active documentation with current facts, add a checked ADR index, and
normalize OpenSpec specs to pass strict validation (ADR 0081).

- **Docs truth.** Updated `docs/project-overview-rus.md`,
  `docs/project-brief.md`, `docs/project-overview.md`, `docs/architecture.md`
  and `docs/agents/quality-gates.md` to current generated facts, residual
  floors and scenario numbers (1 060 / 4 374 = 24.23 %), removing duplicated
  wave-by-wave history in favour of ADR links; linked
  `docs/adr/README.md` from domain/gate docs.
- **ADR index.** Added `docs/adr/README.md` (current decisions by area and
  all-ADR table); `cmake/check_architecture_docs.py` now counts only
  `NNNN-*.md` ADRs and checks index completeness, duplicates, stale/unknown
  entries and all relative README links.
- **Spec normalization and gate.** Shortened 93 requirement bodies to ≤500
  characters and authored 12 placeholder `## Purpose` sections without
  changing requirement/scenario headings, counts or obligations; added
  `check_spec_hygiene` plus self-tests and three
  `quality/architecture-facts` scenario tests; CI runs
  `openspec validate --specs --strict`.
- **Verification.** Strict spec/change/archive validation, static gates,
  targeted Python quality tests and scenario-map regeneration pass; no
  production code, CMake target, threshold, ratchet or coverage change.

## Unreleased — compile-surface-wave6

Convert the two CAN bridge headers to declaration surfaces over compiled
`Impl` state, lower `header_closure_over_50` 4 → 2, refresh the 49-header
header-cost baseline and docs (ADR 0079); no public API/behavior change.

- **CAN bridge refactor.** `include/nexigen/hw/can/com/can_receiver.hpp` and
  `can_transmitter.hpp` keep only public declarations (constructor, lifecycle,
  enqueue/on_message, counters, `to_string`, free helper and formatter) plus
  out-of-line destructors/`submitted()`; `CanReceiver::Impl` /
  `CanTransmitter::Impl` in existing
  `src/hw/can/com/{can_receiver,can_transmitter}.cpp` own channels, rings,
  trackers, schema announcers, `TrackingSink`, workers, atomics and all
  validation/publish/submit logic. Signatures, noexcept, diagnostics/formatter
  text, queue/ring capacities, retry/accounting/status timing and threading are
  unchanged; construction adds one cold `Impl` allocation, hot paths remain
  allocation-free/lock-free.
- **Closures/budgets.** Measured closures 55 → 43 (`can_receiver.hpp`) and
  53 → 43 (`can_transmitter.hpp`); `cmake/header-closure-budget.tsv` 40 → 42
  rows; `quality/build-budget.tsv` `header_closure_over_50` lowered 4/4/ADR
  0075 → `2 2 - 0079-compile-surface-wave6.md` (all other rows including
  `incremental_p95_ms` 669.3 unchanged).
- **Header-cost.** `cmake/header-cost-sample.txt` 47 → 49 (append both CAN
  headers); `quality/header-cost.tsv` regenerated 2026-12-22 with protocol v1
  `--runs 5 --warmup 1` on `build-release-com` (49 headers, 294 compiles,
  2 min 35 s): max median 1 313.1 ms, max p95/max 1 319.2 ms, spread
  1.2 %–18.2 %, worst 18.2 % (`metrics/instrument_helpers.hpp`); CAN rows
  734.1 ms/17.5 % and 729.3 ms/15.7 %; controls drifted −2.48…+2.14 % but the
  spread tail is inconclusive for timing proof under ADR 0060 (a re-run had
  24.3 % worst spread), deterministic closures decide.
- **Docs/records.** Added `docs/adr/0079-compile-surface-wave6.md`; updated
  `quality/traceability.tsv`, `docs/agents/{architecture-rules,quality-gates}.md`,
  project docs/compile-surface summaries and Russian `.doc`; 31 predecessor
  archives amended for the new facts.
- **Verification.** Targeted CAN/quality/install/configure-equivalence tests,
  packaging smoke in both COM modes, static gates, `validate.sh --tier ci -j 64`,
  both coverage tiers and full sequential eight-cell matrix all pass; after
  archive: facts requirements 1 531, scenarios 4 371, ADRs 78 → 79, archived
  changes 362 → 363, headers 608 (556+52), `header_closure_over_50` 2/2,
  closure registry 42, header-cost sample 49.

## Unreleased — compile-measurement-calibration

Repair the fixed compile-measurement inputs, add a compiler-free calibration
test/spec requirement, and record fresh header-cost and incremental-p95
baselines (ADR 0078); deterministic graph metrics remain authoritative.

- **Samples/check.** `cmake/measure_build_budget.py` `SAMPLE` now lists five
  existing TUs (`src/exec/control/execution_dependency.cpp`,
  `src/chrono/adjtimex_status.cpp`, `src/core/log_level_json.cpp`,
  `src/metrics/prometheus_render.cpp`, `src/hub/discovery.cpp`); partial
  build-tree warning/skip and report-only semantics are unchanged. Added
  stdlib-only `tests/quality/measurement_calibration_test.py` with the three
  `quality/header-cost` scenario annotations and CTest
  `nexigen_measurement_calibration_test` (+ Python-absent skip), checking the
  five paths, header-cost sample/artifact match (47 rows, protocol v1, nine
  columns, runs/timings/dates) and compiler-free execution.
- **Recalibration.** `quality/header-cost.tsv` regenerated on
  `build-release-com --runs 5 --warmup 1` (2026-12-22, 47 headers, 282
  compiles, 2 min 27 s): max median 1 305.0 ms, max p95/max 1 328.6 ms
  (`app/detail/application_impl_definitions.hpp`), spread range 1.4 %–17.1 %,
  worst spread 17.1 % (`chrono/timestamp.hpp`); 46 headers drifted
  −9.2 %…−1.0 % while `synchro/sync_generator.hpp` moved +47.0 % because ADR
  0075 added its includes after the old artifact (old-artifact comparison
  recorded inconclusive under ADR 0060; fresh 47-row artifact is the wave-6
  baseline). `quality/build-budget.tsv` report-only `incremental_p95_ms`
  refreshed 727.0 → 669.3 ms (all five TUs, 25 samples, spreads 1.0–3.6 %,
  `build-tidy --samples 5 --warmup 1`, 12.6 s); enforced rows unchanged.
- **Records/docs.** Added `quality/header-cost` spec delta (one requirement,
  three scenarios), `docs/adr/0078-compile-measurement-calibration.md`,
  updated `quality/traceability.tsv`, `docs/agents/{quality-gates,architecture-rules}.md`,
  generated facts regions and Russian `.doc` after archive; 29 predecessor
  archives amended for the new facts.
- **Verification.** Compiler-free calibration/self-tests, static gates,
  `validate.sh --tier ci --j 64`, canonical coverage tiers and full sequential
  eight-cell matrix pass; all 8 cells 100 % tests, existing named skips only.
  After archive (on top of archived `test-cycle-critical-path`): requirements
  1 530 → 1 531, scenarios 4 368 → 4 371, ADRs 77 → 78, archived changes
  361 → 362; scenario map 1 057 / 4 371 = 24.18 % bound (floor 23.92,
  residual 3 314).

## Unreleased — test-cycle-critical-path

Reduce the change/test cycle without touching production code, tests,
assertions, timeouts or gates: reserve CTest `RUN_SERIAL` for the nine
timing/latency/affinity tests, make the static gate runner bounded-parallel and
deterministic, trim the architecture-facts integration fixture and drop the
incompatible clang-tidy pass from `validate.sh --tier ci`.

- **Scheduling.** Added `cmake/TestScheduling.cmake` (`nexigen_test_exclusive`
  / `nexigen_test_mutual_exclusion`) and `quality/run-serial-allowlist.tsv`
  (9 tests); replaced 27 direct `RUN_SERIAL TRUE` assignments in tests, tools
  and examples so heavy e2e/example tests overlap unrelated tests with
  `RESOURCE_LOCK` only. Added compiler-free `cmake/check_test_scheduling.py`
  (+ selftest `tests/quality/test_scheduling_policy_test.py`) to reject raw
  `RUN_SERIAL`, unlisted/stale exclusive tests and missing reasons. CAN bridge
  and CAN tool-common tests joined the heavy lock after fixed-service collision
  audit; example lock removal was attempted and reverted (shared COM/virtual-CAN
  resources). Debug CTest 107.5 → 58.6 s non-COM, 190.5 → 140.4 s COM.
- **Static gate runner.** Added `cmake/quality_gate_runner.py` with bounded
  workers (`min(4, CPU count)`, `NEXIGEN_GATE_JOBS`/`--jobs`), deterministic
  manifest-order output, first-failure verdict and `check_architecture_docs`
  /`check_test_scheduling` first; `scripts/run-quality-gates.sh` delegates to it
  (11.6 → 3.07 s) and `validate.sh` moves `architecture_docs` first.
  `cmake/gen_scenario_map.py` validates active-change delta scenarios
  provisionally (not counted until archive) so annotations can be bound before
  merge. Added `tests/quality/quality_gate_runner_test.py` and updated
  `json_free_gate_test.py` wiring assertion.
- **Integration fixture and ci tier.** `architecture_facts_integration_test.py`
  drops unused git setup and copies neither `.venv-tidy` nor `.cache`
  (47–50 → 12.5–13.1 s). `validate.sh --tier ci` no longer runs PATH
  clang-tidy 21 on the GCC PCH (35 s / 64 false errors); `--tier tidy` stays the
  pinned `check_tidy.py` + `build-tidy` entrypoint. Extended
  `validate_script_test.py` with both contracts. CI tier 551 → 277 s.
- **Budgets/docs.** `quality/test-cycle-budget.tsv` tightened from the final
  matrix/coverage remeasure (matrix ceilings 68/166/67/163/98/203/80/195;
  coverage 208/327; report-only rule unchanged, ADR 0080);
  `quality/traceability.tsv`, `docs/agents/{quality-gates,architecture-rules}.md`,
  project docs/generated facts regions and ADR 0080 updated; 29 archived
  expected-facts amendments record `adrs: 77`.
- **Verification.** Static gates green (3.07 s), quality/unit tests green,
  `validate.sh --tier ci --j 64` green (277 s), canonical coverage tiers green
  (`coverage` CTest 180.34 s step 201 s; `coverage-com` CTest 283.96 s step
  357 s), full sequential eight-cell matrix all PASS (wall 59/144/58/141/85/
  176/69/169 = 901 s, −38.3 % from 1 460 s; 141/248 tests per COM mode,
  existing named skips only). No production `include/`/`src/`/`tools/`/`
  examples/*.cpp` changes.

## Unreleased — public-surface-and-definitions-shrink

Shrink `cmake/public-surface.tsv` 28 → 13 rows and installed public headers
567 → 556, shrink `cmake/definitions-support.tsv` 12 → 10 rows (3 `both`,
7 `com_only`), and lower the public-header, header-ratio and application
closure budgets. Public API behavior, wire formats, module ranks and link
targets are unchanged.

- **Public surface (15 rows removed, 11 public headers removed).** Moved
  `app/bootstrap_diagnostics.hpp` to `src/app/` and `app/embedded_time_base.hpp`
  to `app/detail/`; merged `sigpipe_guard.hpp` into
  `app/detail/application_impl_definitions.hpp`; merged logging JSON/rotation
  helpers into `logging/file_sink.hpp` and `log_service_shape.hpp` into
  `logging/iceoryx2_logger.hpp`; merged metrics JSON writer into
  `metrics/json_file_metric_sink.hpp` (with private scratch constant) and
  change-detection flag into `metrics/thread_slot.hpp`; merged tracing FNV-1a
  and JSON scratch constant into `tracing/span_record.hpp`; merged
  `synchro/sync_clock.hpp` into `synchro/sync_faults.hpp`; removed nested
  `namespace detail` misclassifications in `core/integrity/{crc32c,crc64,digest_compare}.hpp`
  and `com/e2e/e2e_codec.hpp` (CRC tables became private static members).
  Thirteen dated rows remain.
- **Definitions support (12 → 10 rows).** Merged
  `app/detail/application_impl.hpp` and `app/detail/application_supervision.hpp`
  into `app/detail/application_impl_state.hpp`; the six `app/detail/` support
  headers remain (`application_impl_definitions`, `application_impl_state`,
  `application_instruments_definitions`, `telemetry_core_impl`,
  `policies_impl`, `iceoryx2_policy_impl`). `ApplicationImpl<Policy>`,
  `ApplicationImplState<Policy>` and `ApplicationSupervision` stay in
  `nexigen::app::detail`.
- **Budgets and tooling.** `quality/build-budget.tsv` lowers `public_headers`
  567 → 556 and `header_ratio` 1.422 → 1.394; `cmake/header-closure-budget.tsv`
  removes the two deleted rows and lowers state/definitions/instruments to
  53/99/76; `cmake/header-cost-sample.txt` and `quality/header-cost.tsv` drop
  the two deleted samples (49 → 47). Per-module CMake file sets, both configure
  fixtures and `tests/quality/definitions_support_test.py` were updated. No new
  baseline, exception, coverage exclusion, requirement, scenario, `.cpp`,
  module, rank or link target was added.
- **Specs, ADR and docs.** Three MODIFIED requirements
  (`app/compile-surface`, `packaging`, `metrics/metric-provider`), new
  `docs/adr/0077-public-surface-and-definitions-shrink.md`, architecture rules
  and quality-gates, architecture/brief/overview facts, glossaries,
  observability/metrics fragments and TODO paths updated.
- **Verification.** Static gates, affected unit suites, configure equivalence
  in COM and COM-free trees, packaging smoke/install surface, canonical
  coverage tiers and full sequential eight-cell `scripts/run-test-matrix.sh -j
  64` pass. After archive: 19 modules, 608 headers (556 public + 52 detail),
  249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 527 requirements,
  4 360 scenarios, 76 ADRs and 360 archived changes.

## Unreleased — layering-review-rules-gate

Mechanize reviewed layering rules 2.5 (library entry points), 2.8 (sibling
daemon names) and 3.4 (bare top-level `detail` namespaces) with a new
fail-closed static gate; tooling, spec, tests, ADR and docs only.

- **Gate.** Added `cmake/check_layering_review_rules.py` with `--root`,
  `--layering` and `--self-test`: no exception baseline, comment/literal
  masking preserving line numbers, complete 20-entry `DAEMON_MODULES` map
  cross-checked against `check_layering.TOOL_MODULES` for the 11 shared
  entries, own-daemon allowance, and exit 0/1/2 semantics. It reports
  `layering-review-rules: ok (875 file(s), 3 rule(s) checked)` on the clean
  tree.
- **Tests and wiring.** Added `--self-test` fixtures and
  `tests/quality/layering_review_rules_gate_test.py` binding the four new
  `quality/module-layering` scenarios truthfully; wired the gate into
  `scripts/run-quality-gates.sh`, `scripts/validate.sh`,
  `tests/quality/validate_script_test.py`, `.github/workflows/ci.yml` and CTest
  (`nexigen_layering_review_rules_gate` and
  `nexigen_layering_review_rules_gate_selftest`, with exit-77 Python-absent
  fallback). Updated `quality/traceability.tsv`.
- **Spec, ADR and docs.** Added the `quality/module-layering` spec delta
  (requirement `Reviewed layering rules have mechanical gates`, four scenarios;
  requirements 1 526 → 1 527, scenarios 4 356 → 4 360 on archive),
  `docs/adr/0076-layering-review-rules-gate.md`, architecture-rule status
  updates (2.5 partial, 2.8, 3.4, 5.2 note, 5.3/7.4/2.12 partial existing-gate
  coverage) and refinement log, `docs/agents/quality-gates.md` gate-table row
  and `Layering review rules` section, and scenario-binding numbers
  1 046 / 4 360 = 23.99 % (floor 23.92 unchanged, residual 3 314, wave 4
  history retained).
- **Verification.** `layering-review-rules-gate` static gates, new quality
  tests, `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier ci --j 64`
  and the full sequential eight-cell `scripts/run-test-matrix.sh -j 64` passed
  with no budget, floor, exclusion, production header, `.cpp`, module, rank or
  target changes; after archive, facts are 19 modules, 620 headers (567 public
  + 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198, requirements
  1 527, scenarios 4 360, ADRs 75 and archived changes 359.

## Unreleased — shrink-module-namespace-exceptions

Replace 14 reviewed cross-module namespace forward declarations with existing
owning-module headers and shrink `cmake/module-namespace-exceptions.tsv` from
25 to 11 rows; no public header, public API, module rank, link target or
public facade closure budget changes.

- **Namespace exceptions removed (14).** `app/application.hpp` now includes
  `metrics/meter.hpp` and `tracing/tracer.hpp` (closure 23 → 38, budget 50);
  `app/application_ports.hpp` includes `com/event/i_event_consumer.hpp`
  (0 → 10); `app/telemetry_layout.hpp` includes metrics/tracing settings
  headers (6 → 19); `canopen/observability/detail/runtime_metrics.hpp` includes
  `metrics/meter.hpp` (31 → 33); `synchro/sync_consumer.hpp`,
  `sync_generator.hpp` and `sync_runner.hpp` include `com/pubsub/node.hpp` and
  `metrics/meter.hpp` (34/28/36 → 42/38/44, budget 50 each);
  `hw/can/com/can_receiver.hpp` and `can_transmitter.hpp` include
  `com/event/event_producer.hpp` (48/40 → 55/53). `com/pubsub/node.hpp` gains
  the module-local `com::EventConsumerSet` forward declaration so
  `sync_runner.hpp` drops its `nexigen::com` block without including the event
  transport templates. The 11 retained rows keep their reasons:
  `app/application.hpp` com; `app/telemetry_identity.hpp` logging/metrics/
  tracing; `app/app_settings.hpp` tracing; `app/telemetry_core.hpp`
  chrono/logging/metrics/tracing; `core/serialization_mandate.hpp` `nexigen`;
  and `metrics/metric_provider.hpp` runtime.
- **Budget updates.** Six dependent `cmake/header-closure-budget.tsv` rows
  move to measured closures: `app/detail/application_impl.hpp` 26 → 39,
  `app/detail/application_impl_definitions.hpp` 98 → 102,
  `app/detail/application_impl_state.hpp` 36 → 55, and
  `synchro/detail/sync_{generator,consumer,runner}_impl.hpp`
  87/76/85 → 88/77/86. `quality/build-budget.tsv` records
  `header_closure_over_50` 2 → 4 with ADR 0075 as its decision reference
  (`hw/can/com/can_receiver.hpp` 55 and `can_transmitter.hpp` 53 join
  `app/application_events.hpp` 70 and `logging/iceoryx2_logger.hpp` 64). No
  new budget rows and no public facade budget raises.
- **Records.** Added `docs/adr/0075-shrink-module-namespace-exceptions.md`
  (Accepted, 2026-12-21), updated `docs/agents/architecture-rules.md`
  Refinement log and `docs/agents/quality-gates.md` module-namespace and
  closure/build-budget sections. No spec delta (`skip_specs: true`).
- **Verification.** Static gates pass with `check_module_namespace.py`
  reporting `ok (11 exception(s))`, `check_header_closure.py` green with the
  42 budgeted rows (including the six updated rows), and
  `check_build_budget.py` green with the ADR 0075-backed
  `header_closure_over_50` 4/4 row. Targeted COM-free (`build-verify`) and COM
  (`build-release-com`) compile-surface/header probes and suites passed (app
  compile surface and policy probes, synchro declaration/support/negative-link
  probes, hw CAN and canopen observability suites, packaging/install-surface
  test; canview tests passed in the COM coverage tree). Canonical coverage
  tiers ran sequentially with `-j 64`: `coverage` 220 s (tests 179.70 s;
  27 077 / 27 999 = 96.7 % lines, 15 325 / 17 681 = 86.7 % branches; 50/50
  tests), `coverage-com` 365 s (tests 283.42 s; 47 452 / 49 669 = 95.5 % lines,
  25 502 / 30 234 = 84.3 % branches; 156/156 tests including
  `nexigen_canview_tests` and the other 10 canview tests). The full sequential
  eight-cell `scripts/run-test-matrix.sh -j 64` passed with zero failures:
  each COM-free cell ran 133 passed / 2 named skipped of 135 total and each COM
  cell ran 241 passed / 1 named skipped of 242 total (`can_vcan_smoke` in every
  cell and `nexigen_install_surface_test` in the COM-free cells), with wall times
  debug-nocom 103 s, debug-com 201 s, release-nocom 113 s, release-com 207 s,
  tsan-nocom 145 s, tsan-com 255 s, asan-nocom 125 s, asan-com 232 s.
  Report-only `report_test_cycle.py --root .` warned on the eight matrix cell
  wall times with exit status 0 and no budgets tightened. After archive, facts
  stay at modules 19, headers 620 (567 public + 53 detail), `source_cpp` 249,
  CLI tools 20, capabilities 198, requirements 1 526 and scenarios 4 356;
  ADRs 73 → 74 and archived changes 357 → 358, with append-only predecessor
  `amendment.md` fact corrections in the same commit; all 27 archives pass
  `--check-change-facts` and `openspec validate --archived --strict` passes
  358 / 0.

## Unreleased — canview-default-timebase

Align canview default timebase behavior with the existing `hw/can/viewer`
specification without changing specs, scenario counts or ratchet gates.

- **Default heatmap axis and shared-mode flow.** `HeatmapWindow` now defaults
  its `axis_` member and `init()` reset to `HeatmapAxis::HardwareLanes`; added
  `default_heatmap_axis(bool)` returning `SharedHardware` only when shared
  timebase is enabled. `ui/canview_core.cpp::initialize()` applies
  `config.shared_timebase` after `state.heatmap.init(...)`, and
  `ui/canview_views_ui.cpp::rebuild_heatmap()` passes `state.heatmap.axis()` to
  `rebuild(...)` so the default and explicit axis selector persist (replacing
  the hardcoded `SharedHardware`).
- **Model-level divergence seam.** Added pure
  `TimeContext::shared_timebase_diverges(threshold_ns = 1'000'000'000ULL)`
  (strict `>`, at least two started channels) in
  `model/time_presenter.hpp/.cpp`; `ui/canview_trace_ui.cpp::check_shared_timebase()`
  calls it while keeping the shared-mode guard, warning flag and status text,
  and the duplicate GUI-only threshold helper is removed. The warning does not
  clear `assume_shared_timebase` or disable shared mode.
- **Headless test strengthening.** Updated existing
  `tools/nexigen-canview/tests/time_test.cpp` and `heatmap_test.cpp` only:
  `Default mode` checks default/`init()` `HardwareLanes` and the
  `default_heatmap_axis(false/true)` mapping; `Divergent clocks warning` checks
  the model condition (diverged, strict threshold boundary, single channel,
  below threshold) and that shared mode stays enabled; heatmap tests assert the
  default axis and `set_axis(SharedHardware)` preservation through rebuild.
  No new test files/targets; no sleeps/retries.
- **Records.** Added `docs/adr/0074-canview-default-timebase.md` (Accepted,
  2026-12-21) and an append-only follow-up note to ADR 0072 resolving only its
  `hw/can/viewer#Default mode` and `Divergent clocks warning` bounded-evidence
  caveats, leaving the logging/exec caveats and historical text intact.
  `quality/scenario-map.tsv` regenerated for line shifts only: 1 042 data rows
  / 1 042 unique annotations, 1 042 / 4 356 = 23.92 %, 0 duplicate headings,
  64 ratchet gates unchanged.
- **Verification.** Static gates
  (`openspec validate canview-default-timebase --strict`,
  `gen_scenario_map.py --self-test/--check`, `check_ratchet.py`,
  `check_traceability.py`, `check_architecture_docs.py`, `check_docs_links.py`,
  `check_vocabulary.py`, `check_complexity.py --threshold 15`,
  `scripts/run-quality-gates.sh`, `report_test_cycle.py --self-test`),
  `nexigen_canview_tests` in a canview/viewers tree, canonical coverage tiers
  sequentially with `-j 64` and the full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64` passed with only existing named skips and
  no budget/floor/exclusion changes. Coverage: `coverage` 207 s (report
  179.70 s ≤ 192 s; 27 075 / 27 999 = 96.7 % lines, 15 324 / 17 681 = 86.7 %
  branches), `coverage-com` 341 s (report 282.30 s ≤ 309 s; 47 451 / 49 669 =
  95.5 % lines, 25 497 / 30 234 = 84.3 % branches; canview 3 729 / 4 094 =
  91.1 % lines, 1 902 / 2 455 = 77.5 % branches). Matrix wall times:
  debug-nocom 102 s, debug-com 184 s, release-nocom 101 s, release-com 180 s,
  tsan-nocom 128 s, tsan-com 214 s, asan-nocom 113 s, asan-com 210 s;
  report-only `report_test_cycle.py --root .` warns only for debug-nocom
  (102 s > 101 s budget) and no budgets were tightened. After archive,
  `openspec validate --archived --strict` passes 357 / 0 and all 26 archives
  with `expected-facts.tsv` pass `--check-change-facts`.
- **Facts after archive.** Modules 19, headers 620 (567 public + 53 detail),
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 526 and
  scenarios 4 356 unchanged; ADRs 72 → 73; archived changes 356 → 357.
  Predecessor archives with stale `adrs`/`archived_changes` after-values
  receive append-only `amendment.md` corrections in the same commit.

## Unreleased — logging-latency-gate-25ns

Record the 25 ns strict logging latency gate as an explicit decision (ADR 0073)
and synchronize the normative spec and active documentation; no production,
test behavior, ratchet, coverage-exclusion, compile-budget or test-cycle-budget
changes.

- **Decision and spec delta.** Added
  `docs/adr/0073-logging-latency-gate-25ns.md` (Accepted, 2026-12-21)
  recording the 25 ns strict gate for accepted enqueue and metered+anti-spam
  paths, the host frequency-step noise rationale, the dedicated-hardware
  boundary (shared CI runners keep `NEXIGEN_STRICT_LATENCY_TESTS=OFF`),
  unchanged filtered ceilings (3 ns / 2 ns), unchanged tracing/diagnostics
  20 ns gates and rejected alternatives. Modified the
  `logging/log-record` requirement `Hot-path latency budget` and its
  `Release benchmark proves the bound` scenario from ≤ 20 ns to ≤ 25 ns
  (requirement/scenario counts unchanged); kept `Budget excludes background
  work` and historical ADR 0061 unchanged.
- **Documentation and comments.** Updated `README.md`,
  `docs/articles/logging.md`, `docs/articles/platform.md`,
  `docs/project-analysis.md`, `docs/agents/quality-gates.md`, the logging
  comment in `tests/CMakeLists.txt`, the comment in
  `tests/logging/latency_test.cpp` and this changelog to the 25 ns gate and
  ADR 0073. `kAcceptedGateNs = 25.0` and all assertions remain as committed
  in `8e118f0d`.
- **Facts after archive.** Requirements 1 526 and scenarios 4 356 unchanged;
  ADRs 71 → 72; archived changes 355 → 356. All affected predecessor archives
  receive append-only `adrs: 72` / `archived_changes: 356` amendments.

## Unreleased — scenario-traceability-wave4

Bind the complete scenario sets of four more capabilities with truthful
`@scenario` annotations in existing tests only, extend the scenario-map scanner
to tool-local `tools/*/tests/`, and raise/add the scenario ratchet global and
module floors (ADR 0072), with no production, header, `src/`, tool
implementation, CMake or spec-delta changes.

- **Bindings.** Bound all 266 scenarios of `hw/can/viewer` (96),
  `logging/multi-producer` (58), `chrono/time-base` (57) and `exec/logging`
  (55) in existing `tools/nexigen-canview/tests/`, `tests/logging/`,
  `tests/chrono/` and `tests/exec/` suites, adding focused deterministic
  tests/assertions where existing suites lacked an explicit verifier.
  Bounded-evidence caveats (canview default heatmap axis/UI warning, logging
  steady-state instruction/seam checks, exec forced-stop record) are recorded
  in ADR 0072. `quality/scenario-map.tsv` regenerates to **1 042 data rows /
  1 042 unique annotations** at **1 042 / 4 356 = 23.92 %** (measured
  23.9210 %), residual **3 314** unbound scenarios; all headings unique,
  0 duplicate annotations, source paths under `tests/` or `tools/*/tests/`,
  existing 776 pair/source bindings preserved (line shifts only).
- **Tool-local scanner.** `cmake/gen_scenario_map.py` scans both `tests/**` and
  tool-local `tools/*/tests/**` with the same suffix set, validation,
  duplicate-heading rules, `test_id` and TSV schema; `--self-test` adds a
  synthetic `tools/nexigen-demo/tests/demo_test.cpp` fixture proving tool-local
  source recording. `docs/agents/quality-gates.md` states the expanded roots;
  `quality/traceability.tsv` `hw/can/viewer` and `hw/can/viewer-session` rows
  include `nexigen_canview_tests`.
- **Ratchet (ADR 0072).** Updated only `traceability.scenario` rows in
  `quality/ratchet.tsv` (63 → 64 gates): global `-` 17.72 → **23.92**, `hw`
  7.29 → **33.24**, `logging` 15.61 → **30.22**, added `chrono` **24.46**,
  `exec` 49.45 → **61.43** (target 100.0 dated 2027-03-31, ADR 0072); kept
  `app` 40.82, `com` 68.02, `metrics` 23.68, `core` 8.63, `canopen` 8.10 and
  `synchro` 100.0 rows byte-identical.
- **Docs and evidence.** Added
  `docs/adr/0072-scenario-traceability-wave4.md` with baseline, capability
  table, exact annotation-to-test mapping/evidence, tool-local scanner
  decision, bounded-evidence notes, ratchet rows, residual 3 314 and next-wave
  candidates; updated `docs/agents/quality-gates.md`, `docs/architecture.md`,
  `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md` (+ regenerated paired `.doc`),
  `quality/traceability.tsv` `quality/definition-of-done` note and this
  changelog. No spec delta (`.openspec.yaml` keeps `skip_specs: true`).
- **Verification.** `gen_scenario_map.py --self-test/--check` (1 042 bound,
  all 64 ratchet gates within floors), `check_ratchet.py --root .` (64 gates),
  `check_traceability.py`, `check_docs_links.py`, `check_vocabulary.py`,
  `check_complexity.py --threshold 15`, `scripts/run-quality-gates.sh`,
  `report_test_cycle.py --self-test`, `openspec validate
  scenario-traceability-wave4 --strict` before archive and archived validation
  (355 passed / 0 failed), affected suites in COM (`build-release-com`) and
  COM-free (`build-verify`) builds plus all 19 `nexigen_canview_*` tests in
  `build-canview`. Canonical coverage tiers sequentially with `-j 64` were
  green with floors/exclusions unchanged: `coverage` 212 s (report 179.98 s /
  192 s budget; total 27 077 / 27 999 = 96.7 %, branches 15 327 / 17 681 =
  86.7 %), `coverage-com` 372 s (report 282.23 s / 309 s budget). Full
  sequential eight-cell `scripts/run-test-matrix.sh -j 64`: all eight PASS,
  zero failures, only existing named skips (`can_vcan_smoke`;
  `nexigen_install_surface_test` in COM-free cells): debug-nocom 103 s,
  debug-com 183 s, release-nocom 101 s, release-com 180 s, tsan-nocom 128 s,
  tsan-com 213 s, asan-nocom 121 s, asan-com 215 s; report-only
  `report_test_cycle.py --root .` warns only for debug-nocom (103 s > 101 s
  budget) and asan-nocom (121 s > 114 s), no budgets tightened. `graphify
  update .`; archive facts verified with `expected-facts.tsv` and append-only
  `amendment.md` updates across all 23 predecessor archives; no generated
  logs/reports committed.

## Unreleased — enforce-archived-facts

Enforce archived change `expected-facts.tsv` in the normal architecture-docs
static gate (ADR 0071), keeping amendment validation shared, legacy archives
accepted and `--write` fail-closed.

- **Gate enforcement.** `cmake/check_architecture_docs.py` adds
  `check_archived_changes(root, facts)` scanning directories directly under
  `openspec/changes/archive/` and validating every present
  `expected-facts.tsv` strictly (archive-relative path and row/key on parse
  errors), accepting matching `after` values or a valid append-only
  `amendment.md` (`Date:`, `Status:`, structured fact lines and exact
  reference), and failing closed naming archive path, expected/actual facts
  and `amendment.md` reason. `run()` checks active and archived changes
  together; `--write` refuses to rewrite any facts region while either has
  errors, and `--check-change-facts <dir>` keeps its read-only
  selected-change contract. Legacy archives without `expected-facts.tsv` remain
  accepted; the shared runner/hooks/CTest/`scripts/validate.sh` all invoke the
  same default gate and need no new step.
- **Docs and tests.** Added ADR 0071, updated the archive-facts and
  architecture-parity documentation in `docs/agents/quality-gates.md`,
  `quality/traceability.tsv` and the `scripts/run-quality-gates.sh` header
  comment. Extended `check_architecture_docs.py --self-test`,
  `tests/quality/architecture_docs_gate_test.py` and
  `tests/quality/architecture_facts_integration_test.py` for stale archives,
  valid amendments, malformed archived facts, `--write` refusal and shared
  runner/CTest entrypoint failure and recovery. Extended the scenario-map
  scanner to accept `# @scenario` annotations in Python tests and bound the
  five new `quality/architecture-facts` scenarios to the new gate tests so the
  global scenario-binding share stays above its locked floor without touching
  any ratchet threshold.

## Unreleased — mutation-wave1

Add deterministic behavior-asserting tests in existing suites only, re-measure
the three mutation modules with pinned Mull 18 and the serialized no-cache
two-run protocol, and raise the three `mutation.score` ratchet floors
(ADR 0070); no production/header/source/tool/CMake/spec edits, new test targets,
suppressions, fixed sleeps, retries or budget/exclusion changes.

- **Fresh baseline and clusters.** Re-measured `HEAD e1c9f3b` with the honest
  protocol before test edits: `core 135/159 = 84.9`, `chrono 185/304 = 60.9`,
  `com 188/304 = 61.8` (borrowed 179 / 194 / 127). The fresh report corrected
  stale paths and ownership after decomposition; clusters were time-base
  serialization/event-system/sink/monitor/tracker/serialization edges rather
  than the stale 2026-12-10 list.
- **Behavior tests (existing suites only).** Added deterministic edge/boundary
  contracts in `tests/core/core_test.cpp` (`integrity_wave1`,
  `settings_vocabulary_wave1`, `sink_io_wave1` with deterministic EINTR/partial
  pipe handshakes), `tests/chrono/chrono_test.cpp` (time-base
  serialization/block/snapshot, monitor, provider meter/offset, fd-0 sinks and
  history writer, service flags/civil dates/config, stamp re-anchor) and
  `tests/com/com_failures_test.cpp` + `tests/com/com_test_main.cpp` (event
  options/try_wait, pub/sub options, transport header, sequence cursor,
  moves/raw/method, event header/sequence tracker/consumer meters/time source,
  E2E counters/video config, variable options/equal delivery). Each test
  asserts a documented observable behavior contract; no production hooks,
  mutant constants, sleeps, retries, quarantine or suppression.
- **Final measurement and floors.** Serialized no-cache two-run final:
  `core 144/159 = 90.6` (11 survived, 4 timeout, 2.5 %), `chrono 259/304 =
  85.2` (44 survived, 1 timeout, 0.3 %), `com 263/304 = 86.5` (40 survived,
  1 timeout, 0.3 %); borrowed 179 / 194 / 127. Updated only the three
  `mutation.score` rows in `quality/ratchet.tsv` to `core 90.0 / chrono 80.0 /
  com 80.0` (`target_date = "-"`, ADR `0070-mutation-wave1.md`), keeping every
  other row byte-identical; `quality/mutation.tsv` and
  `quality/mutation-survivors.tsv` regenerated from the run.
- **Docs and evidence.** Added `docs/adr/0070-mutation-wave1.md` (baseline,
  clusters, test/assertion mapping, final scores, floors, residuals, rejected
  alternatives and verification); updated the mutation section of
  `docs/agents/quality-gates.md` and the active mutation score/floor row in
  `docs/project-overview-rus.md` (+ regenerated `.doc`). No spec delta
  (`skip_specs: true`): existing `quality/definition-of-done` already covers
  the floors. Verification: static gates, affected COM/COM-free suites,
  sequential coverage tiers with `-j 64`, full sequential eight-cell test
  matrix with `-j 64`, and `graphify update .`/archive fact checks.

## Unreleased — tidy-critical-burndown

Fix the five high-signal clang-tidy families selected by the change into the
existing baseline and regenerate the baseline with the pinned analyzer; no
public API, documented behavior, pin, check, scope, deadline or budget
changes, and no suppressions.

- **Selected families fixed (62 rows / 203 findings).** Production
  `bugprone-unchecked-optional-access` (22 rows / 68 findings) with direct
  optional guards/early returns in `include/nexigen/**` and `src/**`;
  production `bugprone-implicit-widening-of-multiplication-result` (6/6) with
  explicit `std::size_t` operands before multiplication;
  `clang-analyzer-optin.core.EnumCastOutOfRange` (24/66) in tests by avoiding
  out-of-range `static_cast` enum casts through `std::bit_cast` from the
  underlying integer type (the accepted underlying-integer path where the
  fallback/rejection path is under test);
  `clang-analyzer-cplusplus.NewDeleteLeaks` (5/45) in
  `tests/app/` by fixing the test-factory ownership transfer in
  `tests/app/app_test_support.hpp` and `tests/app/time_base_e2e_test.cpp`;
  `clang-analyzer-unix.StdCLibraryFunctions` (5/18) with explicit
  `fd >= 0` / return-value guards. Also cleared one incidental unselected row
  (`tests/core/core_test.cpp` `clang-analyzer-core.NonNullParamChecker`, 2
  findings) and nine post-baseline-frozen findings already present on the
  clean tree (two `bugprone-suspicious-missing-comma`, two
  `bugprone-suspicious-include`, and test optional-access sites in
  `tests/com/com_failures_test.cpp`, `tests/com/com_pubsub_test.cpp` and
  `tests/com/com_vocabulary_test.cpp`) so the regenerated baseline stays
  shrink-only; `tests/exec/suite_control_test.cpp` now links `nexigen_phm`
  through `tests/CMakeLists.txt` instead of including `src/phm/*.cpp`. The
  planned 60-file scope therefore ended at 63 source/test/CMake files, accepted
  as the documented shrink-only deviation.
- **Baseline.** Fresh pinned analyzer (`clang-tidy==19.1.0.1`,
  `build-tidy`, `--scope all`) re-baseline through `--write-baseline`:
  `cmake/tidy-baseline.tsv` **143 rows / 450 findings → 80 rows / 245
  findings** (the 62 selected rows / 203 findings, the incidental
  NonNullParamChecker row / 2 findings, and no new rows); deadline
  `2027-03-31` and ADR 0041 policy unchanged.
- **Docs and gates.** Updated `docs/agents/quality-gates.md` tidy section,
  `quality/traceability.tsv` `quality/tidy-baseline` note,
  `docs/project-overview-rus.md` (+ regenerated `.doc`) and this changelog.
  No new ADR and no spec delta. Verification: `openspec validate
  tidy-critical-burndown --strict`, `check_tidy.py --self-test`,
  `tests/quality/tidy_gate_test.py`, pinned tidy tier (482 TUs, 245 findings,
  80 accepted rows / 245 accepted findings), static gates, affected COM and
  COM-free suites, sequential coverage tiers with `-j 64` (`coverage` green
  199 s, `coverage-com` green 340 s, floors/exclusions unchanged) and
  sequential eight-cell test matrix (`scripts/run-test-matrix.sh -j 64`: all
  eight PASS, zero failures, existing named skips only: 135/133/0/2 COM-free
  cells and 242/241/0/1 COM cells; report-only `report_test_cycle.py --root .`
  shows only report-only wall-time warnings, no budgets tightened).

## Unreleased — scenario-traceability-wave3

Bind the complete scenario sets of four more capabilities with truthful
`@scenario` annotations in existing tests only and raise/add the scenario
ratchet global and module floors (ADR 0069), with no production, header,
`src/`, tool, CMake, spec-delta or generator changes.

- **Bindings.** Bound all 338 scenarios of `exec/app-suite` (134),
  `metrics/metric-provider` (81), `com/event-system` (61) and
  `logging/file-logger` (62) in existing exec/metrics/com/logging test suites,
  adding focused deterministic tests/assertions where the existing suites
  lacked an explicit verifier. `quality/scenario-map.tsv` regenerates to
  **771 data rows / 771 unique annotations** at **771 / 4 351 = 17.72 %**
  (measured 17.7201 %), residual **3 580** unbound scenarios; all headings
  unique, 0 duplicate annotations, source paths under `tests/`, existing 433
  bindings preserved.
- **Ratchet (ADR 0069).** Updated only `traceability.scenario` rows in
  `quality/ratchet.tsv` (61 → 63 gates): global `-` 9.95 → **17.72**,
  `exec` 20.26 → **49.45**, `com` 37.05 → **68.02**, added `metrics`
  **23.68** and `logging` **15.61** (target 100.0 dated 2027-03-31, ADR
  0069); kept `app` 40.82, `core` 8.63, `canopen` 8.10, `hw` 7.29 and
  `synchro` 100.0 rows byte-identical.
- **Docs and evidence.** Added
  `docs/adr/0069-scenario-traceability-wave3.md` with baseline, capability
  table, exact annotation-to-test mapping/evidence, no-false-binding rule,
  ratchet rows, residual and verification; updated
  `docs/agents/quality-gates.md`, `docs/architecture.md`,
  `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md` (+ regenerated paired `.doc`),
  `quality/traceability.tsv` and this changelog. No spec delta
  (`.openspec.yaml` keeps `skip_specs: true`).
- **Verification.** `gen_scenario_map.py --self-test/--check` (771 bound,
  all ten scopes within floors), `check_ratchet.py --root .` (63 gates),
  `check_traceability.py`, `check_architecture_docs.py`, `check_docs_links.py`,
  `check_vocabulary.py`, `check_complexity.py --threshold 15`,
  `scripts/run-quality-gates.sh`, `report_test_cycle.py --self-test`,
  `openspec validate scenario-traceability-wave3 --strict`, affected suites in
  COM (`build-release-com`, 27/27 selected tests) and COM-free (`build-verify`,
  15/15 selected tests) builds. Canonical coverage tiers sequentially with
  `-j 64`: `coverage` 202 s (report 172.14 s / 192 s budget, within),
  `coverage-com` 348 s (report 273.71 s / 309 s budget, within), green with
  floors/exclusions unchanged. Full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`: all eight PASS, zero failures, only
  existing named skips (`can_vcan_smoke`; `nexigen_install_surface_test` in
  COM-free cells): debug-nocom 91 s, debug-com 174 s, release-nocom 94 s,
  release-com 174 s, tsan-nocom 123 s, tsan-com 213 s, asan-nocom 107 s,
  asan-com 201 s; report-only `report_test_cycle.py --root .` all ten scopes
  within budget (no budgets tightened).

## Unreleased — archive-amendment-closeout

Close out the remaining archived-change fact drift after
`quick-hygiene-closeout-wave2` and document the successor-archive check, with
no production, test, spec, map, ratchet, compile-budget or coverage-exclusion
edits and no new ADR.

- **Archive amendment.** Added an append-only `amendment.md` to archived
  `2026-12-21-disambiguate-remaining-scenario-headings` recording
  `scenarios: 4351` and `archived_changes: 349` (the change closed at 4 350
  scenarios / 348 archived changes before `quick-hygiene-closeout-wave2` added
  the duplicate-heading uniqueness scenario and archived; all other archived
  facts unchanged). Referenced the amendment from its `proposal.md`,
  `design.md` and `tasks.md`; `check_architecture_docs.py --check-change-facts`
  passes on the amended archive.
- **Successor archive amendments.** Applying the new rule at this change's own
  archive raised `archived_changes` to 350, so append-only corrections recording
  `archived_changes: 350` were added to archived
  `2026-12-21-quick-hygiene-closeout-wave2` (plus its reference notes) and
  appended to the existing amendments of
  `2026-12-21-test-cycle-performance` and
  `2026-12-21-disambiguate-remaining-scenario-headings`; all four archives now
  pass `--check-change-facts`.
- **Successor archive rule.** Added item 7 «Successor archive check» to the
  `Archive facts verification` section of `docs/agents/quality-gates.md`:
  close-out runs `--check-change-facts` on affected preceding archive(s), adds
  any needed append-only amendment and references in the same commit as the new
  archive, and verifies both; the fast `scripts/run-quality-gates.sh` ladder
  does not check archived facts, so close-out must do it explicitly.
- **Unchanged code/spec/map/ratchet/facts.** No C++/test/CMake/OpenSpec spec
  changes; scenario map, ratchet, compile budgets and coverage exclusions stay
  unchanged; facts remain modules 19, headers 620 (567 + 53), `source_cpp`
  249, CLI tools 20, capabilities 198, requirements 1 525, scenarios 4 351,
  ADRs 67, except `archived_changes 349 → 350` on archive.
- **Verification.** `check_architecture_docs.py --check-change-facts` passes
  for the amended archive and the two preceding archives;
  `check_architecture_docs.py --root .`, `check_docs_links.py --root .`,
  `check_vocabulary.py --root .`, `check_complexity.py --threshold 15`,
  `scripts/run-quality-gates.sh`, `openspec validate
  archive-amendment-closeout --strict` and `openspec validate --archived
  --strict` (349 passed / 0 failed before this change is archived).

## Unreleased — quick-hygiene-closeout-wave2

Close out the remaining governance bookkeeping after
`test-cycle-performance` and `disambiguate-remaining-scenario-headings`:
amend the archived facts, enforce duplicate scenario-heading rejection
mechanically, and sync active traceability prose to the final counts, with no
production, test, map, ratchet, compile-budget or coverage-exclusion edits and
no new ADR.

- **Archive amendment.** Added append-only `amendment.md` to archived
  `2026-12-21-test-cycle-performance` recording `archived_changes: 348` (the
  follow-up `disambiguate-remaining-scenario-headings` archived after it); all
  other archived facts are unchanged. Referenced the amendment from its
  `proposal.md`, `design.md` and `tasks.md`;
  `check_architecture_docs.py --check-change-facts` passes on the archive.
- **Duplicate-heading gate and spec scenario.** `cmake/gen_scenario_map.py`
  now rejects duplicate `Scenario:` headings within one capability, naming
  capability, heading and occurrence count, in both `--root .` and `--check`
  runs; the self-test covers a temporary duplicate fixture and restoration.
  Added the `quality/definition-of-done` requirement delta and
  `Duplicate scenario heading fails` scenario (4 350 → 4 351 scenario
  headings, 1 525 requirements unchanged).
- **Documentation sync.** Updated `docs/agents/quality-gates.md`,
  `docs/architecture.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md` (and regenerated its paired `.doc`),
  `docs/project-brief.md` and `quality/traceability.tsv` to **4 351 scenarios**,
  **433 / 4 351 = 9.95 %** (9.9517 %), residual **3 918**, and documented the
  duplicate-heading rule. Historical ADRs 0063–0067 remain unchanged.
- **Unchanged map/ratchet/ADRs.** `quality/scenario-map.tsv` remains 433 data
  rows / 433 unique annotations, all 61 `quality/ratchet.tsv` gates and floors
  stay unchanged, and the ADR count remains 67.

## Unreleased — disambiguate-remaining-scenario-headings

Rename the remaining 12 duplicate scenario headings across 7 capabilities so
every `(capability, scenario)` key is unique, with no production, behavior,
annotation, test, map or ratchet changes and no new ADR.

- **Spec heading cleanup (12 renames / 7 capabilities; second occurrences
  only).**
  - `sm/manifest`: `Existing manifest remains valid` →
    `Manifest without state machines passes LSM validation`.
  - `tracing/examples`: `The example is self-contained` →
    `Perfetto example is self-contained`.
  - `app/compile-surface`: `The header carries no runtime body` → `The
    TelemetryCore header carries no runtime body`; `Built-in policies link
    without consumer instantiation` → `Built-in TelemetryCore policies link
    without consumer instantiation`; `All four built-in policies are covered` →
    `All four TelemetryCore built-in policies are covered`.
  - `logging/config-json`: `Malformed scalar rejects the document` →
    `Malformed daemon scalar rejects the document`.
  - `hw/can/viewer-session`: `Cancel` → `Export cancellation removes the
    partial file`; `Frame record` → `Frame record round-trips`; `Gap record` →
    `Gap record round-trips`.
  - `canopen/core`: `Interleaved nodes` → `Monitor advances interleaved nodes
    independently`.
  - `diagnostics/examples`: `Example runs to exit zero` → `Histogram example
    runs to exit zero`; `Example seeds its own data and needs no harness` →
    `Histogram example seeds its own data and needs no harness`.

  Requirement prose, requirement names, first occurrences, WHEN/THEN steps and
  totals (198 capabilities, 1 525 requirements, 4 350 scenarios) are unchanged;
  `.openspec.yaml` keeps `skip_specs: true` for the OpenSpec 1.14.3
  scenario-rename limitation.
- **Unique keys; map and ratchet unchanged.** The repository-wide duplicate
  scan reports **0 duplicate scenario headings** across all 4 350 keys.
  `quality/scenario-map.tsv` remains **433 data rows / 433 unique annotations**
  at **433 / 4 350 = 9.95 %** globally (floor 9.95), residual **3 917**;
  `quality/ratchet.tsv` remains **61 gates** with unchanged floors
  (global 9.95, `app` 40.82, `com` 37.05, `exec` 20.26, `core` 8.63,
  `canopen` 8.10, `hw` 7.29, `synchro` 100.0). No annotations or tests changed
  and no ADR was added (ADR 0067 records the duplicate-heading policy).
- **Docs.** Updated the scenario-binding section of
  `docs/agents/quality-gates.md` with the duplicate-free state.
- **Verification.** `openspec validate
  disambiguate-remaining-scenario-headings --strict`,
  `gen_scenario_map.py --self-test` and `--root . --check`,
  `check_ratchet.py`, `check_traceability.py`,
  `check_architecture_docs.py`, `check_docs_links.py`, `check_vocabulary.py`,
  `scripts/run-quality-gates.sh`, and post-archive `openspec validate
  --archived --strict` (347 passed / 0 failed before archive) pass; facts
  unchanged (19 modules, 620 headers = 567 + 53, `source_cpp` 249, 20 CLI
  tools, 198 capabilities, 1 525 requirements, 4 350 scenarios, 67 ADRs) with
  archived changes 347 → 348.

## Unreleased — test-cycle-performance

Profile and speed up the canonical test cycle with test-only/script
optimizations and add report-only wall-time budgets (ADR 0068), with no
production/API/behavior or test-name/assertion changes.

- **Fixture and wait optimizations.** Replaced fixed startup/teardown sleeps
  with bounded readiness polling/event waits in daemon/e2e/CLI/SM/PHM scripts
  and C++ fixtures; recorder collectors wait for session/service readiness and
  reuse one collector per phase where safe, parity-running smoke scripts share
  a readiness helper, SM/PHM test manifests use fast tick/startup budgets where
  the scenario is not asserting a sleep, and `stop_logd` re-raises SIGTERM to
  interrupt WaitSet waits. Targeted before/after (debug-com unless noted):
  `nexigen_logging_com_daemon_tests` 24.22 → 1.55 s (asan-com 35.0 → 2.43 s),
  `nexigen_metrics_tests` 51.61 → 2.69 s (TSan 155.5 → 18.27–19.57 s,
  coverage 207.3/146.4 → 64.14/64.29 s), `nexigen_tracing_tests` tsan-com
  79.0 → 2.74 s, `nexigen_sm_em_ack` 18.1 → 2.08 s, `nexigen_sm_trigger`
  11.6 → 1.50 s, `nexigen_phmd_cli` 10.4 → 0.12 s,
  `nexigen_phmd_safety_sections` 11.4 → 0.73 s, `can_virtual_e2e`
  12.0 → 4.77 s, `can_heartbeat_smoke` 8.23 → 2.34 s, `can_decode_smoke`
  5.01 → 1.70 s, `quickstart_recorder_smoke` 5.67 → 1.17 s,
  `nexigen_recd_smoke` 8.61 → 4.42 s, `nexigen_sm_root_lifecycle`
  6.8 → 0.62 s, `nexigen_sm_lifecycle` 5.69 → 0.81 s. Heavy suites kept all
  checks: serialization abort probes exit via a SIGABRT sentinel instead of the
  host core-dump helper, state-gauge race writers yield between sets, and the
  tracing/counter concurrency fixtures release TLS slots one thread at a time
  to avoid TSan spinlock livelock; residual CPU-bound work is recorded in ADR
  0068.
- **Report-only budgets.** Added `quality/test-cycle-budget.tsv` (strict
  `# scope<TAB>budget_s<TAB>target_date<TAB>adr` grammar for all eight matrix
  cells plus `coverage`/`coverage-com`; final ceilings = post-change measured
  + ~15 %: matrix 101/194/101/190/133/225/114/225 s, coverage 192 s,
  coverage-com 309 s), `cmake/report_test_cycle.py` (compiler-free report over
  matrix summary and coverage logs: `within`/`OVER`/`SKIP`, `unknown` for
  missing observations, warning on overrun with exit 0, exit 2 only on
  malformed budget/usage) and CTest
  `nexigen_test_cycle_report_selftest`. Budgets are never a timing gate,
  release-bar row or matrix/coverage failure condition.
- **Spec, docs and archive.** Added the `quality/definition-of-done` spec delta
  (report-only wall-time-budget requirement and two scenarios), ADR 0068,
  updated `docs/agents/quality-gates.md`, `docs/architecture.md`,
  `docs/agents/architecture-rules.md`, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md` (+ regenerated
  `.doc`), `quality/traceability.tsv` and fact regions.
- **Final measurements.** Full sequential eight-cell matrix (`-j 64`) all
  `PASS`: debug-nocom 87 s, debug-com 168 s, release-nocom 87 s, release-com
  165 s, tsan-nocom 115 s, tsan-com 195 s, asan-nocom 99 s, asan-com 195 s —
  sum **1 111 s** (baseline 2 227 s, −50.1 %). Coverage tiers green:
  `coverage` CTest real 166.70 s / step 190 s (baseline 311.89 s / ~343 s),
  `coverage-com` CTest real 268.22 s / step 323 s (baseline 467.57 s / ~540 s).
  All floors green, zero failures, existing named skips only
  (135/133/2 and 242/241/1 totals/passed/skipped), no retries/quarantine and
  no production edits. Verification: `openspec validate
  test-cycle-performance --strict`; report helper self-test/report (all rows
  `within`, exit 0); scenario map/ratchet/traceability/complexity/
  architecture-docs/docs-links/vocabulary gates;
  `scripts/run-quality-gates.sh`; post-archive facts: requirements
  1 524 → 1 525, scenarios 4 348 → 4 350, ADRs 66 → 67, archived changes
  346 → 347.

## Unreleased — disambiguate-scenario-headings

Disambiguate the two duplicate scenario headings and complete the wave-2
scenario bindings (ADR 0067) with no production, behavior or API changes.

- **Spec heading cleanup.** Renamed the duplicate `a late consumer learns the
  schema` under `com/publish-subscribe` / `Reusable schema announcer` to
  `a late consumer learns the schema from an announcer`, and the duplicate
  `A failed drop starts nothing` under `exec/process-supervision` /
  `RT priority capability is opt-in` to `A failed capability drop starts
  nothing`. Requirement prose, requirement names, other scenarios and the
  4 348 heading total are unchanged.
- **Bindings and ratchet.** Added the two canonical annotations beside the
  existing verifier assertions in `tests/com/com_vocabulary_test.cpp`
  (`test_schema_announcer`) and `tests/exec/execution_manager_test.cpp`
  (`test_rt_capability`). `quality/scenario-map.tsv` regenerates to **433 data
  rows** (com 73, exec 78), 433 unique annotations, global **433 / 4 348 =
  9.96 %** and residual **3 915**. Raised the global/`com`/`exec` floors in
  `quality/ratchet.tsv` to **9.95 / 37.05 / 20.26** (ADR 0067); kept `app`
  40.82 and `core` 8.63, `canopen` 8.10, `hw` 7.29, `synchro` 100.0 rows
  byte-identical.
- **Docs and amendment.** Added `docs/adr/0067-disambiguate-scenario-headings.md`
  and cross-referenced it from ADR 0066; synced `docs/agents/quality-gates.md`,
  `docs/architecture.md`, `docs/project-brief.md`, both project overviews
  (+ regenerated `.doc`), `quality/traceability.tsv` and `CHANGELOG.md`.
  Added the append-only `amendment.md` to archived
  `2026-12-20-scenario-traceability-wave2` (historical closure 431 / 9.91 %,
  all stale expected figures annotated with pointers to the amendment) and
  recorded the post-follow-up facts: ADRs 66, archived changes 346, scenarios
  4 348 unchanged.
- **Verification.** `gen_scenario_map.py --self-test` and `--root . --check`
  (433 bound, all eight scopes within floors), `check_ratchet.py`,
  `check_traceability.py`, `check_complexity.py --threshold 15`,
  `check_docs_links.py`, `check_architecture_docs.py`,
  `check_vocabulary.py`, `scripts/run-quality-gates.sh`, `openspec validate
  disambiguate-scenario-headings --strict`, and affected `nexigen_com_tests` /
  `nexigen_exec_tests` in COM and COM-free builds pass.

## Unreleased — scenario-traceability-wave2

Bind the complete scenario sets of four capabilities with truthful `@scenario`
annotations in existing tests only and raise the global and module scenario
floors (ADR 0066), without production/API/behavior changes or spec deltas.

- **Truthful bindings (258 unique pairs / 431 total bound).** Bound
  `com/publish-subscribe`, `app/application`, `exec/process-supervision` and
  `app/runtime` beside real deterministic assertions; added focused checks in
  existing suites where a scenario lacked one. Two spec headings are verbatim
  duplicates (`com/publish-subscribe`: `a late consumer learns the schema`;
  `exec/process-supervision`: `A failed drop starts nothing`), so 260 heading
  occurrences yield 258 unique string-keyed rows and the achievable total is
  **431 / 4 348 = 9.91 %** (measured 9.9126 %), residual **3 917** scenarios
  (not the 433 predicted in the proposal/design). `quality/scenario-map.tsv`
  has 431 data rows; `tests/` has 431 annotation lines / 431 unique bindings,
  one canonical annotation per pair.
- **Ratchet (ADR 0066).** Updated only `traceability.scenario` rows in
  `quality/ratchet.tsv`: global `-` 3.97 → **9.91**; added `app` **40.82**
  (109/267), `com` **36.54** (72/197), raised `exec` 3.26 → **20.04** (92/459);
  left `core` 8.63, `canopen` 8.10, `hw` 7.29 and `synchro` 100.0
  byte-identical. `check_ratchet.py --root .` accepts all 61 gates;
  `gen_scenario_map.py --root . --check` reports all eight scopes within
  floors. No generator change, no row lowered/removed, no spec delta
  (`skip_specs: true`).
- **Docs and evidence.** Added `docs/adr/0066-scenario-traceability-wave2.md`;
  updated `docs/agents/quality-gates.md`, `docs/architecture.md`,
  `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md` (+ regenerated `.doc`) and the
  `quality/definition-of-done` scenario note in `quality/traceability.tsv`.
  Static gates green: `gen_scenario_map.py --self-test/--check`,
  `check_ratchet.py`, `check_traceability.py`, `check_complexity.py
  --threshold 15`, `check_docs_links.py`, `check_architecture_docs.py`,
  `check_vocabulary.py`, `scripts/run-quality-gates.sh`,
  `openspec validate scenario-traceability-wave2 --strict`.
- **Verification.** Targeted affected suites in the COM ASan build passed
  27/27 (com, event-system, app/runtime/policies/suite/compile-surface, exec
  supervision/child/time-budget/registry/state/suite-control/CLI,
  `nexigen_recd_schema_smoke`, `nexigen_run_cli_tests`), with existing
  assertions and CTest names preserved. Canonical coverage tiers ran
  sequentially with `-j 64`: non-COM passed 50/50 tests, **27 027 / 27 945 =
  96.7 %** lines / 15 291 / 17 667 = 86.6 % branches (Test time 311.89 s,
  coverage step 343 s); COM passed 156/156 tests, **47 281 / 49 536 = 95.4 %**
  lines / 25 398 / 30 183 = 84.1 % branches (Test time 467.57 s,
  coverage-com step 540 s), existing floors/exclusions unchanged. Full
  sequential eight-cell matrix passed all cells with zero failures and only
  existing named skips: `debug-nocom` 134/132/0/2 (181 s), `debug-com`
  241/240/0/1 (311 s), `release-nocom` 134/132/0/2 (103 s), `release-com`
  241/240/0/1 (281 s), `tsan-nocom` 134/132/0/2 (275 s), `tsan-com`
  241/240/0/1 (528 s), `asan-nocom` 134/132/0/2 (142 s), `asan-com`
  241/240/0/1 (406 s). No generated logs/reports committed. Expected facts
  after archive: modules 19, headers 620 (567 + 53), `source_cpp` 249, CLI
  tools 20, capabilities 198, requirements 1 524, scenarios 4 348 unchanged;
  ADRs 64 → 65, archived changes 344 → 345.

## Unreleased — quick-hygiene-closeout

Close four review-noise items and record the accepted residual floors once,
without changing public API, thresholds, floors, exclusions or specs.

- **Duplicate scenario annotations.** Removed the four redundant `@scenario`
  lines while keeping every assertion: one in
  `tests/synchro/integration_test.cpp` and three in
  `tests/synchro/generator_test.cpp` (canonical annotations stay in
  `tests/synchro/{schedule_tracker,protocol}_test.cpp`). `tests/` now has 173
  annotation lines / 173 unique bindings; `quality/scenario-map.tsv` has 173
  data rows and the global share stays **173 / 4 348 = 3.98 %** (module shares
  unchanged). Generator/deduplication behavior untouched.
- **Ratchet dates and accepted residual floors.** Set `target_date` to `-` on
  the five achieved rows where `floor == target` (`coverage.total -`,
  `coverage.total com`, `mutation.score core`, `mutation.score chrono`,
  `mutation.score com`); all floors, targets, scopes and ADRs stay
  byte-identical and `traceability.scenario` rows stay dated. Documented the
  general rule (`target == floor` uses `-`) and the accepted residual floors
  once in `docs/agents/quality-gates.md` (2 public headers >50 closure: 55/64;
  8 JSON direct carriers / 10 reachable public headers / 1.8 %; measured
  closures `telemetry_core_impl` 74, `application_impl_definitions` 98,
  `application_impl_state` 36, synchro supports 87/76/85, exec supports 17/20;
  7 files / 14 lines exclusions and classified defensive lines `com` 70 /
  `app` 48; ADR 0059/0062/0063/0065), plus stale compile-surface prose in
  `docs/project-overview-rus.md` (+ regenerated `.doc`),
  `docs/project-brief.md`, `docs/project-overview.md` and
  `docs/architecture.md`. No new ADR or spec delta (`skip_specs: true`).
- **Tidy quick slice (31 rows / 70 findings fixed, no suppressions).** Fixed
  `bugprone-use-after-move` (33/7) in the com event/pubsub headers and tracing
  tests via explicit move chains/ownership transfer, preserved tracing
  moved-from assertions through test-local move helpers;
  `bugprone-suspicious-stringview-data-usage` (14/8) by replacing assumed-NUL
  `.data()` calls with range-aware copies; `bugprone-integer-division` (10/4)
  by naming the median index constant in latency tests;
  `performance-move-const-arg` (9/9) by dropping redundant `std::move` on
  trivially copyable/scalar arguments; and
  `bugprone-suspicious-memory-comparison` (4/3) with field-wise helpers in
  tracing tests. No NOLINT, exclusions or pin change. Fresh pinned analyzer
  (`clang-tidy==19.1.0.1`, `build-tidy`, `--scope all`, 482 TUs) re-baselined
  `cmake/tidy-baseline.tsv` through `--write-baseline` to **143 rows / 450
  findings** (from 164/480; the honest residual also reconciles pre-existing
  split-path drift from earlier refactors, not just 133/410; recorded in the
  archived `amendment.md`). `check_tidy.py`
  check mode passes; self-test and `tidy_gate_test.py` pass.
- **Verification.** Targeted affected suites passed 46/46 with one existing
  skip (`can_vcan_smoke`). Static gates passed: `gen_scenario_map.py
  --self-test/--check` (173 bindings), `check_ratchet.py` (59 gates),
  `check_traceability.py` (198 capabilities), `check_architecture_docs.py`,
  `check_docs_links.py`, `check_vocabulary.py`, `check_complexity.py
  --threshold 15`, `scripts/run-quality-gates.sh`, `openspec validate
  quick-hygiene-closeout --strict` and `openspec validate --archived --strict`
  (343 passed / 0 failed pre-archive). Canonical coverage tiers run
  sequentially with `-j 64`: non-COM `validate.sh --tier coverage` passed
  50/50 tests, **27 022 / 27 945 = 96.7 %** lines / 15 284 / 17 667 = 86.5 %
  branches (Test time 379.35 s, coverage step 400 s); `--tier coverage-com`
  passed 156/156 tests, **47 269 / 49 531 = 95.4 %** lines / 25 388 / 30 180 =
  84.1 % branches (Test time 537.25 s, coverage-com step 593 s), existing
  floors/exclusions unchanged. Full sequential eight-cell matrix passed all
  cells with zero failures and existing named skips only: `debug-nocom`
  132/134 (119 s), `debug-com` 240/241 (320 s), `release-nocom` 132/134
  (101 s), `release-com` 240/241 (280 s), `tsan-nocom` 132/134 (418 s),
  `tsan-com` 240/241 (451 s), `asan-nocom` 132/134 (152 s), `asan-com` 240/241
  (383 s); earlier attempts hit pre-existing timing flakes
  (`nexigen_metrics_tests`, `ex_stopwatch`) and the final canonical run was
  clean. Post-archive facts: modules 19, headers 620 (567 + 53), `source_cpp`
  249, CLI tools 20, capabilities 198, requirements 1 524, scenarios 4 348,
  ADRs 64 unchanged; archived changes 343 → 344.

## Unreleased — compile-surface-wave5

Time-trace-driven compile-surface wave (ADR 0065): move fixed non-template
runtime/support state behind compiled boundaries, replace synchro channel
wrapper allocation with direct endpoint creation, make `ExecutionManagerMetrics`
and `VirtualCanDriver` declaration surfaces, and lower the public >50 closure
floor without adding any header, `.cpp`, module, target, edge, exclusion,
packaging row or spec delta.

- **App.** `telemetry_core_impl.hpp` declares `detail::TelemetryCoreRuntime`
  compiled in existing `src/app/telemetry_core.cpp` (time-base attach/detach,
  `begin_tick`, bootstrap diagnostics, lazy cold `initialize` allocation);
  `application_impl_state.hpp` hides `EventConsumerSet<16>` and the embedded
  time base behind compiled `ApplicationConsumerSet`/`EmbeddedTimeBaseGuard` in
  existing `src/app/settings_bootstrap.cpp`; `application_impl_definitions.hpp`
  drops the resulting chains. Closures `telemetry_core_impl` 90 → 74,
  `application_impl_definitions` 129 → 98, `application_impl_state` 47 → 36.
  Policy templates, component build/quiesce/signal ordering, rollback,
  diagnostics, formatter output and factory/tick/run allocation contracts stay
  unchanged.
- **Synchro.** `sync_generator_impl.hpp`/`sync_consumer_impl.hpp` create
  `EventProducer`/`EventConsumer` directly instead of a temporary
  `EventChannel`; closures 97/86/94 → 87/76/85 with raw metric pointers and
  inline hot-path increments/observes preserved.
- **Exec.** `execution_manager_metrics.hpp` becomes a declaration surface over
  a compiled `Impl` in existing
  `src/exec/control/execution_manager_metrics.cpp`; registration order,
  synchronous `publish()`, wait-free/allocation-free histogram recording and
  formatter text are preserved. Closures `execution_time_monitor.hpp` 43 → 17
  and `suite_runtime_state.hpp` 46 → 20.
- **Public >50 closure.** `hw/can/com/virtual_can_driver.hpp` moves its nested
  endpoints, wait set, node, loss counter and wait loop behind compiled
  `VirtualCanDriver::Impl` (closure 60 → 16); `header_closure_over_50` lowers
  3 → 2 in `quality/build-budget.tsv` (ADR 0065), and the header joins
  `cmake/header-cost-sample.txt` (48 → 49). `app/application_events.hpp` (55),
  `logging/iceoryx2_logger.hpp` (64), `app/policies/iceoryx2_policy.hpp` (10)
  and `com/pubsub/node.hpp` (4) are audited and left unsplit.
- **Budgets/measurements.** All eight improved closure rows lower to measured
  values (42 rows green); JSON reach/direct-carrier rows (1.8 % / 8) stay
  untouched. `quality/header-cost.tsv` regenerated under protocol v1
  (`--runs 5 --warmup 1`): 49 rows, max median 1 362.7 ms, max p95
  1 412.1 ms, worst spread 18.7 %; unchanged-control drift +45.7 %
  (`application_supervision.hpp`), so timing is recorded as inconclusive under
  ADR 0060 and deterministic closures decide. Report-only
  `incremental_p95_ms` 740.9 → 727.0 ms (Clang 21.1.8 `build-tidy`; per-TU
  medians 702.5/104.6/719.2 ms, spreads 4.2/5.8/3.1 %).
- **Docs/facts.** Added `docs/adr/0065-compile-surface-wave5.md`; updated
  `docs/agents/{quality-gates,architecture-rules}.md`,
  `docs/architecture.md`, `docs/project-brief.md`, both project overviews
  (+ regenerated `.doc`), `quality/traceability.tsv` note and this changelog.
  No spec delta (`skip_specs: true`).
- **Verification.** Targeted app/synchro/exec/hw/compile-surface suites passed
  30/30 on `build-release-com`; packaging smoke passed in both COM modes and
  `nexigen_configure_equivalence` passed in both modes; all static gates are
  green. Coverage tiers ran sequentially with `-j 64`: non-COM `validate.sh
  --tier coverage` passed 50/50 tests, **27 019 / 27 945 = 96.7 %** lines
  (branch 15 281 / 17 667 = 86.5 %, CTest 249.97 s, coverage step 286 s); COM
  viewer-enabled `validate.sh --tier coverage-com` passed 156/156 tests,
  **47 224 / 49 484 = 95.4 %** lines (branch 25 386 / 30 174 = 84.1 %, `app`
  97.6 %, `exec` 95.8 %, `com` 97.5 % branch 89.0 %, `synchro` 96.2 %, CTest
  444.80 s, coverage-com step 517 s); all existing ratchet floors/exclusions
  stayed green. Full sequential eight-cell matrix
  (`NEXIGEN_ICEORYX2_SOURCE_DIR=... scripts/run-test-matrix.sh -j 64`) passed
  all eight cells with zero failures and only existing named skips
  (`can_vcan_smoke` and COM-free `nexigen_install_surface_test`): `debug-nocom`
  134/132/0/2 (108 s), `debug-com` 241/240/0/1 (301 s), `release-nocom`
  134/132/0/2 (101 s), `release-com` 241/240/0/1 (281 s), `tsan-nocom`
  134/132/0/2 (199 s), `tsan-com` 241/240/0/1 (470 s), `asan-nocom`
  134/132/0/2 (215 s), `asan-com` 241/240/0/1 (346 s). Earlier attempts hit the
  pre-existing `nexigen_tracing_tests` TSan timing flake in `tsan-nocom`; the
  final canonical run passed all cells. Post-archive facts: ADRs 63 → 64,
  archived changes 342 → 343; modules 19, headers 620 (567 + 53),
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 524 and
  scenarios 4 348 unchanged.

## Unreleased — scenario-traceability-wave1

Bind the first truthful wave of scenario-level traceability in existing tests
only, add staged module floors to the scenario-map ratchet and record ADR 0064
(no production code/header/API/behavior, module graph, coverage exclusion or
compile-budget changes).

- **173 / 4 348 scenarios = 3.98 % globally** (global floor 3.97, target 100
  dated 2027-03-31), up from 9 / 4 348 = 0.21 %. Completed `core/result`
  24/24 and `canopen/decoders` 9/9, and bound all scenarios of
  `exec/instance-lifecycle` 15/15, `synchro/generator` 34/34,
  `synchro/consumer` 38/38, `synchro/protocol` 26/26 and `hw/can/transport`
  27/27. Every annotation is adjacent to a real assertion; focused deterministic
  assertions/tests were added in existing suites where a scenario lacked one.
- **Staged module floors:** `core` 8.63 (24/278), `canopen` 8.10 (9/111),
  `exec` 3.26 (15/459), `hw` 7.29 (27/370) and `synchro` 100.0 (98/98, dateless
  complete row); all new rows cite ADR 0064, no existing floor/target was
  lowered, and the global row rises 0.15 → 3.97.
- **Generator/gate:** `cmake/gen_scenario_map.py` parses all
  `traceability.scenario` rows by scope, validates unknown/duplicate/malformed
  rows and target dates, computes global/module shares from the authoritative
  spec headings (preserving raw heading counts), accepts multi-segment
  capability paths (`hw/can/transport`), prints the global/module summary and
  ships an extended `--self-test` registered as CTest
  `nexigen_scenario_map_selftest`. `quality/scenario-map.tsv` regenerated with
  the unchanged schema and 173 data rows.
- **Docs/spec:** kept the change's `quality/definition-of-done` delta (five
  scenarios incl. per-module floor failure), added
  `docs/adr/0064-scenario-traceability-wave1.md`, updated
  `docs/agents/quality-gates.md`, `docs/architecture.md`,
  `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md` (+ regenerated `.doc`),
  `quality/traceability.tsv` note/tests and this changelog.
- **Verification:** targeted suites in `build-asan-com` and
  `nexigen_scenario_map_selftest` passed; `gen_scenario_map.py --check`,
  `check_ratchet.py` (59 gates accepted), `check_traceability.py`,
  `check_complexity.py --threshold 15`, `check_docs_links.py`,
  `check_architecture_docs.py` (and `--write`), `openspec validate --strict`
  and `scripts/run-quality-gates.sh` passed. Canonical coverage tiers run
  sequentially with `-j 64`: non-COM `validate.sh --tier coverage` passed
  50/50 tests, **26 961 / 27 883 = 96.7 %** lines (branch 15 272 / 17 645 =
  86.6 %, Test time 252.23 s); COM viewer-enabled
  `validate.sh --tier coverage-com` passed 156/156 tests, **47 126 / 49 384 =
  95.4 %** lines (branch 25 350 / 30 114 = 84.2 %, Test time 426.51 s); all
  existing floors stayed green with no coverage-ratchet or exclusion edits.
  Full sequential eight-cell `NEXIGEN_ICEORYX2_SOURCE_DIR=...
  scripts/run-test-matrix.sh -j 64` passed all eight cells with zero failures
  and only existing named skips: `debug-nocom` 134/132/0/2 (skips
  `can_vcan_smoke`, `nexigen_install_surface_test`) 133 s; `debug-com`
  241/240/0/1 (`can_vcan_smoke`) 288 s; `release-nocom` 134/132/0/2 105 s;
  `release-com` 241/240/0/1 290 s; `tsan-nocom` 134/132/0/2 214 s; `tsan-com`
  241/240/0/1 399 s; `asan-nocom` 134/132/0/2 162 s; `asan-com` 241/240/0/1
  466 s. Post-archive facts: scenarios 4 348 unchanged, ADRs 62 → 63, archived changes
  341 → 342; capabilities 198, requirements 1 524, headers 620 (567 + 53),
  `source_cpp` 249, CLI tools 20 and modules 19 unchanged.

## Unreleased — coverage-debt-wave3

Close the remaining dated coverage rows with deterministic tests in existing
app/COM/PHM/chrono suites, raise only measured ratchet values and classify the
residual `com`/`app` defensive lines by `path:line` (ADR 0063; no production
code, public header, module, target, guard, exclusion or budget change; the
exclusion table stays 7 files / 14 lines).

- **COM `app` → 97.6 %.** `tests/app/` suites were extended for
  `ApplicationCreateError` formatting, `--settings` parser failures and an
  embedded time-base segment conflict; `max_meters=1` meter/instrument failure
  diagnostics; explicit and default input-loss callbacks over deterministic
  queue overflow; consumer-creation failure after an exhausted listener slot;
  supervision setup failures (health/trigger names, readiness reporter,
  fault-injected checkpoint channel) and a successful `ClaimConfig`; plus
  `TelemetryCore` emplace-option edges, required-domain bounds, tracing
  quiescence logging, watcher default-report/unsupported-signal handling, a
  `/dev/full` bootstrap write error, two-diagnostic `CommandLineError` text and
  supervision claim JSON interval edges. Measured **1 937 / 1 985 = 97.6 %**
  lines (baseline 1 885 / 1 985 = 95.0 %, +52 covered lines; branch
  1 037 / 1 196 = 86.7 %); recorded floor/target 97.5 / 97.5, date `-`.
- **Dated file targets → 100.0 %.** Fresh gcov already scored
  `include/nexigen/phm/claim_publisher.hpp` 31 / 31 (branch 14 / 14),
  `include/nexigen/phm/supervised_entity.hpp` 72 / 72 (branch 39 / 42 after a
  cached-group/reopen test) and `src/chrono/time_sync_monitor.cpp` 55 / 55
  (branch 37 / 40 after a negative-step boundary test); all three rows moved
  from dated 99.0 targets to 100.0 / 100.0, date `-`.
- **`com` residual audit.** Existing `tests/com/` suites gained
  `test_consumer_set_invalid_status` (exhausted wake notifier/listener slots
  create an invalid `EventConsumerSet` and exercise attach/detach/drain/wait
  guards), covering 8 previously uncovered lines. Measured `com`
  **2 680 / 2 750 = 97.5 %** lines (floor 97.4; baseline 2 672 / 2 750 = 97.2 %)
  and branch **1 103 / 1 239 = 89.0 %** (floor 87.3 unchanged); the remaining
  70 lines are recorded by `path:line`/reason in ADR 0063 as defensive
  OS/transport failure arms or invariants, alongside 48 residual `app` lines.
- **Viewer/tool and ratchet floors.** Product-only floors were raised to
  measured values: `canview` 89.7, `logview` 91.3, `videoview` 92.8 and
  `coverage.module tools` 97.8 (non-COM; `coverage.module.com tools` stays
  94.0); `coverage.module com` moved 97.1 → 97.4. All other rows and
  `coverage.total com-viewers` 95.2 / `coverage.branch com` 87.3 are
  unchanged (`check_ratchet.py` accepts all 54 gates).
- **Docs and facts.** Added ADR 0063; updated `docs/agents/quality-gates.md`,
  `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md` (+ regenerated
  `.doc`), `README.md`, `quality/traceability.tsv`, the change's
  `expected-facts.tsv` baseline (scenarios 4348, ADRs 61 → 62, archived
  changes 341 → 342) and the generated fact regions.
- **Verification.** Canonical coverage tiers run sequentially with `-j 64`:
  non-COM 50/50 tests, **26 961 / 27 883 = 96.7 %** lines (branch
  15 271 / 17 645 = 86.5 %), `app` 97.8 %, `tools` 97.8 %; COM viewer-enabled
  156/156 tests, **47 126 / 49 385 = 95.4 %** lines (branch 25 355 / 30 115 =
  84.2 %), `app` 97.6 %, `com` 97.5 %, `phm` 96.8 %, `canview` 89.7 %,
  `logview` 91.3 %, `videoview` 92.8 %, `tools` 94.0 %, `tools-hw` 100.0 %.
  `tests/quality/validate_script_test.py`, targeted suites and static gates
  pass. Full sequential eight-cell matrix
  (`NEXIGEN_ICEORYX2_SOURCE_DIR=$PWD/build-release-com/_deps/iceoryx2-src
  scripts/run-test-matrix.sh -j 64`) passed all eight cells with zero failures
  and only the existing named skips (`can_vcan_smoke` and COM-free
  `nexigen_install_surface_test`): `debug-nocom` 131/133 (2 skipped, 121 s),
  `debug-com` 239/240 (1 skipped, 298 s), `release-nocom` 131/133 (2, 110 s),
  `release-com` 239/240 (1, 290 s), `tsan-nocom` 131/133 (2, 214 s),
  `tsan-com` 239/240 (1, 580 s), `asan-nocom` 131/133 (2, 179 s),
  `asan-com` 239/240 (1, 423 s). Post-archive facts: requirements 1 524 and
  scenarios 4 348 unchanged, ADRs 61 → 62, archived changes 341 → 342;
  modules 19, headers 620 (567 public + 53 detail), `source_cpp` 249, CLI
  tools 20 and capabilities 198 unchanged; `check_architecture_docs.py --write`
  is clean on a second pass and `--check-change-facts` reports archived after
  matches.

## Unreleased — compile-surface-wave4

Turn the heavy app/synchro/exec support headers into declaration surfaces
with compiled implementations in existing units, lower their deterministic
include closures, grow the sampled header-cost set 41 → 48 and record ADR 0062
(no public API, behavior, hot-path allocation, module, target or registry
change).

- **App.** `ApplicationSupervision` becomes a declaration surface over a
  compiled `Impl` in existing `src/app/settings_bootstrap.cpp`: lazy nothrow
  allocation only on the cold enabled `initialize` path, zero allocations on
  the disabled/query/run/shutdown paths, unchanged error mapping/rollback/
  shutdown order. `application_supervision.hpp` closure 40 → 13,
  `application_impl_state.hpp` 64 → 47 and
  `application_impl_definitions.hpp` 148 → 129. `SignalWatcher` and the
  command-line settings loader move behind compiled declarations in existing
  `src/app/telemetry_core.cpp`; `make_telemetry_core` allocation count and
  signal/shutdown semantics stay unchanged, `telemetry_core_impl.hpp` closure
  94 → 90 with the concrete provider members recorded as the residual floor.
  Examples that relied on the removed transitive `command_line.hpp` include now
  include it directly.
- **Synchro.** Non-template `register_metrics` bodies move from
  `synchro/detail/sync_{generator,consumer}_impl.hpp` into existing
  `src/synchro/endpoint_stats.cpp` via namespace-scope metric structs and
  declared registration helpers; `metrics/detail/meter_impl.hpp` leaves all
  three support headers and `sync_runner_impl.hpp` forward-declares
  `metrics::Meter`. Raw instrument pointers stay inline for hot-path
  increment/observe; metric names/units/order and failure mapping are
  unchanged. Support closures 103/92/100 → 97/86/94; public declaration
  surfaces stay 28/34/36.
- **Exec.** `ExecutionTimeMonitor` becomes a declaration surface over a
  compiled `Impl` in existing `src/exec/control/execution_time_monitor.cpp`
  (cold `initialize` allocation only; wait-free allocation-free
  `sample`/`record_tick_duration_us`; identical diagnostics, thresholds,
  priming and formatter text). `execution_time_monitor.hpp` closure 55 → 43;
  `suite_runtime_state.hpp` forward-declares `SuiteManifest`/`ControlHost`/
  `ChildProcess` and drops to 46 with the benchmark seam unchanged.
- **Budgets and samples.** `cmake/header-closure-budget.tsv` lowers all nine
  touched rows to measured values; `cmake/header-cost-sample.txt` grows 41 → 48
  by adding the seven heavy support/private headers. `quality/header-cost.tsv`
  is regenerated under protocol v1 (`--runs 5 --warmup 1`): 48 rows, all maxima
  below 5 000 ms (max median 1 418.5 ms, max p95/max 1 448.4 ms), worst spread
  19.1 % (`metrics/instrument_helpers.hpp`). Unchanged-control median drift is
  ≤ 3.6 %, but the >15 % spread makes timing inconclusive under ADR 0060; the
  deterministic closure graph decides. Report-only `incremental_p95_ms` moved
  728.4 → 740.9 ms on `build-tidy` (Clang 21.1.8, Debug COM; three available
  sample TUs, 15 samples); every enforced `quality/build-budget.tsv` row stayed
  byte-identical.
- **Docs and facts.** Added `docs/adr/0062-compile-surface-wave4.md`; updated
  `docs/agents/{quality-gates,architecture-rules}.md`, `docs/architecture.md`
  (including removing the `app → sm` header-edge arrow after the supervision
  include moved to the compiled unit), `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md` (+ regenerated
  `docs/project-overview-rus.doc`), `quality/traceability.tsv` and generated
  fact regions. No new header, support header, `.cpp`, module, rank, edge,
  target, packaging row, exclusion or ratchet row; 12 definitions-support rows
  and the public surface remain unchanged.
- **Verification.** Targeted Release COM suites/probes
  (29/29 including app/telemetry/synchro/exec and configure equivalence) and
  static gates are green (final static-gate/architecture-docs pass recorded
  after archive in ADR 0062); canonical coverage tiers passed sequentially
  with `-j 64`: non-COM 50/50 tests, 26 945 / 27 882 = 96.6 % lines, branch
  15 243 / 17 644 = 86.4 %; COM viewer-enabled 156/156 tests, 47 065 / 49 386 =
  95.3 % lines, branch 25 293 / 30 110 = 84.0 %, `com` 97.2 %, `synchro`
  96.1 %, `canview` 89.7 %, `logview` 91.3 %, `videoview` 92.8 %, `tools`
  94.0 %. Packaging smoke in both COM and COM-free modes and
  `nexigen_configure_equivalence` in both modes pass. Full sequential
  eight-cell `NEXIGEN_ICEORYX2_SOURCE_DIR=$PWD/build-release-com/_deps/iceoryx2-src
  scripts/run-test-matrix.sh -j 64` passed all cells with zero failures:
  `debug-nocom` 133 total / 131 passed / 2 skipped (157 s), `debug-com`
  240 / 239 / 1 (319 s), `release-nocom` 133 / 131 / 2 (112 s), `release-com`
  240 / 239 / 1 (300 s), `tsan-nocom` 133 / 131 / 2 (276 s), `tsan-com`
  240 / 239 / 1 (443 s), `asan-nocom` 133 / 131 / 2 (174 s), `asan-com`
  240 / 239 / 1 (346 s); only the named pre-existing skips remain. After
  archive, facts: requirements 1 524 and scenarios 4 347 unchanged, ADRs
  60 → 61, archived changes 339 → 340; modules 19, headers 620 (567 public +
  53 detail), `source_cpp` 249, CLI tools 20 and capabilities 198 unchanged;
  `check_architecture_docs.py --write` is clean on a second pass and
  `--check-change-facts` reports archived after matches.

## Unreleased — test-architecture-hygiene

Split the two COM test monoliths into domain translation units, make tool-only
test sources visibly non-product in the coverage denominator, restore every
existing floor with real product tests, and root-cause the known logging and
synchro timing flakes (ADR 0061; no public API, hot-path, module, target or
floor change).

- **COM test split.** `tests/com/com_test.cpp` (3 481 lines) became shared
  support plus vocabulary, pub/sub, services, e2e, failures and thin main
  files; `tests/com/event_system_test.cpp` (2 537 lines) became shared support
  plus vocabulary, transport, waitset and thin main files. Existing
  `nexigen_com_tests` / `nexigen_event_system_tests` names, compile definitions,
  timeouts, suite order and check totals (1 385 / 785, 0 failed) are preserved;
  each file is ≤ 1 000 lines and CCN ≤ 15; only the two existing target source
  lists changed (`nexigen_configure_equivalence` green in COM and non-COM).
- **Product-only coverage.** `cmake/coverage_report.py` classifies `tools/`
  paths with a `tests/` segment or `_test`/`_tests` basename stem as a separate
  `test-only` count excluded from scored module/aggregate line and branch ratios
  while product headers exercised by tests still count; the exclusions table is
  unchanged (7 COM / 2 non-COM rows). `--self-test` covers the classifier and
  report contract and is registered as `nexigen_coverage_report_selftest`.
  Focused tests in existing colocated suites raise product-only `canview` to
  3 653 / 4 071 = 89.7 % and `tools` COM to 4 771 / 5 075 = 94.0 % with no
  floor/exclusion edit. Canonical tiers (sequential `-j 64`): non-COM
  26 917 / 27 846 = 96.7 % lines (branch 15 209 / 17 584 = 86.5 %), test-only 1
  file / 1 328 lines; COM viewer-enabled 47 028 / 49 335 = 95.3 % lines (branch
  25 233 / 30 019 = 84.1 %), `logview` 91.3 %, `videoview` 92.8 %, `canview`
  89.7 %, `tools` 94.0 %, test-only 29 files / 7 604 lines.
- **Timing-sensitive suites.** The synchro `generator faulted restart` flake was
  a test ordering race (clock fault armed before the first epoch event reached
  the collector); the test now pumps one event before arming the fault and
  replaces fixed sleeps in runner/integration tests with bounded event-driven
  waits. Logging idle wake bound and the superseded-barrier request handshake now
  use a generous bounded deadline and a `NEXIGEN_LOGGING_TESTING` request-count
  accessor instead of scheduler-sensitive 90 ms / 50 ms assumptions. The strict
  Release latency benchmark now keeps its pinned measurement placement through
  the metered/anti-spam and suppression windows (no threshold or product
  change). No retries, quarantine rows or production hot-path changes.
- **Decision record and docs.** Added `docs/adr/0061-test-architecture-hygiene.md`
  with baseline, split map, classification semantics, product-only coverage
  before/after tables, flake root causes and verification evidence; synchronized
  `docs/agents/quality-gates.md`, `docs/agents/architecture-rules.md`,
  `docs/architecture.md`, `docs/project-overview*.md` (+ paired Russian `.doc`),
  `docs/project-brief.md`, `quality/traceability.tsv`, safety traceability old
  file references and generated fact regions.
- **Verification.** `coverage_report.py --self-test`,
  `check_complexity.py --threshold 15`, `scripts/run-quality-gates.sh`,
  `check_ratchet.py --root .` (54 gates), `check_traceability.py`,
  `check_architecture_docs.py --root .` and `check_docs_links.py` green; both
  canonical coverage tiers re-run sequentially with `-j 64` green (non-COM
  50/50, 26 917 / 27 846 = 96.7 %, branch 15 209 / 17 584 = 86.5 %, ctest
  493.60 s; COM 156/156, 47 028 / 49 335 = 95.3 %, branch 25 233 / 30 019 =
  84.1 %, ctest 716.84 s). Stress loops: 100/100 Release COM logging (745 s),
  100/100 ASan COM synchro (190 s), 100/100 Release COM synchro (140 s).
  Targeted COM/event/logging/synchro tests, `nexigen_configure_equivalence`
  (COM and non-COM) and `nexigen_coverage_report_selftest` pass. Full
  sequential eight-cell `NEXIGEN_ICEORYX2_SOURCE_DIR=$PWD/build-release-com/_deps/iceoryx2-src
  scripts/run-test-matrix.sh -j 64` passed all cells with zero failures
  (`debug-nocom` 131/133, `debug-com` 239/240, `release-nocom` 131/133,
  `release-com` 239/240, `tsan-nocom` 131/133, `tsan-com` 239/240, `asan-nocom`
  131/133, `asan-com` 239/240; only the named pre-existing skips). After
  archive, facts: requirements 1 524 unchanged, scenarios 4 345 → 4 347, ADRs
  59 → 60, archived changes 338 → 339; modules 19, headers 620 (567 public +
  53 detail), `source_cpp` 249, CLI tools 20 and capabilities 198 unchanged.

## Unreleased — measurement-hardening

Harden the compile-surface measurement protocol so deterministic include-graph
metrics decide budget changes while sampled timing remains corroborating
evidence (ADR 0060; no runtime/API/build-surface change, no budget ceiling or
floor changes).

- **Header-cost protocol v1.** `cmake/measure_header_cost.py` adds `--warmup`
  (default 1) discarded warmups per header, rotated interleaved `--runs` rounds,
  `spread_pct` and `runs` after the seven existing columns, a protocol comment
  and a worst-spread summary; `--self-test` is compiler-free. Regenerated
  `quality/header-cost.tsv` with `--runs 5 --warmup 1` on `build-release-com`:
  41 rows × 9 columns, max median 1 594.0 ms, max p95/max 1 602.7 ms (were
  2 052.3 / 2 095.9 ms), worst spread 13.2 %
  (`metrics/instrument_helpers.hpp`), all maxima < 5 000 ms; sample composition
  and row order unchanged.
- **Release bar.** `cmake/release_bar.py::header_cost_verdict` parses the
  nine-column rows, rejects malformed/short/non-numeric rows, reports
  median/p95 plus worst spread and its header, keeps the 5 000 ms hard bound and
  adds no recorded-median comparison or spread gate; self-test fixtures cover
  the new shape, malformed rows and spread detail.
- **Incremental measurement.** `cmake/measure_build_budget.py` adds `--warmup`
  (default 1), rotated interleaved sample TUs, per-TU sample count/median/spread
  output and compiler-free `--self-test`, preserving the fixed five sample TUs,
  five-column build-budget TSV and report-only semantics. `quality/build-budget.tsv`
  changes only `incremental_p95_ms` 1 523.9 → 728.4 ms (Clang 21.1.8
  `build-tidy`, 15 samples over 3 present fixed sample TUs; a quiet re-run
  recorded 731.5 ms with 2.2–5.9 % spreads). All enforced rows are
  byte-identical.
- **Decision record and tests.** Added `docs/adr/0060-measurement-protocol.md`
  (graph metrics authoritative; timing corroborating; 15 % unchanged-control
  median-drift bound; protocol, costs, rejected alternatives and caveats);
  `quality/traceability.tsv` binds the two new CTest entries
  `nexigen_measure_header_cost_selftest` and
  `nexigen_measure_build_budget_selftest` (python3-missing SKIP blocks added).
- **Docs.** Updated `docs/agents/quality-gates.md`,
  `docs/agents/architecture-rules.md`, `docs/architecture.md`,
  `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md` (+ paired `.doc`), `quality/traceability.tsv`
  and generated fact regions.
- **Verification.** Targeted self-tests (`measure_header_cost.py`,
  `measure_build_budget.py`, `release_bar.py`, `check_build_budget.py`) and
  `check_can_client_header_cost.py --build-dir build-release-com` (median
  959.3 ms) pass; `ctest --test-dir build-release-com -L quality -j 64` passes
  47/47 quality tests; `scripts/run-quality-gates.sh`,
  `check_traceability.py`, `check_architecture_docs.py --root .`,
  `check_docs_links.py`, `check_vocabulary.py` and
  `check_build_budget.py --root .` are green. Canonical coverage tiers run
  sequentially with `-j 64`: non-COM 50/50 tests, 28 072 / 29 065 = 96.6 %
  lines / 15 871 / 18 680 = 85.0 % branches (ctest 272.05 s, coverage 293 s);
  COM 156/156 tests, 54 055 / 56 761 = 95.2 % lines / 27 448 / 33 765 = 81.3 %
  branches (ctest 420.48 s, coverage 482 s), no floor/exclusion changes. Full
  sequential eight-cell
  `NEXIGEN_ICEORYX2_SOURCE_DIR=$PWD/build-release-com/_deps/iceoryx2-src scripts/run-test-matrix.sh -j 64`
  passed all cells with zero failures: `debug-nocom` 130/132 (2 skipped,
  111 s), `debug-com` 238/239 (1 skipped, 303 s), `release-nocom` 130/132
  (101 s), `release-com` 238/239 (279 s), `tsan-nocom` 130/132 (230 s),
  `tsan-com` 238/239 (434 s), `asan-nocom` 130/132 (314 s), `asan-com` 238/239
  (415 s); only the named pre-existing `can_vcan_smoke` and COM-free
  `nexigen_install_surface_test` skips remain. `graphify update .` and OpenSpec
  archive completed (`openspec/changes/archive/2026-12-20-measurement-hardening`);
  facts after archive: requirements 1 523 → 1 524, scenarios 4 342 → 4 345,
  ADRs 58 → 59, archived changes 337 → 338; modules 19, headers 620
  (567 public + 53 detail), `source_cpp` 249 and CLI tools 20 unchanged.
  `check_architecture_docs.py --write` updated the fact regions, a second
  `--write` updated 0 documents, and `--check-change-facts` on the archived
  change reports archived after matches.

## Unreleased — compile-surface-wave3

Remove the full `nlohmann/json.hpp` parser from inline diagnostic/template JSON
headers without adding a public header, support header, `.cpp`, module, edge or
target (ADR 0059; byte-identical JSON/diagnostics, no runtime or hot-path change).

- **Metrics.** `metrics/metric_record.hpp` and
  `metrics/instrument_helpers.hpp` use `nlohmann/json_fwd.hpp`; the former
  inline `classification_json`, the six concrete instrument `to_json` payload
  writes and `CompositeMetricSink`'s write-only template delegate to compiled
  non-template writers in `src/metrics/snapshot_format.cpp`; 17 public
  `metrics` headers become parser-free (`metric_record` closure 13,
  `metric_snapshot` 17, `instrument_helpers` 18).
- **Tracing.** `tracing/span_record.hpp` uses `json_fwd` + `enum_engine`, with
  `SpanAttributeType` ADL bodies moved to `src/tracing/vocabulary_json.cpp`;
  `tracer.hpp`, `scoped_span.hpp` and `composite_trace_sink.hpp` keep their
  inline `to_json` templates but delegate to compiled writers in
  `src/tracing/record_format.cpp` (no `from_json` added for factory-bound live
  handles). 12 public `tracing` headers become parser-free (`span_record` 9,
  `tracer` 15, `scoped_span` 13, `composite_trace_sink` 15).
- **App / logging / exec.** `app/supervision_settings.hpp` moves its readers
  and both `from_json` bodies into `src/app/supervision_settings.cpp` and uses
  `json_fwd`; `logging/log_daemon_config.hpp` switches to `json_fwd`;
  `exec/instance/detail/instance_stop.hpp` includes
  `exec/resource/resource_metadata.hpp` directly (closure 14 → 7) while its
  `.cpp` keeps the file-I/O/JSON includes; `app/detail/application_impl_definitions.hpp`
  and `telemetry_core_impl.hpp` become transitively parser-free and lose one
  closure each (149 → 148, 95 → 94).
- **Budgets and JSON-free list.** `cmake/json-free-headers.txt` gains 35
  previously parser-free public headers (3 app, 2 exec-control metrics,
  1 logging, 17 metrics, 12 tracing; 207 → 242 entries). `quality/build-budget.tsv`
  lowers `json_reach_share` 7.9 → 1.8 % (45/567 → 10/567), `json_direct_carriers`
  16 → 8 with ADR 0059 cited; `public_headers` 567, `header_ratio` 1.422,
  `header_closure_over_50` 3 and `source_cpp` 249 stay unchanged. Eight direct
  JSON keepers and 10 reachable public headers are recorded as the floor.
- **Sampled cost.** `cmake/header-cost-sample.txt` grows 35 → 41 headers (new
  samples `tracing/tracer.hpp`, `tracing/scoped_span.hpp`,
  `tracing/composite_trace_sink.hpp`, `metrics/instrument_helpers.hpp`,
  `app/supervision_settings.hpp`, `logging/log_daemon_config.hpp`); the release
  COM measurement records all 41 maxima below 5 000 ms (max 2 095.9 ms; changed
  samples dropped 28–43 % despite host drift).
- **Docs and facts.** Added `docs/adr/0059-compile-surface-wave3.md`; updated
  `docs/agents/quality-gates.md`, `docs/agents/architecture-rules.md`,
  `docs/architecture.md`, `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md` (+ regenerated
  `docs/project-overview-rus.doc`), `quality/traceability.tsv` and generated
  fact regions. Facts after archive: requirements 1 522 → 1 523, scenarios
  4 339 → 4 342, ADRs 57 → 58, archived changes 336 → 337; headers 620
  (567 public + 53 detail), `source_cpp` 249, modules 19, CLI tools 20
  unchanged.
- **Verification.** Targeted Debug COM-free (6/6) and Release COM (13/13,
  including configure equivalence and install surface) checks are green;
  `tests/packaging/smoke_test.sh build-release-com` passes (standalone public
  headers and installed JSON consumers); `scripts/run-quality-gates.sh` and
  static gates are green. Canonical coverage tiers run sequentially with
  `-j 64`: non-COM 50/50 tests, 28 072 / 29 065 = 96.6 % lines / 15 871 /
  18 680 = 85.0 % branches; COM 156/156 tests, 54 057 / 56 761 = 95.2 % lines
  / 27 449 / 33 765 = 81.3 % branches, `metrics` 96.8 %, `tracing` 96.9 %,
  `com` 97.2 % (branch 87.4 %). The first COM coverage pass caught the new
  double-gauge/exponential-scale writers at metrics 96.5 % against 96.6 %; two
  existing-suite serialization assertions closed the gap without changing any
  floor or exclusion. Full sequential eight-cell matrix
  (`NEXIGEN_ICEORYX2_SOURCE_DIR=$PWD/build-release-com/_deps/iceoryx2-src scripts/run-test-matrix.sh -j 64`)
  passed all eight Debug/Release/TSan/ASan × COM/COM-free cells with zero
  failures: `debug-nocom` 128/130 (2 skipped, 118 s), `debug-com` 236/237
  (1 skipped, 312 s), `release-nocom` 128/130 (119 s), `release-com` 236/237
  (312 s), `tsan-nocom` 128/130 (241 s), `tsan-com` 236/237 (446 s),
  `asan-nocom` 128/130 (148 s), `asan-com` 236/237 (396 s); only the named
  pre-existing `can_vcan_smoke` and COM-free `nexigen_install_surface_test`
  skips remain. Facts after archive: requirements 1 522 → 1 523, scenarios
  4 339 → 4 342, ADRs 57 → 58, archived changes 336 → 337; headers 620,
  `source_cpp` 249, modules 19 and CLI tools 20 unchanged.

## Unreleased — coverage-debt-wave2

Close the six remaining dated coverage targets with deterministic tests and
ratchet them to their measured values (ADR 0058; no production behavior, API,
floor reduction or exclusion changes).

- **Hardware tools (`tools-hw` → 100.0 %).** The coverage CTest filter now runs
  the deterministic `nexigen_canrx_hw_help` / `nexigen_cantx_hw_help` tests;
  `nexigen_can_tool_cli` and `tests/tools/can_tool_cli_test.sh` exercise both
  hardware binaries' help, invalid/missing options and `NotInitialized`
  fail-fast paths. Shared rx/tx orchestration moved to
  `tools/detail/can_hw_tool.hpp` (templated runtime factory/driver; thin
  `main.cpp` wrappers pass `VendorCanDriver`), added to the `tools-hw` bucket
  in `cmake/coverage_report.py`; `nexigen_can_tool_common_tests` drives it
  with a fake runtime and `FakeCanDriver`.
- **`hw` → 100.0 % non-COM / 96.2 % COM.** Extended `tests/hw/can/` vocabulary,
  transport and bridge suites for `CanChannelConfig`, service names,
  capabilities, channel sets/tracker, default batch fallback,
  `VendorCanDriver`, `VirtualCanDriver`, `CanReceiver`, `CanTransmitter` and
  `CanPublisher` success/error/rollback/status paths.
- **`com` line ≥ 97.0 %, branch ≥ 85.0 %.** Extended existing `tests/com/`
  event-system and COM suites for event consumer/set/waitset/field/schema,
  pub/sub and request-response error branches, e2e wrappers/codec, partial and
  empty meter bindings, variable publisher exhaustion/move assignment, sample
  move assignment and video-frame validation; measured **2 672 / 2 750 = 97.2
  %** lines (branch **1 092 / 1 249 = 87.4 %**).
- **Viewers aggregate `com-viewers` → 95.2 %.** Added deterministic canview
  session-export format/error and config path/validation tests; canonical COM
  viewer aggregate measures **53 997 / 56 706 = 95.2 %** (branch **27 431 /
  33 748 = 81.3 %**) with `canview` 91.0 %, `logview` 93.2 %, `videoview` 94.7
  % and `tools` 94.1 %.
- **Fixture and sanitizer notes.** Updated `tests/quality/validate_script_test.py`
  expectations for the new `com-viewers` floor `95.2` and closed module rows
  (`tools-hw=100.0`, `com=97.1`, `hw=96.2`). The virtual-driver open/close
  contract tests are skipped only in the TSan cell (`NEXIGEN_BRIDGE_TSAN`)
  because the existing virtual-driver wait-loop shares the `EventConsumerSet`
  with channel mutation; the canonical non-TSan coverage tier exercises them
  (accepted and documented in ADR 0058).
- **Ratchet (ADR 0058).** Closed the dated rows `coverage.module tools-hw`
  (`100.0 100.0 -`), `coverage.module hw` (`96.2 96.2 -`),
  `coverage.module.com hw` (`96.2 96.2 -`), `coverage.module com`
  (`97.1 97.1 -`), `coverage.branch com` (`87.3 87.3 -`) and
  `coverage.total com-viewers` (`95.2 95.2 -`), all citing
  `0058-coverage-debt-wave2.md`; every other row is unchanged and no
  exclusion was added (`cmake/coverage-exclusions.tsv` remains 7 files / 14
  lines).
- **Docs and facts.** Added `docs/adr/0058-coverage-debt-wave2.md` and updated
  `docs/agents/quality-gates.md`, `docs/architecture.md`,
  `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md` (+ regenerated
  `docs/project-overview-rus.doc`), `README.md`, `quality/traceability.tsv` and
  the canonical fact regions (ADRs 56 → 57; archived changes 335 → 336 after
  archive; capabilities 198, requirements 1 522, scenarios 4 339, headers 620
  (567 public + 53 detail), `source_cpp` 249, modules 19, CLI tools 20).
- **Verification.** Canonical `--tier coverage` (50/50 tests; 28 015 / 29 012 =
  96.6 %, `hw` 197 / 197 = 100.0 %), `--tier coverage-com` (156/156 tests;
  53 997 / 56 706 = 95.2 %, `com` 97.2 % line / 87.4 % branch, `hw` 96.2 %,
  `tools-hw` 100.0 %, `canview` 91.0 %, `logview` 93.2 %, `videoview` 94.7 %)
  and `--tier viewers` (24/24) are green with the new floors; the full
  sequential eight-cell matrix (`scripts/run-test-matrix.sh -j 64`) passed all
  Debug/Release/TSan/ASan × COM/COM-free cells with zero failures (per-cell
  results in ADR 0058).

## Unreleased — harden-closeout-checks

Harden the change close-out checks without changing runtime, production code,
thresholds or coverage.

- **Active `before` enforcement in the normal gate.**
  `check_active_changes(root, facts=None)` in
  `cmake/check_architecture_docs.py` now compares every active change's parsed
  `expected-facts.tsv` `before` column against the computed facts and reports
  deterministic per-fact errors naming the change path, fact, expected `before`
  and actual value (plus a defensive message when a computed fact is missing).
  `run()` passes its already-computed facts; `--write` prints the errors and
  `architecture-facts: N mismatch(es)` and returns 1 before rewriting any fact
  region. Missing/malformed file diagnostics, `archive` exclusion,
  `--show-facts`, `--self-test` and `--check-change-facts` contracts stay
  unchanged.
- **Structured amendment fact entries.** `validate_amendment()` now requires a
  structured start-of-line `<fact>: <actual>` or `<fact> = <actual>` entry for
  each mismatched fact via `_has_structured_fact_line()` (optional `-`/`*`
  bullet and markdown backticks/bold, underscores or spaces, optional trailing
  text) and reports
  `missing structured fact line for \`<key>\` with actual value <actual>`.
  Prose-only mentions and wrong values no longer satisfy the check; the exact
  `amendment.md` reference and `Date:`/`Status:` rules are preserved.
- **Tests and docs.** Extended `cmake/check_architecture_docs.py --self-test`
  (39 → 46 scenarios) with active `before` mismatch, structured form acceptance
  and prose-only rejection; extended
  `tests/quality/architecture_docs_gate_test.py` (46 → 51 tests) with normal
  gate active mismatch, `--write` refusal, structured form cases and prose-only
  failure; updated `tests/quality/architecture_facts_integration_test.py`
  fixtures and real-amendment regression to use the structured matcher; updated
  `docs/agents/quality-gates.md` Archive facts verification and the
  `quality/architecture-facts` traceability note.
- **Facts after archive:** scenarios `4337 → 4339` (+2) and
  `archived_changes 334 → 335`; capabilities 198, requirements 1522, ADRs 56,
  modules 19, headers 620 (567 public + 53 detail), `source_cpp` 249 and
  `cli_tools` 20 unchanged. `--write` refreshed all five generated fact
  regions.

## Unreleased — enforce-change-closure

Enforce the change close-out contract in the normal static gate and tighten
amendment reference matching without changing runtime, production code,
thresholds or coverage.

- **Active `expected-facts.tsv` enforcement.** `cmake/check_architecture_docs.py`
  now adds `check_active_changes(root)` to the normal architecture-docs check
  (`run()` in check and `--write` modes), so
  `scripts/run-quality-gates.sh`, the git hooks, CTest and
  `scripts/validate.sh` fail when any active change directory under
  `openspec/changes/<slug>` lacks a valid `expected-facts.tsv`. Missing or
  malformed files report the full change-relative path and parser row/missing
  key; archived legacy changes without the file remain accepted.
  `parse_expected_facts()` accepts an optional `source` label for full-path
  diagnostics, while `--show-facts`, `--self-test` and `--check-change-facts`
  keep their existing behavior.
- **Exact amendment reference.** `validate_amendment()` replaces the
  `"amendment.md" in text` substring test with the exact
  `AMENDMENT_REFERENCE` filename/path token regex, accepting bare, relative,
  directory-prefixed and markdown-link references while rejecting longer names
  such as `old-amendment.md` and `amendment.md.bak`.
- **Tests and docs.** Extended `cmake/check_architecture_docs.py --self-test`
  with active-change and exact-reference scenarios (39 total);
  `tests/quality/architecture_docs_gate_test.py` with normal-gate missing,
  valid, malformed and legacy-archive active-change cases plus exact versus
  substring amendment references (46 tests);
  `tests/quality/architecture_facts_integration_test.py` with a shared-runner
  entrypoint test for an active change missing `expected-facts.tsv` (6 tests);
  updated `docs/agents/quality-gates.md` and the
  `quality/architecture-facts` traceability note.
- **Facts after archive:** requirements `1521 → 1522` (+1), scenarios
  `4333 → 4337` (+4) and `archived_changes 333 → 334`; capabilities 198, ADRs
  56, modules 19, headers 620 (567 public + 53 detail), `source_cpp` 249 and
  `cli_tools` 20 unchanged. `--write` refreshed all five generated fact
  regions.

## Unreleased — docs-drift-recursive-safety

Extend the documentation drift gate to scan nested article and safety
documentation recursively without changing gate rules, allowlist semantics or
runtime/production code.

- **Recursive articles and safety scope.** `cmake/check_docs_links.py`
  `active_documents()` now collects `docs/articles/**/*.md` via `rglob` and adds
  `docs/safety/**/*.md` when present, keeping sorted/dedup/allowlist filtering
  and avoiding whole-`docs/` recursion over the `docs/specs` symlink. Updated the
  module docstring and `docs/agents/quality-gates.md` scope text; active document
  count rises `275 → 277` with `docs/articles/hw/can.md` and
  `docs/safety/traceability.md`.
- **Tests.** Extended `cmake/check_docs_links.py --self-test` with clean nested
  article/safety fixtures and broken-link, missing-backticked-path and forbidden
  token failure cases in both scopes; extended
  `tests/quality/docs_drift_gate_test.py` with six dedicated nested-article and
  safety tests (32 → 38 tests).
- **Spec and traceability.** Updated the `quality/docs-drift` requirement to name
  `docs/articles/**/*.md` and `docs/safety/**/*.md` and added one scenario;
  updated the `quality/docs-drift` traceability note.
- **Facts after archive:** `scenarios 4332 → 4333`, `archived_changes 332 → 333`;
  capabilities 198, requirements 1521, ADRs 56, modules 19, headers 620
  (567 + 53), `source_cpp` 249 and `cli_tools` 20 unchanged. `--write`
  refreshed all five generated fact regions.

## Unreleased — close-archive-tails

Close the five stale archived task tails so `openspec validate --archived` is
green across the whole archive, and record the closure rule. No runtime,
production code, spec behavior or threshold changes.

- **Closed archived task tails (Archive closure 2026-12-19).**
  - `2026-11-07-refactor-logging-json-deserialization`: marked the final archive
    task complete — archived at this path in `9fe318d`, all 19 substantive tasks
    complete.
  - `2026-11-11-refactor-complexity-hotspots`: marked task 6.4 complete after
    re-verifying `check_naming.py` and `check_result_value.py` exit 0, static
    ladder green, `clang-format --dry-run --Werror` clean on surviving `a7e7929`
    C++ files, and `graphify-out/` current.
  - `2026-11-27-add-canview-view-titles`: marked task 5.2 complete — archived in
    `e07140e`, altered spec `openspec/specs/hw/can/viewer/spec.md`.
  - `2026-11-27-fix-com-multi-publisher-sequence`: marked task 6.2 complete —
    archived in `e07140e`, altered spec
    `openspec/specs/com/event-system/spec.md`.
  - `2026-12-17-app-compile-surface-wave2`: marked task 5.1 complete —
    verification debt closed by archived `2026-12-17-close-full-test-matrix`
    (8/8 matrix cells PASS on `HEAD 9ab088f` plus applied working tree).
- **Archive-tail rule.** Added item 6 to `### Archive facts verification` in
  `docs/agents/quality-gates.md`: `openspec validate --archived` must stay green;
  a resolved or superseded unchecked task in an archived change is marked `[x]`
  with a short evidence note appended, never deleted or left red.
- **Facts after archive:** `archived_changes 331 → 332`; capabilities 198,
  requirements 1521, scenarios 4332, ADRs 56, modules 19, headers 620 (567 + 53),
  `source_cpp` 249 and `cli_tools` 20 unchanged. `--write` refreshed all five
  generated fact regions.

## Unreleased — change-closure-facts

Add a mechanical close-out contract for change facts without changing runtime,
production code, thresholds or coverage.

- **`--check-change-facts <dir>`.** Extended `cmake/check_architecture_docs.py`
  with a read-only mode that parses each change's strict
  `expected-facts.tsv` (`# fact<TAB>before<TAB>after`, all canonical facts),
  verifies active changes against `before` and archived changes against `after`,
  and rejects missing/malformed files, invalid change paths or `--write`
  combinations with exit 2. Active mismatches exit 1; archived mismatches exit 1
  unless a valid referenced `amendment.md` records `Date:`/`Status:`, every
  mismatched fact name and its actual value, and is pointed to from the change
  artifacts.
- **Tests.** Extended `--self-test` (parsing, active/archived classification and
  amendment validation), `tests/quality/architecture_docs_gate_test.py`
  (all match/mismatch/amendment/exit-2/read-only/CLI scenarios) and
  `tests/quality/architecture_facts_integration_test.py` (entrypoint scenarios
  plus a regression fixture modeled on the real
  `docs-residual-sync-rus-export/amendment.md`).
- **Docs and traceability.** Documented the `expected-facts.tsv` and
  `--check-change-facts` close-out flow (active check, post-archive `--write`,
  archived check, amendment exit codes; fast quality gates do not run the
  selected-change mode) in `docs/agents/quality-gates.md` and noted the mode in
  `quality/traceability.tsv`.
- **Facts after archive:** requirements `1519→1521` (+2), scenarios `4325→4332`
  (+7), archived_changes `330→331`; capabilities 198, ADRs 56 and all other
  facts unchanged. `--write` refreshed all five generated fact regions.

## Unreleased — archive-integrity-reconcile

Reconcile the archived `2026-12-19-docs-residual-sync-rus-export` record with
the final facts and document the archive-integrity process rule. No runtime,
production code or spec behavior changes.

- **Post-archive amendment.** Added
  `openspec/changes/archive/2026-12-19-docs-residual-sync-rus-export/amendment.md`
  recording the closure facts (`capabilities 198`, `requirements 1519`,
  `scenarios 4325`, `ADRs 56`, `archived_changes 329`, becoming `330` when this
  reconciliation change is archived), the post-archive split of
  `quality/docs-drift` from 4 requirements / 11 scenarios through the archived
  3-block delta into 6 requirements / 14 scenarios, and the authoritative main
  spec path.
- **1517 → 1519 reconciliation.** Annotated every stale `1517` claim in the
  archived `proposal.md`, `design.md` and `tasks.md` with a post-archive note
  naming the actual requirements count `1519` and pointing to `amendment.md`,
  without rewriting historical expectations or archived delta specs.
- **Process rule.** Added `### Archive facts verification` to
  `docs/agents/quality-gates.md`: compare `check_architecture_docs.py
  --show-facts` against expected facts before close-out, refresh with `--write`
  after archive and verify final values, require a new change for post-archive
  spec restructures (or an append-only amendment and annotations if folded into
  an archived change), and keep archived deltas historical while
  `openspec/specs/` remains authoritative.
- **Verification.** `openspec validate archive-integrity-reconcile --strict`,
  `check_docs_links.py --root .` (275 active documents) and `--self-test`,
  `check_architecture_docs.py --root .` and `scripts/run-quality-gates.sh`
  passed; facts refreshed after archive for `archived_changes 329 → 330` only.

## Unreleased — docs-residual-sync-rus-export

Close the residual documentation drift outside the original gate scope and
harden the Russian Word-export helper without touching production code, public
headers, CMake targets, thresholds, coverage floors or `.doc` binaries.

- **Migrated stale articles and prose.** Rewrote `docs/articles/app.md` around
  `Application<Policy>`/`TelemetryCore<Policy>`, the stateless policy hooks,
  `Application::create/run/shutdown`, `TimeBaseMode`, current CLI options,
  `StopReason`, settings/identity types and examples. Reworked the stale
  `Infrastructure` sections/examples in `docs/articles/logging.md` to
  `TelemetryCore` and current logging settings/policy APIs, updated
  `chrono`, `metrics` and `platform` articles to `Application`/`TelemetryCore`
  ownership, and replaced the legacy `App` facade wording in `docs/metrics.md`
  and `docs/metrics-rus.md`.
- **Cleaned normative spec vocabulary.** Applied 16 capability deltas
  (`app/telemetry-layout`, `chrono/stamp-source`, `chrono/time-format`,
  `diagnostics/examples`, `diagnostics/scoped-stopwatch`,
  `examples/app-quickstart`, `exec/instance-lifecycle`,
  `exec/process-supervision`, `hw/can/client`, `logging/file-logger`,
  `logging/logging-settings`, `metrics/metric-provider`, `quality/docs-drift`,
  new `quality/docs-export`, `quality/target-ownership`,
  `tracing/tracer-provider`) and made the four direct main-spec edits
  (`app/settings` scenario title, `diagnostics/stopwatch` purpose/requirement/
  scenario title, `app/runtime` and `examples/app-quickstart` purpose). Legacy
  identifiers and stale `src/exec/...` paths are gone from specs except the
  single reviewed illustrative `quality/docs-drift` scenario line.
- **Expanded the docs drift gate.** `cmake/check_docs_links.py` now audits
  `docs/articles/*.md` for links, paths and forbidden tokens, and
  `openspec/specs/**/*.md` for links and forbidden tokens while intentionally
  skipping backticked path resolution in normative specs. Added legacy facade
  token patterns (`` `App` ``, `App<...`, `app::App`, `App::`), the reviewed
  line-scoped `term` allowlist row for the `quality/docs-drift` example, and
  self-test/fixture coverage for article paths/links/tokens, spec failures,
  retired spec paths, facade tokens, contextual allowlist exemptions,
  clean-tree scope and read-only/fail-closed behavior. Updated
  `docs/agents/quality-gates.md` and the gate runner header comment.
- **Hardened Word export.** Registered
  `nexigen_regenerate_rus_docs_selftest` in `tests/CMakeLists.txt` (quality
  label, timeout 120, Python-absent skip fallback) running
  `scripts/regenerate-rus-docs.py --self-test` without LibreOffice. Added the
  explicit manual release-checklist policy to `docs/agents/quality-gates.md`,
  `.opencode/skills/component-docs/SKILL.md` and the helper docstring/help:
  `.doc` binaries are never regenerated by fast gates/CI; after changing
  `docs/*-rus.md`, run the helper manually and commit the paired
  `docs/*-rus.doc` files; missing `soffice` fails before modifying any target.
- **Specs, traceability and facts.** Archived the change as
  `2026-12-19-docs-residual-sync-rus-export`; added the `quality/docs-export`
  traceability row bound to `nexigen_regenerate_rus_docs_selftest`, refreshed
  the `quality/docs-drift` note, and regenerated architecture facts:
  capabilities `197 → 198`, requirements `1515 → 1517` (and `1519` after the
  post-archive split of the two long `quality/docs-drift` requirement bodies
  into behavior-scoped requirements), scenarios `4318 → 4325`, archived changes
  `328 → 329`; all other facts unchanged.
- **Verification.** `openspec validate docs-residual-sync-rus-export --strict`,
  expanded `check_docs_links.py --root .` (275 active documents, clean) and
  `--self-test`, `tests/quality/docs_drift_gate_test.py`,
  `scripts/regenerate-rus-docs.py --self-test` (including the
  missing-LibreOffice fail-closed path), `check_architecture_docs.py`,
  `check_traceability.py`, CTest `nexigen_regenerate_rus_docs_selftest` /
  `nexigen_docs_links_gate*` and `scripts/run-quality-gates.sh` passed. No
  `docs/*-rus.doc` was regenerated or modified; future `.doc` refresh remains a
  manual release-checklist step by design.

## Unreleased — docs-desync-sync

Synchronize the active hand-written documentation with the current tree, without
changing production code, public headers, targets, gates, thresholds or spec
behavior.

- **README sync.** Rebuilt the `nexigen::app` section around `Application<Policy>` /
  `TelemetryCore<Policy>`, the policy hooks and `TelemetryIdentity`, current CLI
  options and settings pipeline (`AppSettingsPaths`, `app::Settings`, `RunIdentity`,
  `TelemetryPaths`); replaced the `nexigen::runner` section with `nexigen::exec`
  (`nexigen_exec`, `ExecutionManager`, `nexigen-exec`); updated logging, metrics,
  tracing and chrono API names/headers/snippets; rewrote the coverage section for
  the `quality/ratchet.tsv` contract and canonical `coverage`/`coverage-com`/`viewers`
  tiers; synced hub/install/example descriptions (`nexigen-exec`,
  `execution_manager.jsonl`).
- **Renamed `docs/runner-suite.md` → `docs/exec-suite.md`** and rewrote it for
  `nexigen-exec`, the execution-manager log paths, manifest tables, metadata names
  and thread-affinity contract; updated inbound links and the exec/hub/thread
  articles' source paths and type names.
- **Synced article paths, names and links.** Metrics (promoted
  `thread_slot`/`sharded_scalar`/`welford` headers, `MetricProviderConfig`,
  `detail::CounterStorage`/`detail::GaugeStorage`, `TelemetryCore`/`Application`),
  chrono/time-base (`TelemetryCore`, promoted `domain_map`/`time_base_seqlock`
  paths), PHM (`contracts/recovery_action.hpp`), observability/telemetry
  (`BootstrapDiagnostics`, archived CANopen paths), tracing (`trace_context.hpp`,
  relative example links) and the low-latency guide (`Application::run(tick)`).
- **Refreshed backlog and quality prose.** `TODO.md` §JSON now records the current
  `7.9 % (45/567)` / 16 direct-carrier baseline with the actual carrier list;
  `docs/project-brief.md` app/definitions-support/viewer/coverage/CI/backlog rows;
  `docs/project-overview-rus.md` 12-gate release bar, measured quality table and
  goals; `docs/project-overview.md` `Application`/`TelemetryCore` rows;
  `docs/architecture.md` §11 12-gate table; removed the duplicate `# Changelog`
  heading.
- **Verification.** `openspec validate docs-desync-sync --strict`,
  `python3 cmake/check_architecture_docs.py --root .` (facts unchanged before
  archive; after archive `archived_changes 324 → 325`, all other counts unchanged),
  `scripts/run-quality-gates.sh`, and the active-doc path/link/legacy-token audit.

## Unreleased — coverage-viewer-tiers

Close the viewer/tool coverage gap by making the canonical COM coverage tier
configure and score all three headless viewers, giving viewer-enabled COM
coverage its own aggregate scope, and raising the viewer/tool floors to their
measured targets (ADR 0057; delta in `quality/coverage`).

- **Canonical COM coverage tier includes the viewers.** `scripts/validate.sh
  --tier coverage-com` and the CI `coverage-com` job now configure
  `-DNEXIGEN_BUILD_{CANVIEW,LOGVIEW,VIDEOVIEW}=ON` with all three `*_GUI=OFF`
  alongside coverage, COM, MCAP and fault injection, so the existing `coverage`
  target builds and scores the three headless viewer buckets and enforces their
  module floors. The fast `--tier viewers` headless contract tier is unchanged.
- **Aggregate scope validation.** `cmake/Coverage.cmake` selects
  `coverage.total com-viewers` for COM plus all three viewers, keeps `com` for
  COM without viewers and `-` for non-COM, rejects partial viewer coverage
  configurations with an error naming all three build options, and fails
  configure when the selected aggregate row is absent instead of silently
  disabling the aggregate gate. Existing COM module floors and `.com` overrides
  remain in force. `tests/quality/validate_script_test.py` adds the
  `coverage-com` command contract test under `nexigen_validate_script_test`,
  and real CMake configure probes cover `com-viewers`, stock `com`/`-`,
  partial-viewer rejection and missing-row failure. `cmake/coverage_report.py
  --self-test` also checks failing aggregate/module floor diagnostics name the
  gate.
- **Targets and ratchet.** `quality/ratchet.tsv` adds
  `coverage.total com-viewers 94.7 95.0 2027-03-31
  0057-viewer-coverage-tiers.md` and raises `coverage.module logview` and
  `coverage.module videoview` to `88.0 88.0 -`, `coverage.module tools` and
  `coverage.module.com tools` to `94.0 94.0 -`, all referencing ADR 0057; the
  stock `-`/`com` rows and all other rows are unchanged.
- **Coverage-debt tests (tests/scripts only).** Extended existing suites for
  `logview` (`logview_model_test.cpp`, `logview_transport_test.cpp`,
  `ui_scale_cli_test.sh`), `videoview` (`model_test.cpp`, `cli_test.cpp`,
  `cli_contract_test.sh`), and `tools` (CAN option/client/CLI tests, export
  CLI/MCAP tests and scripts, logd/chronod/exec/hub/sm/recd/phmd/em/traced
  scripts and helpers, `tests/tools/recd_producer.cpp`,
  `tests/logging/log_daemon_test.cpp`, `tests/hub/hub_cli_test.sh`,
  `tests/hw/can/can_virtual_e2e.sh`). MCAP-only export test code is compiled
  only when `NEXIGEN_ENABLE_MCAP=ON` (`NEXIGEN_HAS_MCAP` on the test target),
  keeping the non-COM denominator honest, and the exception-enabled MCAP
  adapter now receives the build-mode RTTI flag required by the RTTI gate. The
  GUI-aware viewer CLI contracts keep headless-only assertions out of
  GUI-enabled trees via OpenGL-linkage detection. No production source, public
  header, target, link edge, exclusion or behavior changed.
- **Docs, spec and facts.** Added ADR 0057, updated `docs/agents/quality-gates.md`,
  `docs/architecture.md`, `docs/project-brief.md`, `quality/traceability.tsv`
  and the `quality/coverage` delta spec; archived the change and refreshed the
  generated architecture facts.
- **Verification.** Canonical `scripts/validate.sh --tier coverage` passed
  (50/50 tests; total 27 970 / 29 003 = 96.4 %, `tools` 2 744 / 2 840 = 96.6 % (branch 1 611 / 2 158 = 74.7 %));
  `scripts/validate.sh --tier coverage-com` passed (154/154 tests;
  total 53 481 / 56 466 = 94.7 %, `logview` 4 744 / 5 089 = 93.2 % (branch 1 887 / 2 549 = 74.0 %), `videoview` 2 266 / 2 393 = 94.7 % (branch 1 152 / 1 715 = 67.2 %),
  `canview` 5 986 / 6 665 = 89.8 % (branch 2 251 / 3 193 = 70.5 %), `tools` 6 445 / 6 852 = 94.1 % (branch 3 635 / 4 842 = 75.1 %)). `scripts/validate.sh --tier
  viewers --j 64` passed; targeted viewer-GUI COM tests passed unchanged;
  configure probes verified scope selection/partial rejection/missing row;
  static gates including complexity (CCN ≤15) and traceability passed; full
  sequential eight-cell matrix `scripts/run-test-matrix.sh -j 64` passed with
  zero failures (skips `can_vcan_smoke` and `nexigen_install_surface_test` in
  non-COM only; `debug-nocom` 124/126 103 s, `debug-com` 232/233 419 s,
  `release-nocom` 124/126 98 s, `release-com` 232/233 283 s, `tsan-nocom`
  124/126 245 s, `tsan-com` 232/233 430 s, `asan-nocom` 124/126 115 s,
  `asan-com` 232/233 311 s). Facts after archive: requirements
  1 510 → 1 511, scenarios 4 304 → 4 307, ADRs 55 → 56, archived changes
  323 → 324; capabilities 196, headers 620, `source_cpp` 249, modules 19,
  CLI tools 20, targets 32, edges 68 and build budget unchanged.

## Unreleased — viewer-ui-convergence

Extend `tools/viewer-common` with the shared GUI-free pane descriptor and
process CPU-time helper, pin all three viewers' fixed pane tables with headless
golden tests and couple fixed window titles/dock names to those tables
(ADR 0056; spec delta in `quality/viewer-common`).

- **Shared GUI-free layer.** Added header-only
  `tools/viewer-common/include/nexigen/viewer/pane_spec.hpp`
  (`nexigen::viewer::PaneSpec` with `label` and `id`) and
  `tools/viewer-common/include/nexigen/viewer/process_time.hpp`
  (`nexigen::viewer::process_cpu_ns()` over `CLOCK_PROCESS_CPUTIME_ID` with
  unchanged zero-on-failure behavior). No `.cpp`, target, link edge or install
  entry was added; `viewer_common_test.cpp` now covers `PaneSpec`
  default/aggregate initialization and monotonic positive process-time samples.
- **Per-viewer pane tables and golden pane-list tests.** Added private
  `ui/pane_table.{hpp,cpp}` (`pane_specs()`, `pane_label()`) for canview
  (`Toolbar`, `Channels & CANopen`, `Inspector`, `Status`, `Heatmap`) and
  logview (`Toolbar`, `Sources`, `Workspace`, `Inspector`, `Minimap`,
  `Status`), and migrated videoview's `ui/pane_spec.{hpp,cpp}` to
  `ui/pane_table.{hpp,cpp}` (`Streams`, `Video`, `Controls`, `Stats`) over the
  shared type. Fixed window titles and default dock-layout names now call
  `pane_label()`, preserving every literal string, draw order, dock geometry
  and scripted UI output; dynamic per-view windows, modals/popups and
  conditional auxiliary panels stay outside the tables. Extended
  `nexigen_canview_tests` and `nexigen_logview_tests` with headless
  `tests/pane_list_test.cpp` (and logview's small `pane_list_test.hpp`) and
  extended `nexigen_videoview_tests/pane_list_test.cpp`; no new CTest name,
  target or GUI dependency was added to the headless tests.
- **Process-time deduplication.** Removed the three duplicate
  `process_cpu_ns()` bodies/declarations from canview, logview and videoview;
  their resource sampling calls `viewer::process_cpu_ns()`. Monotonic clock
  sampling stays per-viewer (`steady_clock` in canview/videoview,
  `CLOCK_MONOTONIC_RAW` in logview).
- **Budget, spec and docs.** Four new `tools/` translation units move the
  reference `header_ratio` denominator 395 → 399 and measured value to
  567 / 399 = 1.421; `quality/build-budget.tsv` lowers the ceiling
  1.436 → 1.422. Updated `quality/traceability.tsv`, added ADR 0056 with the
  measured baseline and unify/keep/defer inventory, updated
  `docs/agents/{monitor-tool-recipe.md,quality-gates.md}`,
  `docs/architecture.md`, `GLOSSARY.md`, `GLOSSARY_RUS.md` and generated
  architecture facts; `tools/support/ui` is not created and
  `tools/viewer-common` remains the single shared viewer layer.
- **Verification.** Headless `scripts/validate.sh --tier viewers --j 64`
  passed; fresh Debug COM GUI `build-viewers-gui` passed all 47
  `nexigen_(canview|logview|videoview|viewer_common)` tests (including all 22
  Xvfb scripted UI tests) with names/scripts/expected output unchanged;
  `nexigen_configure_equivalence` passed in COM and COM-free trees;
  `scripts/run-quality-gates.sh` and `clang-format --dry-run --Werror` passed;
  production lizard scan reports 0 functions >12 CCN; stock
  `scripts/validate.sh --tier coverage` (50/50 tests, total 95.7%, tools 89.8%)
  and `--tier coverage-com` (129/129 tests, total 95.1%, tools 90.8%, synchro
  96.1%) passed. The viewer-enabled COM coverage tree passed 154/154 tests with
  all bucket floors held (`canview` 89.8% ≥ 89.2, `logview` 86.0% ≥ 85.5,
  `videoview` 86.2% ≥ 85.3, `tools` 91.1% ≥ 90.8); its aggregate 93.4% is below
  the stock 95% total floor because the viewer buckets join the denominator
  outside the stock `coverage-com` scope (no floor lowered). Full sequential
  eight-cell matrix on `fadcb65` + working tree at 2026-12-19
  (32 cores / 64 threads, 122 GiB RAM; GCC 15.2, Ninja, ccache;
  `NEXIGEN_ICEORYX2_SOURCE_DIR=... scripts/run-test-matrix.sh -j 64`): all
  eight cells PASS with zero failures. `debug-nocom` 126/124/0/2
  (`can_vcan_smoke`, `nexigen_install_surface_test`), configure 0.2 s / build
  0.0 s / ctest 96.8 s / wall 97 s; `debug-com` 233/232/0/1
  (`can_vcan_smoke`), 0.3 / 37.2 / 325.2 / 363 s; `release-nocom` 126/124/0/2,
  0.3 / 0.0 / 94.6 / 95 s; `release-com` 233/232/0/1, 0.4 / 53.1 / 261.9 /
  315 s; `tsan-nocom` 126/124/0/2, 0.3 / 0.0 / 250.0 / 250 s; `tsan-com`
  233/232/0/1, 0.4 / 69.7 / 438.2 / 508 s; `asan-nocom` 126/124/0/2,
  0.2 / 0.0 / 293.8 / 294 s; `asan-com` 233/232/0/1, 0.3 / 46.0 / 462.2 /
  509 s. Canonical matrix cells keep optional viewer GUI targets off, so the
  GUI-on 47-test/Xvfb run above supplies the UI-script evidence. After archive
  (`2026-12-19-viewer-ui-convergence`), generated architecture facts were
  refreshed idempotently to capabilities 196, requirements 1 510, scenarios
  4 304, ADRs 55 and archived changes 323 (headers 620 = 567 public + 53
  detail, `source_cpp` 249, modules 19, `cli_tools` 20, targets 32, edges 68
  unchanged; budget `header_ratio` measured 1.421 / ceiling 1.422), and the
  `quality/viewer-common` main spec carries the two added requirements and
  three scenarios. No generated logs or summaries are committed.

## Unreleased — logview-window-decompose

Split the `nexigen-logview` GUI window monolith into private domain-focused
translation units, isolate its scripted UI-test harness and close the remaining
production complexity headroom in the same tool (ADR 0055; `skip_specs: true`,
no capability changes).

- **Private UI state header and modules.** Added private
  `tools/nexigen-logview/ui/logview_ui_state.hpp` with the complete
  `ViewUiState`/`UiState` layouts and cross-TU declarations, and moved GUI
  bodies verbatim into `logview_controls.cpp` (toolbar, sources, navigation,
  view actions, filters, find/time/progress/counters),
  `logview_table.cpp` (table header, rows, cells, tooltips, context menu,
  scroll, records table, log view), `logview_panels.cpp` (inspector, minimap,
  status, workspace), `logview_modals.cpp` (save/clone/open/colors modals and
  dispatch) and `logview_ui_tests.cpp` (scripted actions/input/view/focus/splash
  harness, phase tables, result predicates and printers). `logview_window.cpp`
  now owns only GLFW/ImGui lifecycle, default layout, model frame processing,
  shortcut dispatch, present frame, splash phases, workspace frame loop,
  startup/result orchestration and `run_ui` (2 987 → 635 lines; split UI
  2 682 NLOC with private header/test harness, production mean CCN 3.2 → 3.0).
  `logview_window.hpp`, `UiOptions`, `run_ui`, CLI flags, test names, scripts
  and exact printed UI lines are unchanged.
- **Complexity headroom.** Split the six UI production functions above 12 CCN:
  `draw_view_actions` 13 → 1 (navigation/clone/save/bookmark/anchor helpers),
  `draw_source_filter` 13 → 4 (popup entries/mask/buttons/popup helpers),
  `draw_row_context_menu` 14 → 2 (prepare/message/record menu sections),
  `draw_record_row` 14 → 7 (selection cell, delta cell, cells helper),
  `apply_table_scroll` 15 → 4 (manual-scroll detection/reveal helpers) and
  `handle_view_shortcuts` 15 → 2 (pause/anchor/navigation/selection helpers).
  Split the five non-UI production functions above 12 in the same tool:
  `FrozenHistory::capture` 15 → 5 (selection/collection/trim helpers),
  `ExportWriter::run` 15 → 9 (thread/header/fd helpers),
  `ExportWriter::write_record` 13 → 5 (format-specific line writers),
  `FilterIndex::step_rebuild` 14 → 6 (live/frozen/catch-up scan helpers) and
  `parse_numeric_option` 14 → 6 (validation helpers). All production functions
  in `tools/nexigen-logview/` are now ≤ 12 CCN (UI max 12); the hard gate stays
  15 and pre-existing model-test helpers at CCN 14–15 remain unchanged.
- **CMake, docs and reference metric.** Wired the five new `.cpp` files into the
  existing `if(NEXIGEN_LOGVIEW_GUI)` target list only; no new target, include
  path, link library, installed file or headless dependency. Adding five
  `tools/` TUs lowers the reference `header_ratio` ceiling 1.454 → 1.436
  (measured 1.435 = 567 headers / 395 `.cpp`), recorded in
  `quality/build-budget.tsv` and `docs/agents/quality-gates.md`; other facts
  (`public_headers` 567,
  `json_reach_share` 7.9 %, `json_direct_carriers` 16,
  `header_closure_over_50` 3, installed headers 620, `source_cpp` 249,
  modules 19, targets 32, edges 68) stay unchanged. Updated
  `docs/architecture.md`, `docs/agents/monitor-tool-recipe.md` and added
  ADR 0055. Shared viewer-UI extraction into `tools/support/ui` remains
  deferred.
- **Verification.** Targeted GUI COM Debug build passed all 15
  `nexigen_logview_*` tests (including the eight Xvfb scripts, 5.37 s) with
  names/scripts/expected strings unchanged; `nexigen_configure_equivalence`
  passed in COM and COM-free trees; `scripts/run-quality-gates.sh`,
  `clang-format --dry-run --Werror` on touched C++ files and
  `scripts/validate.sh --tier viewers --j 64` (24/24 tests) passed. Coverage
  tiers (`coverage` 50/50, 95.7%; `coverage-com` 129/129, 95.1%) and the
  viewer-enabled COM coverage tree (`logview` 86.0% ≥ 85.5 floor, 137/137
  tests) passed. Full sequential eight-cell Debug/Release/TSan/ASan ×
  COM/COM-free matrix (`scripts/run-test-matrix.sh -j 64`): all eight cells
  PASS with zero failures (`debug-nocom` 126/124/0/2 wall 104 s, `debug-com`
  233/232/0/1 wall 307 s, `release-nocom` 126/124/0/2 wall 95 s, `release-com`
  233/232/0/1 wall 315 s, `tsan-nocom` 126/124/0/2 wall 177 s, `tsan-com`
  233/232/0/1 wall 396 s, `asan-nocom` 126/124/0/2 wall 168 s, `asan-com`
  233/232/0/1 wall 362 s); per-cell step timings are recorded in ADR 0055.

## Unreleased — canview-window-decompose

Split the `nexigen-canview` GUI window monolith into private domain-focused
translation units (ADR 0054; `skip_specs: true`, no capability changes).

- **Private UI state header and modules.** Added private
  `tools/nexigen-canview/ui/canview_ui_state.hpp` with the complete `UiState`
  layout and cross-TU declarations, and moved the GUI bodies verbatim into
  `canview_core.cpp` (signal/clock, ingest/mock, initialization, scripted
  runners), `canview_session.cpp` (session import/export), `canview_config_ui.cpp`
  (toolbar/config/EDS/minimap/filter/find), `canview_trace_ui.cpp`
  (Trace/Overwrite tables), `canview_views_ui.cpp` (views/inspector/status/
  heatmap) and `canview_modals_ui.cpp` (clone/rename modals and hotkeys).
  `canview_window.cpp` now owns only GLFW/ImGui lifecycle, dock layout, splash,
  resource pacing, the workspace frame loop and `run_gui` (3 474 → 391 lines;
  UI total 3 251 → 3 482 NLOC with the private header; production mean CCN 3.1).
- **Complexity headroom.** Split the 15-CCN `load_decoded` into
  `load_offline_decoded` (7 CCN), `load_live_decoded` (8 CCN) and the
  offline-first dispatcher (3 CCN), preserving source/status/hash-mismatch,
  summary completed-write lookup and inspector/CANopen behavior. All production
  functions in `tools/nexigen-canview/` are now ≤ 12 CCN (UI max 11); the hard
  gate stays 15 and existing test functions at 14–15 are unchanged.
- **CMake and reference metric.** Wired the six `.cpp` modules into the existing
  `if(NEXIGEN_CANVIEW_GUI)` target only; no new target, include path, link
  library, installed file or headless dependency. Adding six `tools/` TUs lowers
  `header_ratio` from 1.477 to 1.454 (567 headers / 390 cpp), so the ceiling in
  `quality/build-budget.tsv` is lowered accordingly and documented; other facts
  (`public_headers` 567, `json_reach_share` 7.9 %, `header_closure_over_50` 3,
  installed headers 620, `source_cpp` 249, modules 19, targets 32, edges 68)
  stay unchanged. Updated `docs/architecture.md`, `docs/agents/quality-gates.md`,
  `docs/agents/monitor-tool-recipe.md` and added ADR 0054. Shared viewer-UI
  extraction into `tools/support/ui` remains deferred.
- **Verification.** Targeted GUI COM Debug build passed all 19
  `nexigen_canview_*` tests (including the eight Xvfb scripts, 9.94 s) with
  names/scripts/expected strings unchanged; `nexigen_configure_equivalence`
  passed in COM and COM-free trees; `scripts/run-quality-gates.sh`,
  `clang-format --dry-run --Werror` on touched C++ files and
  `scripts/validate.sh --tier viewers --j 64` passed. Coverage reports:
  `scripts/validate.sh --tier coverage --j 64` green: 50/50 tests, total 27 711/28 953 = 95.7%, tools 2 505/2 789 = 89.8%. `scripts/validate.sh --tier coverage-com --j 64` green: 129/129 tests, total 39 828/41 864 = 95.1%, tools 5 814/6 400 = 90.8%, synchro 1 214/1 264 = 96.0%. A viewer-enabled COM coverage tree (`-DNEXIGEN_BUILD_CANVIEW=ON -DNEXIGEN_CANVIEW_GUI=OFF`, the headless viewers configuration) scored `canview` at 5 962/6 642 = 89.8% ≥ 89.2 floor with 141/141 tests passed (branch 2 239/3 181 = 70.4%); that auxiliary tree's aggregate is 46 037/48 756 = 94.4% because the viewer bucket enters the denominator outside the stock coverage-com scope (stock coverage-com stays 95.1% green; no floor lowered). With `NEXIGEN_CANVIEW_GUI=ON`, 150/150 tests also passed under instrumentation, but the coverage report rejects the pre-existing compile-only `tools/nexigen-canview/tests/implot_smoke.cpp` object (no gcov data), so the headless viewer configuration supplies the canview bucket score.. Full sequential eight-cell Debug/Release/TSan/ASan × COM/COM-free
  matrix (`scripts/run-test-matrix.sh -j 64`): all eight cells PASS with zero failures. `debug-nocom` 126 total / 124 passed / 0 failed / 2 skipped (`can_vcan_smoke`, `nexigen_install_surface_test`), configure 0.2 s / build 0.0 s / ctest 101.5 s / wall 102 s; `debug-com` 233 / 232 / 0 / 1 (`can_vcan_smoke`), 0.3 / 0.2 / 347.3 / 348 s; `release-nocom` 126 / 124 / 0 / 2, 0.3 / 0.0 / 94.9 / 95 s; `release-com` 233 / 232 / 0 / 1, 0.4 / 0.2 / 266.6 / 267 s; `tsan-nocom` 126 / 124 / 0 / 2, 0.3 / 0.0 / 213.3 / 214 s; `tsan-com` 233 / 232 / 0 / 1, 0.4 / 70.4 / 377.9 / 449 s; `asan-nocom` 126 / 124 / 0 / 2, 0.2 / 0.0 / 134.3 / 135 s; `asan-com` 233 / 232 / 0 / 1, 0.3 / 47.3 / 329.6 / 377 s. Earlier attempts hit two unrelated pre-existing flaky runs (`nexigen_logd_smoke` in release-com and a `nexigen_tracing_tests` timeout in tsan-nocom) that pass standalone and are not compiled from this change; the final canonical `NEXIGEN_ICEORYX2_SOURCE_DIR=... scripts/run-test-matrix.sh -j 64` run above passed all eight cells..

## Unreleased — synchro-header-compile-surface

Turned the synchro generator, consumer and runner headers into declaration
surfaces backed by three installed COM-only definitions-support headers
(ADR 0053; specs `synchro/generator`, `synchro/consumer`, `packaging`).

- **Declaration surfaces.** `synchro/sync_generator.hpp` (closure 102 → 28),
  `sync_consumer.hpp` (91 → 34) and `sync_runner.hpp` (98 → 36) now declare
  `SyncGenerator<Logger>`, `SyncConsumer<Logger>` and `SyncRunner<Logger>` over
  opaque `detail::Sync*Impl` state, preserving the public API, default
  `NullLogger`, formatters, diagnostics, behavior and hot-path allocation
  contracts. Their six cross-module forward declarations are documented module
  namespace exceptions. The runtime state and former inline bodies moved
  verbatim into COM-only installed `synchro/detail/sync_generator_impl.hpp`,
  `sync_consumer_impl.hpp` and `sync_runner_impl.hpp` (closures 103/92/100).
- **Registry, packaging and consumers.** Added the three `com_only` support rows
  (registry now twelve rows: three `both`, nine `com_only`) and private
  `nexigen_synchro` sources, updated the configure baseline fixture, tests,
  docs and support tests; all in-tree synchro test suites include the needed
  support headers. Added compile-surface probes for declaration-only link,
  support instantiation and missing-support negative link, bound in
  traceability. No public header, `.cpp`, module, edge or target changed:
  public headers stay 567, total 620 (detail 53), `source_cpp` 249,
  `header_ratio` 1.477; `header_closure_over_50` lowers 6 → 3,
  `json_reach_share` lowers 8.5 → 7.9 % (45/567).
- **Budgets and docs.** Added the three declaration rows (budget ≤ 50) and three
  measured support rows to `cmake/header-closure-budget.tsv`, added the three
  public headers to `cmake/header-cost-sample.txt` (32 → 35), re-measured
  `quality/header-cost.tsv`, recorded creation cold-path allocation deltas
  (+1 generator, +1 consumer, +2 runner opaque-state allocations; hot paths
  remain allocation-free) and updated ADR 0053, `docs/architecture.md`,
  `architecture-rules.md` and `quality-gates.md`.
- **Verification.** Targeted synchro suites and probes, packaging smoke
  COM/COM-free (12/3 support headers), install-surface, configure-equivalence,
  RTTI and static quality gates pass; coverage tiers pass with `synchro`
  1214/1264 = 96.0% (floor 95.0), COM-free total 95.7%, COM total 95.1%. The
  full sequential eight-cell Debug/Release/TSan/ASan × COM/COM-free matrix
  (`scripts/run-test-matrix.sh -j 64`) passed all eight cells with zero failures
  (1834 s sum of wall times; 126/233 tests per cell, skips `can_vcan_smoke`
  everywhere and `nexigen_install_surface_test` in COM-free cells); per-cell
  timings are recorded in ADR 0053.

## Unreleased — hub-http-server-decompose

Decomposed the hub HTTP/1.1 + SSE server into socket-free routing and SSE
session seams plus a slim transport loop (ADR 0052; spec `hub/http-api`), with
no public API, wire, limit, JSON, asset or SSE behavior change.

- **Routing seam.** Added source-private `src/hub/http_router.{hpp,cpp}`
  owning `http_limits`, `inspect_request_frame`, `HttpResponse`/
  `append_response`, `json_error_response`, the `SseRequest` descriptor and
  `route_request` (request-line parsing, `/api/health`, `/api/tree`,
  `/api/streams`, `/api/streams/<id>/recent`, assets, errors and keep-alive)
  with no sockets, epoll or client state.
- **SSE hub seam.** Added source-private `src/hub/http_sse_hub.{hpp,cpp}`
  owning `SseHub` sessions (`open` unknown-stream rejection/headers/replay
  snapshot/gaps/cursor from query or `Last-Event-ID`, `dispatch_live` tree
  revision/live records/overflow and 1 MiB backpressure close decisions,
  `heartbeat`, `close`/destructor unsubscribe) over in-memory output; the
  transport performs actual socket close and chunked terminator sends.
- **Slim transport and helpers.** Rewrote `src/hub/http_server.cpp` 854 → 398
  lines (`HttpServer::Impl` ~756 → 339), retaining listener/epoll/eventfd/
  inotify, clients, framing, timers/rescan, epoll dispatch, live delegation,
  output draining and `run`; moved low-level socket/epoll helpers into existing
  `src/hub/http_transport.{hpp,cpp}`. Every touched/new function stays within
  the CCN ≤ 12 target; no `include/`, target or module graph change.
- **Direct tests and budgets.** Added `tests/hub/http_routes_test.cpp` and
  `tests/hub/http_sse_hub_test.cpp` to `nexigen_hub_tests` (private `src/hub`
  include; `run_hub_http_internals_suites()`), keeping existing raw-socket/
  fuzz/fault/pressure `http_server_test.cpp` cases unchanged. Lowered
  `quality/build-budget.tsv` `header_ratio` 1.485 → 1.477 (567/384), updated
  both configure fixtures' `nexigen_hub SOURCES`, traceability note,
  architecture docs, architecture-rules refinement log, `TODO.md` P3-30 (closed)
  and ADR 0052; `source_cpp` facts move 247 → 249 and the archived spec adds the
  seam requirement/scenarios.
- **Verification.** Targeted Debug/COM tests, CLI tests, both
  configure-equivalence modes, RTTI gates, packaging smoke and static quality
  gates pass; both coverage tiers hold `hub` at 97.5% (floor 97.0, COM-free
  total 95.7%, COM total 95.1%). The full sequential eight-cell
  Debug/Release/TSan/ASan × COM/COM-free matrix (`scripts/run-test-matrix.sh
  -j 64`) passed all eight cells with zero failures (2424 s sum of cell wall
  times; skips `can_vcan_smoke` everywhere and `nexigen_install_surface_test`
  in COM-free cells); per-cell timings are recorded in `design.md`.

## Unreleased — definitions-support-registry

Replace the duplicated definitions-support lists with a single validated
registry (ADR 0051); build-tooling/governance only, with no runtime,
compiled-library, public-header or install-surface behavior change.

- **Single registry.** Added `cmake/definitions-support.tsv` with the strict
  five-column `# header\tcom_mode\towner\tadr\treason` header and nine rows
  (three `both`, six `com_only`), `cmake/check_definitions_support.py`
  (stdlib-only parser, `--root` gate and `--self-test`) and
  `cmake/DefinitionsSupport.cmake` (configure-time validation/select and
  `nexigen_install_definitions_support()`). Invalid/missing/duplicate rows,
  unknown modes, missing files, owner mismatches, bad ADRs and empty reasons
  fail closed with row/field diagnostics.
- **Consumers and root headroom.** `cmake/check_layering.py`,
  `tests/quality/install_surface_test.py` and `tests/packaging/smoke_test.sh`
  read the registry instead of hardcoded nine-header sets (smoke parses the TSV
  with Bash/awk, no Python dependency); root `CMakeLists.txt` install rules use
  the helper and shrink from 399 to 394 lines under the unchanged 400-line
  budget. Installed paths, destinations and COM modes stay identical and
  configure-baseline fixtures are unchanged.
- **Tests, docs and gates.** Added `tests/quality/definitions_support_test.py`,
  CTest `nexigen_definitions_support_gate`/`_selftest` (with Python-absent
  `SKIP_RETURN_CODE 77` fallback), the quality-gates loop/CI static gate and
  traceability bindings; extended layering fixtures for manifest allow/deny and
  fail-closed cases. Added ADR 0051 and synchronized architecture-rules,
  quality-gates, architecture/brief wording, `packaging` and
  `quality/definition-of-done` specs.

## Unreleased — metrics-meter-compile-surface

Split the metrics meter/provider facade into declaration surfaces and an
installed definitions-support header, lower the telemetry/app compile floor and
preserve all metric behavior, diagnostics, JSON and allocation contracts
(ADR 0050; specs `metrics/metric-provider`, `packaging`).

- **Metrics declaration surfaces.** `include/nexigen/metrics/meter.hpp` now
  declares `MeterPasskey`/`Meter` and the six `create_*` templates over
  lightweight identity/policy/core headers (closure 35 → 11, cost 3056.1 →
  433.8 ms median) with the concept static assertions moved to
  `src/metrics/instrument_assertions.cpp`.
  `include/nexigen/metrics/metric_provider.hpp` keeps the public API over
  opaque `detail::MetricProviderImpl` (closure 48 → 20, cost 3468.3 → 481.4 ms)
  with all state, worker, mutex/condition-variable and non-template bodies in
  `src/metrics/provider.cpp`; provider construction adds one cold-path impl
  allocation while creation/harvest remain zero-allocation with the same single
  aligned registry block, lock order and quiescence behavior.
- **Definitions support and packaging.** Added COM-free
  `include/nexigen/metrics/detail/meter_impl.hpp` (closure 35, 3512.4 ms) with
  the concrete instrument headers and `Meter::create_instrument`/`create_*`
  template bodies; it is the ninth documented definitions-support header,
  installed in both COM modes outside public `FILE_SET HEADERS`, allowed by the
  layering gate as installed support, and included by all in-tree creators.
  Updated root/`src/metrics` CMake, install-surface/smoke checks (three
  COM-free + six COM-only headers), both configure fixtures, and added the
  installed-packaging consumer `tests/packaging/consumer/metrics_meter.cpp`.
  New probes cover declaration-only compile/link/run, support-header creation
  and missing-support negative link.
- **Telemetry floor and include hygiene.** Removed the concrete instrument tree
  and unnecessary settings-sink/includes from telemetry headers:
  `app/detail/telemetry_core_impl.hpp` closure 126 → 95, cost 3956.2 → 1634.7
  ms; `app/detail/application_impl_definitions.hpp` closure 180 → 149, cost
  4165.1 → 1729.5 ms; `metrics_settings.hpp` 35 → 11 and
  `tracing_settings.hpp` 49 → 12 via config-header includes;
  `application.hpp` 25 → 23 and the metric-policy umbrella removed from metric
  closures (`json_reach_share` 9.3 → 8.5 %, 48/567). Budgets, sample list
  (30 → 32 headers), `quality/header-cost.tsv`, ADR 0050, architecture/agent
  docs and traceability notes were updated; public headers stay 567, total
  headers 616 → 617 (detail 49 → 50), `source_cpp` 247, modules/edges/targets
  unchanged. Added `metrics/metric-provider` probe/consumer test identifiers to
  traceability and extended recorder edge assertions to hold the coverage-com
  floor after the fresh COM coverage run.

- **Verification evidence (2026-12-18, `v86e9-algo`).** Full eight-cell
  `scripts/run-test-matrix.sh -j 64` matrix passed all eight cells
  (Debug/Release/TSan/ASan × COM/COM-free) with zero failures; fresh
  `coverage`/`coverage-com` tiers passed with `metrics` 96.5 % / 96.7 % and
  `recorder` 96.9 % / 96.7 %; packaging smoke + installed meter consumer
  passed in both COM modes; targeted probes, configure-equivalence and RTTI
  gates passed in both modes. Details are recorded in `design.md`. To keep
  that verification deterministic, nested-build negative-link tests now share
  `RESOURCE_LOCK "nexigen-build-tree"`, the strict latency benchmark pins its
  timing thread to one allowed CPU (thresholds unchanged), and post-destruction
  `MetricProvider::get_meter()` UB assertions were replaced by safe coverage
  tests after TSan reported heap-use-after-free.

## Unreleased — quality-docs-governance

Synchronize active quality documentation and specs with the current tree and
add baseline-backed build-budget governance (ADR 0049); no C++, CMake target or
flag, runtime behavior, hot-path, wire or public API change.

- **Build-budget governance.** Added `docs/adr/0049-build-budget-governance.md`.
  `quality/build-budget.tsv` now has the five-column header
  `# metric\tvalue\ttarget\ttarget_date\tadr` with `-` in every existing row and
  no changed threshold or measurement (`public_headers 567`, `header_ratio`
  1.485 measured 1.484, `json_reach_share` 9.3 % / 10.9 % target,
  `json_direct_carriers` 16 / 16 target, `header_closure_over_50` 6 / 6 target
  dated 2027-03-31, report-only `incremental_p95_ms 1523.9`).
  `cmake/check_build_budget.py` validates the five-column current file and row
  `adr` cells (existing `docs/adr/` file mentioning the metric), loads the
  committed baseline from `HEAD` (or `--git-ref`/`--baseline`) with legacy
  four-column compatibility and absent-baseline tolerance, rejects ceiling,
  target and target-date relaxations without a valid row ADR, and keeps
  shrink-only/stale/dated-target checks unchanged; the embedded `--self-test`
  covers the new governance fixtures. `cmake/measure_build_budget.py` writes
  five-column rows and preserves untouched rows including their `adr` cells.
- **Documentation and spec sync.** Rewrote the `docs/agents/quality-gates.md`
  Build budget section with current values, the five enforced rows plus
  report-only `incremental_p95_ms`, the baseline/ADR contract (ADR 0049) and
  the opt-in MCAP benchmark `-fexceptions` exception contract (isolated target
  linked after `nexigen_options`; compile-enforced by MCAP's explicit `throw`;
  production targets never inherit it). Updated
  `docs/agents/architecture-rules.md` rule 7.3 and refinement log, plus
  `quality/traceability.tsv` notes without adding test identifiers. Updated
  global RTTI wording in `docs/tracing-guide*.md`,
  `docs/metrics-deep-dive*.md`, `docs/articles/{platform,com,core}.md` to ADR
  0048 (`-fno-exceptions` always; COM-free `-fno-rtti`; COM-on `-frtti` for
  every TU; production RTTI-construct-free via `check_rtti_policy.py`; tests
  opt in only for ABI pins) and corrected the `packaging` and
  `quality/definition-of-done` specs. Dated historical analyses untouched.

## Unreleased — formalize-com-rtti

Formalize the build-mode-wide COM RTTI policy (ADR 0048), clean up redundant
overrides and add a mechanical RTTI policy gate; no runtime, hot-path, wire or
public API changes.

- **Decision and configuration sync.** Added `docs/adr/0048-com-rtti-mode.md`
  recording the iceoryx2 `typeid` requirement, the mixed-RTTI ABI failure
  evidence from `close-full-test-matrix` (`asan-com`), the decision (`-fno-exceptions`
  always; COM-free `-fno-rtti`; COM-on `-frtti` for every project TU via
  `nexigen_options`; production code never uses RTTI constructs) and rejected
  localization/fork alternatives. Synchronized `cmake/Optimizations.cmake` to
  one explicit mode branch and updated `openspec/config.yaml` mandate 2,
  `docs/architecture.md`, `docs/project-brief.md`, `docs/project-overview*.md`,
  `README.md`, `docs/agents/architecture-rules.md` (new rule 4.5 `[now]` plus
  refinement log) and `docs/agents/quality-gates.md`.
- **CMake cleanup.** Removed the redundant `src/com` `INTERFACE -frtti`, local
  canview/videoview `-frtti` options, source-level `-frtti` on the contracts
  payload golden test (comment updated), and deleted the obsolete
  `tools/nexigen-canview/model/rtti_anchor.cpp`. Kept the explicit `-frtti` on
  the standalone `nexigen_com_message_negative_compile` direct compiler command
  and attached `nexigen_options` to the standalone test targets plus the opt-in
  MCAP benchmark target (with its `-fexceptions` ordered last). Regenerated the
  COM configure fixture (only the `nexigen_options` RTTI option and removed
  viewer override changed); the nocom fixture is unchanged, and the
  `header_ratio` reference ceiling is recorded at 1.485 (567 headers / 382 cpp)
  after removing the obsolete tool TU.
- **RTTI policy gate and wiring.** New `cmake/check_rtti_policy.py` scans
  production sources under `include/ src/ tools/ examples/ benchmarks/` for
  `typeid`, `dynamic_cast`, `type_info`, `bad_cast`, `bad_typeid` and
  `<typeinfo>`/`"typeinfo"` (comments/literals ignored, `// NX_ALLOW_RTTI <reason>`
  opt-out, tests excluded), and checks every project compile command in
  `compile_commands.json` for the expected `-frtti`/`-fno-rtti` mode. New
  `tests/quality/rtti_gate_test.py` covers the pass/fail matrix; `nexigen_rtti_gate`
  and `nexigen_rtti_gate_selftest` are registered in CTest with the Python-absent
  skip fallback, `check_rtti_policy` is in `scripts/run-quality-gates.sh`, CI
  static checks run the source scan, and the `quality/definition-of-done`
  traceability row/note names the gate.
- **Recorded result.** Tested `HEAD dd6714bd9d849ea006bc58c93ff10957c2497589`
  plus the applied change working tree on 2026-12-17 (host `v86e9-algo`) with
  `NEXIGEN_ICEORYX2_SOURCE_DIR=$PWD/build-release-com/_deps/iceoryx2-src scripts/run-test-matrix.sh -j 64`:
  all eight cells `PASS`, exit 0, zero failed tests, no omitted cell, 36 m 11 s
  total. COM-free cells: 121 total / 119 passed / 2 skipped (`can_vcan_smoke`,
  `nexigen_install_surface_test`); COM cells: 225 total / 224 passed / 1 skipped
  (`can_vcan_smoke`). Targeted canview/videoview/contracts/app/negative/packaging
  smoke tests and both configure-equivalence modes pass; per-cell evidence is
  recorded in `openspec/changes/formalize-com-rtti/design.md` ("Recorded evidence").

## Unreleased — close-full-test-matrix

Eight-cell sequential full test matrix and honest local validation; closes the
`app-compile-surface-wave2` task 5.1 verification debt without editing the frozen archive.

- **Canonical manifest and runner.** New `quality/test-matrix.tsv` defines the required eight
  cells in order (`debug`, `release`, `tsan`, `asan` × COM `OFF`/`ON`) with their build types,
  CMake flags and ASan/UBSan environment. `scripts/run-test-matrix.sh` wraps
  `cmake/run_test_matrix.py`, which validates the manifest, configures dedicated
  `build-matrix/<config>` trees (forwarding `NEXIGEN_ICEORYX2_SOURCE_DIR` to COM cells), builds
  and tests strictly one cell at a time with `-j 64`, writes
  `matrix-{configure,build,ctest}.log` plus `build-matrix/test-matrix-summary.tsv`, fails
  fast by default (`--keep-going` continues), and treats a failed step, zero-test run, missing
  summary or omitted cell as red. `--list`, `--dry-run` and `--self-test` inspect the
  contract without building.
- **`scripts/validate.sh` sequential and honest.** All tiers now run configurations one at a
  time (no background `&`/pidfile Release/ASan/TSan branch), `--serial` is an accepted no-op,
  default jobs are 64 and every build/test receives `-j "$JOBS"`, a missing expected tree is a
  named failure instead of `missing, skipped`, and each CTest run must produce a parsed
  non-empty `0 tests failed out of N` summary.
- **Contract tests and wiring.** New `tests/quality/test_matrix_runner_test.py` (stub
  `cmake`/`ctest`; no compiler needed) covers the committed manifest, malformed manifests and
  jobs values, the complete sequential success path and summary counts, fail-fast and
  `--keep-going`, missing/zero-test summaries, dry-run side-effect freedom, and Iceoryx2
  source forwarding. Registered as `nexigen_test_matrix_runner_test` with the Python-absent
  skip pattern and added to the `quality/definition-of-done` traceability row. A companion
  `tests/quality/validate_script_test.py` (`nexigen_validate_script_test`) uses stub
  `cmake`/`ctest` to assert sequential fixed-order `--tier ci`, default `-j 64` propagation and
  named red failure when a configured tree is missing. Docs updated in
  `docs/agents/quality-gates.md`, `README.md`, `docs/project-brief.md` and `AGENTS.md`;
  `scripts/clean.sh` keeps `build-matrix`.
- **Latent gate fixes surfaced by closure.** `check_configure_baseline.py` now ignores
  configuration-dependent `nexigen_options` definitions and optional benchmark targets; the
  declaration-only policy-hook negative probe no longer links `nexigen_app`; canopen
  observability and COM latency timing gates compile out under sanitizers; the tracing COM
  sink latency check gates best-of-three strict windows (400 ns gate unchanged); recorder
  footer damage is deterministic; CAN client test counters are atomic; and COM builds now
  apply `-frtti` consistently to every TU (COM-free stays `-fno-rtti`) so mixed-RTTI
  `std::shared_ptr` vtables no longer fail UBSan.
- **Recorded closure result.** Tested `HEAD 9ab088f8c003a3434f06be33b7ff5b4ec5c901dd` plus
  the applied change working tree on 2026-12-17 (host `v86e9-algo`) with
  `NEXIGEN_ICEORYX2_SOURCE_DIR=$PWD/build-release-com/_deps/iceoryx2-src scripts/run-test-matrix.sh -j 64`:
  all eight cells `PASS`, exit 0, zero failed tests, no omitted cell, 39 m 05 s total. COM-free
  cells: 118 total / 116 passed / 2 skipped (`can_vcan_smoke`,
  `nexigen_install_surface_test`); COM cells: 222 total / 221 passed / 1 skipped
  (`can_vcan_smoke`). Per-cell timings and evidence are recorded in
  `openspec/changes/close-full-test-matrix/design.md` ("Recorded evidence").

## Unreleased — app-compile-surface-wave2

Policy declaration surfaces and split `ApplicationImpl` definitions (ADR 0047).
No public header, module rank, edge, target or runtime behavior changes.

- **Policy headers declare; support defines.** `app/policies/{policies,console_policy,file_policy,null_policy,iceoryx2_policy}.hpp`
  declare policy structs, aliases, hooks, `to_string`, formatters and JSON
  without concrete logger/sink/settings or `nlohmann/json.hpp` includes
  (closures 7–10, `json_direct_carriers` 17 → 16, `json_reach_share` 10.2 →
  9.3 %). Hook and template-JSON bodies moved verbatim to installed
  `app/detail/policies_impl.hpp` (COM-free) and `app/detail/iceoryx2_policy_impl.hpp`
  (COM-only).
- **`ApplicationImpl` declaration surface.** `application_impl.hpp` declares
  `ApplicationImpl<Policy>` over opaque `ApplicationImplState` (closure 26,
  down from 153); `application_impl_state.hpp` holds state/accessors,
  `application_impl_definitions.hpp` keeps core lifecycle/supervision
  definitions (closure 180), optional `application_instruments_definitions.hpp`
  defines counter/gauge/histogram (closure 92), and `application_events.hpp`
  keeps subscribe/publish. Built-in units include every support header they
  instantiate; custom policies include only the optional headers they use.
- **Packaging and gates.** Eight documented `app/detail/` support headers are
  installed (two COM-free, six COM-only; public surface stays 567, total 616,
  app 37); packaging smoke/install-surface tests, compile-surface positive and
  negative probes, closure budgets, build-budget ceilings
  (`header_closure_over_50` 11 → 6) and header-cost measurements are updated.
  `application_impl.hpp` median falls 3808.5 → ~515 ms and
  `iceoryx2_policy.hpp` 4005.8 → ~668–763 ms across two runs;
  `application_impl_definitions.hpp` measures 4009.7–4536.1 ms because the
  accepted 126-header `telemetry_core_impl`/`metrics/meter.hpp` floor remains
  the dominant cost (the ≥ 15 % median target is recorded as not met and
  deferred to the follow-up, ADR 0047).

## Unreleased — p3-42-quarantine-readmission

Both quarantined tests are fixed at their root causes and re-admitted; the
quarantine table is now header-only and the policy formalizes 1,000-run
re-admission.

- **`nexigen_state_client_tests`:** per-test RAII `StateClientTestRun` fixture
  allocates a unique `/tmp/opencode/state_client_*` directory, tracks every
  manifest application instance, stops still-running applications through
  `ExecutionManager::stop`, waits boundedly for status/process reaping, removes
  the directory only afterwards, and checks that no child still references the
  run or any state-client run directory. Request helpers no longer spin a fixed
  200-iteration server loop.
- **`can_fault_seed_smoke`:** retained `can-seed-fail.*` artifacts showed
  `canmon` JSON lines being split by raw logger writes on the shared stdout and
  by merged stderr. `canmon` now flushes each JSON line, the script separates
  stdout/stderr, keeps raw artifacts on failure (or `NEXIGEN_CAN_SEED_KEEP=1`),
  and enforces the strict 10-message × 5-fault per-channel contract in addition
  to the two-run diff. The open `.scratch` determinism issue is resolved.
- **Recorded re-admission evidence:** 1,000/1,000 consecutive clean runs of
  `nexigen_state_client_tests` (Debug COM, 53 m 33 s, no leftover dirs/children) and of
  `can_fault_seed_smoke` (Debug COM, 3 h 05 m 39 s, all runs `identical 100 fault records
  for seed 42`, no leftover dirs/processes), plus 20/20 Debug and 20/20 ASan loops for each.
- **Quarantine policy:** `cmake/quarantine.tsv` has only its four-column header;
  `check_flake_policy.py` self-test covers the header-only table,
  `docs/agents/quality-gates.md` drops the stale example row and documents the
  empty-table/re-admission rule, and `quality/definition-of-done` gains the
  re-admission and empty-table requirement.

## Unreleased — fix-todo-exec-followup-note

Documentation-only roadmap truth correction. Aligns the `decompose-exec`
follow-up sentence in `TODO.md` with the archived `latency-budget` and closed
P3-40 state, naming P3-30, P3-42 and the `nexigen-hub` dashboard as the real
remaining follow-ups; no code, spec, API or behavior changes.

## Unreleased — latency-budget

Latency becomes a failing gate and closes P3-40. Baseline measurement is
unchanged; the budget, history-backed regression rule, injection proof and the
single supervisor-tick metric are added.

- **Budget file and history:** `quality/latency-budget.tsv` records six
  `(scenario, metric)` rows with `budget_ns = ceil(baseline × 1.25)` and 25 %
  starting slack; `quality/latency-history.tsv` is the non-committed nightly
  history artifact (`last_run`, `method`, `scenario`, `p99_9_ns`, `host`, `cpu`).
- **Checker (`cmake/check_latency.py`):** `--budget` enforces the absolute
  p99.9 ceiling and the two-criteria regression rule (current five-run median
  vs previous five-run median: >15 % **AND** >2σ), requires nine prior runs and
  a matching `method`, and rejects slack increases or expired `target_date`
  rows without an ADR naming the `latency` gate. Report-only mode is unchanged.
- **Release bar and nightly:** `cmake/release_bar.py` fails the `latency` row on
  a budget/regression breach or missing budget/history, passes otherwise, and
  skips only an absent current artifact. `latency-nightly` restores, appends,
  saves and uploads `quality/latency-history.tsv` even on failure, then runs
  the budget gate; pull requests do not.
- **Injection proof:** the benchmark `supervisor_tick` harness reads
  `NEXIGEN_LATENCY_INJECT_NS` (benchmark only, no production hook); an injected
  run fails the gate and passes when the budget is loosened.
- **Observability:** `exec.supervisor.tick_jitter_us` (`ExplicitBucketHistogram`,
  `MultiThreaded`/`Readable`/`Cumulative`, unit `us`, p99.9, meter
  `exec`/`1.0.0`) is registered before transport open and recorded wait-free on
  every tick by `exec`/`nexigen_exec_supervision`, with no duplicate in
  `com`/`logging` and no benchmark registration.
- **Docs/tests:** ADR 0039 records the 30-day observation evidence, budget
  values, the AND deviation, tightening/date rules, metric ownership and nightly
  wiring; `docs/architecture.md`, `GLOSSARY.md`/`GLOSSARY_RUS.md`,
  `docs/agents/quality-gates.md`, `TODO.md` and the gate/release-bar self-tests
  are updated.

## Unreleased — sync-todo-archive-status

Roadmap, archive and spec-sync truth cleanup; no code, runtime, public API or
OpenSpec capability changes.

- **`latency-budget` restored to active.** The prematurely archived
  `openspec/changes/archive/2026-12-16-latency-budget/` (0/15 tasks, all budget
  artifacts absent) moved back verbatim to
  `openspec/changes/latency-budget/` with its original `created: 2026-12-13`
  metadata and delta spec.
- **Main latency spec reverted.** Removed the five prematurely synced budget
  requirements from `openspec/specs/quality/latency/spec.md`, restoring the
  six-requirement measurement-only contract (`requirements` 1494 -> 1489,
  `scenarios` 4251 -> 4245).
- **`TODO.md` aligned with evidence.** `P3-40` stays open with the 2026-12-16
  status (measurement half closed by `latency-baseline`, budget half owned by
  the restored active `latency-budget` change); the `decompose-exec` follow-up
  note names the real remaining items (P3-30, P3-40, P3-42, dashboard).
- **Generated facts refreshed.** Restoring `latency-budget` lowered
  `archived_changes` 309 -> 308, and archiving this change raised it back to
  309 across the architecture documents and `README.md`; capabilities, modules,
  headers, source files and ADRs unchanged.

## Unreleased — decompose-exec

### `exec` sub-area targets, TelemetryCore declaration surface and application supervision helper

`exec` remains one rank-6 module with namespace `nexigen::exec` and unchanged
include paths, but `nexigen_exec` is now an INTERFACE umbrella over three
ordered exported/installed STATIC sub-area targets: `nexigen_exec_manifest`,
`nexigen_exec_state_control` and `nexigen_exec_supervision` (ADR 0046). Every
one of the 63 exec headers (48 public, 15 detail) is owned exactly once; the
same-module target graph is acyclic and checked by `check_link_graph.py`
(downward ownership includes pass, upward/missing links and target cycles fail,
umbrella propagation reaches sub-area dependencies). `ExecutionStateTracker`
definitions moved out of line to `src/exec/state/execution_state_tracker.cpp`;
`suite_manifest.cpp` split into parsing/serialization and
`suite_manifest_validation.cpp`; `execution_manager.cpp` split into
orchestration and `execution_manager_launch.cpp`. Public paths, symbols, JSON,
CLI text and behavior are unchanged.

- **TelemetryCore split.** `include/nexigen/app/telemetry_core.hpp` is a
  declaration surface (closure 7 headers against the new ≤ 15 budget, down
  from 125) over opaque `detail::TelemetryCoreImpl`; the inline stop atomic and
  run loop stay direct and delegate the time-base check to compiled
  `begin_tick()`. `include/nexigen/app/detail/telemetry_core_impl.hpp` is the
  COM-free installed definitions-support header; `src/app/telemetry_core.cpp`
  explicitly instantiates Console/File/Null policies and the COM-gated
  `src/app/telemetry_core_iceoryx2.cpp` instantiates the canonical Iceoryx2
  policy. Custom policy test/example TUs include the support header, which is
  installed unconditionally and allowlisted in packaging with the three
  application support headers.
- **Application supervision split.** `detail::ApplicationSupervision` in
  `include/nexigen/app/detail/application_supervision.hpp` (COM-gated installed
  support) owns resolved channels, PHM `SupervisedEntity`, SM reporter,
  group-state listener and trigger client; `application_impl.hpp` delegates
  construction, reporting/queries and ordered shutdown, while `application.hpp`
  API/25-header closure/budget 50 stay unchanged.
- **Tests, packaging and quality metadata.** Packaging smoke runs a custom
  TelemetryCore policy consumer in both COM modes; tests add a declaration-only
  TelemetryCore compile-surface probe and built-in Console/File/Null/Iceoryx2
  link probes, plus same-module/umbrella/cycle scenario tests and the four
  definitions-support allowlist entries in the install-surface check. Configure
  baselines, traceability (`exec/subareas`, extended `app/compile-surface` and
  `quality/target-ownership`), build-budget ceilings (`header_ratio` 1.481,
  `json_reach_share` 10.2, `header_closure_over_50` 11; `public_headers` 567
  unchanged, root `CMakeLists.txt` 400 lines) and coverage/header-cost rows are
  measured and recorded in ADR 0046. Architecture tables/facts (612 headers =
  567 public + 45 detail, 247 `src` `.cpp`, `exec` type `INTERFACE`, `app`
  headers 33), architecture rules rules 1.3/1.9/3.6/7.2/7.5/refinement log,
  quality-gates docs, `TODO.md` and `CHANGELOG.md` follow the tree.

## Unreleased — contracts-com-split

### `contracts` core-only (R1) and readiness reporter moved to COM-gated `sm`

`contracts` loses its last `com` dependency: the four payload headers use
`core::concepts::Message` from `<nexigen/core/concepts/message_concept.hpp>`, all
18 remaining headers are listed and installed unconditionally, the target links only
`nexigen_core`, and `contracts` lowers from rank 3 to rank 1 (ADR 0045).
`ApplicationStateReporter` moves verbatim to
`include/nexigen/sm/application_state_reporter.hpp` / `nexigen::sm`, and the pure
`application_state_service` helper moves into `contracts/app_state.hpp`. Payload
layouts, text, JSON, formatter and reporter behavior/diagnostics are unchanged; the
header/namespace move is source-breaking and adds no shim (no release exists).

- **Module and build split.** `include/nexigen/contracts/application_state.hpp` is
  deleted; `src/contracts/CMakeLists.txt` drops the COM-gated header block and the
  `nexigen_com` link, while `src/sm/CMakeLists.txt` adds the reporter header to
  `nexigen_sm`'s public file set (14 -> 15 headers). `include/nexigen/app/detail/application_impl.hpp`
  and `nexigen_app`'s COM link list gain `nexigen_sm`; `sm/root_lifecycle`,
  `nexigen-phmd`, `nexigen-traced`, the simulation-suite example and COM-gated exec,
  tracing and contracts tests update includes/namespaces and links. The include graph
  swaps `contracts -> com` for `app -> sm` (68 direct module edges); layering,
  link-graph, namespace and public-surface checks pass with zero baseline rows and
  567 public headers.
- **Install surface.** A COM package installs 18 `contracts` headers and 15 `sm`
  headers with no `contracts/application_state.hpp`; a COM-free package installs all
  18 pure `contracts` headers and no gated `sm` headers. Packaging smoke verifies
  per-module counts and installed-header self-compilation on both builds.
- **Tests and quality metadata.** `tests/contracts/payload_golden_test.cpp` checks
  `application_state_service` unconditionally and keeps the COM identity pin via a
  source-level `-frtti` option (no transport link); golden and reporter tests pass in
  both COM modes. Traceability, configure baselines, packaging expectations and both
  coverage tiers are refreshed; measured floors lower `coverage.module sm` 97.1 ->
  97.0 and `coverage.module.com hw` 82.8 -> 82.7, and raise
  `coverage.module.com contracts` 99.2 -> 100.0 under ADR 0010/0045. Build-budget
  ceilings and the pinned clang-tidy baseline remain green.
- **Docs and specs.** `contracts/shared-contracts` and `exec/application-state`
  specs are synced; architecture docs/tables/mermaid (CON at rank 1, no
  `CON --> COM`, new `APP --> SM`), project overview/brief (RU/EN), architecture
  rules (ranks, rule 2.2, refinement log), ADR 0045, `TODO.md` and generated facts
  blocks (43 ADRs, 610/567 headers) are updated.

## Unreleased — can-client-to-tools

### CAN tool support moved to tool-only `tools/can-support`

`CanClient<Policy>`, `CanToolOptions`/`parse_tool_options`/`can_tool_usage` and
`EdsBinding` moved out of the library module `hw` into the tool-only static library
`nexigen_can_tool_support` under `tools/can-support` in namespace `nexigen::tools::can`
(ADR 0044). The source-breaking include path and namespace move removes the only
`hw -> app` include/link dependency (`hw` rank 6 -> 3, 69 -> 68 direct module edges) and
takes three headers off the installed library surface. Runtime behavior, payload layouts,
wire formats and CLI diagnostics are unchanged; no compatibility shim is added (no release
exists).

- **Header and namespace move.** The new paths are
  `tools/can-support/include/nexigen/tools/can/{can_client,can_tool_options,eds_binding}.hpp`
  with implementations under `tools/can-support/src/`; the old
  `include/nexigen/hw/can/can_tool_options.hpp`, `eds_binding.hpp` and
  `include/nexigen/hw/can/com/can_client.hpp` paths and `src/hw/can/{can_tool_options,eds_binding}.cpp`
  are removed with no shim. The support target is not installed.
- **Build and link graph.** `tools/can-support/CMakeLists.txt` defines the `STATIC`
  target `nexigen_can_tool_support` with `PUBLIC` include dir and links
  `nexigen_core nexigen_hw_can nexigen_wire` (plus `nexigen_app nexigen_com nexigen_hw_can_com`
  under `NEXIGEN_ENABLE_COM`); top-level `CMakeLists.txt` adds it unconditionally before
  `tests` so the options parser test builds in COM-free, tools-off trees. `nexigen_hw_can`
  drops the two `.cpp` units and headers; `nexigen_hw_can_com` drops `nexigen_app`; the six
  CAN tools and two test senders link `nexigen_can_tool_support`. The include graph loses
  `hw -> app` (69 -> 68 direct edges), `hw` ranks 3, `hw` headers drop 21 -> 18, total
  headers 613 -> 610 (570 -> 567 public), `src/` `.cpp` 244 -> 242; layering and link-graph
  checks pass with zero baseline rows.
- **Tests and quality metadata.** `tests/hw/can/can_tool_options_test.cpp` moved to
  `tests/tools/can_tool_options_test.cpp` (CTest name kept) and
  `tests/hw/can/can_client_test.cpp` moved to `tests/tools/can_client_test.cpp` (renamed
  `nexigen_can_client_tests`), both labelled `tools;can` and linked to the support target.
  The `hw/can/com/can_client.hpp` header-closure budget row is removed (`app/application.hpp`
  is the only budgeted facade); traceability, tidy baseline, link-graph ownership fixture,
  configure baselines and measured coverage/ratchets follow the move; packaging smoke
  verifies the three paths are absent and 567 public headers are installed.
- **Docs and specs.** New `tools/can-support` capability spec, modified
  `app/compile-surface` requirement (no `can_client` budget/adapter scenario), ADR 0044,
  architecture tables/mermaid (HW under rank 3, no `HW --> APP`, 68 edges), rules 3.7/7.2/7.5,
  quality-gates, CAN article, TODO/follow-up issue and generated facts blocks are updated.

## Unreleased — wire-schema

### POD schema-layout vocabulary moved to rank-1 `wire::schema`

`recorder/schema_layout.hpp` moved to `include/nexigen/wire/schema/schema_layout.hpp` in
namespace `nexigen::wire::schema` (ADR 0043), removing the `hw -> recorder` and
`synchro -> recorder` include/link edges; `synchro -> wire` is the only new edge (70 -> 69
direct module edges). Runtime behavior, payload layouts and descriptor JSON are unchanged;
no C++ runtime/API beyond the moved header and namespace changed.

- **Header and namespace move.** `FieldDescriptor`, `layout_traits`, `element_size`,
  `element_count`, `fields_to_json`, `NEXIGEN_SCHEMA_FIELD` and `NEXIGEN_SCHEMA_BLOB` live
  in `include/nexigen/wire/schema/schema_layout.hpp` / `nexigen::wire::schema`; the old
  `include/nexigen/recorder/schema_layout.hpp` path is removed with no shim (no release
  exists). `src/wire/schema/CMakeLists.txt` assigns the header to `nexigen_wire`'s public
  `FILE_SET HEADERS`; the header is listed in `cmake/json-free-headers.txt`.
- **Consumers and link graph.** `src/recorder/builtin_schemas.cpp`, the two
  `hw/can/com/can_*_schema.hpp` headers and `synchro/sync_payload_schema.hpp` include the
  new path. `nexigen_recorder` links `nexigen_wire` privately; `nexigen_hw_can_com` drops
  `nexigen_recorder`; `nexigen_synchro` links `nexigen_wire` publicly. The layering and
  link-graph checks pass with zero baseline rows, and `docs/architecture.md` draws 69 edges.
- **Tests and docs.** `tests/wire/schema/schema_layout_test.cpp` pins descriptors and exact
  `fields_to_json` text; existing CAN/synchro/recorder descriptor tests stay unchanged and
  pass; packaging smoke verifies the installed `wire/schema/schema_layout.hpp` and absence
  of the old recorder path. Module header counts (`wire` 11, `recorder` 22), facts regions,
  ADR 0043, rule 2.12, TODO, the follow-up issue and traceability are updated.

## Unreleased — architecture-facts-parity

### Architecture documents and README checked against repository facts

The architecture-docs gate now checks counts, module metadata and diagram edges, not
only module ranks (ADR 0042). The documents and README regain their single source of
truth; runtime code is untouched (Python tooling + docs only).

- **Generated facts regions.** The four architecture documents and `README.md` each
  carry one `<!-- architecture-facts:begin -->` .. `<!-- architecture-facts:end -->`
  region with deterministic counts: 19 modules, 613 headers (570 public + 43 detail),
  244 `src/` `.cpp`, 20 `tools/nexigen-*`, 192 capabilities / 1465 requirements /
  4172 scenarios (193 / 1470 / 4190 after this change adds its spec), 40 ADRs and
  303 archived changes. `python3 cmake/check_architecture_docs.py --root . --write`
  rewrites only existing regions; check mode fails on stale values and on missing,
  duplicated, nested or unbalanced markers.
- **Module table metadata.** Where a document declares target, type or header-count
  columns, cells are checked against `cmake/link-targets.tsv`, `add_library(<target>
  <TYPE>)` and `include/nexigen/<module>/`; `core` and `contracts` are corrected to
  `STATIC`, `docs/project-overview.md` joins the ranked documents and its 15-module
  table becomes the standard 19-module `R<n>` table.
- **Diagram edge parity.** Mermaid arrows in `docs/architecture.md` must equal the
  direct module-to-module include graph under `include/nexigen/` (optional/guarded
  headers included, `tools/*` arrows ignored). The stale map (57 edges, 14 missing,
  one invented `recorder -> contracts`) is redrawn to the 70 real edges.
- **Documentation drift fixed and historical snapshots dated.** Stale counts in
  `docs/architecture.md`, `docs/project-brief.md`, `docs/project-overview-rus.md`,
  `docs/project-overview.md` and `README.md` are replaced by references to the facts
  region; historical snapshot tables are explicitly dated. The synthetic-tree tests
  in `tests/quality/architecture_docs_gate_test.py` cover every new failure and the
  writer; `quality/architecture-facts` is bound in `quality/traceability.tsv`.
- **Entrypoint integration.** `scripts/validate.sh` runs the gate in its
  static-gate block, and `tests/quality/architecture_facts_integration_test.py`
  proves on a temporary copy that the shared runner and a CTest invocation of
  the gate fail on the same stale fact, while `.githooks/pre-commit` blocks a
  staged stale document.

## Unreleased — honest-tidy-baseline

### The clang-tidy gate is pinned, counted and shrink-only

`cmake/tidy-baseline.tsv` is no longer a line-keyed snapshot of whichever
analyzer happened to run. The gate now pins its tool, keys acceptance by count
and fails on stale rows, as ADR 0041 records.

- **One analyzer version.** `cmake/tidy-toolchain.txt` records
  `clang-tidy 19.1.0.1` and the expected `LLVM version 19.1.0`; the gate fails
  *before analyzing* on a mismatch, names both versions and prints the install
  command. CI installs the same PyPI wheel into a venv instead of an unpinned
  apt package, and `scripts/validate.sh --tier tidy` forwards
  `NEXIGEN_CLANG_TIDY` when it is set. A local `clang-tidy` that is not the pin
  now fails instead of silently accepting a different baseline.
- **Counted `(path, check)` rows.** The grammar is
  `path<TAB>check<TAB>count<TAB>deadline<TAB>reason`, counting distinct
  `(path, line, check)` sites, so a line shift no longer changes acceptance and a
  header finding reported by many TUs counts once. The 610 rows collapse to 165
  rows / 481 findings; the review of every removed and added row is in ADR 0041.
- **Shrink-only.** More findings than accepted fails as a new finding, fewer
  fails as a stale row, a row with no finding must be deleted, and an expired row
  fails — ADR 0012's stale rule, implemented. Regeneration goes through
  `--write-baseline`, which prints the row and finding totals and still enforces
  the pin. Every row's reason now names its check family (`analyzer`,
  `bugprone`, `performance`, `security`, `other`) and the decision record.
- **PCH-agnostic analysis.** The pinned wheel is a vanilla LLVM build and cannot
  read a PCH built by a distro compiler (the PCH records the compiler's branch).
  The gate drops `-include-pch` from a temporary copy of the compilation
  database and keeps CMake's `-include <cmake_pch.hxx>`, so the analysis sees
  identical preprocessed input and does not depend on the build compiler.
- **No library change.** No source, header, `.clang-tidy` check, scope or build
  option changed; the gate, its baseline, the toolchain file, CI, `validate.sh`
  and the docs are the whole diff.
- **The gate's rules are tested in CI.** `cmake/check_tidy.py --self-test`
  covers the toolchain, grammar, matching, families, PCH and write paths, and
  `tests/quality/tidy_gate_test.py` drives the whole gate with a stub analyzer
  (wrong version before analysis, counted rows, growth/stale/absent/expiry,
  write-mode refusal, configured binary, PCH substitution). Both run in CTest
  and the tidy job runs the self-test before the real analysis.

## Unreleased — extract-wire-module

### CAN wire vocabulary moved to the rank-1 `wire` module

The CAN frame vocabulary (`CanMessage`, `CanMessageBatch`, `CanChannelStatus`,
their enums/flags and event codes) moved out of `hw` into a new lowest-rank
`wire` module (rank 1, target `nexigen::wire`, namespace `nexigen::wire::can`),
depending only on `core`. `canopen` now includes and links `wire` instead of
`hw`, so its rank lowers from 7 to 4; `hw` stays at rank 6 for drivers,
channel config/tracker, rings/filters, CLI options and COM adapters.

- **Source-breaking spelling and include paths.** Consumers use
  `<nexigen/wire/can/can_message.hpp>` and `nexigen::wire::can::CanMessage`
  (and the sibling moved headers/types) instead of the old
  `nexigen/hw/can/` paths and `nexigen::hw::can` spelling. No alias or shim is
  kept (`quality/shim-budget.tsv` stays at zero); there is no release tag, so
  there is no shipped consumer to preserve.
- **Wire identity and layout are unchanged.** `CanMessage` keeps its
  `alignas(8)` layout (112 bytes), `CanMessageBatch` and `CanChannelStatus`
  keep their layouts, and both `IOX2_TYPE_NAME` strings remain the historical
  `nexigen.hw.can.CanMessageBatch` / `nexigen.hw.can.CanChannelStatus` so
  existing `.nxrec` sessions stay readable. A golden test
  (`tests/wire/can/can_wire_golden_test.cpp`) pins layouts and strings, and
  `nexigen_wire_tests` covers the formatting and JSON contracts.
- **Boundary and registries.** `wire` is added to `cmake/layering.tsv`,
  `cmake/link-targets.tsv`, the architecture docs/diagram, the JSON-free and
  header-cost registries, the glossary and the coverage scopes; ADR 0040
  records the decision. `cmake/json-free-headers.txt` paths and
  `quality/header-cost.tsv` (`wire/can/can_message.hpp`, measured within 5 %
  of the 458 ms anchor) are updated.

## Unreleased — architecture-docs-parity

### The architecture documents state the real ranks

`cmake/layering.tsv` carried 18 modules and ranks 0–7 while
`docs/project-brief.md` and `docs/project-overview-rus.md` still described a
five-level scheme from before `runtime`, `contracts` and the `canopen`/`hub`
move.

- **Two tables rebuilt.** Both now state `R0`–`R7` with all 18 modules:
  `runtime` (R1) and `contracts` (R3) are added, and `hw::can` 6, `canopen` 7,
  `recorder` 4, `phm`/`sm` 4, `app`/`synchro` 5, `exec` 6 and `hub` 7 match the
  table. `project-brief.md` is no longer "(16)", and `core` no longer claims the
  thread, worker and ring primitives that moved to `runtime`.
- **Rule 1.5 is mechanical.** `cmake/check_architecture_docs.py` reads
  `cmake/layering.tsv` and checks every module table plus the
  `docs/architecture.md` mermaid map for a missing, duplicated, extra or
  wrongly ranked module and for the retired `L<n>` numbering. The diagram's
  subgraph identifiers are `rank1`…`rank7`, so they no longer shadow the
  notation.
- **Wired like the layering gate.** It runs in
  `scripts/run-quality-gates.sh`, as `nexigen_architecture_docs_gate` and
  `nexigen_architecture_docs_gate_selftest` in CTest, is documented in
  `docs/agents/quality-gates.md`, and rule 1.5 in
  `docs/agents/architecture-rules.md` is `[now]`. ADR 0015 records the
  amendment.
- **Verification follow-up.** The module-count sentences outside the tables now
  say 18 (`docs/project-brief.md`, `docs/project-overview-rus.md`; the dated
  snapshot stays dated), and the diagram gate rejects a `· ранг <n>` label on
  any node except the standalone `core` node, so a node cannot self-declare its
  rank outside its subgraph.

## Unreleased — latency-baseline

### The platform publishes its first pinned p99.9 series

Ten release gates covered coverage, mutation, tidy, fuzzing, traceability,
vocabulary, build, supply chain, header cost and layering; none measured the
platform's central promise. This change adds the measurement half of P3-40 and
deliberately adds no threshold: a budget on an uncalibrated host is a flake
generator (P1-15), so the budget waits for the observation window.

- **Five scenarios in one opt-in executable.** `benchmarks/latency/` builds
  `nexigen-latency` only with `NEXIGEN_BUILD_LATENCY_BENCHMARKS=ON` and measures
  `supervisor_tick`, `com_publish_receive`, `logging_emit_drain`,
  `recorder_capture_pwrite` and `waitset_try_wait_drain`.
- **Measurement discipline.** `CLOCK_MONOTONIC_RAW`, `sched_setaffinity`
  pinning inside the harness, 25 % warmup, 10 000 samples per repeat, five
  repeats, median of repeats. A refused pin or a missing COM option fails the
  run instead of writing a row.
- **Versioned artifact.** `scripts/run-latency.sh` writes `quality/latency.tsv`
  atomically with the spec header, the harness revision (`latency-1`), the host
  and the CPU. `cmake/check_latency.py` enforces the schema, one row per
  scenario, samples/repeats floors and a seven-day freshness rule;
  `--report` prints the p99.9 per scenario.
- **First measured baseline (host `v86e9-algo`, CPU 0, GCC 15.2 Release).**
  p99.9: `supervisor_tick` 431 ns, `com_publish_receive` 550 ns,
  `logging_emit_drain` 314 010 ns, `recorder_capture_pwrite` 14 562 ns,
  `waitset_try_wait_drain` 5 148 ns. p50: 240 / 301 / 248 455 / 80 / 2 014 ns.
  The logging row is queue dwell under an unthrottled producer and is dominated
  by the worker's 100 µs poll ceiling.
- **Report-only in the release bar.** `latency SKIP` names the absent artifact;
  `latency PASS` prints the worst p99.9 and the host. `--strict` can require the
  artifact. The schedule-only `latency-nightly` job runs on the
  `nexigen-cgroup` runner, uploads the artifact and never runs on a pull
  request.
- **Phase boundary.** No budget, no regression rule, no delay-injection test and
  no `exec.supervisor.tick_jitter_us` metric. They belong to `latency-budget`,
  which starts after a 30-day series. ADR 0038 records the method and the
  baseline.

## Unreleased — raise-coverage-floors

### Module and branch floors rise to the measured tree

`close-hygiene` raised the aggregate floor to 95.0 while the per-module and
per-branch floors stayed at their pre-gain levels, so a module could lose two to
five points without failing. The trees now measure 95.6 % (non-COM,
27 437 / 28 688) and 95.0 % (COM, 39 369 / 41 422), and the ratchet follows
them.

- **The rule is the minimum over the trees that enforce a row.** A
  `coverage.module` row holds in both trees unless a `coverage.module.com` row
  overrides it, so the floor is the lower measurement, never the best one:
  `tools` measures 93.4 % non-COM and 91.4 % COM, and its floor rises 91.1 →
  91.4, not to 93.4.
- **Fourteen module floors rise.** `logging` 91.7 → 96.4, `exec` 93.3 → 96.2,
  `canopen` 95.0 → 96.9, `hub` 95.9 → 97.0, `metrics` 95.8 → 96.4,
  `chrono` 96.3 → 96.5, `recorder` 96.1 → 96.9, `phm` 96.7 → 96.8,
  `app` 96.7 → 96.9, `tracing` 95.3 → 95.4, `com` 94.5 → 94.9,
  `tools` 91.1 → 91.4, `tools-hw` 37.4 → 38.6, `hw` 57.5 → 69.7.
- **Seven COM module floors rise.** `app` 93.8 → 94.8, `logging` 96.0 → 96.1,
  `metrics` 95.9 → 96.6, `tracing` 96.0 → 96.9, `exec` 95.0 → 95.6,
  `recorder` 95.9 → 96.7, `hw` 83.0 → 84.6.
- **Four branch floors rise.** `core` 88.5 → 89.0, `chrono` 85.5 → 86.1,
  `com` 80.0 → 81.2, `canopen` 85.0 → 86.3; branch `runtime` stays 90.1.
- **Achieved targets collapse, future targets stay.** Every row whose old
  target sits at or below the new floor takes target = floor and loses its date
  (the ten non-COM module rows, the five COM module rows, branch
  `chrono`/`canopen`, and branch `core`, which already targeted 89.0). The dated
  goals stay: `com` 97.0, `tools` 94.0, `tools-hw` 88.0, `hw` 88.0,
  `.com app` 96.7, `.com hw` 88.0 and branch `com` 85.0. The `adr` column is
  unchanged; only a decrease needs a decision record.
- **Five floors track the low sample.** `logging`, `hub`, `.com metrics`, branch
  `chrono` and `.com hw` swing by one or two lines between runs of the same
  tree. The `logging` case is `console_sink.hpp`'s zero-padding body, which only
  runs when the record's sub-second remainder needs padding, and the test stamps
  that record from `Timestamp::now()`. Those floors use the lowest observed
  value so a clean CI does not fail on the unlucky sample; making the tests
  deterministic is left to a future change.
- **Both tiers re-run green.** `scripts/validate.sh --tier coverage` reports
  `TOTAL` 95.6 % and `--tier coverage-com` 95.0 %, every module at or above its
  new floor, and `cmake/check_ratchet.py` accepts the same 50 gates.

## Unreleased — reconcile-todo-roadmap

### The roadmap's layering section matches the tree

`TODO.md` advertised four layering follow-ups as open after their changes had
already shipped: `split-core-runtime` (archived 2026-12-12),
`per-module-cmake` (archived `2026-12-12-module-surface`),
`application-slimming` (archived `2026-12-13-split-application`) and the
forwarding-shim removal (archived `2026-12-13-shim-removal`).

- **Four bullets collapse into one `[x]` record.** The line names each change,
  its archive date, the ADR that holds the decision (0018, 0019, 0024) and the
  proof that keeps it from regressing: `include/nexigen/runtime/`, 17
  `src/<module>/CMakeLists.txt` with `cmake/check_link_graph.py` at 28 targets in
  18 modules, the explicit `template class Application<...>` instantiations in
  `src/app/`, `quality/shim-budget.tsv` at 0, and `cmake/check_layering.py` for
  the rank floor.
- **One open item remains.** `decompose-exec` keeps its full text, including the
  two headers it still has to split (`application.hpp`,
  `telemetry_core.hpp`), and is the section's only `- [ ]` bullet.
- **Nothing else moves.** The `nexigen-hub` dashboard, the JSON "Optional"
  bullet and P3-30/P3-38/P3-40/P3-42 are untouched; `git diff TODO.md` shows the
  layering section only. No gate reads the roadmap, so the change is a
  documentation correction: `scripts/run-quality-gates.sh` stays green and
  `cmake/check_ratchet.py` accepts the same gates.

## Unreleased — gate-stale-layering-rows

### A `core-detail-count` row no longer outlives its include

The layering gate checked `core/detail` counts in one direction only: a module
above its baseline row failed and a module with an include but no row failed,
but a row whose module had no includes was invisible. Sixteen such rows were
still in `cmake/layering-baseline.tsv` after `promote-core-shared-utilities`
finished in code, allowing 73 includes over a tree with zero.

- **The count rule is symmetric.** `cmake/check_layering.py` now fails a
  `core-detail-count` row whose module no longer includes any
  `nexigen/core/detail/` header, with the same "stale row, the violation no
  longer exists: … (delete the row)" wording the rank baseline uses, and fails
  a duplicate row for one module by name instead of silently shadowing it. The
  module docstring records both rules.
- **The baseline is header-only.** All 16 rows (73 allowed includes, 0 actual)
  are deleted from `cmake/layering-baseline.tsv`, a `-16` line diff; the gate
  prints `0 baseline row(s), 0 core/detail include(s) in 0 module(s)`.
- **Two scenarios added.** `tests/quality/layering_gate_test.py` gains
  `test_stale_core_detail_count_row_fails` and
  `test_duplicate_core_detail_count_rows_fail`; all 30 scenarios pass, the two
  existing count scenarios are unchanged, and a temporary `app` row fails the
  real tree as stale.
- **The spec and the records agree.** `quality/module-layering` gains a
  stale-row scenario, a duplicate-row scenario and an end-state scenario "the
  baseline holds no rows", and
  `openspec validate gate-stale-layering-rows --strict` passes.
  `docs/agents/quality-gates.md`, the refinement log in
  `docs/agents/architecture-rules.md`, ADR 0015 and `TODO.md` state the same
  end state; `promote-core-shared-utilities` is closed.
- **No threshold moves.** `scripts/run-quality-gates.sh` stays green and
  `cmake/check_ratchet.py` still accepts 50 gates.

## Unreleased — close-hygiene

### The aggregate coverage target is met and the bookkeeping matches the tree

The architecture review's last item was hygiene: nothing in the design was
open, but four quality artifacts and four changes no longer described the
repository. This change closes them without touching run-time code.

- **Aggregate coverage reaches 95 %.** Non-COM `TOTAL` **95.6 %** (27 438 /
  28 689, from 94.6 %) and COM `TOTAL` **95.0 %** (39 371 / 41 423 = 95.047 %,
  nineteen lines above the exact target; was 94.8 %). The `coverage.total` floors
  rise **94.1 → 95.0** and **94.5 → 95.0**; `cmake/check_ratchet.py` accepts 50
  gates. The lines come from the modules both trees build: `exec` 96.2 %
  (`suite_supervisor` 166 → 21 uncovered, `execution_manager` 51 → 47),
  `logging` 96.5 % (`log_frame.cpp` 32/32 → 0 and `log_daemon_config.cpp`
  47/47 → 0 uncovered), `hub` 97.1 % (`http_server` 42 → 25, `streaming`),
  `metrics` 96.4 % (`provider` 26 → 18, `exponential_histogram.hpp` 21 → 9),
  `recorder` 96.9 % (`session_reader` 47 → 33 uncovered) and `chrono` 96.5 %. The hardware tail stays inside its
  dated buckets (ADR 0013, ADR 0014); no coverage exclusion was added.
- **The four completed changes are archived** — `shim-removal`,
  `split-application`, `raise-aggregate-coverage` (15/15) and `quality-9-5`
  (67/67) now live under `openspec/changes/archive/`. Archiving
  `split-application` required converting its delta from ADDED to MODIFIED:
  its requirements had already been merged into `app/compile-surface` during
  implementation, so the archive re-applies the current text instead of adding
  it twice. The two new main capabilities (`quality/shim-retirement`,
  `quality/definition-of-done`) are bound in `quality/traceability.tsv`, so the
  traceability gate stays green.
- **The recorded header cost describes the measured sample.**
  `quality/header-cost.tsv` is regenerated from the current 30-header sample
  (median **477 ms**, p95 4 328 ms, 2026-12-13) and `quality/release-bar.tsv`
  now reports the same sample: `header-cost PASS — 30 header(s): median 479 ms,
  p95 4 354 ms` against the 5 000 ms hard bound (ADR 0030). The old row
  described a 24-header run. The median is 12 ms above the 465 ms recorded in
  the design; that is run-to-run noise on this machine, not a regression, and
  the gate stays informational.
- **One baseline horizon.** The 28 `cmake/public-surface.tsv` deadlines and
  `header_closure_over_50` move **2027-06-30 → 2027-03-31**, the horizon the
  ratchet baselines use. Both JSON rows drop their dates because both targets
  are met: `json_direct_carriers` is 17/17 and `json_reach_share` is 10.4 %
  against the 10.9 % upper bound (ADR 0032). The earlier deferral note on
  `json_reach_share` misread the lower-is-better metric as though 10.4 % were
  above the target; the shrink-only 10.4 % ceiling is what enforces the row
  (corrected in `close-json-reach-target`).
- **ADR 0037 records the `diagnostics` decision.** The module stays a public
  leaf at rank R3: `Ca = 0` is the expected state of a leaf whose consumers are
  the examples, `tests/diagnostics` and `tests/packaging/consumer`, and merging
  it into `chrono` would rename a namespace, move install entries and rewrite
  rank, ratchet and capability rows for no runtime gain. Revisit only if a
  module needs the stopwatch types or the split starts costing a dependency
  edge.
- **Verification follow-ups: one diagnostics defect is fixed at the source.**
  `src/recorder/session_reader.cpp` now stops the record scan before a closed
  segment's 64-byte footer, so `diagnose_footer()` runs and a corrupt footer is
  reported at the footer offset instead of being misread as a bad record; the
  pass/fail verdict is unchanged, only the reported location is correct. The
  scan was split into `record_scan_limit`/`check_record` to stay inside the
  CCN 15 gate. The other candidate, moving the `coverage_flush()` in
  `src/exec/control/execution_manager.cpp`, was measured and reverted: removing
  the pre-exec dump cost ~39 `exec` lines because force-killed supervisors
  never reach their own exit dump, while the post-dump counters stay
  unreportable either way. The instrumentation is left as it was and the limit
  is recorded in the next bullet.
- **One reporting limit remains, and it is documented.** The child-setup and
  `execvp`-failure lines that follow the pre-exec flush in
  `src/exec/control/execution_manager.cpp` stay unmeasured: libgcov drops
  counters accumulated after a dump in a forked child, and the pre-exec dump is
  what keeps force-killed supervisors reportable, so the trade-off was measured
  in both directions and the original instrumentation kept.

## Unreleased — narrow-wide-headers

### The wide header set falls 22 → 13 and tracing settings move behind an accessor

Seven public headers stop carrying their full include closure. Four are
mechanical include removals and three are structural cuts.

- **Group A (22 → 16).** `app/command_line.hpp` (102 → 10) and
  `app/telemetry_layout.hpp` (101 → 6) forward-declare the settings they only
  take by reference; `metrics/metrics_settings.hpp` (60 → 35) includes
  `metric_provider_config.hpp` instead of `metric_provider.hpp`;
  `logging/file_logger.hpp` (52 → 50) drops the concept header (the
  `concepts::Logger` pin stays in `tests/logging/null_logger_test.cpp` for two
  instantiations). `exec/instance/instance_lifecycle.hpp` and
  `instance_settings.hpp` leave the wide set as a side effect.
- **CAN adapters (16 → 14).** `hw/can/com/can_receiver.hpp` (55 → 48) and
  `can_transmitter.hpp` (53 → 40) drop `event_producer.hpp` and forward-declare
  the constrained `EventProducer` template; the members were already pointers.
- **Settings (14 → 13).** `app/app_settings.hpp` (82 → 47) no longer includes
  the tracing settings tree: `tracing` is reached through
  `const tracing::Settings& tracing() const` over a shared immutable
  `std::shared_ptr<const tracing::Settings>`, and `set_tracing()` publishes a
  merged value. This is a source change from `settings.tracing.x` to
  `settings.tracing().x`; the loader, the execution manager's stream-path
  rewrite, the examples, the tests and the README are updated. No release
  exists, so no shim is added.
- **The logger stays wide.** `logging/iceoryx2_logger.hpp` keeps inheritance;
  composing `detail::LoggerCore` is not implementable for a header-only class
  template (open instantiation set; type erasure would dispatch on the producer
  hot path). The cut is deferred to a redesigned non-template core.
- `header_closure_over_50` drops **22 → 13** and its target is re-scoped to 13;
  `json_reach_share` drops **10.9 % → 10.4 %** as a side effect, with its
  ceiling lowered. `public_headers` (570) and `header_ratio` (1.508) are
  unchanged.
- The logging allocation trap and producer latency gate, the chrono TSC gates,
  the app settings/aggregate/serialization tests and the packaging smoke test
  (COM and non-COM) pass.

## Unreleased — json-out-of-line-wave-4

### Wave 4 converts `core`, `sm`, `runtime` and `diagnostics`

14 public headers in the four modules stop including `nlohmann/json.hpp`. They
declare their `to_json`/`from_json` pair with `<nlohmann/json_fwd.hpp>`, use the
JSON-free `core/enum_engine.hpp` for their names, and the definitions compile in
`src/core/vocabulary_json.cpp`, `src/sm/vocabulary_json.cpp`,
`src/diagnostics/vocabulary_json.cpp` and the existing
`src/runtime/thread_management_json.cpp`.

- `json_direct_carriers` drops **31 → 17**; `json_reach_share`
  **20.9 % (119 / 570) → 10.9 % (62 / 570)**. The pair programme is complete;
  the measured share beats ADR 0032's 12.6 % floor by 1.7 points.
- The six keepers are `core/enum_traits`, `core/json_field`, `core/pch`,
  `core/settings_io`, `runtime/thread_spec_settings_json` and
  `runtime/worker_thread_json`; the other 11 carriers are the `tracing` (4),
  `app` (2), `metrics` (2), `chrono` (1), `exec` (1) and `logging` (1)
  stragglers listed with their blocking use in ADR 0035.
- Budgets now record the floor as both ceiling and target (`json_reach_share`
  10.9 %, `json_direct_carriers` 17); the gate enforces no regression. The
  header ratio drops to 1.508 and the JSON-free list grows 192 → 206.
- Header-cost samples: `sm/sm_manifest.hpp` **969.2 → 482.0 ms**,
  `diagnostics/stopwatch_state.hpp` **816.3 → 448.0 ms`; the
  `app/application.hpp` sample drops 1062.2 → 601.8 ms because it reaches the
  converted core vocabulary. `app/application.hpp` also gains the explicit
  `<functional>` include it had been receiving through the parser.
- The new units are scored in `core` (97.4 %), `sm` (97.1 %), `runtime`
  (97.4 %) and `diagnostics` (93.4 %) with their floors unchanged.
- `tests/packaging/smoke_test.sh` passes for COM and non-COM with one installed
  consumer per converted module (`core`, `sm`, `runtime`, `diagnostics`); no
  public header count change (570).

## Unreleased — json-out-of-line-wave-3

### Wave 3 converts `hw`, `recorder`, `logging`, `hub`, `phm` and `contracts`

59 public headers in the six modules stop including `nlohmann/json.hpp`. They
declare their `to_json`/`from_json` pair with `<nlohmann/json_fwd.hpp>`, use the
JSON-free `core/enum_engine.hpp` for their names, and the definitions compile in
`src/{hw/can,logging,phm}/vocabulary_json.cpp`,
`src/recorder/{recorder_types,recorder_daemon_config}_json.cpp` and the modules'
existing `*_format` units. `contracts` becomes a `STATIC` library with
`src/contracts/vocabulary_json.cpp`.

- `json_direct_carriers` drops **90 → 31**; `json_reach_share`
  **41.8 % (238 / 570) → 20.9 % (119 / 570)**. The 40 % ambition is crossed with
  19.1 points of margin; the measured share beats ADR 0032's 22.3 % projection
  because the converted closures shed more carriers than the simulation
  assumed.
- `logging/log_daemon_config.hpp` is the wave's only keeper
  (`parse_log_daemon_config`); the proposal's 60-convertible count is corrected
  in ADR 0034, which also records that the predicted `app` and `metrics`
  unlocks do not happen (their carriers are `app/supervision_settings.hpp`,
  `core/app_id.hpp`, `core/settings_diagnostic.hpp`).
- `contracts` is compiled and scored: `coverage.module contracts 100.0`
  (220/220 non-COM) and `coverage.module.com contracts 99.2` (246/248 COM). The
  two COM-only uncovered lines are the `ApplicationStateReporter` formatter,
  which needs a live com node.
- Header-cost samples: `contracts/app_state.hpp` **928 → 220.3 ms**,
  `phm/phm_manifest.hpp` **491.5 ms** and
  `recorder/recorder_daemon_config.hpp` **481.0 ms**. The packaging smoke test
  compiles and runs one installed consumer per converted module, and its
  definitions-support check now applies to COM packages only.
- `tests/packaging/smoke_test.sh` passes for COM and non-COM; no public header
  count change (570).

## Unreleased — json-out-of-line-wave-2

### Wave 2 converts the `tracing`, `metrics`, `synchro` and `app` JSON

65 public headers in `tracing`, `metrics`, `synchro` and `app` stop including
`nlohmann/json.hpp`. They declare their `to_json`/`from_json` pair with
`<nlohmann/json_fwd.hpp>`, use the JSON-free `core/enum_engine.hpp` for their
names, and the definitions compile in `src/tracing/vocabulary_json.cpp`,
`src/metrics/vocabulary_json.cpp`, `src/synchro/vocabulary_json.cpp`,
`src/app/vocabulary_json.cpp` and the modules' existing `*_format` units.
`metrics/null_metric_sink.hpp` joins them because its inline pair reached the
parser through the converted `metric_snapshot.hpp` umbrella.

- `json_direct_carriers` drops **155 → 90**; `json_reach_share`
  **50.9 % (290 / 570) → 41.8 % (238 / 570)**. The 40 % milestone therefore
  stays in wave 3, where ADR 0032 placed it (the proposal's 40.5 % projection
  was optimistic; ADR 0033 records the correction).
- The eight keepers stay: `tracing/composite_trace_sink.hpp`,
  `tracing/scoped_span.hpp`, `tracing/span_record.hpp`, `tracing/tracer.hpp`
  (template pairs and a document reader), `metrics/instrument_helpers.hpp`,
  `metrics/metric_record.hpp`, `app/policies/iceoryx2_policy.hpp` and
  `app/supervision_settings.hpp`.
- 22 converted headers still reach a later-wave carrier (`tracing/span_record`,
  `core/app_id`, `core/settings_diagnostic`, `logging/settings`,
  `app/supervision_settings`, `metrics/metric_record`,
  `metrics/instrument_helpers`) and are recorded in ADR 0033; they join
  `cmake/json-free-headers.txt` in the wave that converts the carrier.
- `nexigen_tracing_com` becomes a compiled archive: the COM-facing
  `iceoryx2_trace_sink.hpp` pair is defined in
  `src/tracing/com/iceoryx2_trace_sink_json.cpp`.
- Header-cost samples: `metrics/metric_provider_config.hpp` **509.6 ms** and
  `tracing/trace_daemon_config.hpp` **473.8 ms** (0.1–0.6 s band). The packaging
  smoke test compiles and runs one installed consumer per converted module.
- COM coverage lane repaired: `scripts/validate.sh --tier coverage-com` now
  runs the CI `coverage-com` gate from a fresh tree, and the two include-only
  app units are declared in `cmake/coverage-exclusions.tsv`. On the fresh run
  `synchro` is **95.0 %** (1112/1171, floor met), `metrics` 96.1, `tracing`
  96.9, `app` 94.7 and aggregate 94.8. A deterministic `publish() == nullptr`
  case in `tests/tools/can_tool_common_test.cpp` keeps the hardware-deferred
  `tools-hw` bucket at 38.6 % without depending on a live service.

Decision, baseline and measurements: `docs/adr/0033-json-out-of-line-wave-2.md`.

## Unreleased — json-out-of-line-modules

### Wave 1 converts the `exec`, `chrono` and `canopen` vocabulary JSON

68 public headers in `exec`, `chrono` and `canopen` stop including
`nlohmann/json.hpp`, and three headers that reached the parser only through a
project header join them (`chrono/console_sink.hpp`, `chrono/null_sink.hpp`,
`canopen/sdo_event.hpp`). They declare their `to_json`/`from_json` pair with
`<nlohmann/json_fwd.hpp>`, use the JSON-free `core/enum_engine.hpp` for their
names, and the definitions compile in `src/exec/vocabulary_json.cpp`,
`src/chrono/vocabulary_json.cpp` and `src/canopen/vocabulary_json.cpp`.
`chrono/composite_sink.hpp` is a template pair, so its parser include is now
explicit instead of arriving through `snapshot.hpp`.

- `json_direct_carriers` is a new build-budget metric: public headers that
  include the parser directly. It drops **222 → 155** in wave 1 (ceiling and
  18-carrier floor dated 2028-06-30).
- `json_reach_share` **67.2 % (383 / 570) → 50.9 % (290 / 570)**. The 60 % and
  40 % directions are crossed by the pair program itself; the measured floor is
  the post-wave projection **12.6 % (72 / 570)**. `header_ratio` follows the
  three new units (1.59218 → 1.57895); `header_closure_over_50` stays 23.
- The converted definitions are compiled, never companion headers: a consumer
  that serialises links the module archive, a consumer that only includes the
  vocabulary header never compiles the parser. `exec/suite/suite_manifest.hpp`
  standalone halves from 980.4 ms to **494.1 ms**.
- `cmake/json-free-headers.txt` gains the wave-1 headers whose project closure
  is parser-free; the ten headers that still reach `app/run_identity.hpp`,
  `contracts/app_state.hpp`, `core/settings_diagnostic.hpp`,
  `core/diagnostic_event.hpp` or `hw/can/can_message.hpp` join it in the wave
  that converts those carriers.
- `cmake/audit_json_carriers.py` is the committed analysis method for the
  per-module table, the keep list and the wave ladder. The packaging smoke test
  compiles and runs one installed consumer per converted module.

Decision, baseline and measurements: `docs/adr/0032-json-out-of-line-modules.md`.

## Unreleased — json-out-of-line-core

### The core vocabulary declares JSON; the core library defines it

`nexigen/core/result.hpp` and `nexigen/core/log_level.hpp` no longer include
`nlohmann/json.hpp` or `enum_traits.hpp`. They include `enum_engine.hpp`, declare
the `to_json`/`from_json` pair with `<nlohmann/json_fwd.hpp>`, and the
definitions live in `src/core/error_code_json.cpp` and
`src/core/log_level_json.cpp`. `nexigen_core` becomes a static library; its
include directories, compile definitions and JSON/no-exception usage
requirements are unchanged, and every consumer already links it. ADL, JSON
output and the formatter are unchanged.

- `core/result.hpp` standalone 937 ms → **457 ms**; `core/log_level.hpp` drops
  from about 0.89 s to 0.42 s.
- `json_reach_share` 70.5 % (402 / 570) → **67.2 % (383 / 570)**; ceiling lowered,
  interim target 60 % by 2027-06-30, 40 % kept as the long-term direction of the
  module-wide program in `TODO.md`. `header_closure_over_50` stays 23;
  `header_ratio` follows the two new `.cpp` files (1.60113 → 1.59218).
- `cmake/json-free-headers.txt` gains both headers. The gate now checks the full
  parser only: a `nlohmann/json_fwd.hpp` forward declaration is allowed, so the
  same list covers both the strictly nlohmann-free hot-path headers and the
  compiled-pair vocabulary headers.
- The installed package places the core archive and the packaging smoke test
  compiles and runs a consumer that calls `to_json`/`from_json` on `ErrorCode`
  through ADL.

Decision and measurements: `docs/adr/0031-json-out-of-line-core.md`.

## Unreleased — header-cost-metrics

### The build budget measures header cost, not a file-count ratio

`header_ratio` was a target (1.4 by 2027-03-31) that the architecture series made
worse while improving the tree (1.732 → 1.601), and empty `.cpp` files could
lower it. It stays in `quality/build-budget.tsv` as a reference ceiling with no
dated target; two causal metrics carry the targets instead, both computed from
the include graph with no compiler:

- `json_reach_share` — public headers whose closure reaches the full
  `nlohmann/json.hpp`, today 70.5 % (402 / 570), target 40 % by 2027-06-30;
  reaching only `nlohmann/json_fwd.hpp` does not count;
- `header_closure_over_50` — public headers whose project-include closure
  exceeds 50, today 23, target 12 by 2027-06-30.

The closure walk moves to `cmake/header_graph.py` and is shared by the JSON-free,
build-budget and header-closure gates. `cmake/measure_header_cost.py` compiles a
fixed 24-header sample standalone (three runs, median/p95/max with compiler and
flags) into `quality/header-cost.tsv`; the release bar gains a `header-cost` row
that fails above the 5 000 ms hard bound, while the pre-commit gate does not
compile headers for timing. Decision: `docs/adr/0030-header-cost-metrics.md`.

## Unreleased — canmon-decode

### The CLI monitor decodes CANopen frames

`nexigen-canmon` now turns a raw CAN trace into a protocol trace with
`--decode` and one or more `--eds <channel>:<node>:<path>` bindings — the
spelling `canview` already uses:

- a frame whose node is bound prints one decoded record (text
  `[can0] CoDecoded(...) signals: <name>=<value>, ...`, or the `CoDecoded` JSON
  object plus `channel`); a frame with no binding keeps the raw line, so the
  monitor loses no traffic;
- filters run before decoding, so a filtered frame never advances NMT,
  heartbeat or SDO state;
- startup is fail-fast: a malformed value, unknown channel, node outside
  `1..127`, unreadable EDS, duplicate `(channel, node)` or more than the
  registry's 128 bindings exits 1 with a message naming the binding, before the
  bus opens; `--decode` without `--eds` and `--eds` without `--decode` are usage
  errors;
- the options live in the shared parser behind a capability flag, so `canrx`,
  `cantx` and `canvbus` keep rejecting them as unknown;
- `canmon` links `nexigen_canopen_decode` and no viewer target. ADR 0028's reuse
  claim now has a headless production consumer.

Tests: parser and fixture units, a renderer unit for both output shapes, the
extended CAN CLI contract, and a virtual-bus smoke that decodes NMT, EMCY, SDO
and TPDO for fixture node 5. Decision: `docs/adr/0029-canmon-decode.md`.

## Unreleased — canopen-decoders

### The CANopen decoders move into the canopen module

`canview` carried the project's only CANopen decoding stack: 23 files and 2 300
lines under `tools/nexigen-canview/canopen/`. The composition layer now lives in
the module that owns the domain, as a secondary target:

- `nexigen::canopen::decode` / `nexigen_canopen_decode`, headers under
  `include/nexigen/canopen/decode/` and units under `src/canopen/decode/`;
- the decoded-frame model (`CoDecoded`), the SDO/PDO/NMT/EMCY decoders, the node
  registry, the COB-ID router rebuild, the 16-epoch PDO history and the EDS
  cache. It depends only on `canopen`, `hw::can` and `core`;
- `CanOpenDecoder` now takes frame primitives (`CanMessage`, mapping epoch and
  the completed-write size) instead of the viewer's `CanRecordView`, so the layer
  has no viewer dependency;
- `canview` links the target, keeps its record ring, reindex pass, summary
  journal, presentation and UI, and `tools/nexigen-canview/canopen/` shrinks to
  the reindex pass and its README.

The decode tests moved to `tests/canopen/` and build without a GUI
(`nexigen_canopen_decode_tests`), so the path is tested in a headless tree and
scored in the canopen coverage floor. A golden at
`tests/canopen/fixtures/decode_golden.txt` pins the decoded text and JSON forms
recorded before the move. The module gains ten public headers; the
`public_headers` budget rises from 559 to 569, and the canopen branch floor is
now gated at 85.0 in `quality/ratchet.tsv` (measured 86.0%). Decision:
`docs/adr/0028-canopen-decoders.md`.

## Unreleased — viewer-common

### One shared layer for the desktop viewers

`canview`, `logview` and `videoview` carried up to three copies of the same
helpers. The identical copies now live once in `tools/viewer-common/`, split by
GUI dependency:

- `nexigen_viewer_common` (no GUI): `eco_trigger`, `resource_guard` (including
  `ResourceGuard::note_input`, formerly only in `canview`) and `resource_mode`,
  declared in `nexigen::viewer`;
- `nexigen_viewer_common_ui` (links ImGui/GLFW/PNG, built only when a viewer
  window is enabled): `theme`, `splash_image` and the single `draw_splash(const
  SplashImage&, float alpha)`.

The viewers include `<nexigen/viewer/...>` and link the layer; `canview` and
`logview` no longer carry `ui/theme.*` or `ui/splash_image.*`, and the three
viewers no longer carry `model/{eco_trigger,resource_guard,resource_mode}`.
A new gate, `cmake/check_viewer_duplication.py`, fails a viewer that re-forks a
shared file or references a shared header the layer no longer ships; vetted
exceptions carry a reason in `cmake/viewer-duplication-exceptions.tsv`.
`nexigen_viewer_common_tests` covers the shared state without a window and
`nexigen_viewer_common_ui_tests` pins the theme palette. Measured effect:
viewer C++ shrinks by 1 741 lines and 8 of the 26 shared relative paths
disappear. Decision: `docs/adr/0027-viewer-common.md`.

## Unreleased — runtime-namespace

### Source-breaking spelling: runtime types move to `nexigen::runtime`

The rank-1 runtime types are now declared in `nexigen::runtime` instead of
`nexigen::core`: `CpuSet`, `ThreadSpec`, `SchedulingPolicy`, `ThreadApplyMode`,
`ThreadApplyReport`, `WorkerThread<Body>`, `WorkerBody`, `SpscRingBuffer`,
`ShardPool`, `ShardPoolState` and `WorkerTuning`. Their sub-namespaces follow:
`nexigen::runtime::affinity`, `nexigen::runtime::thread_management_detail` and
`nexigen::runtime::settings_io`. The `EnumTraits<SchedulingPolicy>` and
`EnumTraits<ThreadApplyMode>` tables stay in `nexigen::core` because they
specialise the `core::EnumTraits` template.

Old spelling → new spelling:

- `nexigen::core::CpuSet` → `nexigen::runtime::CpuSet` (and the other ten types)
- `nexigen::core::affinity::pin_self` / `self_affinity` →
  `nexigen::runtime::affinity::pin_self` / `self_affinity`
- `nexigen::core::settings_io::read_core_mask_into` / `read_worker_spec` /
  `read_env_core_mask` → `nexigen::runtime::settings_io::…`

No alias is provided: no release exists, so the old spelling is removed rather
than shimmed (ADR 0021). Only the spelling changes — type names, members,
behaviour, ranks, file layout and include paths are unchanged. A new gate,
`cmake/check_module_namespace.py`, fails when a public header declares its body
outside its module's namespace. Decision: `docs/adr/0026-runtime-namespace.md`.

## Unreleased — split-core-runtime

### `runtime` module: threads, workers, shards, rings and affinity leave `core`

`nexigen::core` is now vocabulary only (rank 0). The runtime primitives live in
the new rank-1 STATIC module `nexigen::runtime` (`nexigen_runtime`), which
depends only on `core`. The moved headers keep the `nexigen::core` namespace in
this step; the `runtime-namespace` entry above renames them to
`nexigen::runtime`. Only the include path changes. Non-template definitions are compiled under
`src/runtime/`; `spsc_ring_buffer` and `shard_pool` stay inline because their
bodies are templates on the recording path. Decision:
`docs/adr/0024-core-runtime-module.md`.

Moved (old path → new path):

- `nexigen/core/thread_management.hpp` → `nexigen/runtime/thread_management.hpp`
- `nexigen/core/thread_management_json.hpp` → `nexigen/runtime/thread_management_json.hpp`
- `nexigen/core/worker_thread.hpp` → `nexigen/runtime/worker_thread.hpp`
- `nexigen/core/worker_thread.hpp`'s `to_json` → `nexigen/runtime/worker_thread_json.hpp`
- `nexigen/core/worker_thread.hpp`'s `std::formatter` → `nexigen/runtime/worker_thread_format.hpp`
- `nexigen/core/affinity.hpp` → `nexigen/runtime/affinity.hpp`
- `nexigen/core/shard_pool.hpp` → `nexigen/runtime/shard_pool.hpp`
- `nexigen/core/spsc_ring_buffer.hpp` → `nexigen/runtime/spsc_ring_buffer.hpp`
- `nexigen/core/worker_tuning.hpp` → `nexigen/runtime/worker_tuning.hpp`
- the `ThreadSpec` settings helpers of `nexigen/core/settings_io.hpp` →
  `nexigen/runtime/thread_spec_settings_json.hpp`

No release exposed the old paths, so they are removed rather than shimmed
(ADR 0021). `worker_thread.hpp` is now JSON-free; a consumer that serialises a
worker includes `worker_thread_json.hpp`, and one that formats it includes
`worker_thread_format.hpp`.

## Unreleased — public-surface-consolidation

### Packaging: 10 promoted helpers leave the installed public surface

The installed public surface is now the supported contract: `cmake/check_public_surface.py`
fails when a public-path `detail/` header is neither used in a public declaration nor listed
in `cmake/public-surface.tsv` with a reason and a deadline. The header count falls
**566 → 556** and `header_ratio` **1.726 → 1.685**. Decision:
`docs/adr/0023-public-surface-consolidation.md`.

Demoted (old public path → new `detail/` path, unless noted):

- `metrics/layout.hpp` → `metrics/detail/layout.hpp`
- `metrics/registry_slot.hpp` → `metrics/detail/registry_slot.hpp`
- `metrics/probes.hpp` → `metrics/detail/probes.hpp`
- `logging/affinity.hpp` — deleted; include `nexigen/core/affinity.hpp`
- `logging/bounded_sink.hpp` — merged into `nexigen/logging/arg_pack.hpp`
- `logging/rotation_scratch.hpp` — merged into `nexigen/logging/rotation.hpp`
- `chrono/affinity.hpp` — deleted; include `nexigen/core/affinity.hpp`
- `chrono/log_binding.hpp` — merged into `nexigen/chrono/worker.hpp`
- `chrono/kalman2.hpp` → `chrono/detail/kalman2.hpp`
- `tracing/attribute_format.hpp` → `tracing/detail/attribute_format.hpp`

Headers that must stay public because they are template bases/members or recording hot-path
state are recorded with a dated reason in `cmake/public-surface.tsv` (28 rows). The original
25-header target was revised to the achievable 10 after the hot-path/template exceptions; the
`header_ratio` target remains 1.4 (2027-03-31).

## Unreleased — custom-policy-definitions

### Custom policies: a definitions header instead of a header that includes a source

`Application<Policy>` is a class template, so a custom policy needs the member definitions in
its own translation unit. The escape hatch was a public header that textually included
`src/app/application.cpp`; that header is removed. A custom policy now includes the
definitions-support header:

```cpp
#include <nexigen/app/detail/application_impl_definitions.hpp>
```

- `nexigen/app/application_impl_definitions.hpp` (public wrapper) is deleted. It was added in
  the unreleased `split-application`; no released consumer exists.
- `nexigen/app/application_impl.hpp` returns to `nexigen/app/detail/` and is no longer public
  API. Both headers are installed as definitions support and excluded from the public header
  set and its budget (public headers 568 -> 566).
- The package no longer installs `nexigen/app/application_impl.cpp`; no `.cpp` is installed
  under `<prefix>/include/`. The only installed `detail/` files are the two definitions-support
  headers above.
- `cmake/check_header_prints.py` now fails when a header under `include/` includes a `.cpp`,
  `.cc` or `.c` file, so the pattern cannot return. Decision: `docs/adr/0022-custom-policy-definitions.md`.

## Unreleased — shim-removal

### Packaging: 118 compatibility shims removed

No release has ever shipped, so the forwarding headers left by the module
subdivision and the `contracts` move are removed instead of being kept for a
deprecation window. The old include paths below no longer exist; include the new
path. The budget gate (`quality/shim-budget.tsv`) now starts at zero and the
decision is recorded in `docs/adr/0021-shim-retirement.md`.

`com/` (53): `nexigen/com/<name>.hpp` -> `nexigen/com/<topic>/<name>.hpp`.
The topics are `pubsub` (33), `event` (13), `schema` (3), `video` (3) and
`field` (1).

`exec/` (53): 47 subdivision forwards follow
`nexigen/exec/<name>.hpp` -> `nexigen/exec/<topic>/<name>.hpp` (`control` 11,
`suite` 11, `instance` 9, `process` 8, `resource` 4, `state` 4). The other six
are `contracts` aliases:

- `nexigen/exec/application_state.hpp` -> `nexigen/contracts/application_state.hpp`
- `nexigen/exec/app_state.hpp` -> `nexigen/contracts/app_state.hpp`
- `nexigen/exec/root_state_query.hpp` -> `nexigen/contracts/root_state_query.hpp`
- `nexigen/exec/state_ack.hpp` -> `nexigen/contracts/state_ack.hpp`
- `nexigen/exec/state_command.hpp` -> `nexigen/contracts/state_command.hpp`
- `nexigen/exec/state_result.hpp` -> `nexigen/contracts/state_result.hpp`

`phm/` (6) and `sm/` (5) `contracts` aliases:

- `nexigen/phm/recovery_ack.hpp` -> `nexigen/contracts/recovery_ack.hpp`
- `nexigen/phm/recovery_action.hpp` -> `nexigen/contracts/recovery_action.hpp`
- `nexigen/phm/recovery_outcome.hpp` -> `nexigen/contracts/recovery_outcome.hpp`
- `nexigen/phm/recovery_reason.hpp` -> `nexigen/contracts/recovery_reason.hpp`
- `nexigen/phm/recovery_request.hpp` -> `nexigen/contracts/recovery_request.hpp`
- `nexigen/phm/recovery_response.hpp` -> `nexigen/contracts/recovery_response.hpp`
- `nexigen/sm/group_state_payload.hpp` -> `nexigen/contracts/group_state_payload.hpp`
- `nexigen/sm/recovery_notification.hpp` -> `nexigen/contracts/recovery_notification.hpp`
- `nexigen/sm/transition_result.hpp` -> `nexigen/contracts/transition_result.hpp`
- `nexigen/sm/trigger_request.hpp` -> `nexigen/contracts/trigger_request.hpp`
- `nexigen/sm/trigger_response.hpp` -> `nexigen/contracts/trigger_response.hpp`

`hub/` (1): `nexigen/hub/detail/http_parse.hpp` -> `nexigen/core/http_parse.hpp`.
The `detail/` path was never installed.

`tests/contracts/shim_compat_test.cpp` is deleted, and the packaging consumer
uses the `contracts` paths only. The installed public count falls from 685 to
568; the header/`.cpp` ratio is unchanged because it already excluded shims.

## Unreleased — install-public-surface

### Packaging: the installed public surface is the contract

`cmake --install` no longer ships `detail/` headers. A public header is now one that is
not under a `detail/` directory, the package installs exactly those (plus the documented
custom-policy definitions unit), and every installed header compiles on its own. The
gate is `cmake/check_detail_privacy.py` with the now-empty, shrink-only
`cmake/detail-api-baseline.tsv`; the decision record is
`docs/adr/0020-install-public-surface.md`.

Upgrading: code that included `nexigen/<module>/detail/<name>.hpp` directly must include
the promoted public path below. Names and namespaces are unchanged; there is no shim,
because a `detail/` header was never part of the installed API.

Promoted detail headers (old `detail/` path -> public path):

- `metrics` (11):
  - `nexigen/metrics/detail/change_detection.hpp` -> `nexigen/metrics/change_detection.hpp`
  - `nexigen/metrics/detail/instrument_facade.hpp` -> `nexigen/metrics/instrument_facade.hpp`
  - `nexigen/metrics/detail/instrument_helpers.hpp` -> `nexigen/metrics/instrument_helpers.hpp`
  - `nexigen/metrics/detail/layout.hpp` -> `nexigen/metrics/layout.hpp`
  - `nexigen/metrics/detail/probes.hpp` -> `nexigen/metrics/probes.hpp`
  - `nexigen/metrics/detail/seq_lock_bank.hpp` -> `nexigen/metrics/seq_lock_bank.hpp`
  - `nexigen/metrics/detail/sharded_scalar.hpp` -> `nexigen/metrics/sharded_scalar.hpp`
  - `nexigen/metrics/detail/thread_slot.hpp` -> `nexigen/metrics/thread_slot.hpp`
  - `nexigen/metrics/detail/welford.hpp` -> `nexigen/metrics/welford.hpp`
  - `nexigen/metrics/detail/json_writer.hpp` -> `nexigen/metrics/json_writer.hpp`
  - `nexigen/metrics/detail/registry_slot.hpp` -> `nexigen/metrics/registry_slot.hpp`

- `logging` (21):
  - `nexigen/logging/detail/affinity.hpp` -> `nexigen/logging/affinity.hpp`
  - `nexigen/logging/detail/arg_pack.hpp` -> `nexigen/logging/arg_pack.hpp`
  - `nexigen/logging/detail/async_worker.hpp` -> `nexigen/logging/async_worker.hpp`
  - `nexigen/logging/detail/bounded_sink.hpp` -> `nexigen/logging/bounded_sink.hpp`
  - `nexigen/logging/detail/console_sink.hpp` -> `nexigen/logging/console_sink.hpp`
  - `nexigen/logging/detail/file_sink.hpp` -> `nexigen/logging/file_sink.hpp`
  - `nexigen/logging/detail/fixed_text.hpp` -> `nexigen/logging/fixed_text.hpp`
  - `nexigen/logging/detail/format_param.hpp` -> `nexigen/logging/format_param.hpp`
  - `nexigen/logging/detail/iceoryx2_sink.hpp` -> `nexigen/logging/iceoryx2_sink.hpp`
  - `nexigen/logging/detail/json_writer.hpp` -> `nexigen/logging/json_writer.hpp`
  - `nexigen/logging/detail/level_control.hpp` -> `nexigen/logging/level_control.hpp`
  - `nexigen/logging/detail/log_service_shape.hpp` -> `nexigen/logging/log_service_shape.hpp`
  - `nexigen/logging/detail/logger_cold_path.hpp` -> `nexigen/logging/logger_cold_path.hpp`
  - `nexigen/logging/detail/logger_convenience.hpp` -> `nexigen/logging/logger_convenience.hpp`
  - `nexigen/logging/detail/logger_core.hpp` -> `nexigen/logging/logger_core.hpp`
  - `nexigen/logging/detail/producer.hpp` -> `nexigen/logging/producer.hpp`
  - `nexigen/logging/detail/record_sink_concept.hpp` -> `nexigen/logging/record_sink_concept.hpp`
  - `nexigen/logging/detail/rotation.hpp` -> `nexigen/logging/rotation.hpp`
  - `nexigen/logging/detail/rotation_scratch.hpp` -> `nexigen/logging/rotation_scratch.hpp`
  - `nexigen/logging/detail/spam_protection.hpp` -> `nexigen/logging/spam_protection.hpp`
  - `nexigen/logging/detail/spam_shard_state.hpp` -> `nexigen/logging/spam_shard_state.hpp`

- `tracing` (6):
  - `nexigen/tracing/detail/active_span_stack.hpp` -> `nexigen/tracing/active_span_stack.hpp`
  - `nexigen/tracing/detail/attribute_format.hpp` -> `nexigen/tracing/attribute_format.hpp`
  - `nexigen/tracing/detail/fnv1a_64.hpp` -> `nexigen/tracing/fnv1a_64.hpp`
  - `nexigen/tracing/detail/id_generator.hpp` -> `nexigen/tracing/id_generator.hpp`
  - `nexigen/tracing/detail/json_writer.hpp` -> `nexigen/tracing/json_writer.hpp`
  - `nexigen/tracing/detail/trace_context.hpp` -> `nexigen/tracing/trace_context.hpp`

- `app` (7):
  - `nexigen/app/detail/application_ports.hpp` -> `nexigen/app/application_ports.hpp`
  - `nexigen/app/detail/bootstrap_diagnostics.hpp` -> `nexigen/app/bootstrap_diagnostics.hpp`
  - `nexigen/app/detail/diagnostic_forwarder.hpp` -> `nexigen/app/diagnostic_forwarder.hpp`
  - `nexigen/app/detail/application_impl.hpp` -> `nexigen/app/application_impl.hpp`
  - `nexigen/app/detail/embedded_time_base.hpp` -> `nexigen/app/embedded_time_base.hpp`
  - `nexigen/app/detail/sigpipe_guard.hpp` -> `nexigen/app/sigpipe_guard.hpp`
  - `nexigen/app/detail/application_impl_definitions.hpp` -> `nexigen/app/application_impl_definitions.hpp`

- `com` (4):
  - `nexigen/com/detail/error_mapping.hpp` -> `nexigen/com/error_mapping.hpp`
  - `nexigen/com/detail/variable_payload_type.hpp` -> `nexigen/com/variable_payload_type.hpp`
  - `nexigen/com/detail/event_time_source.hpp` -> `nexigen/com/event_time_source.hpp`
  - `nexigen/com/detail/event_sequence_tracker.hpp` -> `nexigen/com/event_sequence_tracker.hpp`

- `chrono` (5):
  - `nexigen/chrono/detail/affinity.hpp` -> `nexigen/chrono/affinity.hpp`
  - `nexigen/chrono/detail/kalman2.hpp` -> `nexigen/chrono/kalman2.hpp`
  - `nexigen/chrono/detail/log_binding.hpp` -> `nexigen/chrono/log_binding.hpp`
  - `nexigen/chrono/detail/time_base_segment.hpp` -> `nexigen/chrono/time_base_segment.hpp`
  - `nexigen/chrono/detail/time_base_seqlock.hpp` -> `nexigen/chrono/time_base_seqlock.hpp`

- `core` (3):
  - `nexigen/core/detail/fault_injection.hpp` -> `nexigen/core/fault_injection.hpp`
  - `nexigen/core/detail/int128.hpp` -> `nexigen/core/int128.hpp`
  - `nexigen/core/detail/json_field.hpp` -> `nexigen/core/json_field.hpp`

- `synchro` (2):
  - `nexigen/synchro/detail/sync_clock.hpp` -> `nexigen/synchro/sync_clock.hpp`
  - `nexigen/synchro/detail/sync_faults.hpp` -> `nexigen/synchro/sync_faults.hpp`

- `hw` (1):
  - `nexigen/hw/detail/can/can_message_ring.hpp` -> `nexigen/hw/can/can_message_ring.hpp`

- `exec` (1):
  - `nexigen/exec/detail/control/start_report.hpp` -> `nexigen/exec/control/start_report.hpp`

Merged rather than promoted:

- `nexigen/exec/process/detail/sys_helpers.hpp` -> `nexigen/exec/process/sys_helpers.hpp` (the
  existing public facade now carries the definitions).

Other packaging changes:

- The custom-policy definitions unit is installed as `nexigen/app/application_impl.cpp`; its
  wrapper is the public header `nexigen/app/application_impl_definitions.hpp`. (Superseded by
  the `custom-policy-definitions` entry above: the wrapper is deleted, the definitions ship as
  a header under `app/detail/`, and no `.cpp` is installed.)
- A COM-free package omits the COM-facing headers of `app`, `contracts` and `exec` instead of
  installing headers that include a `com` module it does not ship.
- The build-budget header-to-`.cpp` ceiling moves from 1.627 to 1.732 because the promoted
  helpers enter the public set; the 1.4 target and its date are unchanged.
