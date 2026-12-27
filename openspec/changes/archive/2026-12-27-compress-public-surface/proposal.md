# Proposal

## Why

The configuration/config-validation waves closed the mutable construction API
debt (ADR 0120–0121), but the installed public header surface remains the
largest structural architectural debt:

- **577 public headers** (630 total with 53 `detail/` headers), `header_ratio`
  1.136 (577/508), while the project has repeatedly compressed the surface
  down to 549 in earlier waves and then regrown it through new feature headers;
- **65 public headers are ≤ 40 lines** and many are forwarding umbrellas,
  compatibility aliases, one-function helper headers or single small frozen
  value/vocabulary records. The file-per-entity layout rule in
  `openspec/config.yaml` produced discoverability at the cost of a fragmented
  installed surface: every installed header is a public contract, an install
  artifact, a compile-time dependency and a review/ABI obligation;
- current gates only *pin* the count at 577 (`quality/build-budget.tsv` has no
  target/date). There is no rule that a change adding a public header must pay
  for it by removing/merging one, so surface growth is one ADR away;
- the public surface also carries avoidable JSON cost: 8 direct parser carriers
  (10/577 public headers reach `nlohmann/json.hpp`, 1.7 %), including the
  compile-only PCH prelude `core/pch.hpp` and two runtime JSON companion
  headers;
- the lowest architecture criterion is **Публичная поверхность и ceilings
  (9.8)**; reducing the installed surface is the single highest-leverage,
  long-lived improvement because it improves compiled surface, install size,
  API stability, header closure and review cost simultaneously.

This change **compresses the installed public surface from 577 to 500 headers**
(exactly 77 removals, no new public headers), moves the PCH prelude out of the
installed tree, consolidates helper/umbrella/frozen-value headers into owning
existing headers, and turns the shrink-only budget into a permanent
**net-zero-or-smaller** policy. It is **BREAKING at source level for include
paths only** (no symbols, layouts, namespaces or runtime behavior change); no
tagged release exposed these paths, so no compatibility shims are added (rule
8.1). An explicit ADR 0122 narrows the file-per-entity rule for cohesive small
frozen value/vocabulary records so the reduction cannot be undone by the old
layout default.

Baseline on clean `HEAD 4e0c4b61`: 19 modules, 630 headers (577 public + 53
detail), 274 `source_cpp`, 23 CLI tools, 239 capabilities, 1 886 requirements,
5 736 scenarios, 120 ADRs, 412 archived changes; scenario map 2 898 / 5 736 =
50.52 % (70 gates + 239 floors); 13 platform contracts; 28 JSON schemas
(24 config), 62 valid / 114 invalid examples, `migration_candidates=0`;
config-api `# config_api 3` with 72 types/258 rows/23 pinned headers; 6
`public-surface.tsv` rows; 49 sampled header-cost headers; JSON-free list 241
headers.

## What Changes

