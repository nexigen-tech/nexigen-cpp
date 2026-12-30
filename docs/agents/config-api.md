# Config API guardrail

Public construction-configuration types across modules are pinned by one
strict registry, `quality/config-api.tsv` (`# config_api 3`), and one
deterministic gate, `cmake/check_config_api.py`. Rule 7.9 in
`docs/agents/architecture-rules.md`, **ADR 0114**, **ADR 0120** and
**ADR 0121** record the policy. The original validated-config waves
(ADR 0112–0119) were the deprecation window; ADR 0120 retired the raw
construction API without shims and ADR 0121 completed the immutable config
surface by encapsulating policy values and best-effort loader snapshots.

## Construction API (immutable values and snapshots)

- **Validated values only:** every immutable `Validated*Config` /
  `Validated*Settings` exposes a nested `Builder` with private staged fields,
  fluent setters and `build(std::string_view* failure_field = nullptr) ->
  core::Result<Validated...>`.
- **Validated JSON:** `to_json` takes the immutable value and each validated
  config provides a static `from_json(...) -> core::Result<Validated...>`
  preserving the registered dialect, legacy placement keys and atomic
  rejection.
- **Validated settings mapping:** `make_validated_*_config(const Settings&)`
  and validated loaders return validated values directly.
- **Immutable policy values:** `LoggerPolicyConfig`, `FileLogPolicy`,
  `RotationConfig`, `ThrottleConfig`, `SpamProtectionConfig`,
  `MetricCapacityConfig` and `HardwareDomainConfig` live in their existing
  public headers as immutable classes with private storage, read-only
  accessors, nested `Builder`s, static `from_json`/`to_json` and immutable
  `with_*` update helpers. Defaults, validation tokens/precedence and JSON
  dialects are unchanged. No public data member or setter exists.
- **Immutable loader snapshots:** `logging::{Settings,Sinks,LoggerOptions}`,
  `metrics::{Settings,Settings::Options,Sinks}`,
  `tracing::{Settings,Settings::Options,Sinks}`,
  `chrono::{Settings,Settings::Options}`,
  `app::{Settings,SupervisionSettings,SupervisionSettings::Claim}` are
  immutable classes with private storage, read-only accessors matching former
  field names, nested `Builder`s and `to_json`/static JSON factories where one
  was previously provided. Best-effort loaders keep their existing signatures
  and partial values/diagnostics/loaded flags; they populate snapshots through
  module-private `detail::*SettingsStaging` friend helpers under
  `src/<module>/settings_staging.hpp` (logging/metrics/tracing/chrono) and
  module-owned builders in `app`. `suite_telemetry_profile` keeps its
  documented best-effort exception. The retained `initialize(const Settings&)`
  convenience overloads on file/console/COM loggers and `TelemetryCore`
  (and the internal `ApplicationSupervision::initialize` detail overload taking
  `SupervisionSettings`) are documented best-effort conveniences: they
  map/validate internally through builders or settings factories before
  constructing and are not raw config construction APIs.
- **Module-owned mutation boundary:** CLI overrides (`app::apply_to`),
  `settings_bootstrap`, execution-manager snapshot sink-path updates,
  `TelemetryCore`/policies/tools/tests use owning-module builders, `with_*`
  immutable updates or apply helpers. `app::Settings` publishes/replaces
  tracing through `with_tracing`/the builder while preserving shared
  `std::shared_ptr<const tracing::Settings>` storage; the public mutable
  `set_tracing` API is removed. `SupervisionSettings`/`Claim` updates go
  through builders or `with_*`.
- **Removed raw API:** `FileLoggerConfig`, `ConsoleLoggerConfig`,
  `ComLoggerConfig`, `LogDaemonConfig`, `MetricProviderConfig`,
  `MetricDaemonConfig`, `ComMetricSinkConfig`, `TracerProviderConfig`,
  `TraceDaemonConfig`, `ComTraceSinkConfig`, `ProviderConfig`,
  `TimeBaseDaemonConfig`, `TelemetrySpoolConfig`, raw overloads,
  `config_error`/raw `validate()` wrappers, `apply_to(Settings, Raw&)` and raw
  `resolve_supervision_channels(const SupervisionSettings&)` are absent from
  public headers with no aliases or shim headers.

## Telemetry vocabulary and settings dialect v2

