# Design

## Context

See `proposal.md` — Why. State on clean `HEAD 4e0c4b61` (after
`encapsulate-loader-policy-configs`):

- **19 modules, 630 headers (577 public + 53 `detail/`), 274 `source_cpp`,
  23 CLI tools**, 239 capabilities, 1 886 requirements, 5 736 scenarios,
  120 ADRs, 412 archived changes;
- public headers per module: com 75, canopen 53, chrono 50, exec 50,
  metrics 44, core 38, logging 37, tracing 29, phm 28, recorder 28, app 27,
  contracts 23, synchro 22, hw 18, sm 15, hub 14, wire 11, runtime 10,
  diagnostics 5; 65 public headers are ≤ 40 lines; 179 public headers live in
  logging/metrics/tracing/chrono/app/com;
- `quality/build-budget.tsv` ceilings: `public_headers` 577, `header_ratio`
  1.136 (577/508), `json_reach_share` 1.7 % (10/577), `json_direct_carriers` 8,
  `header_closure_over_50` 2; `cmake/public-surface.tsv` has 6 listed rows;
  `cmake/json-free-headers.txt` lists 241 headers; header-cost sample has 49
  existing headers (none in the removal set); `cmake/header-size-budget.tsv`
  is empty (`# ceiling 0`);
- config-api registry `quality/config-api.tsv` (`# config_api 3`) pins 72
  types/258 rows across 23 headers; none of those 23 headers is in the removal
  set;
- JSON direct carriers are `chrono/composite_sink.hpp`,
  `core/{enum_traits,json_field,pch,settings_io}.hpp`,
  `exec/instance/instance_file_io.hpp` and
  `runtime/{thread_spec_settings_json,worker_thread_json}.hpp`;
  `core/integrity/verified_file.hpp` and
  `exec/instance/instance_lifecycle.hpp` are the two additional transitive
  reachers (10/577 = 1.7 %);
- six obvious compatibility surfaces exist: `app/policies/policies.hpp`,
  `exec/process/executable_digest.hpp`, `exec/instance/instance_lifecycle.hpp`,
  `exec/suite/app_suite.hpp`, `metrics/concurrency_policy.hpp`,
  `metrics/policy_enums.hpp`, `tracing/span_enums.hpp`; `policies.hpp`,
  `executable_digest.hpp`, `instance_lifecycle.hpp`, `app_suite.hpp`,
  `span_enums.hpp` and `concurrency_policy.hpp` are removed/consolidated;
  `policy_enums.hpp` stays as the spec-required re-export umbrella;
- `openspec/config.yaml` mandates file-per-entity layout; `docs/agents/
  architecture-rules.md` rule 7.4/7.8 governs surface and budget changes;
  `tests/quality/spec_consistency_test.py` binds
  `openspec/specs/{quality/public-surface,app/compile-surface}` values to
  `quality/build-budget.tsv`.

## Goals / Non-Goals

**Goals:**

- Reduce installed public headers **577 → 500** and total headers **630 → 553**
  with exactly 77 removals, no new public header, no module/target/CLI/
  `source_cpp` change; retain 53 `detail/` headers.
- Move `core/pch.hpp` to `src/core/pch.hpp` (private, not installed) and
  consolidate helpers/umbrellas/frozen value records into existing public
  owning headers, preserving every symbol, namespace, layout and behavior.
- Lower the build budget in the same change: public headers 500, header ratio
  0.984 (500/508), JSON reach 1.4 % (7/500), direct carriers 6, closure ≤2;
  prune JSON-free list 241→219.
- Clarify the file-per-entity rule with a narrow ADR 0122 exception for small
  frozen value/vocabulary records and concepts grouped into their owning header,
  and make net-zero-or-smaller public surface the standing rule for new
  headers.
- Keep config-api registry, JSON schemas, platform contracts, runtime behavior,
  hot paths and install surface ownership checks green; update all consumers,
  docs, specs, facts and traceability.

**Non-Goals:**

- No behavior, output, format, placement, retention, spool, protocol, schema
  key/bounds/example or platform-contract change; no symbol rename/signature/
  layout change; no new runtime or format behavior.