- **Compress 77 public headers into existing owners (577 → 500 public, 630 →
  553 total, 53 detail unchanged).** Remove/consolidate exactly the ADR 0122
  inventory:
  - **Compatibility umbrellas/shims/aliases (6):** remove
    `app/policies/policies.hpp`, `exec/process/executable_digest.hpp`,
    `exec/instance/instance_lifecycle.hpp`, `exec/suite/app_suite.hpp`,
    `metrics/concurrency_policy.hpp` and `tracing/span_enums.hpp`; update
    callers to the concrete entity headers or `core/integrity/sha256.hpp` /
    `core/concurrency_policy.hpp`. `metrics::ConcurrencyPolicy` and its helpers
    remain re-exported by `metrics/policy_enums.hpp` as required by
    `metrics/policy-enums`.
  - **PCH prelude demotion (1):** move `include/nexigen/core/pch.hpp` to
    `src/core/pch.hpp`, update `cmake/Pch.cmake`, `src/core/CMakeLists.txt`
    and the configure-baseline fixtures; unchanged prelude content and
    per-target PCH behavior; removed from install surface.
  - **Free-function/utility/constant consolidation (part of the 77):** merge
    decoder/naming/schema/path/validation/JSON glue helpers into the existing
    public header of the entity they serve (e.g., canopen decoders into
    `decode/canopen_decoder.hpp`, channel validation/service names into
    `can_channel_config.hpp`, CAN schema helpers into `can_transport.hpp`,
    `lap_snapshot` into `stopwatch_state.hpp`, runtime affinity into
    `thread_management.hpp`, runtime JSON companions into
    `thread_management_json.hpp`, `sync_payload_schema` into `sync_payload.hpp`).
  - **Small frozen value/vocabulary record grouping (part of the 77):** under
    the ADR 0122 exception, move small aggregates/enums without independent
    lifecycle into their owning existing header (e.g., canopen EDS/PDO/COB-ID
    records into `eds_parser.hpp`/`eds_dictionary.hpp`/`cob_id_router.hpp`/
    `pdo_decode_result.hpp`, `empty_payload`/event options/time into
    `event_producer.hpp`/`event.hpp`/`event_header.hpp`, `VideoSubscription`/
    `VideoDrainStats` into `video_drain.hpp`, `SegmentInfo` into
    `session_manifest.hpp`, `SecurityEvent` schema helper into
    `security_event.hpp`). No behavior-bearing class and no config-api-pinned
    header is merged.
  - **Concept header grouping (part of the 77):** group core/chrono/com/logging
    concept declarations into one existing concepts header per module
    (`core/concepts/logger_concept.hpp`, `chrono/concepts/provider_concept.hpp`,
    `com/concepts/message_concept.hpp`, `logging/concepts/logger_concept.hpp`);
    concept names/constraints stay identical.
- **Exact per-module result:** app 27→25, canopen 53→32, chrono 50→45,
  com 75→67, core 38→30, contracts 23→23, diagnostics 5→4, exec 50→41,
  hub 14→13, hw 18→13, logging 37→34, metrics 44→43, phm 28→27,
  recorder 28→24, runtime 10→7, sm 15→15, synchro 22→19, tracing 29→28,
  wire 11→10. No public header is added; no module/target/CLI/`source_cpp`
  changes; existing `FileSet HEADERS` ownership is updated per module.
- **File-per-entity policy clarified (ADR 0122).** Keep one header per
  behavior-bearing class/entity and per config-api type; permit cohesive small
  frozen value/vocabulary records and concepts to live in their owning existing
  header; record the 77-header inventory and destinations in ADR 0122. Update
  `openspec/config.yaml`, `docs/agents/architecture-rules.md` (rule 7.4/7.8
  and layout note), AGENTS.md and `docs/agents/quality-gates.md`.
- **Net-shrink budget and long-term rule.** Lower `quality/build-budget.tsv`
  ceilings to the measured values in the same change: `public_headers`
  577→**500**, `header_ratio` 1.136→**0.984** (500/508), `json_reach_share`
  1.7 % (10/577)→**1.4 %** (7/500), `json_direct_carriers` 8→**6**,
  `header_closure_over_50` stays ≤2 (lowered to measured value if it drops),
  with targets tightened to the measured values and ADR 0122 naming every
  metric. Prune the 21 removed headers plus now-parser-carrying
  `runtime/thread_management_json.hpp` from `cmake/json-free-headers.txt`
  (241→219). `cmake/public-surface.tsv` stays at its six unchanged rows;
  config-api stays `# config_api 3` with 72 types/23 pinned headers (none
  removed); 28 JSON schemas, 13 platform contracts, all runtime formats,
  defaults, diagnostics and golden examples stay unchanged.
- **Migrate all in-repo users and metadata.** Update includes in
  `include/`, `src/`, `tests/`, `tools/`, `examples/`; update CMake
  `FILE_SET HEADERS` lists; update configure-baseline fixtures (PCH path),
  `tests/recorder/recorder_telemetry_test.cpp` bridge allowlist,
  `tests/quality/config_api_gate_test.py` (public count 577→500),
  `tests/quality/json_contract_generated_gate_test.py` (facts 577/630→500/553),
  spec-consistency authorities and all docs/specs/namespace references.
