# ADR 0122: Compress the installed public header surface to 500 headers

- **Status:** Accepted
- **Date:** 2026-12-27
- **Change:** `compress-public-surface`
- **Specs:** `quality/public-surface-compression`, `quality/public-surface`, `app/compile-surface`, `com/compiled-units`, `core/runtime-boundary`
- **Decision:** Compress the installed public header surface from 577 to 500
  headers (exactly 77 removals, no new public header), demote the PCH prelude
  to `src/core/pch.hpp`, consolidate helper/umbrella/frozen-value/concept
  headers into their existing owning headers, and make net-zero-or-smaller
  public surface the standing rule. This is **BREAKING at source level for
  include paths only**; namespaces, signatures, layouts, runtime behavior,
  JSON output and diagnostics are unchanged and no compatibility shims are
  added.

## Context

The configuration/config-validation waves closed mutable construction API
debt, but the installed surface still carried 577 public headers plus 53
`detail/` headers (630 total), a header ratio of 1.136 (577/508 cpp), ten
public headers reaching the JSON parser (1.7 %), eight direct parser carriers
and 65 public headers of 40 lines or fewer. Many were forwarding umbrellas,
compatibility aliases, one-function helpers or tiny frozen value records. The
built-in gate only pinned the count at 577 with no net-shrink rule, so every
new feature header could grow the install/compile/review surface one ADR away.

## Decision: 500-header target and exact 77-header inventory

The installed public header count drops from 577 to **500** and total headers
from 630 to **553** (53 `detail/` headers unchanged), keeping 19 modules, 274
`source_cpp` files and 23 CLI tools. No module, target, CLI, schema or config
API type is added; all 23 config-api headers, all 6 `public-surface.tsv`
rows, all 11 `definitions-support.tsv` rows and all 49 header-cost sample
headers are untouched. The complete removal inventory (paths relative to
`include/nexigen/`) and destinations:

| # | Removed public header | Destination / action |
|---|---|---|
| 1 | `app/policies/policies.hpp` | removed umbrella; callers include concrete policy headers |
| 2 | `app/command_line_diagnostic.hpp` | app/command_line_error.hpp |
| 3 | `canopen/decode/emcy_decoder.hpp` | canopen/decode/canopen_decoder.hpp |
| 4 | `canopen/decode/nmt_decoder.hpp` | canopen/decode/canopen_decoder.hpp |
| 5 | `canopen/decode/pdo_decoder.hpp` | canopen/decode/canopen_decoder.hpp |
| 6 | `canopen/emcy_code.hpp` | canopen/emcy_event.hpp |
| 7 | `canopen/heartbeat_timeout.hpp` | canopen/eds_dictionary.hpp |
| 8 | `canopen/pdo_decode.hpp` | canopen/pdo_decode_result.hpp |
| 9 | `canopen/sdo_abort_code.hpp` | canopen/sdo_event.hpp |
| 10 | `canopen/eds_diagnostic.hpp` | canopen/eds_parser.hpp |
| 11 | `canopen/eds_limits.hpp` | canopen/eds_parser.hpp |
| 12 | `canopen/eds_parse_result.hpp` | canopen/eds_parser.hpp |
| 13 | `canopen/eds_mapping_entry.hpp` | canopen/eds_dictionary.hpp |
| 14 | `canopen/eds_cob_id_entry.hpp` | canopen/eds_dictionary.hpp |
| 15 | `canopen/eds_data_type_info.hpp` | canopen/eds_data_kind.hpp |
| 16 | `canopen/eds_object_type.hpp` | canopen/eds_object.hpp |
| 17 | `canopen/cob_id_binding.hpp` | canopen/cob_id_router.hpp |
| 18 | `canopen/cob_id_conflict.hpp` | canopen/cob_id_router.hpp |
| 19 | `canopen/cob_id_route.hpp` | canopen/cob_id_router.hpp |
| 20 | `canopen/sdo_completed_write.hpp` | canopen/sdo_assembler.hpp |
| 21 | `canopen/pdo_config_write.hpp` | canopen/pdo_config_tracker.hpp |
| 22 | `canopen/pdo_signal.hpp` | canopen/pdo_decode_result.hpp |
| 23 | `canopen/eds_pdo_mapping.hpp` | canopen/eds_dictionary.hpp |
| 24 | `chrono/tai_deadline.hpp` | chrono/timestamp.hpp |
| 25 | `chrono/utc_offset.hpp` | chrono/timestamp.hpp |
| 26 | `chrono/concepts/logger_concept.hpp` | chrono/concepts/provider_concept.hpp |
| 27 | `chrono/concepts/sink_concept.hpp` | chrono/concepts/provider_concept.hpp |
| 28 | `chrono/concepts/stamper_concept.hpp` | chrono/concepts/provider_concept.hpp |
| 29 | `com/concepts/event_payload_concept.hpp` | com/concepts/message_concept.hpp |
| 30 | `com/concepts/bounded_payload_concept.hpp` | com/concepts/message_concept.hpp |
| 31 | `com/pubsub/safe_id.hpp` | com/pubsub/service_naming.hpp |
| 32 | `com/event/event_options.hpp` | com/pubsub/channel_config.hpp |
| 33 | `com/event/event_time.hpp` | com/event/event_header.hpp |
| 34 | `com/pubsub/variable_payload_options.hpp` | com/pubsub/publish_subscribe_options.hpp |
| 35 | `com/video/video_frame_schema.hpp` | com/video/video_frame.hpp |
| 36 | `com/pubsub/empty_payload.hpp` | com/event/event_producer.hpp |
| 37 | `core/pch.hpp` | moved to private src/core/pch.hpp |
| 38 | `core/integrity/digest_compare.hpp` | core/integrity/verified_file.hpp |
| 39 | `core/concepts/diagnostic_logger_concept.hpp` | core/concepts/logger_concept.hpp |
| 40 | `core/concepts/level_logger_concept.hpp` | core/concepts/logger_concept.hpp |
| 41 | `core/concepts/message_concept.hpp` | core/concepts/logger_concept.hpp |
| 42 | `core/concepts/sink_concept.hpp` | core/concepts/logger_concept.hpp |
| 43 | `core/sink_binding.hpp` | core/sink_io.hpp |
| 44 | `core/null_diagnostic_logger.hpp` | core/diagnostic_binding.hpp |
| 45 | `diagnostics/lap_snapshot.hpp` | diagnostics/stopwatch_state.hpp |
| 46 | `exec/process/executable_digest.hpp` | removed shim; callers include core/integrity/sha256.hpp |
| 47 | `exec/instance/instance_lifecycle.hpp` | removed umbrella; callers include concrete headers |
| 48 | `exec/suite/app_suite.hpp` | removed umbrella; callers include concrete headers |
| 49 | `exec/resource/admission_control.hpp` | exec/resource/host_capacity.hpp |
| 50 | `exec/instance/instance_layout.hpp` | exec/instance/instance_settings.hpp |
| 51 | `exec/instance/settings_digest.hpp` | exec/instance/instance_settings.hpp |
| 52 | `exec/suite/suite_paths.hpp` | exec/suite/suite_manifest.hpp |
| 53 | `exec/control/root_function_group.hpp` | exec/suite/suite_manifest.hpp |
| 54 | `exec/suite/suite_control.hpp` | exec/suite/suite_manifest.hpp |
| 55 | `hub/web_assets.hpp` | hub/http_server.hpp |
| 56 | `hw/can/can_channel_name.hpp` | hw/can/can_channel_config.hpp |
| 57 | `hw/can/can_channel_set.hpp` | hw/can/can_channel_config.hpp |
| 58 | `hw/can/can_service_names.hpp` | hw/can/can_channel_config.hpp |
| 59 | `hw/can/com/can_channel_status_schema.hpp` | hw/can/com/can_transport.hpp |
| 60 | `hw/can/com/can_message_batch_schema.hpp` | hw/can/com/can_transport.hpp |
| 61 | `logging/log_service_capacity.hpp` | logging/log_service_options.hpp |
| 62 | `logging/concepts/quiescable_logger_concept.hpp` | logging/concepts/logger_concept.hpp |
| 63 | `logging/concepts/suspendable_logger_concept.hpp` | logging/concepts/logger_concept.hpp |
| 64 | `metrics/concurrency_policy.hpp` | removed alias; ConcurrencyPolicy re-export stays in metrics/policy_enums.hpp (core/concurrency_policy.hpp) |
| 65 | `phm/security_event_schema.hpp` | phm/security_event.hpp |
| 66 | `recorder/builtin_schemas.hpp` | recorder/schema_declare.hpp |
| 67 | `recorder/segment_info.hpp` | recorder/session_manifest.hpp |
| 68 | `recorder/video_subscription.hpp` | recorder/video_drain.hpp |
| 69 | `recorder/video_drain_stats.hpp` | recorder/video_drain.hpp |
| 70 | `runtime/affinity.hpp` | runtime/thread_management.hpp |
| 71 | `runtime/thread_spec_settings_json.hpp` | runtime/thread_management_json.hpp |
| 72 | `runtime/worker_thread_json.hpp` | runtime/thread_management_json.hpp |
| 73 | `synchro/start_policy.hpp` | synchro/sync_config.hpp |
| 74 | `synchro/sync_channel_config.hpp` | synchro/sync_config.hpp |
| 75 | `synchro/sync_payload_schema.hpp` | synchro/sync_payload.hpp |
| 76 | `tracing/span_enums.hpp` | removed umbrella; callers include sampling_decision.hpp/span_kind.hpp/span_status.hpp |
| 77 | `wire/can/can_event_code.hpp` | wire/can/can_message.hpp |