- No new public header, module, rank/edge, CMake target, CLI tool or `.cpp`
  translation unit (`source_cpp` stays 274); no compatibility shim/alias
  header.
- No change to the 23 config-api headers/types/builders, the 6
  `public-surface.tsv` listed helpers, 49 header-cost sample headers,
  `quality/json-schemas.tsv`, `quality/host-metrics.tsv`,
  `quality/host-facts.tsv` or `cmake/definitions-support.tsv` rows.
- No blanket removal of file-per-entity for behavior-bearing classes or public
  configuration types; the exception is inventory-bounded by ADR 0122.

## Decisions

### D1. Target, module counts and exact 77-header inventory

Target: `headers_public = 500`, `headers_total = 553`, `headers_detail = 53`,
modules/source_cpp/CLI unchanged. Per-module public before → after:

| Module | Before | After | Removed |
|---|---:|---:|---:|
| app | 27 | 25 | 2 |
| canopen | 53 | 32 | 21 |
| chrono | 50 | 45 | 5 |
| com | 75 | 67 | 8 |
| contracts | 23 | 23 | 0 |
| core | 38 | 30 | 8 |
| diagnostics | 5 | 4 | 1 |
| exec | 50 | 41 | 9 |
| hub | 14 | 13 | 1 |
| hw | 18 | 13 | 5 |
| logging | 37 | 34 | 3 |
| metrics | 44 | 43 | 1 |
| phm | 28 | 27 | 1 |
| recorder | 28 | 24 | 4 |
| runtime | 10 | 7 | 3 |
| sm | 15 | 15 | 0 |
| synchro | 22 | 19 | 3 |
| tracing | 29 | 28 | 1 |
| wire | 11 | 10 | 1 |
| **Total** | **577** | **500** | **77** |

The complete removal inventory (paths relative to `include/nexigen/`; every
destination already exists and is public; no config-api/sampled/listed header
appears):

#### app (2)

| # | Removed header | Destination / action | Mechanism |
|---|---|---|---|
| 1 | `app/policies/policies.hpp` | remove umbrella; callers include concrete policy headers | umbrella |
| 2 | `app/command_line_diagnostic.hpp` | `app/command_line_error.hpp` | frozen-value merge |

#### canopen (21)

| # | Removed header | Destination / action | Mechanism |
|---|---|---|---|
| 3 | `canopen/decode/emcy_decoder.hpp` | `canopen/decode/canopen_decoder.hpp` | free-function merge |
| 4 | `canopen/decode/nmt_decoder.hpp` | `canopen/decode/canopen_decoder.hpp` | free-function merge |
| 5 | `canopen/decode/pdo_decoder.hpp` | `canopen/decode/canopen_decoder.hpp` | free-function merge |
| 6 | `canopen/emcy_code.hpp` | `canopen/emcy_event.hpp` | free-function merge |
| 7 | `canopen/heartbeat_timeout.hpp` | `canopen/eds_dictionary.hpp` | free-function merge |
| 8 | `canopen/pdo_decode.hpp` | `canopen/pdo_decode_result.hpp` | free-function merge |
| 9 | `canopen/sdo_abort_code.hpp` | `canopen/sdo_event.hpp` | free-function merge |
| 10 | `canopen/eds_diagnostic.hpp` | `canopen/eds_parser.hpp` | frozen-value merge |
| 11 | `canopen/eds_limits.hpp` | `canopen/eds_parser.hpp` | frozen-value merge |
| 12 | `canopen/eds_parse_result.hpp` | `canopen/eds_parser.hpp` | frozen-value merge |
| 13 | `canopen/eds_mapping_entry.hpp` | `canopen/eds_pdo_mapping.hpp` (then `eds_dictionary.hpp`) | frozen-value merge |
| 14 | `canopen/eds_cob_id_entry.hpp` | `canopen/eds_dictionary.hpp` | frozen-value merge |
| 15 | `canopen/eds_data_type_info.hpp` | `canopen/eds_data_kind.hpp` | frozen-value merge |
| 16 | `canopen/eds_object_type.hpp` | `canopen/eds_object.hpp` | frozen-value merge |
| 17 | `canopen/cob_id_binding.hpp` | `canopen/cob_id_router.hpp` | frozen-value merge |
| 18 | `canopen/cob_id_conflict.hpp` | `canopen/cob_id_router.hpp` | frozen-value merge |
| 19 | `canopen/cob_id_route.hpp` | `canopen/cob_id_router.hpp` | frozen-value merge |
| 20 | `canopen/sdo_completed_write.hpp` | `canopen/sdo_assembler.hpp` | frozen-value merge |
| 21 | `canopen/pdo_config_write.hpp` | `canopen/pdo_config_tracker.hpp` | frozen-value merge |
| 22 | `canopen/pdo_signal.hpp` | `canopen/pdo_decode_result.hpp` | frozen-value merge |
| 23 | `canopen/eds_pdo_mapping.hpp` | `canopen/eds_dictionary.hpp` | frozen-value merge |

