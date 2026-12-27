# Proposal

## Why

`retire-raw-config-api` (ADR 0120) removed raw construction config DTOs and
compatibility overloads, but deliberately left two classes of public mutable
data types:

- **7 policy option types** with public mutable fields:
  `LoggerPolicyConfig`, `FileLogPolicy`, `RotationConfig`, `ThrottleConfig`,
  `SpamProtectionConfig`, `MetricCapacityConfig`, `HardwareDomainConfig`;
- **loader result DTOs** with public mutable fields across logging/metrics/
  tracing/chrono/app: `Settings`, `Sinks`, `LoggerOptions`, `Settings::Options`,
  `SupervisionSettings`/`Claim` (14 type records; `quality/config-api.tsv` still
  has `policy-option`/`loader-dto` rows and 0 `validated-config` for these).

They keep the public API partly mutable: callers can construct/mutate policy
values after validation or directly edit loader snapshots, bypassing
immutability/staging and maintaining a second style of configuration API next
to validated builders. Making these types immutable with read-only accessors,
nested builders, private loader staging and module-owned override/apply APIs
completes the configuration architecture without changing external JSON
schemas, best-effort loader diagnostics or runtime behavior.

Baseline on clean `HEAD c2d7fa07` (after `retire-raw-config-api`): 19 modules,
630 headers (577 public + 53 detail), 274 `source_cpp`, 23 CLI tools, 238
capabilities, 1 881 requirements, 5 716 scenarios, 119 ADRs, 411 archived
changes; scenario map 2 878 / 5 716 = 50.35 % (70 gates + 238 floors); 13
platform contracts; 28 JSON schemas (24 config); `quality/config-api.tsv`
`# config_api 2`: 51 types, 216 members, 0 raw members, 15 validated config
types/builders, 7 policy types, 6 loader types (14 loader type records), 23
headers.

## What Changes

- **Make the 7 policy option types immutable classes in existing headers.**
  Replace flat public fields with private storage, read-only accessors, nested
  `Builder`s (private staged fields, fluent setters, `build() -> core::Result`),
  static validated JSON factories and `to_json`; preserve defaults, nested
  values, validation tokens/precedence and JSON key dialects (schemas/
  examples unchanged). No new public headers.
- **Make loader result types immutable classes with best-effort snapshots.**
  Convert logging/metrics/tracing/chrono/app loader aggregates (`Settings`,
  `Sinks`, `LoggerOptions`, `Settings::Options`, `SupervisionSettings`,
  `SupervisionSettings::Claim`) to private fields + read-only accessors +
  nested builders/JSON; loaders remain best-effort (preserve partial values,
  diagnostics, loaded/flags and `suite_telemetry_profile` exception) and write
  through module-private staging/friend access; strict
  `load_validated_*`/`make_validated_*` boundaries compose over immutable
  snapshots unchanged.
- **Module-owned mutation boundary:** CLI overrides (`app::apply_to`),
  `settings_bootstrap`, `execution_manager` snapshot sink-path updates,
  `TelemetryCore`/policies/observe/tools/tests use module-owned
  builder/`apply`/`with` APIs instead of mutating public fields; app tracing
  replacement uses controlled immutable API preserving shared storage; no
  external module can mutate another module's snapshot in place.
- **Guardrail v3:** bump `quality/config-api.tsv` to `# config_api 3`; replace
  `policy-option`/`loader-dto` raw member rows with immutable type rows
  (`member=-`, `validated-policy`/`validated-loader`) and nested builder method
  rows (`builder-setter`/`builder-build`); extend `cmake/check_config_api.py`
  to enforce zero public data members/setters and exact builder methods for
  these types, qualified nested builder extraction, and reject reintroduced
  mutable fields/setters; update fixture tests.
- **Preserve contracts:** 28 JSON schemas (24 config), 13 platform contracts,
  runtime outputs/formats/defaults/diagnostics/hot paths, public surface
  (577/630, ratio 1.136), `source_cpp` 274, CLI 23, modules 19 unchanged.
- **Capability/traceability/docs:** new `quality/config-api-immutability`
  (5 requirements, 20 scenarios), traceability/risk row (`standard`, floor
  100.0), ADR 0121, updates to config-api/module docs/specs/architecture rules/
  AGENTS/glossaries/CHANGELOG/facts/overview/Russian doc/amendments; final wave
  runs the full eight-cell `scripts/run-test-matrix.sh -j 64` once.

## Capabilities

### New Capabilities

- `quality/config-api-immutability`: immutable policy and loader result types,
  nested builders/JSON, private best-effort staging and module-owned mutation
  boundary, guardrail v3 and final verification (5 requirements, 20 scenarios).

### Modified Capabilities

_None in the new-capability delta; affected config/loader specs are updated in
place for immutable snapshots/policy builders as recorded in ADR 0121._

## Impact

- **Performance/latency/memory:** cold construction/loading/serialization only;
  immutable result snapshots own the same data as current DTOs; zero hot-path
  or steady-state behavior change.
- **Public API (BREAKING, source-level):** public mutable fields on policy and
  loader result types removed (replaced by read-only accessors/builders/module
  APIs); no compatibility shims; external JSON dialects unchanged; public
  header count/ceilings unchanged (577/630).
- **Code/tooling:** existing logging/metrics/tracing/chrono/app headers and
  loader/config `.cpp`/validation units, private module staging helpers,
  CLI/startup/execution_manager/policies/tools/examples/tests migration;
  `quality/config-api.tsv` v3, `cmake/check_config_api.py`, fixture tests,
  traceability/risk rows, scenario map/floors. No new public header/target/
  CLI/`source_cpp`.
- **Specs/docs/records:** new `quality/config-api-immutability` spec; ADR 0121;
  updates to all config/loader docs/specs, architecture rules/AGENTS,
  quality-gates/architecture/glossaries/CHANGELOG, generated facts/overview and
  amendments.
- **Gates:** `openspec validate encapsulate-loader-policy-configs --strict`;
  `check_config_api --report` (v3); JSON schema compatibility/generated/field-
  coverage/enforcement gates; config/loader/runtime tests; quality gates;
  sequential CI tier; both coverage tiers; final full eight-cell
  `scripts/run-test-matrix.sh -j 64`.
- **Expected facts after archive:** modules 19; headers 630 (577+53);
  `source_cpp` 274; CLI 23; capabilities **238 -> 239**; requirements
  **1 881 -> 1 886**; scenarios **5 716 -> 5 736**; ADRs **119 -> 120**;
  archived changes **411 -> 412**; contracts 13; schemas 28.