`metrics::ConcurrencyPolicy` and its helper re-exports remain available from
`metrics/policy_enums.hpp` (backed by `core/concurrency_policy.hpp`), as
required by `metrics/policy-enums`. `core/integrity/sha256.hpp` renames its
internal helper namespace to `sha256_detail` so it stays API-by-construction
without adding a public-surface row. Existing compiled `.cpp` definitions
stay in their modules and `source_cpp` remains 274.

## Closure-preserving implementation notes

Two merge details keep the existing public closure and link budgets intact
while preserving declarations and output exactly:

- `sync_payload_schema()` remains inline in `synchro/sync_payload.hpp` but
  formats its `nexigen.pod.v1` field JSON directly from `offsetof`/`sizeof`
  instead of including `wire/schema/schema_layout.hpp`; the descriptor bytes
  stay identical and the synchro public closure and link graph stay within
  their unchanged ceilings/budgets.
- The `metrics::ConcurrencyPolicy` alias and helper re-exports remain in
  `metrics/policy_enums.hpp` as required by `metrics/policy-enums`;
  `metrics/access_policy.hpp` also re-exports the same alias from
  `core/concurrency_policy.hpp` so instrument headers that already include
  `access_policy.hpp` do not pull the whole policy umbrella and existing
  closure budgets stay at or below their recorded ceilings.

## No shims and BREAKING migration

No tagged release exposed the removed include paths, so rule 8.1 permits
removing them without shims: `quality/shim-budget.tsv` stays at zero and no
`// nexigen-shim:` marker is added. Consumers migrate by changing only their
`#include` line to the destination in the table above (or to the concrete
entity/umbrella member headers for the three removed umbrellas and the
`executable_digest.hpp` alias). Symbol names, namespaces, qualifiers,
`sizeof`/`alignof`, `to_string`, `std::format`, `to_json`/`from_json` and
runtime formats are byte-identical.

## File-per-entity layout exception and net-shrink policy