- **New capability/traceability/docs/verification:**
  `quality/public-surface-compression` (5 requirements, 20 scenarios), risk
  row `standard` floor 100.0, ADR 0122, updates to `quality/public-surface` and
  `app/compile-surface` specs (via MODIFIED deltas), architecture-rules,
  AGENTS, quality-gates, config-api/layout docs, CHANGELOG, GLOSSARY/RUS,
  architecture facts/module tables/Mermaid check, project overview/brief/README,
  Russian overview doc and amendments. Final wave includes sequential CI tier,
  both coverage tiers and the canonical eight-cell
  `scripts/run-test-matrix.sh -j 64`.

## Capabilities

### New Capabilities

- `quality/public-surface-compression`: installed surface compression to 500
  headers, exact 77-header inventory and category policy, PCH demotion and
  JSON/budget/metric sync, behavior/CMake/config/schema contract preservation,
  net-shrink guardrail and final traceability/verification (5 requirements,
  20 scenarios).

### Modified Capabilities

- `quality/public-surface`: reviewed ratio/count authority moves to 500
  headers (at least 77 removals/consolidations) with the shrink-only ceilings
  lowered in the same change.
- `app/compile-surface`: policy declaration surface no longer includes the
  removed `policies.hpp` umbrella; the public-header ceiling in the built-in
  policy scenario moves to 500 and JSON/closure authorities to 6/2.

## Impact

- **Performance/latency/memory:** zero runtime/hot-path behavior change;
  declarations move verbatim and no new allocation, lock, indirection or
  format change is introduced. Compile/install surface shrinks (fewer installed
  headers and direct JSON carriers); PCH prelude content is byte-identical and
  still applied per target privately.
- **Public API (BREAKING, source-level include paths):** 77 headers removed
  with no shims/aliases; consumers include the owning header instead. All
  namespaces, symbol signatures, sizes/alignment, `to_string`, `std::format`
  and JSON output stay identical. `metrics::ConcurrencyPolicy` remains
  re-exported by `metrics/policy_enums.hpp`. The 23 config-api headers, 6
  `public-surface.tsv` rows and 49 header-cost sampled headers are untouched.
- **Code/tooling:** existing module headers and `.cpp` units (including
  compiled definitions in `src/` kept intact so `source_cpp` stays 274),
  module `CMakeLists.txt` header lists, configure-baseline fixtures,
  `quality/build-budget.tsv`, `cmake/json-free-headers.txt`,
  `cmake/public-surface.tsv` (unchanged), gate tests, recorder bridge test,
  packaging/install-surface tests, examples/tests/tools includes. No new
  public header/module/target/CLI/`source_cpp`.
- **Specs/docs/records:** new capability spec, MODIFIED deltas for
  `quality/public-surface` and `app/compile-surface`, ADR 0122, 7 agents docs
  where counts/layout appear, architecture-rules/AGENTS/quality-gates,
  architecture/project brief/overview/README/CHANGELOG/glossaries, facts and
  archived-change amendments.
- **Gates:** `openspec validate compress-public-surface --strict`;
  `check_build_budget --root .` (500/0.984/1.4 %/6/≤2);
  `check_public_surface --root .` (500 public, 6 listed); `check_json_free`
  (219 listed); `check_header_closure`, `check_header_size`,
  `check_configure_baseline`, `check_layering`, `check_detail_privacy`,
  `check_config_api`, `check_json_schema_*`, `check_contract_compatibility`,
  `spec_consistency_test`, install-surface/packaging smoke, targeted suites,
  quality gates, sequential CI tier, both coverage tiers and the canonical
  full eight-cell `scripts/run-test-matrix.sh -j 64`.
- **Expected facts after archive:** modules 19; headers total **630 → 553**;
  headers public **577 → 500**; headers detail 53; `source_cpp` 274; CLI 23;
  capabilities **239 → 240**; requirements **1 886 → 1 891**; scenarios
  **5 736 → 5 756**; ADRs **120 → 121**; archived changes **412 → 413**;
  contracts 13; schemas 28.
