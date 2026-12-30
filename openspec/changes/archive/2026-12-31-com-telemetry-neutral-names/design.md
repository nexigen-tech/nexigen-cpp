# Design

## Context

See `proposal.md` – Why. ADR 0136 already moved all transport access behind
`nexigen::com` and the private backend SPI; the remaining active leak is
telemetry vocabulary inherited from the pre-seam API (`Iceoryx2*` types,
`iceoryx2*` headers, `sinks.iceoryx2`, schema metadata, active specs/docs).
The repository is pre-release and already has clean-break conversion patterns
(`rename-runner-to-exec`, ADR 0120 retirement without shims), but its external
contract gates impose hard constraints:

- `cmake/check_json_schema_compatibility.py` / `json_schema_engine.py` reject
  removal of any row from `quality/json-schemas.tsv`; breaking in-place schema
  changes require a higher version and a new accepted ADR;
- OpenSpec spec-driven deltas require the exact existing capability path and
  keep existing scenario titles inside `MODIFIED` requirements; capability
  destination paths and scenario title renames are therefore mechanical
  post-archive relocations, not delta operations;
- `quality/config-api.tsv` and `cmake/check_config_api.py` pin public
  construction type names and owning header paths;
- `public_headers` is at its 480 ceiling, so rename-in-place is allowed while
  adding alias/shim headers is not.

## Goals / Non-Goals

**Goals:**

- Make every active public telemetry name and user-facing settings key
  backend-neutral `Com*`/`sinks.com` while keeping the iceoryx2 backend identity
  and all wire/service contracts unchanged.
- Keep the public header surface net-zero: rename existing headers and remove
  old names with no compatibility aliases or shim headers.
- Make `sinks.iceoryx2` failure loud and actionable during settings loading.
- Update active telemetry specs/traceability/docs/examples/tools/tests and
  registries in lockstep, with historical ADRs/archives untouched.

**Non-Goals:**

- No alternate/custom transport backend and no change to the private COM
  backend SPI.
- No renaming of `src/com/backend/iceoryx2/`, `NEXIGEN_COM_BACKEND=iceoryx2`,
  packaging dependency, `IOX2_TYPE_NAME`, `wire_type_name`, raw-iox2 tests or
  backend-specific `com/transport-backend`/raw-transport specs.
- No generic cleanup of every iceoryx2 mention in unrelated platform specs
  (PHM, CAN, application-state, etc.) and no rewriting of archived changes or
  historical ADRs.
- No renaming of the three frozen sink-config schema IDs (see D3) and no
  generator redesign to decouple private validator identifiers from schema IDs.
- No new runtime dependency, capability or behavioral change on producer,
  worker, transport or timer paths.

## Decisions

### D1 — Vocabulary and exact public rename map

Use `Com*`, matching the stable abstraction boundary `nexigen::com` and the
existing `File*`/`Console*` naming symmetry. Avoid `PubSub*` (names a mechanism)
and `SharedMemory*`/`ZeroCopy*` (couple names to the current implementation).

| Current | New |
|---|---|
| `Iceoryx2Logger<...>` | `ComLogger<...>` |
| `ValidatedIceoryx2LoggerConfig` | `ValidatedComLoggerConfig` |
| `make_validated_iceoryx2_logger_config`, `check_iceoryx2_capacity`, `iceoryx2_initial_level`, `iceoryx2_poll_interval_us`, `iceoryx2_spam_protection`, `iceoryx2_throttle` | `make_validated_com_logger_config`, `check_com_capacity`, `com_initial_level`, `com_poll_interval_us`, `com_spam_protection`, `com_throttle` |
| `detail::Iceoryx2Sink` | `detail::ComSink` |
| `Iceoryx2SinkSettings` / `Settings::Sinks::iceoryx2()` / `with_iceoryx2` | `ComSinkSettings` / `com()` / `with_com` |
| `Iceoryx2MetricSink`, `ValidatedIceoryx2MetricSinkConfig`, `Iceoryx2MetricSinkSettings` | `ComMetricSink`, `ValidatedComMetricSinkConfig`, `ComMetricSinkSettings` |
| `Iceoryx2TraceSink`, `ValidatedIceoryx2TraceSinkConfig`, `Iceoryx2TraceSinkSettings` | `ComTraceSink`, `ValidatedComTraceSinkConfig`, `ComTraceSinkSettings` |
| `Iceoryx2Policy`, `BuiltInIceoryx2Policy`, `iceoryx2_shared_node()` | `ComPolicy`, `BuiltInComPolicy`, `com_shared_node()` |
| `logging/iceoryx2_logger.hpp`, `iceoryx2_sink*.hpp`, `metrics/iceoryx2_metric_sink*.hpp`, `tracing/iceoryx2_trace_sink*.hpp`, `app/policies/iceoryx2_policy.hpp`, `app/detail/iceoryx2_policy_impl.hpp` | `logging/com_logger.hpp`, `com_sink*.hpp`, `metrics/com_metric_sink*.hpp`, `tracing/com_trace_sink*.hpp`, `app/policies/com_policy.hpp`, `app/detail/com_policy_impl.hpp` |
| `src/**/iceoryx2_logger_config.cpp` and sibling telemetry units | `src/**/com_logger_config.cpp` and sibling `com*` units |

