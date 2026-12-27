# Tasks

BREAKING removal of raw construction config DTOs/compatibility overloads,
nested builders/validated JSON/settings factories, guardrail v2, caller/test/
docs migration, traceability and final verification: no runtime output/format/
behavior/hot-path change, no new public header/module/target/CLI/`source_cpp`,
no JSON schema/platform-contract semantic change, no threshold/floor lowering.
Prior ADR 0112-0119 compatibility APIs are the deprecation window recorded by
ADR 0120. This is the final wave and alone runs the full eight-cell
`scripts/run-test-matrix.sh -j 64`. Heavy builds/tests/coverage sequentially
with `-j 64`. Do not touch unrelated dirty files.

## 0. Baseline and inventory

- [x] 0.1 Confirm clean baseline at `HEAD f610937a`: 19 modules, 630 headers
  (577 public + 53 detail), 274 `source_cpp`, 23 CLI, 237 capabilities,
  1 876 requirements, 5 696 scenarios, 118 ADRs, 410 archived changes; scenario
  map 2 858/5 696=50.18 %; 13 contracts; 28 schemas (24 config); config-api v1
  35 types/116 raw members/15 validated types/6 modules/17 headers. Confirm
  facts match `expected-facts.tsv` `before`.
- [x] 0.2 Inventory every raw construction type/overload/parser/wrapper and
  all in-repo references (`FileLoggerConfig`, `ConsoleLoggerConfig`,
  `Iceoryx2LoggerConfig`, `LogDaemonConfig`, `MetricProviderConfig`,
  `MetricDaemonConfig`, `Iceoryx2MetricSinkConfig`, `TracerProviderConfig`,
  `TraceDaemonConfig`, `Iceoryx2TraceSinkConfig`, `ProviderConfig`,
  `TimeBaseDaemonConfig`, `TelemetrySpoolConfig`, raw supervision resolution/
  `apply_to`/`config_error`/raw JSON parse) and loader-DTO exception map.

## 1. Builders, validated JSON/settings factories and raw removal

- [x] 1.1 Add nested `Builder`s to every validated config/settings type in
  existing headers (private staging fields/defaults matching old raw DTOs,
  fluent setters, `build() -> core::Result<Validated...>` using existing private
  validation units/factories with same tokens/precedence); validated types keep
  private storage/read-only accessors/to_string; no new public headers.
- [x] 1.2 Move JSON APIs to validated types: `to_json` on validated configs and
  static validated `from_json`/parse factories preserving current dialects,
  legacy placement keys (`background_cpus`, `bg_cpu_affinity`, `core_mask`),
  atomic rejection and generated-schema validation; move any raw staging DTOs
  to private `src/<module>/` headers (no `source_cpp` growth). Replace raw
  settings `apply_to` with `make_validated_*_config(const Settings&)`/validated
  loaders preserving mapping/diagnostics/redaction.
- [x] 1.3 Remove raw top-level configs/overloads/parsers/wrappers across
  logging/metrics/tracing/chrono/com: delete raw structs/typedefs from public
  headers, raw `initialize`/constructor/`open` overloads, `config_error`/raw
  `validate` wrappers, raw daemon/provider parser outputs; remove raw
  `resolve_supervision_channels(const SupervisionSettings&)` overload; retain
  documented loader result DTOs and `suite_telemetry_profile` best-effort
  exception; no shims/aliases.
- [x] 1.4 Migrate all in-repo callers/tools/examples/tests to builders,
  validated JSON and validated factories/settings mapping; update bridge,
  sinks, execution_manager, app policies, chronod/phmd/sm, logd, observe,
  benchmarks/tests. Verify no removed raw names/overloads remain via
  grep/gate; add builder/default/error-token/immutability equivalence tests.

## 2. Guardrail v2 and schema/behavior preservation

- [x] 2.1 Bump `quality/config-api.tsv` to `# config_api 2`: remove raw
  top-level config rows; register validated types (`member=-`, role
  `validated-config`), nested builder methods (`role=builder-setter`/`builder-build`),
  retained policy-option types and loader-DTO rows (`loader-dto`); ADR 0120.
- [x] 2.2 Extend `cmake/check_config_api.py` to extract public builder methods
  for qualified nested `Outer::Builder` types, validate validated immutability/
  factories/builders, reject removed raw config type declarations/raw
  overloads/shims and unexpected public fields, update per-module rules and
  fixture tests; report modules/types/validated/builders/raw counts.
- [x] 2.3 Keep JSON schema contracts unchanged: update conformance/parity/
  field-coverage tests to validated JSON APIs while schema files/examples/
  keys/bounds stay unchanged; verify `check_json_schema_compatibility --report`
  (28 schemas, config 24, `migration_candidates=0`), generated/field-coverage/
  enforcement gates and platform contracts 13.
- [x] 2.4 Preserve runtime behavior/contracts: run logging/metrics/tracing/
  chrono/com/app tests proving outputs, rotation/retention/placement/replay/
  degraded paths, defaults, diagnostics and hot-path invariants unchanged; no
  public header count/ratio/`source_cpp`/CLI/module change.

## 3. Capability, ADR/docs and final closeout

- [x] 3.1 Add traceability/risk rows `quality/config-api-retirement`
  (`standard`, floor 100.0, 20/20 bound) and annotations for all 20 scenarios;
  verify `openspec validate retire-raw-config-api --strict` and
  `openspec validate --specs --strict`.
- [x] 3.2 Add ADR 0120 (`0120-retire-raw-config-api.md`) recording BREAKING
  removal, prior ADR 0112-0119 deprecation window, builder/JSON/settings
  migration, loader-DTO exception, rejected alternatives and verification;
  update docs/agents/config-api.md and all validated-config docs, app/metrics/
  logging/tracing/chrono/com specs/docs, rule 7.9/8.4, AGENTS, quality-gates,
  architecture, glossaries, CHANGELOG, facts/overview/Russian doc/amendments.
- [x] 3.3 Archive closeout: archive change, regenerate scenario map/floors
  (5 716 scenarios; 70 gates; risk floors for all 238 capabilities), refresh
  facts twice; verify modules 19, headers 630 (577+53), source_cpp 274, CLI 23,
  capabilities 238, requirements 1 881, scenarios 5 716, ADRs 119, archived
  411; amend predecessors and verify facts.
- [x] 3.4 Final sequential verification (only this wave runs full matrix):
  openspec strict/specs/archived validations; `check_config_api --report`
  (v2); JSON schema compatibility/generated/field-coverage/enforcement gates;
  logging/metrics/tracing/chrono/com/app/bridge/tools/examples tests; quality
  gates; `scripts/validate.sh --tier ci --j 64`; both coverage tiers `-j 64`;
  canonical full eight-cell `scripts/run-test-matrix.sh -j 64`; temp-copy
  negative tests (raw config type/overload/shim reintroduced, builder method
  drift, validated public field, raw supervision overload, schema/legacy key
  drift, loader-DTO exception broken) fail closed; all cells/steps PASS with
  zero failures and only existing named skips; no generated logs committed;
  clean `git status`.

Post-archive fact refresh: see `amendment.md` for the refresh.
