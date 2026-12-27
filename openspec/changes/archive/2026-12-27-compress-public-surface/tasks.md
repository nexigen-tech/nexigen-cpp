# Tasks

Compress the installed public header surface 577 → 500 (exactly 77 removals,
630 → 553 total, 53 detail unchanged), move the PCH prelude to the private
source tree, consolidate helper/umbrella/frozen-value/concept headers into
existing owners, lower the shrink-only build budget and JSON-free list, update
the file-per-entity rule with the bounded ADR 0122 exception and the net-shrink
policy, migrate all consumers/tests/docs/specs, and verify with the final
sequential full eight-cell matrix. No runtime behavior/format/layout/hot-path
change; no JSON schema/platform-contract change; no new public header/module/
target/CLI/`source_cpp`; no threshold/floor lowering. This is the final wave and
alone runs `scripts/run-test-matrix.sh -j 64`. Heavy builds/tests/coverage run
sequentially with `-j 64`. Do not touch unrelated dirty files.

## 0. Baseline and inventory

- [x] 0.1 Confirm clean baseline at `HEAD 4e0c4b61`: 19 modules, 630 headers
  (577 public + 53 detail), 274 `source_cpp`, 23 CLI, 239 capabilities,
  1 886 requirements, 5 736 scenarios, 120 ADRs, 412 archived changes;
  scenario map 2 898/5 736 = 50.52 %; 13 platform contracts; 28 JSON schemas
  (24 config); config-api v3 72 types/258 rows/23 pinned headers; 6
  `public-surface.tsv` rows; JSON-free 241; header-cost sample 49. Confirm
  `expected-facts.tsv` `before` matches `check_architecture_docs --show-facts`.
- [x] 0.2 Inventory and freeze the ADR 0122 77-header list and destinations
  (app 2, canopen 21, chrono 5, com 8, core 8, diagnostics 1, exec 9, hub 1,
  hw 5, logging 3, metrics 1, phm 1, recorder 4, runtime 3, synchro 3,
  tracing 1, wire 1). Verify none is one of the 23 config-api headers, 6
  `public-surface.tsv` listed helpers, 49 header-cost sampled headers, 11
  definitions-support rows, or a platform-contract/schema marker source.
  Record per-module before/after counts and symbol/move mapping.
- [x] 0.3 Confirm baseline gates green (`check_build_budget`,
  `check_public_surface`, `check_json_free`, `check_config_api --report`,
  `check_json_schema_*`, `check_contract_compatibility`, `check_layering`,
  `check_detail_privacy`, `check_configure_baseline`,
  `spec_consistency_test`, docs links) and capture baseline JSON-free 241
  entries, JSON metrics 10/577 and 8 direct carriers, JSON-free/closure values.

## 1. Compress the public header surface (77 removals)

- [x] 1.1 **PCH demotion:** move `include/nexigen/core/pch.hpp` verbatim to
  `src/core/pch.hpp`; update `cmake/Pch.cmake` to
  `${CMAKE_SOURCE_DIR}/src/core/pch.hpp` (BUILD_INTERFACE private PCH) and
  `src/core/CMakeLists.txt` remove it from `FILE_SET HEADERS`; update both
  `tests/quality/fixtures/configure-baseline-{com,nocom}.tsv` PCH paths and
  any docs/comments; confirm PCH prelude content and per-target behavior
  unchanged.
- [x] 1.2 **Compatibility umbrellas/shims/aliases (6):** remove
  `app/policies/policies.hpp`, `exec/process/executable_digest.hpp`,
  `exec/instance/instance_lifecycle.hpp`, `exec/suite/app_suite.hpp`,
  `tracing/span_enums.hpp`; migrate callers to concrete policy/enum/entity
  headers or `core/integrity/sha256.hpp`. Remove
  `metrics/concurrency_policy.hpp` while preserving `metrics::ConcurrencyPolicy`
  and its helper re-exports inside `metrics/policy_enums.hpp` (include
  `core/concurrency_policy.hpp`), keeping `metrics/policy-enums` scenarios
  green. Add no shims/aliases.
