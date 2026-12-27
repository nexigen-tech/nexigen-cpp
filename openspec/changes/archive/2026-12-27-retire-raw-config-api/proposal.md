# Proposal

## Why

The validated-config series (ADR 0112–0119) introduced immutable
`Validated*Config` values and factories across logging, metrics, tracing,
chrono, com spool, and app/supervision, but every wave deliberately kept the old
mutable raw config DTOs and raw compatibility overloads:

- `quality/config-api.tsv` currently pins **116 raw members** across 35 types
  and 15 validated types; public headers still expose raw `*Config` structs and
  raw `initialize`/ctor/open/`apply_to`/`config_error`/parser/supervision
  resolution overloads;
- application/tool/test code still has two construction paths (raw vs
  validated), keeping the public API permanently wider and making it possible
  to bypass validated construction in new code;
- JSON parse/serialize APIs and settings loaders are tied to raw DTO types,
  so external JSON contracts and internal construction types remain coupled.

This change **retires the raw construction config API** and completes the
parse-don't-validate architecture. It is **BREAKING (source API)**: prior
ADR 0112–0119 compatibility APIs have served as the transitional deprecation
window; ADR 0120 records that window, the migration to builders/validated JSON,
and the removal with no compatibility shims (consistent with the public-surface
wave policy). Existing JSON dialects, best-effort settings-loader DTOs and
runtime behavior stay unchanged.

Baseline on clean `HEAD f610937a` (after the six validated-config waves): 19
modules, 630 headers (577 public + 53 detail), 274 `source_cpp`, 23 CLI tools,
237 capabilities, 1 876 requirements, 5 696 scenarios, 118 ADRs, 410 archived
changes; scenario map 2 858 / 5 696 = 50.18 % (70 gates + 237 floors); 13
platform contracts; 28 JSON schemas (24 config); 15 validated config types and
116 raw members in `quality/config-api.tsv`.

## What Changes

- **Remove raw top-level construction configs and raw overloads.** Delete from
  public headers the raw construction DTOs for logging (`FileLoggerConfig`,
  `ConsoleLoggerConfig`, `Iceoryx2LoggerConfig`, `LogDaemonConfig`), metrics
  (`MetricProviderConfig`, `MetricDaemonConfig`, `Iceoryx2MetricSinkConfig`),
  tracing (`TracerProviderConfig`, `TraceDaemonConfig`,
  `Iceoryx2TraceSinkConfig`), chrono (`ProviderConfig`,
  `TimeBaseDaemonConfig`), com (`TelemetrySpoolConfig`) and raw
  `SupervisionSettings` resolution path; remove raw `initialize`/constructor/
  `open`/`resolve_supervision_channels` overloads, `apply_to(Settings,
  RawConfig&)` functions, `config_error`/raw `validate()` compatibility
  wrappers, raw daemon/provider public parser outputs and raw copies in public
  headers. No shim/alias headers.
- **Add nested `Builder` APIs in existing headers.** Every validated config
  gains a nested `Builder` (`Validated*Config::Builder`) with private fields,
  fluent setters for its fields/policies, defaults matching current raw DTOs,
  and `build() -> core::Result<Validated...>` using the existing single private
  validation units; no new public headers/header count growth.
- **Move JSON/settings construction onto validated APIs.** Validated types gain
  JSON serialization (`to_json`) and static `from_json`/parse factories
  preserving registered JSON dialects, legacy placement keys and atomic
  rejection; settings mapping/factories produce validated configs directly
  (`make_validated_*_config(const Settings&)`/validated loaders); public raw
  parsers removed. `json-schema` catalog/examples/coverage stay 28 schemas/
  24 config schemas and generated validators continue as structural contracts.
- **Preserve documented loader-DTO exception.** `logging::Settings`,
  `metrics::Settings`, `tracing::Settings`, `chrono::Settings`, `app::Settings`
  and `SupervisionSettings` remain best-effort loader result DTOs with
  `loaded`/diagnostics/partial semantics and `suite_telemetry_profile`'s
  documented exception; they are explicitly marked `loader-dto` in the
  registry and excluded from construction API.