#### chrono (5)

| # | Removed header | Destination / action | Mechanism |
|---|---|---|---|
| 24 | `chrono/tai_deadline.hpp` | `chrono/timestamp.hpp` | free-function merge |
| 25 | `chrono/utc_offset.hpp` | `chrono/timestamp.hpp` | free-function merge |
| 26 | `chrono/concepts/logger_concept.hpp` | `chrono/concepts/provider_concept.hpp` | concept grouping |
| 27 | `chrono/concepts/sink_concept.hpp` | `chrono/concepts/provider_concept.hpp` | concept grouping |
| 28 | `chrono/concepts/stamper_concept.hpp` | `chrono/concepts/provider_concept.hpp` | concept grouping |

#### com (8)

| # | Removed header | Destination / action | Mechanism |
|---|---|---|---|
| 29 | `com/concepts/event_payload_concept.hpp` | `com/concepts/message_concept.hpp` | concept grouping |
| 30 | `com/concepts/bounded_payload_concept.hpp` | `com/concepts/message_concept.hpp` | concept grouping |
| 31 | `com/pubsub/safe_id.hpp` | `com/pubsub/service_naming.hpp` | free-function merge |
| 32 | `com/event/event_options.hpp` | `com/pubsub/channel_config.hpp` (vocabulary destination; avoids channel_config including transport) | frozen-value merge |
| 33 | `com/event/event_time.hpp` | `com/event/event_header.hpp` | frozen-value merge |
| 34 | `com/pubsub/variable_payload_options.hpp` | `com/pubsub/publish_subscribe_options.hpp` | frozen-value merge |
| 35 | `com/video/video_frame_schema.hpp` | `com/video/video_frame.hpp` | free-function merge |
| 36 | `com/pubsub/empty_payload.hpp` | `com/event/event_producer.hpp` | frozen-value merge |

#### core (8)

| # | Removed header | Destination / action | Mechanism |
|---|---|---|---|
| 37 | `core/pch.hpp` | move to private `src/core/pch.hpp` | PCH demotion |
| 38 | `core/integrity/digest_compare.hpp` | `core/integrity/verified_file.hpp` | free-function merge |
| 39 | `core/concepts/diagnostic_logger_concept.hpp` | `core/concepts/logger_concept.hpp` | concept grouping |
| 40 | `core/concepts/level_logger_concept.hpp` | `core/concepts/logger_concept.hpp` | concept grouping |
| 41 | `core/concepts/message_concept.hpp` | `core/concepts/logger_concept.hpp` | concept grouping |
| 42 | `core/concepts/sink_concept.hpp` | `core/concepts/logger_concept.hpp` | concept grouping |
| 43 | `core/sink_binding.hpp` | `core/sink_io.hpp` | frozen-value merge |
| 44 | `core/null_diagnostic_logger.hpp` | `core/diagnostic_binding.hpp` | frozen-value merge |

#### diagnostics (1)

| # | Removed header | Destination / action | Mechanism |
|---|---|---|---|
| 45 | `diagnostics/lap_snapshot.hpp` | `diagnostics/stopwatch_state.hpp` | frozen-value merge |

#### exec (9)