- [x] 1.3 **canopen (21):** move/merge decoders (`decode/emcy_decoder.hpp`,
  `nmt_decoder.hpp`, `pdo_decoder.hpp` → `decode/canopen_decoder.hpp`),
  code/timeout/decode helpers (`emcy_code.hpp`→`emcy_event.hpp`,
  `heartbeat_timeout.hpp`→`eds_dictionary.hpp`, `pdo_decode.hpp`→
  `pdo_decode_result.hpp`, `sdo_abort_code.hpp`→`sdo_event.hpp`), EDS/PDO/COB
  value records (`eds_diagnostic.hpp`, `eds_limits.hpp`,
  `eds_parse_result.hpp`→`eds_parser.hpp`; `eds_mapping_entry.hpp`/
  `eds_pdo_mapping.hpp`→`eds_dictionary.hpp`; `eds_cob_id_entry.hpp`→
  `eds_dictionary.hpp`; `eds_data_type_info.hpp`→`eds_data_kind.hpp`;
  `eds_object_type.hpp`→`eds_object.hpp`; `cob_id_binding.hpp`/
  `cob_id_conflict.hpp`/`cob_id_route.hpp`→`cob_id_router.hpp`;
  `sdo_completed_write.hpp`→`sdo_assembler.hpp`; `pdo_config_write.hpp`→
  `pdo_config_tracker.hpp`; `pdo_signal.hpp`→`pdo_decode_result.hpp`).
  Preserve include order/no cycles and update `src/canopen/*` includes.
- [x] 1.4 **chrono (5):** merge `tai_deadline.hpp`/`utc_offset.hpp` into
  `chrono/timestamp.hpp`; consolidate `concepts/{logger,sink,stamper}_concept.hpp`
  declarations into `chrono/concepts/provider_concept.hpp` preserving
  `Provider`/`Stamper`/`Sink`/`Logger` constraints and namespaces.
- [x] 1.5 **com (8):** consolidate `concepts/event_payload_concept.hpp` and
  `bounded_payload_concept.hpp` into `com/concepts/message_concept.hpp`;
  `pubsub/safe_id.hpp`→`pubsub/service_naming.hpp`;
  `event/event_options.hpp`→`pubsub/channel_config.hpp` (vocabulary destination;
  `event.hpp`/`event_consumer_set.hpp` include `channel_config.hpp`);
  `event/event_time.hpp`→`event/event_header.hpp`;
  `pubsub/variable_payload_options.hpp`→`pubsub/publish_subscribe_options.hpp`;
  `video/video_frame_schema.hpp`→`video/video_frame.hpp`;
  `pubsub/empty_payload.hpp`→`event/event_producer.hpp`; keep all JSON pairs,
  formatters and ABI/layout unchanged, update `src/com/*` includes.
- [x] 1.6 **core (7 remaining):** fold `integrity/digest_compare.hpp` into
  `integrity/verified_file.hpp`; consolidate `concepts/{diagnostic_logger,
  level_logger,message,sink}_concept.hpp` into `core/concepts/logger_concept.hpp`;
  move `sink_binding.hpp` into `core/sink_io.hpp`; move
  `null_diagnostic_logger.hpp` into `core/diagnostic_binding.hpp`; preserve
  exact templates/constraints, `sizeof` assertions and namespaces; rename the
  internal helper namespace inside `core/integrity/sha256.hpp` from `detail` to
  `sha256_detail` (internal only) so removing the `exec/process/
  executable_digest.hpp` alias does not leave it unbacked in
  `check_public_surface` (no new public-surface row).
- [x] 1.7 **diagnostics/hub/hw/wire/logging/metrics/phm (13):** merge
  `diagnostics/lap_snapshot.hpp`→`diagnostics/stopwatch_state.hpp`;
  `hub/web_assets.hpp`→`hub/http_server.hpp`; `hw/can/can_channel_name.hpp`,
  `can_channel_set.hpp`, `can_service_names.hpp`→`hw/can/can_channel_config.hpp`;
  `hw/can/com/can_channel_status_schema.hpp`,
  `can_message_batch_schema.hpp`→`hw/can/com/can_transport.hpp`;
  `logging/log_service_capacity.hpp`→`logging/log_service_options.hpp`;
  `logging/concepts/quiescable_logger_concept.hpp`/
  `suspendable_logger_concept.hpp`→`logging/concepts/logger_concept.hpp`;
  `phm/security_event_schema.hpp`→`phm/security_event.hpp`;
  `wire/can/can_event_code.hpp`→`wire/can/can_message.hpp`; preserve constants,
  schema bytes, concept names and diagnostics.