- **Migrate all in-repo callers:** application/settings_bootstrap/TelemetryCore,
  app policies, execution_manager, logging/metrics/tracing/chrono/com tools and
  sinks, examples and tests move to builders/validated JSON/settings factories;
  no raw compatibility path remains.
- **Config API guardrail v2:** bump `quality/config-api.tsv` to
  `# config_api 2` with validated-type rows, nested builder public method rows
  (`role=builder-setter`/`builder-build`, ADR 0120), retained policy-option and
  loader-DTO rows; remove raw top-level config rows. Extend
  `cmake/check_config_api.py` to extract public builder methods, enforce
  validated immutability and reject raw config types/overloads/shims or extra
  public fields; update fixtures.
- **Capability/traceability/docs:** new `quality/config-api-retirement` (5
  requirements, 20 scenarios), traceability/risk row (`standard`, floor 100.0),
  ADR 0120, updates to config-api/validated docs/architecture-rules/AGENTS/
  specs/glossaries/CHANGELOG, facts/overview/Russian doc/amendments; final wave
  runs `scripts/run-test-matrix.sh -j 64` once.
- **No runtime/external contract change:** runtime outputs, formats, defaults,
  error codes/diagnostics, hot paths, 28 JSON schemas, 13 platform contracts,
  public header count (577/630), `source_cpp` 274, CLI 23 and modules 19 stay
  unchanged.

## Capabilities

### New Capabilities

- `quality/config-api-retirement`: removal of raw construction config types and
  compatibility overloads, nested builders and validated JSON/settings
  factories, guardrail v2 builder/raw-rejection policy, loader-DTO exception,
  migration and final verification (5 requirements, 20 scenarios).

### Modified Capabilities

_None in the new-capability delta; affected config/logging/metrics/tracing/
chrono/com/app specs are updated in place for builder/validated-only
construction as recorded in ADR 0120._

## Impact

- **Performance/latency/memory:** cold construction/parsing only; builders and
  validated JSON allocate cold-path only; no hot-path/runtime behavior change.
- **Public API (BREAKING, source-level):** raw `*Config` types and raw
  construction overloads removed with no shim; nested builders/validated JSON
  replace them; policy option types and loader result DTOs remain; public header
  count/ceilings unchanged (577/630).
- **Code/tooling:** existing logger/metrics/tracing/chrono/com/app headers and
  config `.cpp`/validation units, tools/sinks/bridge/chronod/logd, app/
  settings_bootstrap/TelemetryCore/policies, examples/tests;
  `quality/config-api.tsv` v2, `cmake/check_config_api.py`, fixture tests,
  traceability/risk rows, scenario map/floors. No new public header/target/
  CLI/`source_cpp`.
- **Specs/docs/records:** new `quality/config-api-retirement` spec; ADR 0120;
  updates to all validated-config docs, architecture-rules/AGENTS,
  quality-gates/architecture/glossaries/CHANGELOG, generated facts/overview/
  Russian doc/amendments.
- **Gates:** `openspec validate retire-raw-config-api --strict`;
  `check_config_api --report` (v2); JSON schema compatibility/generated/field-
  coverage/enforcement gates; logging/metrics/tracing/chrono/com/app tests;
  quality gates; sequential CI tier; both coverage tiers; **final full
  eight-cell `scripts/run-test-matrix.sh -j 64`**.
- **Expected facts after archive:** modules 19; headers 630 (577 public + 53
  detail); `source_cpp` 274; CLI 23; capabilities **237 -> 238**; requirements
  **1 876 -> 1 881**; scenarios **5 696 -> 5 716**; ADRs **118 -> 119**;
  archived changes **410 -> 411**; contracts 13; schemas 28.

Post-archive fact refresh: see `amendment.md` for the refresh.