Diagnostic strings, `std::formatter` text and policy/sink JSON diagnostics
derive from the new type names. Wire frames, service names, layout and
`wire_type_name` remain unchanged.

### D2 — Clean break for C++ with no aliases

Remove old symbols/headers outright; no `using` aliases and no forwarding
headers. Rationale: (a) the goal is to remove old names from the active public
surface, (b) an alias header per retired entity would grow `public_headers`
past 480 and violates one-header-per-entity, (c) repository precedent retires
raw config APIs and public surfaces without shims. All in-repo callers,
compile-surface probes, packaging checks and docs move in the same change.
Alternative rejected: a compatibility alias window adds public surface and
keeps the old vocabulary alive without a backend requirement.

### D3 — Settings key v2 with frozen sink-config schema IDs

- `logging-config`, `metrics-config`, `tracing-config` are external settings
  schemas: rename `sinks.iceoryx2` -> `sinks.com`, bump `$id`-adjacent
  `x-nexigen-schema`/catalog versions from `1` to `2`, add ADR 0139 naming each
  schema plus `json-schema-contracts`, and regenerate descriptors, profiles,
  field coverage, examples, parity fixtures and conformance probes.
- The three sink-config schema IDs (`iceoryx2-logger-config`,
  `iceoryx2-metric-sink-config`, `iceoryx2-trace-sink-config`) stay frozen in
  `quality/json-schemas.tsv` and schema/example paths because catalog row
  removal is hard-failed by `compare_baseline`. Their title/description become
  neutral; generator-derived private validator identifiers stay tied to the
  frozen IDs. Approved exception: contract ID identity wins over cosmetic
  cleanup here, like `IOX2_TYPE_NAME` wire identity. Alternative rejected:
  adding `com-*` alias schemas creates two permanent dialects; changing the
  platform-contract gate policy is a separate governance change.
- Settings loaders explicitly treat `sinks.iceoryx2` as retired: values are
  not read/applied, a diagnostic names `sinks.com`, loading returns failure
  while applying other valid fields, and `sinks.com` wins when both keys are
  present. This mirrors `retire-legacy-sink-aliases` and prevents silent
  fallback to defaults under lenient `additionalProperties: true` schemas.
  Serializers, generated suite profile defaults in
  `src/exec/instance/instance_lifecycle.cpp` and active examples emit only
  `sinks.com`.

### D4 — Active spec/traceability migration order

Spec deltas target existing capability paths because OpenSpec forbids moving or
renaming capabilities in delta files and requires existing scenario titles in
`MODIFIED` blocks. Requirement headings are renamed with `RENAMED Requirements`
+ `MODIFIED Requirements`; requirement bodies/scenario bodies use `Com*` and
`sinks.com`; three settings capabilities gain one `ADDED` retired-key
requirement (3 scenarios each). After implementation and `openspec archive`
applies those deltas:

1. mechanically move `openspec/specs/logging/iceoryx2-logger` ->
   `logging/com-logger`, `metrics/iceoryx2-metric-sink` ->
   `metrics/com-metric-sink`, `tracing/iceoryx2-trace-sink` ->
   `tracing/com-trace-sink`;
2. rename remaining telemetry scenario titles containing `Iceoryx2`/`iceoryx2`
   (and the semantic config-api scenario titles) to COM wording and update the
   matching `@scenario` annotations;
3. regenerate `quality/scenario-map.tsv`, update `quality/traceability.tsv`,
   risk rows and facts.

Backend-specific mentions (e.g. `com/transport-backend`) and archived history
stay byte-identical. Pure Purpose edits for the existing/renamed capabilities
are applied to the active spec files during the post-archive move.

### D5 — Telemetry-only semantic boundary