| # | Removed header | Destination / action | Mechanism |
|---|---|---|---|
| 46 | `exec/process/executable_digest.hpp` | remove shim; callers include `core/integrity/sha256.hpp` | alias/shim removal |
| 47 | `exec/instance/instance_lifecycle.hpp` | remove umbrella; callers include concrete headers | umbrella |
| 48 | `exec/suite/app_suite.hpp` | remove umbrella; callers include concrete headers | umbrella |
| 49 | `exec/resource/admission_control.hpp` | `exec/resource/host_capacity.hpp` | free-function merge |
| 50 | `exec/instance/instance_layout.hpp` | `exec/instance/instance_settings.hpp` | free-function merge |
| 51 | `exec/instance/settings_digest.hpp` | `exec/instance/instance_settings.hpp` | frozen-value merge |
| 52 | `exec/suite/suite_paths.hpp` | `exec/suite/suite_manifest.hpp` | free-function merge |
| 53 | `exec/control/root_function_group.hpp` | `exec/suite/suite_manifest.hpp` | free-function/alias merge |
| 54 | `exec/suite/suite_control.hpp` | `exec/suite/suite_manifest.hpp` | free-function merge |

#### hub (1)

| # | Removed header | Destination / action | Mechanism |
|---|---|---|---|
| 55 | `hub/web_assets.hpp` | `hub/http_server.hpp` | free-function merge |

#### hw (5)

| # | Removed header | Destination / action | Mechanism |
|---|---|---|---|
| 56 | `hw/can/can_channel_name.hpp` | `hw/can/can_channel_config.hpp` | free-function merge |
| 57 | `hw/can/can_channel_set.hpp` | `hw/can/can_channel_config.hpp` | free-function merge |
| 58 | `hw/can/can_service_names.hpp` | `hw/can/can_channel_config.hpp` | free-function merge |
| 59 | `hw/can/com/can_channel_status_schema.hpp` | `hw/can/com/can_transport.hpp` | free-function merge |
| 60 | `hw/can/com/can_message_batch_schema.hpp` | `hw/can/com/can_transport.hpp` | free-function merge |

#### logging (3)

| # | Removed header | Destination / action | Mechanism |
|---|---|---|---|
| 61 | `logging/log_service_capacity.hpp` | `logging/log_service_options.hpp` | constant/utility merge |
| 62 | `logging/concepts/quiescable_logger_concept.hpp` | `logging/concepts/logger_concept.hpp` | concept grouping |
| 63 | `logging/concepts/suspendable_logger_concept.hpp` | `logging/concepts/logger_concept.hpp` | concept grouping |

#### metrics (1)

| # | Removed header | Destination / action | Mechanism |
|---|---|---|---|
| 64 | `metrics/concurrency_policy.hpp` | remove alias header; keep `metrics::ConcurrencyPolicy` + helper re-exports in `metrics/policy_enums.hpp` using `core/concurrency_policy.hpp` | alias removal |

#### phm (1)

| # | Removed header | Destination / action | Mechanism |
|---|---|---|---|
| 65 | `phm/security_event_schema.hpp` | `phm/security_event.hpp` | free-function merge |

#### recorder (4)

| # | Removed header | Destination / action | Mechanism |
|---|---|---|---|
| 66 | `recorder/builtin_schemas.hpp` | `recorder/schema_declare.hpp` | free-function merge |
| 67 | `recorder/segment_info.hpp` | `recorder/session_manifest.hpp` | frozen-value merge |
| 68 | `recorder/video_subscription.hpp` | `recorder/video_drain.hpp` | frozen-value merge |
| 69 | `recorder/video_drain_stats.hpp` | `recorder/video_drain.hpp` | frozen-value merge |

#### runtime (3)

| # | Removed header | Destination / action | Mechanism |
|---|---|---|---|
| 70 | `runtime/affinity.hpp` | `runtime/thread_management.hpp` | free-function merge |
| 71 | `runtime/thread_spec_settings_json.hpp` | `runtime/thread_management_json.hpp` | JSON companion merge |
| 72 | `runtime/worker_thread_json.hpp` | `runtime/thread_management_json.hpp` | JSON companion merge |

#### synchro (3)

| # | Removed header | Destination / action | Mechanism |
|---|---|---|---|
| 73 | `synchro/start_policy.hpp` | `synchro/sync_config.hpp` | frozen-value merge |
| 74 | `synchro/sync_channel_config.hpp` | `synchro/sync_config.hpp` | frozen-value merge |
| 75 | `synchro/sync_payload_schema.hpp` | `synchro/sync_payload.hpp` | free-function merge |

