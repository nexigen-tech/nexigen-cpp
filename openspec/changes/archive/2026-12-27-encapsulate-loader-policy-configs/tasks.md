# Tasks

Immutable policy/loader result types, private best-effort staging, module-owned
mutation/override APIs, guardrail v3, migration of callers/tests/docs/
traceability and final verification: no runtime output/format/behavior/hot-path
change, no JSON schema/platform-contract change, no new public header/module/
target/CLI/`source_cpp`, no threshold/floor lowering. This is the final wave and
alone runs the full eight-cell `scripts/run-test-matrix.sh -j 64`. Heavy
builds/tests/coverage sequentially with `-j 64`. Do not touch unrelated dirty
files.

## 0. Baseline and inventory

- [x] 0.1 Confirm clean baseline at `HEAD c2d7fa07`: 19 modules, 630 headers
  (577 public + 53 detail), 274 `source_cpp`, 23 CLI, 238 capabilities,
  1 881 requirements, 5 716 scenarios, 119 ADRs, 411 archived changes; scenario
  map 2 878/5 716=50.35 %; 13 contracts; 28 schemas (24 config); config-api v2
  51 types/216 members/0 raw/15 validated/15 builders/7 policy types/6 loader
  types (14 loader type records)/23 headers. Confirm facts match
  `expected-facts.tsv` `before`.
- [x] 0.2 Inventory all public mutable fields/setters/references of 7 policy
  types and 14 loader type records across include/src/tools/examples/tests;
  locate all best-effort loader merge routines, CLI/startup/execution_manager/
  TelemetryCore/policy overrides, `set_tracing`/supervision replacements, JSON
  serialization/conformance hooks.

## 1. Immutable policy and loader value types

- [x] 1.1 Convert 7 policy types (`LoggerPolicyConfig`, `FileLogPolicy`,
  `RotationConfig`, `ThrottleConfig`, `SpamProtectionConfig`,
  `MetricCapacityConfig`, `HardwareDomainConfig`) to immutable classes in
  existing headers with private storage/read-only accessors/nested `Builder`/
  static validated `from_json`/`to_json`; preserve defaults/tokens/JSON key
  dialects and immutability; update config builders/accessors/validation units.
- [x] 1.2 Convert loader result types (`logging::{Settings,Sinks,LoggerOptions}`,
  `metrics::{Settings,Settings::Options,Sinks}`,
  `tracing::{Settings,Settings::Options,Sinks}`,
  `chrono::{Settings,Settings::Options}`, `app::{Settings,SupervisionSettings,
  SupervisionSettings::Claim}`) to immutable classes in existing headers with
  private storage/read-only accessors/nested builders/JSON serialization;
  preserve defaults/flags/diagnostics/tracing shared-storage semantics.
- [x] 1.3 Add module-private staging/friend helpers (`src/<module>/...`) for
  best-effort loaders so they populate immutable snapshots without public
  fields; preserve loader signatures/partial values/diagnostics/precedence and
  `suite_telemetry_profile`/strict `load_validated_*` behavior; no new
  `source_cpp` (reuse existing TUs/private headers).

## 2. Module-owned mutation APIs and caller migration

- [x] 2.1 Replace direct field mutations in app CLI override (`apply_to`),
  `settings_bootstrap`, `execution_manager` snapshot sink paths,
  `TelemetryCore`/policies, observe/tools/examples/tests with module-owned
  builders/apply/`with_*`/loader APIs preserving exact resulting values/errors;
  remove public `set_tracing`/mutable field/staging leaks; app tracing shared
  storage and supervision resolution preserve semantics.
- [x] 2.2 Update JSON/static parse/format/serialization/tests to accessor/builder
  APIs without changing schema files/keys/bounds/examples; verify policy/loader
  builder default/error-token/atomicity/immutability equivalence and best-effort
  partial/diagnostics tests; migrate all in-repo callers (grep/gate no mutable
  field access remains).
- [x] 2.3 Add negative tests for mutable field/setter/policy/loader bypass and
  cross-module mutation attempts; preserve runtime outputs/formats/defaults/
  diagnostics/hot-path invariants and existing app/command-line/runtime tests.

## 3. Guardrail v3 and schema/contract verification

- [x] 3.1 Bump `quality/config-api.tsv` to `# config_api 3`: remove
  `policy-option`/`loader-dto` raw member rows; register immutable policy/loader
  types (`member=-`, `validated-policy`/`validated-loader`) and nested builder
  method rows; retain 15 validated config types/builders; ADR 0121.
- [x] 3.2 Extend `cmake/check_config_api.py` to enforce zero public data
  members/setters on policy/loader types, exact builder methods/qualified nested
  types, reject old member rows/reintroduced mutable fields/setters/shims;
  update module rules, fixture tests and reports; verify all prior config types
  remain green.
- [x] 3.3 Verify JSON schema compatibility (28 schemas/config24, examples62/114,
  `migration_candidates=0`), generated/field-coverage/enforcement gates current,
  13 platform contracts, public headers 577/630, ratio/closure/size,
  `source_cpp` 274, CLI 23, modules 19; no new schema row/header/source.

## 4. Capability, ADR/docs and final closeout

- [x] 4.1 Add traceability/risk rows `quality/config-api-immutability`
  (`standard`, floor 100.0, 20/20) and annotations for all 20 scenarios; verify
  `openspec validate encapsulate-loader-policy-configs --strict` and
  `openspec validate --specs --strict`.
- [x] 4.2 Add ADR 0121 (`0121-encapsulate-loader-policy-configs.md`) recording
  BREAKING conversion, private staging/module-owned APIs, preserved best-effort/
  strict contracts, rejected alternatives and verification; update
  docs/agents/config-api.md and all module config docs/specs, rule 7.9/8.4,
  AGENTS, quality-gates, architecture, glossaries, CHANGELOG,
  facts/overview/Russian doc/amendments.
- [x] 4.3 Archive closeout: archive change, regenerate scenario map/floors
  (5 736 scenarios; 70 gates; risk floors for all 239 capabilities), refresh
  facts twice; verify modules 19, headers 630 (577+53), source_cpp 274, CLI 23,
  capabilities 239, requirements 1 886, scenarios 5 736, ADRs 120, archived
  412; amend predecessors and verify facts.
- [x] 4.4 Final sequential verification (only this wave runs full matrix):
  openspec strict/specs/archived validations; `check_config_api --report` (v3);
  JSON schema compatibility/generated/field-coverage/enforcement gates;
  config/loader/runtime/app/command-line/bridge/tools/examples tests; quality
  gates; `scripts/validate.sh --tier ci --j 64`; both coverage tiers `-j 64`;
  canonical full eight-cell `scripts/run-test-matrix.sh -j 64`; temp-copy
  negative tests (public field/setter reintroduced on policy/loader, builder
  method drift/missing immutability, old policy/loader raw member row, loader
  partial/diagnostics regression, JSON legacy key drift, cross-module override
  change) fail closed; all cells/steps PASS with zero failures and only
  existing named skips; no generated logs committed; clean `git status`.