Apply textual replacements semantically to telemetry capabilities and docs;
never run a blind global `iceoryx2` -> `COM` sweep. In particular protect
`<iox2/iceoryx2.hpp>`, `src/com/backend/`, `NEXIGEN_COM_BACKEND=iceoryx2`, the
packaging dependency, `IOX2_TYPE_NAME`, raw-iox2 interop tests/specs and
historical ADRs/archives. `docs/agents` config-api docs, active articles,
architecture Mermaid diagrams, Russian copies, examples/tools/tests and quality
registries move with the API.

### D6 — Concurrency, memory layout and performance

No concurrent/atomic component is changed: no new `alignas(64)`, cache-line
cell, per-thread shard sizing or `std::memory_order` choice is introduced.
Producer/worker/transport code and frame layouts stay byte-identical. The only
new runtime work is one cold-path retired-key lookup in settings parsing
(before existing field parsing) and string-constant renames in diagnostics;
expected hot-path cost is 0 ns and 0 bytes allocated. Header rename keeps the
480 public-header count and existing closure budgets unchanged; header-cost
sample paths are updated and evidence refreshed under ADR 0137 rules without
changing timing thresholds.

### D7 — Derived registries and evidence in lockstep

Update `quality/config-api.tsv` and `cmake/check_config_api.py` `MODULE_RULES`
(required validated type names plus tests), header closure budgets, header-cost
sample/evidence, definitions-support table, JSON-free header lists, tidy
baseline, install/export lists, package links/probes and SBOM regeneration.
Keep old removed raw-config header prohibition (`logging/iceoryx2_logger_config.hpp`)
in the config-api gate; it remains forbidden even though active telemetry
headers are now `com*`. Update `quality/json-schemas.tsv` only by version bump
for the three settings schemas and description/title edits for the frozen ones.

## Risks / Trade-offs

- [Downstream source break for C++ users and configs] -> pre-release clean cut;
  document migration map in ADR 0139/CHANGELOG and keep compile diagnostics
  direct; retired JSON key produces an actionable failure rather than silent
  default fallback.
- [Frozen schema IDs and generator-derived private identifiers still contain
  `iceoryx2`] -> accepted and documented in ADR as external contract identity;
  revisit only via an explicit schema-ID rename policy change.
- [Broad rename accidentally rewrites backend identity or raw include paths]
  -> semantic allowlist/protect list (D5), targeted grep audit outside
  archived/history and backend-specific files, and a check that
  `src/com/backend`, backend selector, packaging and wire tokens are unchanged.
- [Scenario/capability rename after archive breaks traceability or facts] -> do
  it as an ordered post-archive task, regenerate scenario-map/traceability/risk
  and run traceability/spec-consistency/doc/facts gates; keep requirement and
  scenario counts otherwise stable (+3 requirements, +9 scenarios only).
- [Header-cost/release-bar evidence becomes stale after header path rename] ->
  update `cmake/header-cost-sample.txt`/`quality/header-cost.tsv`, rerun header
  measurement and `release_bar.py`; calibration test compares sample count and
  exact ordered paths without asserting timings.
- [Many spec deltas drift from actual code names] -> generate from current
  spec blocks with review; run `openspec validate --strict` after capture and
  after archive relocation; spec consistency and traceability gates must pass.

## Migration Plan

1. Add ADR 0139 and rename public C++ types/headers/source units/callers/tests
   with clean break; update registries and compile/package probes.
2. Migrate settings key to `sinks.com`, add retired-key diagnostics, bump
   settings schema versions to 2, regenerate descriptors/examples/profiles/
   coverage/conformance artifacts; keep sink-config IDs frozen.
3. Update active telemetry docs/glossary/architecture/articles/examples/tools
   and gates; archive the OpenSpec change; then mechanically relocate the
   three capability directories, rename remaining telemetry scenario titles,
   update traceability/risk/scenario maps/facts and refresh evidence.
4. Verify fast loop targeting logging/metrics/tracing/app/exec/tools plus
   static gates first, then full quality gates, both coverage tiers and the
   sequential eight-cell matrix with `-j 64`.

Rollback: the change adds no persistent data or wire-format migration. Revert
the code/config/spec commits together to restore the old names and
`sinks.iceoryx2` dialect; users migrating configs move the single `sinks`
subsection key back. No runtime state or backend selection change requires a
data rollback.

## Open Questions

None — vocabulary, compatibility mode, active spec scope and schema-ID handling
were resolved before capture.