#### tracing (1)

| # | Removed header | Destination / action | Mechanism |
|---|---|---|---|
| 76 | `tracing/span_enums.hpp` | remove umbrella; callers include `sampling_decision.hpp`/`span_kind.hpp`/`span_status.hpp` | umbrella |

#### wire (1)

| # | Removed header | Destination / action | Mechanism |
|---|---|---|---|
| 77 | `wire/can/can_event_code.hpp` | `wire/can/can_message.hpp` | constant/utility merge |

All removals preserve declarations verbatim in their existing namespaces; no
new public header is created. Where a source `.cpp` exists for a removed
header (for example `safe_id.cpp`, `pch` has none, runtime JSON companions,
canopen helpers), it stays in the module with its include updated and
`source_cpp` remains 274. Merging `eds_mapping_entry.hpp` and
`eds_pdo_mapping.hpp` into `eds_dictionary.hpp` preserves include order
without cycles; `chrono/concepts/provider_concept.hpp`, `core/concepts/
logger_concept.hpp`, `com/concepts/message_concept.hpp` and `logging/concepts/
logger_concept.hpp` become the single concepts headers for their modules.
`app/policies/policies.hpp` and the two exec umbrellas have all in-repo callers
migrated to the concrete headers.

### D2. Mechanics: no shims, source compatibility and behavior preservation

- Deletion is installation/source-path breaking only. No tagged release exposed
  these paths (rule 8.1); therefore no `// nexigen-shim:` headers are added and
  `quality/shim-budget.tsv` stays zero. Migration is a mechanical include-path
  change to the destination header; ADR 0122 and CHANGELOG mark it **BREAKING**.
- Declarations are moved without changing namespace, type/function names,
  signatures, `inline`/`constexpr`/`noexcept`/attributes, memory layout or
  serialization; `to_string`, `std::format` and `to_json`/`from_json` output
  stays byte-identical. Existing compiled `.cpp` definitions remain in their
  modules and include the new owning header.
- `exec/process/executable_digest.hpp` was the only public header whose
  declarations backed `core/integrity/sha256.hpp` in
  `check_public_surface` (the `sha256.hpp` internal helper block uses
  `namespace detail`). To keep `sha256.hpp` API-by-construction after the
  alias shim is removed, rename that internal helper namespace to
  `nexigen::core::integrity::sha256_detail` (only internal uses inside
  `sha256.hpp`; no public symbol or layout changes) and verify the gate passes
  with the six unchanged `public-surface.tsv` rows and no new row.
- No public header gains an include of its own or foreign `detail/`; promoted
  helper dependencies stay in existing public headers or compiled units;
  layering/detail-privacy/JSON-free/json-schema gates validate the result.
- Update every module `CMakeLists.txt` `FILE_SET HEADERS` list to remove the 77
  paths and add nothing; keep ownership-module mapping intact. The 11
  definitions-support rows and the six `public-surface.tsv` rows are unchanged.

### D3. File-per-entity layout clarification (ADR 0122) and net-shrink policy

The project rule "each top-level enum, struct, and class lives in its own
header" caused header fragmentation (65 headers ≤40 lines) and conflicts with
surface compression. ADR 0122 records a deliberately narrow exception:

- One header per **behavior-bearing class/entity** and per **config-api
  type** remains mandatory (including all 23 config-api headers/72 types).
- A **small frozen value/vocabulary record** (plain aggregate/enum/diagnostic
  record with no independent lifecycle) may be grouped into its **existing
  owning public header** when listed in the ADR 0122 inventory; concepts may
  be grouped into one existing concepts header per module.
- No new public header is added by this change; later changes must keep the
  public header count **net-zero-or-smaller** (replace/merge an existing
  header or remove one) or carry an ADR naming `public_headers` and the new
  value. This is enforced mechanically by the shrink-only budget plus the
  change-facts header delta and documented in `openspec/config.yaml` Code
  Organization, `docs/agents/architecture-rules.md` rule 7.4/7.8, AGENTS.md
  and `docs/agents/quality-gates.md`.

