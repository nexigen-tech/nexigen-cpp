# Design

## Context

See `proposal.md` — Why. State on `HEAD c2d7fa07`:

- `quality/config-api.tsv` (`# config_api 2`) has 218 rows: 15 validated config
  types (zero public fields, nested builders, 106 methods), 7 `policy-option`
  mutable types (`LoggerPolicyConfig` 3 fields, `FileLogPolicy` 4,
  `RotationConfig` 2, `ThrottleConfig` 3, `SpamProtectionConfig` 4,
  `MetricCapacityConfig` 8, `HardwareDomainConfig` 6), and loader `loader-dto`
  types across modules:
  * logging: `Settings` 8 fields, `Sinks` 2, `LoggerOptions` 6;
  * metrics: `Settings` 4, `Settings::Options` 4, `Sinks` 2;
  * tracing: `Settings` 4, `Settings::Options` 5, `Sinks` 2;
  * chrono: `Settings` 6, `Settings::Options` 3;
  * app: `Settings` 8, `SupervisionSettings` 7, `SupervisionSettings::Claim` 3;
- 1 769 references access loader/policy fields across include/src/tools/tests;
  loaders (`src/<module>/*settings*.cpp`) mutate Settings in place best-effort;
  CLI/identity/pool/sink-path overrides mutate loaded snapshots in app/exec/
  tools; `suite_telemetry_profile` intentionally best-effort; validated config
  builders/accessors currently take/return mutable policy types by value/const
  reference; JSON schema dialects (28; 24 config) cover all these types.
- `check_config_api.py` v2 extracts public data fields for raw/policy/loader
  types, public methods for validated builders, qualified nested types; fixture
  test is 350 lines.

## Goals / Non-Goals

**Goals:**

- Make the 7 policy types and 14 loader type records immutable classes in
  existing headers: private storage, read-only accessors, nested `Builder`s,
  validated JSON factories/`to_json`, defaults/error tokens/dialects preserved.
- Keep best-effort loaders' partial values/diagnostics exactly, using private
  module staging/friend access; strict validated boundary unchanged.
- Move CLI/override/startup/cross-module mutations to module-owned builder/apply
  APIs; no public mutable data fields or setters remain.
- Bump guardrail to `# config_api 3` pinning immutable policy/loader types and
  builder methods and rejecting reintroduced mutable fields/setters.
- Preserve external JSON schemas, platform contracts, public header count/
  budgets, `source_cpp`, CLI and runtime behavior.

**Non-Goals:**

- No change to runtime formats/output/diagnostics content/defaults/hot paths,
  JSON schema keys/bounds/examples, platform contracts, loader best-effort
  semantics or `suite_telemetry_profile` exception.
- No new public header/module/target/CLI/`source_cpp`; no compatibility shims;
  no changes to `Validated*Config` constructor/from_json semantics beyond
  taking/returning immutable policy types.
- No changes to non-configuration public types or unrelated modules.

## Decisions

### D1. Immutable policy value types

Convert each of the 7 policy types in its existing header to immutable class
with private fields/read-only accessors/nested `Builder`/static validated JSON
factory/`to_json`:

- `LoggerPolicyConfig` (`logger_options.hpp`): accessors `initial_level()`,
  `worker_poll_interval_us()`, `spam_protection()` (returns immutable
  `SpamProtectionConfig`); Builder setters `set_initial_level`,
  `set_worker_poll_interval_us`, `set_spam_protection`, `build(Result)`.
- `SpamProtectionConfig`: accessors + Builder (`set_enable_repeat_suppression`,
  `set_repeat_suppression_window_ms`, `set_max_messages_per_sec_per_shard`,
  `set_bypass_min_level`) preserving JSON `to_json`/validated `from_json`.
- `ThrottleConfig`: accessors + Builder; JSON preserve.
- `RotationConfig`: accessors + Builder; JSON preserve.
- `FileLogPolicy`: accessors `rotation()`, `max_file_size_bytes()`,
  `max_files()`, `max_total_bytes()` + Builder; JSON preserve.
- `MetricCapacityConfig`: 8 capacity accessors + Builder; flat JSON keys preserved.
- `HardwareDomainConfig`: accessors + Builder; JSON preserve.
- Policy builders default values and validation tokens/precedence match prior
  structs/validated config units; policy types have zero public data fields/
  setters; copyable/movable immutable values; policy JSON parsing stays atomic
  and legacy keys preserved.

### D2. Immutable loader result snapshots and private staging

Convert loader result types to immutable classes with private storage/read-only
accessors/nested `Builder`/`to_json`+static `from_json` where currently
provided:

- `logging::LoggerOptions`, `Sinks`, `Settings` (`logger_options.hpp`,
  `settings.hpp`), `metrics::Settings`/`Options`/`Sinks`,
  `tracing::Settings`/`Options`/`Sinks`, `chrono::Settings`/`Options`,
  `app::Settings`, `SupervisionSettings`, `SupervisionSettings::Claim`.