ADR 0139 makes the public telemetry vocabulary backend-neutral: the validated
types are `ValidatedComLoggerConfig`, `ValidatedComMetricSinkConfig` and
`ValidatedComTraceSinkConfig` owned by `logging/com_logger.hpp`,
`metrics/com_metric_sink_config.hpp` and `tracing/com_trace_sink_config.hpp`,
and the loader sink accessors/builders are `Sinks::com()`/`with_com`/`set_com`.
The `logging.json`, `metrics.json` and `tracing.json` settings dialect is v2
(`x-nexigen-schema` `@2`) and carries `sinks.com`; `sinks.iceoryx2` is retired,
rejected with a diagnostic naming `sinks.com`, and never converted. The three
frozen sink-config schema IDs (`iceoryx2-logger-config`,
`iceoryx2-metric-sink-config`, `iceoryx2-trace-sink-config`) retain their
external contract identities and files with neutral titles/descriptions while
their private generated validator identifiers stay tied to those IDs.

## Registry schema

`quality/config-api.tsv` is a strict six-column TSV:

```tsv
# config_api 3
# module	header	type	member	role	adr
logging	logging/file_logger.hpp	ValidatedFileLoggerConfig	-	validated-config	0120-retire-raw-config-api.md
logging	logging/file_logger.hpp	ValidatedFileLoggerConfig::Builder	set_app_name	builder-setter	0120-retire-raw-config-api.md
logging	logging/logger_options.hpp	LoggerPolicyConfig	-	validated-policy	0121-encapsulate-loader-policy-configs.md
logging	logging/logger_options.hpp	LoggerPolicyConfig::Builder	set_initial_level	builder-setter	0121-encapsulate-loader-policy-configs.md
logging	logging/settings.hpp	Settings	-	validated-loader	0121-encapsulate-loader-policy-configs.md
```

- `module` matches `^[a-z][a-z0-9_]*$` and names an existing directory under
  `include/nexigen/<module>/`.
- `header` is relative to `include/nexigen/`, exists, and is owned by the
  declared module (`<module>/<relative>.hpp`).
- `role` is one of `validated-config`, `validated-policy`,
  `validated-loader`, `builder-setter` or `builder-build`. Removed
  `policy-option`/`loader-dto` raw member rows are rejected.
- Immutable validated types use `member = -`; builder rows use
  `type = <Outer>::Builder` (including qualified nested builders such as
  `Settings::Options::Builder`) with `builder-setter` setters and one
  `builder-build` row for `build`.
- `adr` is an Accepted record under `docs/adr/` mentioning `config-api`
  (ADR 0120 for validated configs/builders, ADR 0121 for encapsulated policies
  and loader snapshots).
- Row cells have no surrounding whitespace; malformed shape, wrong version,
  duplicate/stale/extra/missing rows fail naming module/header/type/member.

Current report: 72 types, 258 rows, 0 raw members, 15 validated config types,
7 policy types, 14 loader type records, 36 builders with 222 builder methods
and 23 headers across `logging`, `metrics`, `tracing`, `chrono`, `com` and
`app`.

## Gate checks

`cmake/check_config_api.py` parses comments/strings safely and checks:

- `quality/config-api.tsv` version/header/schema, ownership, uniqueness,
  role/member consistency and ADR rules;
- `validated-config`, `validated-policy` and `validated-loader` types have
  zero public data members, private immutable storage, no public `set_*`
  setter, no `mutable` and a nested `Builder`; validated-config/policy types
  also declare static `from_json` and `to_json`; matching `builder-setter` /
  `builder-build` rows are required;
- qualified nested type extraction resolves direct nested definitions (so
  `Settings::Builder` is distinct from `Settings::Options::Builder`);
  builder public methods are compared with the exact registered set, extra,
  missing, renamed or stale methods fail naming module/type/method, and
  `build()` must return `core::Result<Outer>`;
- `MODULE_RULES` requires each module's validated, policy and loader types to
  stay registered with the correct role, and removed headers must stay absent;
- removed raw construction config tokens, `config_error` helpers,
  `resolve_supervision_channels(const SupervisionSettings&)` overloads,
  alias/shim declarations and removed config headers fail anywhere in the
  public include tree.

Add rows to `quality/config-api.tsv` rather than forking the gate. The fixture
suite is `tests/quality/config_api_gate_test.py`.