### D4. PCH prelude demotion

Move `include/nexigen/core/pch.hpp` byte-for-byte to `src/core/pch.hpp`:

- `cmake/Pch.cmake` `target_precompile_headers` points to
  `${CMAKE_SOURCE_DIR}/src/core/pch.hpp` with `$<BUILD_INTERFACE:...>`;
  prelude content, GCC pragma guard and per-target PCH behavior are unchanged.
- `src/core/CMakeLists.txt` removes the header from `FILE_SET HEADERS`; the
  installed header tree no longer contains `core/pch.hpp` in COM or COM-free
  packages (install-surface/packaging tests updated).
- Regenerate/update `tests/quality/fixtures/configure-baseline-com.tsv` and
  `configure-baseline-nocom.tsv` (`PRECOMPILE_HEADERS` path) and any references
  in docs/tests (`cmake/Pch.cmake` comments, `docs/architecture.md`,
  `docs/agents/quality-gates.md`, TODO/ADR historical records untouched as
  historical). `src/core/pch.hpp` is not included in any public header.
- `core/pch.hpp` was one direct JSON carrier; removing it (together with the
  runtime JSON companion merge below) yields `json_direct_carriers` 6.

### D5. Budget arithmetic and authority updates

Measured/predicted values from the inventory (recompute in implementation and
lower the ceilings to actual measured values in the same change):

| Metric | Before | After (expected) | Authority |
|---|---:|---:|---|
| `public_headers` | 577 | **500** (500/500/53 = total 553) | `quality/build-budget.tsv` |
| `header_ratio` | 1.1358267716535433 (1.136) | **0.984251968503937** (500/508, docs 0.984) | `quality/build-budget.tsv` |
| `json_reach_share` | 1.7 % (10/577) | **1.4 % (7/500)** | `quality/build-budget.tsv` |
| `json_direct_carriers` | 8 | **6** | `quality/build-budget.tsv` |
| `header_closure_over_50` | 2 | **≤2** (lower to measured if it drops) | `quality/build-budget.tsv` |
| JSON-free list | 241 headers | **219 headers** (remove 21 removed entries + `runtime/thread_management_json.hpp`, which becomes a parser carrier after merging the two JSON companions) | `cmake/json-free-headers.txt` |
| `public-surface.tsv` rows | 6 | 6 (unchanged; no listed header removed) | `cmake/public-surface.tsv` |
| closure-budget rows | 42 | **40** (remove stale rows for removed `app/policies/policies.hpp` and `runtime/affinity.hpp`; no new rows) | `cmake/header-closure-budget.tsv` |
| com group rows | 75 | **67** (remove the 8 removed com headers; all destinations stay in their existing vocabulary/transport group; `event_options` merges into vocabulary `channel_config.hpp`) | `cmake/com-groups.tsv` |

Reasoning for JSON numbers: `core/pch.hpp` leaves the public tree;
`runtime/thread_spec_settings_json.hpp` and `runtime/worker_thread_json.hpp`
are merged into `runtime/thread_management_json.hpp` (the latter becomes the
single runtime JSON companion carrier); the six remaining direct carriers are
`chrono/composite_sink.hpp`, `core/{enum_traits,json_field,settings_io}.hpp`,
`exec/instance/instance_file_io.hpp` and `runtime/thread_management_json.hpp`;
`core/integrity/verified_file.hpp` is the only remaining transitive public
reacher, so reach is 7/500 = 1.4 %. No other merged header adds a full parser
include (`nlohmann/json_fwd.hpp` stays allowed). The build-budget row targets
for JSON/direct-carrier metrics tighten to the measured values; ADR 0122
contains the literal strings `public_headers`, `header_ratio`,
`json_reach_share`, `json_direct_carriers`, `header_closure_over_50`, and the
new values 500, 0.984251968503937, 1.4, 7, 6, 2 so baseline comparison and ADR
naming checks pass.

Authority updates in the same change:

- `openspec/specs/quality/public-surface/spec.md` (MODIFIED delta included in
  this change): scenario "The reviewed ratio target is met" moves to below
  1.00 / at most 500 / at least 77 removals/consolidations; no dated target.
