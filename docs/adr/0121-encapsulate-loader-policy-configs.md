# ADR 0121: Encapsulate policy and loader config types as immutable values

- **Status:** Accepted
- **Date:** 2026-12-27
- **Change:** `encapsulate-loader-policy-configs`
- **Specs:** `quality/config-api-immutability`, `quality/config-api`, `logging/config-api`, `logging/validated-config`, `logging/logger-options`, `logging/logging-settings`, `metrics/config-api`, `metrics/metrics-settings`, `tracing/config-api`, `tracing/tracing-settings`, `chrono/config-api`, `chrono/time-base`, `app/settings`, `app/validated-settings`
- **Decision:** Convert the seven policy option value types
  (`LoggerPolicyConfig`, `FileLogPolicy`, `RotationConfig`, `ThrottleConfig`,
  `SpamProtectionConfig`, `MetricCapacityConfig`, `HardwareDomainConfig`) and
  the fourteen loader result type records (`logging::{Settings,Sinks,LoggerOptions}`,
  `metrics::{Settings,Settings::Options,Sinks}`,
  `tracing::{Settings,Settings::Options,Sinks}`,
  `chrono::{Settings,Settings::Options}`,
  `app::{Settings,SupervisionSettings,SupervisionSettings::Claim}`) into
  immutable classes in their existing public headers, with private storage,
  read-only accessors, nested builders, static JSON factories/`to_json`, and
  module-private staging for best-effort loaders. Cross-module overrides use
  module-owned immutable update/apply APIs. Bump the guardrail to
  `quality/config-api.tsv` (`# config_api 3`) with `validated-policy` and
  `validated-loader` roles.

## Context

ADR 0120 retired the mutable raw top-level construction config DTOs and
validated builders, but deliberately left two public mutable classes of types:
the seven policy option structs and the best-effort loader result aggregates
across logging/metrics/tracing/chrono/app. Callers could still mutate policy
values after validation or edit loader snapshots in place from other modules,
keeping a second mutable configuration API next to the validated construction
path. Loader merge routines also wrote partial values and diagnostics directly
into public fields, making ownership of the best-effort boundary implicit.

## Decisions

- **Immutable policy types:** each of the seven policy types keeps its existing
  public header and default/copy/move value semantics but moves storage behind
  read-only accessors, a nested `Builder` with private staged fields and
  `build(std::string_view* failure_field = nullptr) -> core::Result<T>`, a
  static validated `from_json` factory and `to_json`. Defaults, validation
  tokens/precedence, JSON keys/bounds/examples and the
  `bg_cpu_affinity`/`background_cpus`/`core_mask` legacy placement rules stay
  unchanged. Immutable `with_*` helpers replace ad-hoc mutation.
- **Immutable loader snapshots with private staging:** all fourteen loader
  type records use private fields, read-only accessors matching former field
  names and nested builders, plus `to_json` and static JSON factories where one
  was previously provided. Loaders keep their existing best-effort signatures
  and partial/diagnostics/loaded/flag semantics, writing merge state through
  module-private `detail::*SettingsStaging` friend helpers under
  `src/<module>/settings_staging.hpp` before committing an immutable snapshot.
  Strict `load_validated_*`/`make_validated_*` boundaries and
  `suite_telemetry_profile` best-effort behavior compose unchanged.
- **Module-owned mutation boundary:** `app::apply_to` (CLI overrides),
  `settings_bootstrap`, execution-manager snapshot sink-path updates,
  `TelemetryCore`/policies/observe/tools/examples and tests use owning module
  builders, `with_*` immutable updates or module-owned apply helpers instead of
  touching another module's snapshot. `app::Settings` keeps shared immutable
  tracing storage semantics through `with_tracing`/builder publication and
  removes the public mutable `set_tracing` API; supervision settings/claims
  update through builders and `with_*` helpers.
- **Guardrail v3:** `quality/config-api.tsv` uses `# config_api 3` with roles
  `validated-config`, `validated-policy`, `validated-loader`, `builder-setter`
  and `builder-build`. `cmake/check_config_api.py` verifies zero public data
  members, private storage, no mutable storage/public setters, nested builders
  and exact builder methods including qualified nested builders such as
  `Settings::Options::Builder`, rejects old `policy-option`/`loader-dto` rows
  and reintroduced mutable fields/setters, and reports modules/types/validated/
  policy/loader/builders/methods.
- **Preserved contracts:** no JSON schema or platform-contract change (28
  schemas / 24 config, 62/114 examples, `migration_candidates=0`, 13 contracts);
  runtime outputs/formats/defaults/diagnostics/hot paths unchanged; public
  headers stay 577/630, `source_cpp` 274, CLI 23, modules 19.

## Rejected alternatives

- Keeping mutable DTOs leaves the validation bypass and cross-module mutation
  path open; the guardrail would keep documenting the second API forever.
- New wrapper types with compatibility aliases would grow the public surface and
  keep dual types alive; the guardrail rejects alias/shim headers.
- Global fail-closed loaders would change long-standing best-effort partial
  diagnostics and `suite_telemetry_profile` semantics; staging preserves them
  behind immutable snapshots instead.
- Changing external JSON schemas or legacy placement key handling is
  unnecessary; the registered dialects and examples remain byte-compatible.

## Verification

- `openspec validate encapsulate-loader-policy-configs --strict` and
  `openspec validate --specs --strict`.
- `python3 cmake/check_config_api.py --root . --report` (v3) and
  `python3 tests/quality/config_api_gate_test.py`; negative fixtures reject
  reintroduced public fields/setters, removed old member rows, builder method
  drift and bypassed immutability.
- JSON schema compatibility/generated/field-coverage/enforcement gates:
  28 schemas, config 24, `migration_candidates=0`; platform contracts 13;
  public surface unchanged (577/630 headers, `source_cpp` 274, CLI 23,
  modules 19).
- Tests for config/loader/policy/runtime/app/command-line/bridge/tools/examples,
  quality gates, `scripts/validate.sh --tier ci --j 64`, both coverage tiers and
  the canonical sequential `scripts/run-test-matrix.sh -j 64`.