One header per behavior-bearing class/entity and per config-api type remains
mandatory (all 23 config-api headers, 72 types and 258 rows are unchanged).
A deliberately narrow exception, bounded by the inventory above, allows small
frozen value/vocabulary records without independent lifecycle to live in the
existing owning public header, and concept declarations to be grouped into
one existing concepts header per module (`core/concepts/logger_concept.hpp`,
`chrono/concepts/provider_concept.hpp`, `com/concepts/message_concept.hpp`,
`logging/concepts/logger_concept.hpp`). No behavior-bearing class and no
config-api-pinned header is merged. Later changes must keep the public header
count **net-zero-or-smaller** (add a header only by replacing/merging an
existing header or removing one) or carry an ADR naming `public_headers` and
the new value. The shrink-only budget plus change-facts header delta enforce
this mechanically; the rule is recorded in `openspec/config.yaml`,
`docs/agents/architecture-rules.md` rules 7.4/7.8, AGENTS.md and
`docs/agents/quality-gates.md`.

## Budget and JSON arithmetic

Measured and lowered in the same change in `quality/build-budget.tsv`:

- `public_headers`: **500** (577 -> 500; 500 public + 53 detail = 553 total).
- `header_ratio`: **0.984251968503937** (500 / 508; docs round to 0.984).
- `json_reach_share`: **1.4 %** (7 of 500 headers).
- `json_direct_carriers`: **6** of 500 headers.
- `header_closure_over_50`: **2** (unchanged; measured 2).

`core/pch.hpp` leaves the public tree (PCH prelude moves byte-identically to
`src/core/pch.hpp`); the two runtime JSON companions merge into
`runtime/thread_management_json.hpp`, which becomes the single runtime parser
carrier. The six remaining direct carriers are `chrono/composite_sink.hpp`,
`core/{enum_traits,json_field,settings_io}.hpp`,
`exec/instance/instance_file_io.hpp` and `runtime/thread_management_json.hpp`;
`core/integrity/verified_file.hpp` is the only remaining transitive reacher,
so reach is 7 / 500 = 1.4 %. `cmake/json-free-headers.txt` is pruned from 241
to 219 entries (21 removed entries plus `runtime/thread_management_json.hpp`),
`cmake/header-closure-budget.tsv` drops the two stale rows (42 -> 40), and
`cmake/com-groups.tsv` drops the eight removed com headers (75 -> 67).
`cmake/public-surface.tsv` stays at its six unchanged rows and
`cmake/header-size-budget.tsv` stays `# ceiling 0`.

## Rejected alternatives

- **Keep 577 headers** — leaves the largest structural debt and the compile /
  review / install surface unchanged; the waves repeatedly regrew the count.
- **Add compatibility shims for old paths** — violates rule 8.1 because no
  tagged release exposed these paths and keeps 77 forwarding weights forever.
- **Merge behavior-bearing classes, config-api types or contracts payloads** —
  the exception is inventory-bounded; those surfaces keep one header per type.
- **Change schemas, runtime formats or platform contracts** — no behavior,
  JSON key, example, runtime format or marker changes in this wave.
- **Demote detail helpers into public-surface exceptions or raise ceilings** —
  `public-surface.tsv` rows stay six and every enforced budget was lowered or
  held, never raised.

## Verification

Verified with strict OpenSpec validation (`openspec validate
compress-public-surface --strict`, `--specs --strict`), all static quality
gates (`check_build_budget --root .` at 500 / 0.984 / 1.4 % / 6 / <=2,
`check_public_surface --root .` at 500 public and 6 listed, `check_json_free`
at 219, `check_header_closure`, `check_header_size`, `check_configure_baseline`,
`check_layering`, `check_detail_privacy`, `check_config_api`, JSON-schema
compatibility/generated/field-coverage/enforcement, `check_contract_compatibility`,
`check_docs_links`, `spec_consistency_test`), targeted module/behavior suites,
install-surface and packaging smoke in COM and COM-free modes, the sequential
CI tier, both coverage tiers and the canonical eight-cell sequential
`scripts/run-test-matrix.sh -j 64`, plus temporary-copy negative fixtures
proving fail-closed behavior for new/removed/mis-budgeted/stale list entries.