- `openspec/specs/app/compile-surface/spec.md` (MODIFIED delta included):
  policy requirement drops `policies.hpp` umbrella and moves JSON/closure
  ceilings to 6/2; built-in policy scenario moves public ceiling to 500.
- `openspec/specs/com/compiled-units/spec.md` (MODIFIED delta): the
  vocabulary-header failure scenario uses surviving
  `com/pubsub/service_naming.hpp` instead of removed
  `com/pubsub/safe_id.hpp`.
- `openspec/specs/core/runtime-boundary/spec.md` (MODIFIED delta): the
  compiled-affinity scenario uses `runtime/thread_management.hpp`, and the
  JSON-free requirement names the single `runtime/thread_management_json.hpp`
  companion for the merged runtime JSON helpers.
- `docs/agents/quality-gates.md` values and historical note (500/553, 0.984,
  1.4 % 7/500, 6 direct, 219 JSON-free, 6 public-surface rows, 42→40
  closure-budget rows, 49 header-cost sample), `docs/agents/
  validated-logger-config.md` count note, and all active docs/module tables
  (19 module header counts in `docs/project-overview*.md` etc.; facts writer
  updates generated fact blocks in `docs/architecture.md`,
  `docs/project-brief.md`, `docs/project-overview*.md`, `README.md`). Audit
  active removed-header references in `docs/architecture.md`,
  `docs/articles/app.md`, `docs/articles/logging.md`,
  `docs/chrono-in-apps*.md`, `docs/chrono-time-scales*.md`, `docs/exec*.md`,
  `docs/observability-embedding.md`, README and glossary active lists; keep
  historical ADRs/dated snapshots as frozen history.
- Gate tests hardcoding old facts/count:
  `tests/quality/config_api_gate_test.py` (`577`→`500` public header
  assertion; config-api 72/258/23 headers unchanged),
  `tests/quality/json_contract_generated_gate_test.py`
  (`headers_public: 577`→`500`, `headers_total: 630`→`553`),
  `tests/quality/spec_consistency_test.py` (authority checks read updated rows;
  self-test fixture remains synthetic), plus
  `tests/recorder/recorder_telemetry_test.cpp` COM bridge allowlist
  (`video_drain.hpp` only after merging stats/subscription) and any header-path
  assertions found by grep.
- `cmake/json-free-headers.txt` pruned as above; `cmake/header-closure-budget.tsv`
  per-header note updated only if a budgeted sampled header changed (sampled
  headers not removed; measured closures verified); `cmake/header-size-budget.tsv`
  remains `# ceiling 0`; `quality/header-cost.tsv` sample list remains 49
  existing headers, calibration passes without re-timing; `quality/ratchet.tsv`
  unchanged except new traceability floor row for the capability.

### D6. External contracts and safety preservation

- Config API: all 23 `quality/config-api.tsv` headers and all 72 types/258
  rows stay; `check_config_api --report` must remain `raw_members=0`,
  `validated_types=15`, `policy_types=7`, `loader_types=14`, `builders=36`,
  `builder_methods=222`, `headers=23`; `metrics::ConcurrencyPolicy` re-export
  stays in `metrics/policy_enums.hpp` per `metrics/policy-enums`.
- JSON schemas/platform contracts: `quality/json-schemas.tsv` 28 schemas (24
  config), 62 valid/114 invalid examples, `migration_candidates=0`, generated
  descriptors/validators/profiles/coverage/enforcement unchanged (owners and
  parser sources do not reference removed headers except `src/` includes
  migrated to owning headers; generated validators private); 13 platform
  contracts markers unchanged because all marker-bearing headers are kept.
- Runtime/hot paths: no changes to layouts, `alignas`, atomics, wait-free
  paths or formats; memory layout and serialization golden tests must pass.
- Hot-path/JSON-free: moved inline helpers are unchanged; `runtime/thread_
  management_json.hpp` becomes the single full-JSON runtime companion (cold
  path only) and is removed from the JSON-free list; no hot-path header gains
  the parser.
- Install/ownership: verify `install_surface_test`, packaging smoke in COM and
  COM-free, `check_link_graph` ownership map, definitions-support 11 rows.