## Workflow and review checklist

Run before changing any public construction-config type:

```sh
python3 cmake/check_config_api.py --root . --report
python3 tests/quality/config_api_gate_test.py
scripts/run-quality-gates.sh
```

The gate runs as `check_config_api` in `cmake/quality_gate_runner.py` and as
`nexigen_config_api_gate`/`nexigen_config_api_gate_selftest` in both Python
branches of `tests/CMakeLists.txt` (skip-return-77 when Python is absent).

- [ ] Every validated config/policy/loader has a nested `Builder`, matching
      type and builder rows in `quality/config-api.tsv`, immutable storage and
      no public data members or setters; validated configs/policies expose
      static `from_json`/`to_json`.
- [ ] Best-effort loaders write only through module-private staging/friends
      and commit immutable snapshots; cross-module overrides use module-owned
      builders/apply/`with_*` APIs.
- [ ] No removed raw config type/overload, `config_error`, raw supervision
      overload, old `policy-option`/`loader-dto` member row or shim header is
      reintroduced.
- [ ] Markdown/AI guidance for the affected module names the v3 immutable
      types, builders and validated JSON/settings factories
      (`docs/agents/config-api.md` and the module-specific docs:
      `logging/settings.hpp`, `metrics/metrics_settings.hpp`,
      `tracing/tracing_settings.hpp`, `chrono/settings.hpp`,
      `app/app_settings.hpp`, `app/supervision_settings.hpp`).
- [ ] `check_config_api.py --root . --report`, fixture tests, quality gates,
      traceability/scenario map, docs, glossary and facts pass.

## Related records

- `docs/adr/0121-encapsulate-loader-policy-configs.md`
- `docs/adr/0120-retire-raw-config-api.md`
- `docs/adr/0114-config-api-guardrail.md`
- `docs/adr/0112-logging-config-api.md`
- `docs/adr/0113-validated-logger-config.md`
- `docs/adr/0115-metrics-config-api.md`
- `docs/adr/0116-tracing-config-api.md`
- `docs/adr/0117-chrono-config-api.md`
- `docs/adr/0118-com-spool-config-api.md`
- `docs/adr/0119-app-settings-validation.md`
- `docs/agents/logging-config-api.md`
- `docs/agents/validated-logger-config.md`
- `docs/agents/metrics-config-api.md`
- `docs/agents/tracing-config-api.md`
- `docs/agents/chrono-config-api.md`
- `docs/agents/com-spool-config-api.md`
- `docs/agents/app-settings-validation.md`
- `docs/agents/architecture-rules.md` rule 7.9
- `docs/agents/quality-gates.md`
- `quality/config-api.tsv`
- `openspec/specs/quality/config-api/spec.md`
- `openspec/specs/quality/config-api-retirement/spec.md`
- `openspec/specs/quality/config-api-immutability/spec.md`

## Public-surface layout

Construction configuration types keep one header per type and stay in the
23 registered config-api headers (`# config_api 3`; 72 types, 258 rows). The
installed public header count is net-zero-or-smaller (ADR 0122): a new public
header needs an existing header removed or merged, or an ADR naming
`public_headers` and the new value (current ceiling 480 in
`quality/build-budget.tsv`). The bounded ADR 0122 exception permits small
frozen value/vocabulary records in their existing owning public header and
concepts in one existing concepts header per module; no config-api-pinned
header and no behavior-bearing class is merged, and `cmake/public-surface.tsv`
is header-only with zero data rows.

## Shared validation runtime (ADR 0123)

The generated validators/profile helpers mentioned above are thin tables,
aliases and wrappers over the single private runtime
`nexigen::core::json_schema` declared in existing
`include/nexigen/core/json_field.hpp` and compiled once in
`src/core/json_field.cpp`; generated owner headers are declaration-only and
paired with compiled `src/<owner>/generated/json_schema_validation.cpp` units
(`engine_copies=0`, 390 header lines ≤ 800 and 5 426 unit lines ≤ 8 000;
manifest `# production_descriptors 3`, ADR 0126).
`quality/json-schema-profiles.tsv` is the versioned `json-schema-profiles`
platform contract (14 contracts) with baseline-aware semantic enforcement in
`check_json_schema_enforcement.py`; public headers stay 480/534/54 and
`source_cpp` is 276.