- Accessors expose former field names as methods (`options()`, `sinks()`,
  `loaded()`, `diagnostics()`, flags, etc.); no public data members/setters.
  `std::formatter`/`to_string`/JSON outputs and `std::formatter` for nested
  types stay byte-compatible.
- Builders (`Settings::Builder`/nested options builders) support tests and
  explicit programmatic construction without exposing mutable fields; default
  values match current DTO defaults; JSON static parse factories preserve
  current parse acceptance/atomicity/unknown-key behavior; `Loaded` flags and
  diagnostics are accessible/serializable as before.
- Loaders keep **best-effort** public semantics (same signatures where
  feasible: `load_*_settings(path, Settings& out)` populates immutable `out`
  through module-private friend/staging access; or return snapshot with same
  status/partial behavior). Add one private staging/friend helper per module
  (`src/<module>/settings_staging.hpp` or module-internal builder access) so
  merge routines write staging fields, then commit immutable snapshot; errors
  keep diagnostics/partial values; no public field mutation.
- `load_validated_*`/`make_validated_*` factories accept immutable snapshots/
  policies via accessors and preserve strict rejection/best-effort exceptions.
- `app::Settings`: `tracing()` accessor keeps shared `const tracing::Settings`
  semantics; `set_tracing` replaced by controlled immutable builder/`with_*`/
  module-owned update API/friend loader staging; no public mutable storage.

### D3. Module-owned mutation/override boundary

- Add explicit public immutable update/build APIs where cross-module consumers
  need changes:
  * `app::apply_to(CommandLineOptions, ...)`/CLI override application and
    `settings_bootstrap` produce updated immutable snapshots via app builder/
    module-owned functions instead of mutating fields;
  * `execution_manager` snapshot sink-path updates use app-owned helper
    (e.g., `app::Settings` builder/`with_sink_paths` or module-owned apply
    function) instead of touching nested settings fields;
  * `TelemetryCore`/policies/observe/tools apply identity/background/pool
    overrides through module builders/validated factories;
  * `load_validated_*`, `suite_telemetry_profile` best-effort exception and
    strict app/supervision startup preserved.
- No public data members/setters on policy/loader types; internal loaders/
  builders may use private friend access; no public mutable DTOs.
- Migrate all in-repo callers/tests/examples; ensure no mutation of another
  module's snapshot in place.

### D4. Guardrail v3 and schema/runtime compatibility

- `quality/config-api.tsv` `# config_api 3`: remove all `policy-option`/
  `loader-dto` raw member rows; register policy types (`member=-`, role
  `validated-policy`) and loader result types (`member=-`, role
  `validated-loader`) plus nested builder method rows (`builder-setter`/
  `builder-build`); retain 15 validated config types/builders; ADR 0121.
- `cmake/check_config_api.py`: verify zero public data members/setters on
  validated-policy/validated-loader types, exact builder method sets,
  qualified nested builder extraction, reject removed old member rows/
  reintroduced public fields/setters/shims; report modules/types/validated/
  policy/loader/builders/methods; update fixture tests and module rules.
- Preserve JSON schema contracts: 28 schemas/24 config unchanged, 62/114
  examples, `migration_candidates=0`, generated validators/profiles/field
  coverage/enforcement current (update tests to read-only accessors/validated
  JSON APIs without changing schema files). 13 platform contracts unchanged.
- Preserve public surface: headers 577/630, ratio 1.136, closure/size; no new
  public header/source/target/CLI/module; `source_cpp` 274.
- Tests: policy/loader builder defaults/tokens/immutability/JSON parity;
  best-effort partial/diagnostics via loader snapshots; strict boundary;
  cross-module override parity; app tracing/supervision; guardrail negative
  fixtures; schema/conformance/field coverage.

### D5. Capability, ADR/docs and final matrix

Capability `quality/config-api-immutability` 5 requirements/20 scenarios;
traceability/risk row (`standard`, floor 100.0, 20/20); ADR 0121
(`0121-encapsulate-loader-policy-configs.md`, Accepted, 2026-12-27) records
BREAKING conversion, private staging/module-owned APIs, preserved best-effort/
strict contracts, rejected alternatives (keep mutable DTOs, new wrapper types
with aliases, global fail-closed loaders, external schema changes) and
verification; docs/agents/config-api.md + all module config docs/specs, rule
7.9/8.4, AGENTS, quality-gates, architecture, glossaries, CHANGELOG,
facts/overview/Russian doc/amendments; final wave runs full eight-cell
`scripts/run-test-matrix.sh -j 64` once. Expected facts: capabilities 238 ->
239, requirements 1 881 -> 1 886, scenarios 5 716 -> 5 736, ADRs 119 -> 120,
archived 411 -> 412; headers 630 (577+53), source_cpp 274, CLI 23 unchanged.

See `amendment.md` for append-only successor fact corrections.