### D7. Capability, ADR 0122, docs and final verification

- New capability `quality/public-surface-compression` with 5 requirements/20
  scenarios; traceability/risk row `standard` floor 100.0 (20/20);
  `quality/traceability.tsv` binds retired tests/gates; scenario map/floors
  regenerated after archive for the 5 756-scenario tree (measured standard/low
  floors recomputed by script, never lowered manually).
- ADR 0122 (`docs/adr/0122-compress-public-surface.md`, Accepted, 2026-12-27)
  records the BREAKING include-path removal, no-shim rationale, exact 77
  inventory and destinations, file-per-entity exception and net-shrink rule,
  budget numbers/JSON reach math, rejected alternatives (keep 577; add shims
  for old paths; merge behavior-bearing classes/config-api types/contracts
  headers; change schemas/runtime; demote detail helpers into public-row
  exceptions; raise ceilings), migration guide, verification (including full
  eight-cell `scripts/run-test-matrix.sh -j 64`). Add to `docs/adr/README.md`.
- Expected facts after archive: modules 19, headers_total 553, headers_public
  500, headers_detail 53, source_cpp 274, cli_tools 23, capabilities 240,
  requirements 1 891, scenarios 5 756, adrs 121, archived_changes 413.

## Risks / Trade-offs

- **Include-path break for external consumers:** accepted as BREAKING; no
  tagged release exposed paths, no shims; migration table in ADR 0122 and
  changelog. Symbol/layout stability means only `#include` lines change.
- **Accidental symbol/behavior drift while merging:** mitigate by verbatim
  declaration moves, unchanged `.cpp` units, golden/behavior suites, config/
  schema/layering/install gates and full matrix.
- **Closure/fan-in regressions from larger owning headers:** run
  `check_build_budget`/`check_header_closure` after every module batch; if a
  destination would cross closure 50 or gain parser includes, split the move
  into the destination's compiled unit (cold-path) without adding a public
  header or `.cpp`; never raise a ceiling.
- **File-per-entity exception scope creep:** ADR 0122 is inventory-bounded;
  behavior-bearing classes, config-api types and contracts payloads remain
  one-per-header; a fixture/review checks no unlisted header is merged.
- **Stale lists/docs/tests:** finite grep list of removed paths across
  include/src/tests/tools/examples/cmake/quality/docs/specs/openapi; gate tests
  updated with facts; `check_docs_links`, `check_architecture_docs --write`.
- **PCH path change breaks configure baseline:** update `cmake/Pch.cmake`,
  `src/core/CMakeLists.txt` and both configure-baseline fixtures in the same
  commit; verify configure-equivalence tests.

## Verification

- `openspec validate compress-public-surface --strict`,
  `openspec validate --specs --strict`, `openspec status --change ... --json`.
- `python3 cmake/check_architecture_docs.py --root . --check-change-facts
  openspec/changes/compress-public-surface`, then after archive
  `--show-facts`/`--write` and archive/amendment validation.
- `check_build_budget.py --root . --report` (500/0.984/1.4 %/6/≤2; raise
  fixtures fail), `check_public_surface.py --root .` (500 public, 6 listed),
  `check_json_free.py` (219), `check_header_closure`, `check_header_size`,
  `check_configure_baseline`, `check_layering`, `check_detail_privacy`,
  `check_config_api --report`, `check_json_schema_compatibility/generated/
  field-coverage/enforcement --report`, `check_contract_compatibility`,
  `check_docs_links`, `spec_consistency_test`.
- Targeted and full tests: module/unit suites (canopen/logging/metrics/
  tracing/chrono/com/app/exec/hub/recorder/phm/sm/synchro/core/runtime/hw/wire/
  diagnostics/config), install-surface, packaging smoke COM/COM-free,
  configure-equivalence, header-cost calibration, traceability/ratchet gates.
- Negative temp-copy checks: 501st public header fails budget; removing a
  header without lowering ceiling fails; removed header/shim/json-free/CMake
  stale reference fails; stale spec values fail `spec_consistency_test`;
  public-surface row stale/expired fails; full matrix sequential cells PASS
  with only existing named skips; clean `git status`.

Archived fact refresh is recorded in [amendment.md](amendment.md).