- [x] 1.8 **exec (9):** move `exec/resource/admission_control.hpp` into
  `exec/resource/host_capacity.hpp` (forward-declare `SuiteManifest` so no
  closure cycle); merge `instance_layout.hpp` and `settings_digest.hpp` into
  `exec/instance/instance_settings.hpp`; merge `suite_paths.hpp`,
  `exec/control/root_function_group.hpp` and `suite_control.hpp` into
  `exec/suite/suite_manifest.hpp`; update all `.cpp`/tests/tools includes;
  preserve function signatures/default args and diagnostics.
- [x] 1.9 **recorder/runtime/synchro (10):** merge
  `recorder/builtin_schemas.hpp`→`recorder/schema_declare.hpp`;
  `recorder/segment_info.hpp`→`recorder/session_manifest.hpp`;
  `recorder/video_subscription.hpp`/`video_drain_stats.hpp`→
  `recorder/video_drain.hpp`; `runtime/affinity.hpp`→
  `runtime/thread_management.hpp`; merge
  `runtime/thread_spec_settings_json.hpp` and `worker_thread_json.hpp` into
  `runtime/thread_management_json.hpp` (full parser allowed only in this cold
  companion header; update existing runtime `.cpp` includes; no new `.cpp`);
  `synchro/start_policy.hpp`/`sync_channel_config.hpp`→`synchro/sync_config.hpp`;
  `synchro/sync_payload_schema.hpp`→`synchro/sync_payload.hpp`.
- [x] 1.10 **All callers and build metadata:** update every `#include` in
  `include/`, `src/`, `tests/`, `tools/`, `examples/`, CMake `FILE_SET HEADERS`
  lists (remove 77 paths, add none), private support headers and packaging
  fixtures. Grep for all 77 removed paths and ensure zero active references
  (historical archives/ADRs may remain as history). Keep existing `.cpp` files
  and `source_cpp` at 274; update moved declarations' Doxygen comments
  (`/// @brief`, `@param`, `@return`, `@tparam`) and owning-header docs.

## 2. Budget, specs, guards and contract verification

- [x] 2.1 Lower `quality/build-budget.tsv` ceilings to measured values:
  `public_headers` 500, `header_ratio` 0.984251968503937 (500/508),
  `json_reach_share` 1.4 (7/500), `json_direct_carriers` 6,
  `header_closure_over_50` measured (expected ≤2; lower if it drops), tighten
  targets to measured values, row ADR `0122-compress-public-surface.md`; keep
  `incremental_p95_ms` report-only unchanged.
- [x] 2.2 Prune registries for removed headers: remove the 21 removed entries
  and `runtime/thread_management_json.hpp` (now parser carrier) from
  `cmake/json-free-headers.txt` → expected 219 headers; remove the two stale
  rows (`app/policies/policies.hpp`, `runtime/affinity.hpp`) from
  `cmake/header-closure-budget.tsv` → 42→40 rows (no new rows); remove the 8
  removed com headers from `cmake/com-groups.tsv` → 75→67 rows while keeping
  every destination in its existing vocabulary/transport group; keep
  `cmake/public-surface.tsv` 6 rows unchanged (no stale rows, no new rows);
  verify no other destination becomes parser-reaching (`nlohmann/json_fwd.hpp`
  allowed), `cmake/header-size-budget.tsv` stays `# ceiling 0`, and
  `quality/header-cost.tsv` sample 49 stays aligned.
- [x] 2.3 Update authority specs and gate tests:
  `tests/quality/config_api_gate_test.py` (577→500 public headers; 72/258/23
  config-api unchanged), `tests/quality/json_contract_generated_gate_test.py`
  (facts 577/630→500/553), `tests/recorder/recorder_telemetry_test.cpp`
  (COM bridge allowlist now `video_drain.hpp`), configure-baseline fixtures and
  any path/header-count assertions found by grep. Add/adjust negative fixture
  coverage for 501st public header, stale ceiling, stale json-free/CMake
  entries and removed-header reintroduction.
- [x] 2.4 Verify contracts with targeted gates: `check_build_budget --report`
  (500/0.984/1.4 %/6/≤2), `check_public_surface --root .` (500 public, 6
  listed), `check_json_free` (219), `check_header_closure`, `check_header_size`,
  `check_configure_baseline`, `check_layering`, `check_detail_privacy`,
  `check_config_api --report` (unchanged 72/258/23, raw 0), JSON schema
  compatibility/generated/field-coverage/enforcement (28/24,
  `migration_candidates=0`, 62/114, validators 24/profiles 26/normalizers 1/
  owners 9), `check_contract_compatibility` (13), `host-metrics`/`host-facts`,
  `privileged-tools`, `docs-links`, ownership/install tests.
- [x] 2.5 Run targeted and behavior suites proving symbol/layout/diagnostic/JSON
  parity: canopen, logging, metrics, tracing, chrono, com, app, exec, hub,
  recorder, phm, sm, synchro, core, runtime, hw, wire, diagnostics, policies,
  config, bridge/tools/examples tests; install-surface/packaging smoke in COM
  and COM-free; header-cost calibration; verify no hot-path/allocation/latency
  or format regression and no library header printing.

## 3. Capability, ADR/docs and final closeout

- [x] 3.1 Add `quality/public-surface-compression` traceability/risk rows
  (`standard`, floor 100.0, 20/20) and test bindings; add scenario/test tags as
  needed; verify `openspec validate compress-public-surface --strict` and
  `openspec validate --specs --strict` and `openspec status --change ... --json`;
  confirm the MODIFIED delta requirements for `quality/public-surface`,
  `app/compile-surface`, `com/compiled-units` and `core/runtime-boundary` replace
  the existing requirements one-for-one without changing their counts.
- [x] 3.2 Add ADR 0122 (`docs/adr/0122-compress-public-surface.md`, Accepted,
  2026-12-27): BREAKING include-path removal/no shims, exact 77 inventory with
  destinations, file-per-entity exception/net-shrink rule, budget/JSON math
  naming `public_headers`/`header_ratio`/`json_reach_share`/
  `json_direct_carriers`/`header_closure_over_50` and values 500/0.984/1.4/6/2,
  rejected alternatives, migration guide, verification; add to
  `docs/adr/README.md`. Update `openspec/config.yaml` Code Organization
  (ADR 0122 exception), `docs/agents/architecture-rules.md` rule 7.4/7.8,
  AGENTS.md, `docs/agents/quality-gates.md`, `docs/agents/config-api.md`/
  validated/relevant module docs, CHANGELOG (BREAKING), GLOSSARY/GLOSSARY_RUS,
  docs/architecture.md (facts, module header counts, Mermaid check/update),
  docs/project-brief.md, docs/project-overview.md/Russian `.md`/`.doc`,
  README, affected docs/specs/archived-change amendments and Doxygen comments.
  Update module tables (after totals: app 32, canopen 38, chrono 47, com 67,
  contracts 23, core 30, diagnostics 4, exec 61, hub 13, hw 13, logging 35,
  metrics 50, phm 27, recorder 24, runtime 7, sm 15, synchro 22, tracing 35,
  wire 10) and all removed-header references in active docs.
- [x] 3.3 Archive closeout: archive change, regenerate scenario map/floors
  (5 756 scenarios, 70 gates, 240 capability floors; use script, never lower
  manually), refresh facts with `check_architecture_docs --write` twice if
  needed; verify facts modules 19, headers_total 553, headers_public 500,
  headers_detail 53, source_cpp 274, cli_tools 23, capabilities 240,
  requirements 1 891, scenarios 5 756, adrs 121, archived_changes 413; amend
  predecessors and verify change facts; verify archive validation.
- [x] 3.4 Final sequential verification (only this wave runs full matrix):
  strict OpenSpec validation (active/specs/archived); `check_config_api
  --report`; JSON schema compatibility/generated/field-coverage/enforcement;
  logging/metrics/tracing/chrono/com/app/exec/hub/recorder/phm/sm/synchro/
  canopen/hw/wire/core/runtime/diagnostics/bridge/tools/examples tests;
  install-surface + packaging/configure-equivalence; full quality gates;
  `scripts/validate.sh --tier ci --j 64`; both coverage tiers `-j 64`;
  canonical full eight-cell `scripts/run-test-matrix.sh -j 64`; temporary-copy
  negative tests (501st public header, stale ceiling, removed header/shim,
  stale json-free/CMake/public-surface/spec values, edited config-api/schema/
  platform marker, reintroduced removed header, public-surface unlisted helper)
  fail closed; all cells/steps PASS with zero failures and only existing named
  skips; no generated logs committed; clean `git status`.
