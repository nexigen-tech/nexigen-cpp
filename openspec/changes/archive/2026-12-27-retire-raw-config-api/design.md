# Design

## Context

See `proposal.md` — Why. Current state on `HEAD f610937a`:

- validated config series complete: 15 validated config types across
  logging/metrics/tracing/chrono/com/app; `quality/config-api.tsv`
  (`# config_api 1`) has 116 raw member rows +15 validated rows across 6
  modules/17 headers; `cmake/check_config_api.py` (811 lines) pins public data
  members, nested policies, removed headers and validated factories;
- raw construction types/overloads remain public in:
  - logging: `FileLoggerConfig`, `ConsoleLoggerConfig`, `Iceoryx2LoggerConfig`,
    `LogDaemonConfig`; raw `initialize/validate/config_error/apply_to` and raw
    daemon parser paths; policy option types `LoggerPolicyConfig`,
    `FileLogPolicy`, `RotationConfig`, `ThrottleConfig`, `SpamProtectionConfig`;
  - metrics: `MetricProviderConfig`, `MetricDaemonConfig`,
    `Iceoryx2MetricSinkConfig`, `MetricCapacityConfig`; raw provider/sink
    constructors and daemon loader;
  - tracing: `TracerProviderConfig`, `TraceDaemonConfig`,
    `Iceoryx2TraceSinkConfig`; raw provider/daemon/sink constructors/loaders;
  - chrono: `ProviderConfig`, `TimeBaseDaemonConfig`, `HardwareDomainConfig`;
    raw provider ctor/`load_time_base_daemon_config`;
  - com: `TelemetrySpoolConfig`; raw `TelemetrySpool::open`;
  - app: `SupervisionSettings` raw `resolve_supervision_channels`; raw
    `Settings`/`SupervisionSettings` loader DTOs (documented best-effort
    exception);
- JSON schemas (28; 24 config) and conformance/field coverage currently bind
  raw DTO `to_json`/`from_json` functions; settings loaders populate raw
  `Settings` aggregates best-effort; `suite_telemetry_profile` intentionally
  keeps best-effort exception.

## Goals / Non-Goals

**Goals:**

- Remove public raw top-level construction config DTOs and raw compatibility
  overloads/parsers/wrappers across logging/metrics/tracing/chrono/com and raw
  supervision resolution path; no shims/aliases.
- Replace programmatic construction with nested `Builder`s in existing headers
  and JSON/settings factories on validated types; preserve JSON dialects,
  defaults, error tokens, diagnostics and runtime behavior.
- Keep best-effort loader result DTOs (`Settings`/`SupervisionSettings`) as
  documented exceptions, marked in registry, never accepted by construction
  APIs.
- Upgrade guardrail to `# config_api 2` with builder-method/validated registry
  and raw-API rejection checks; migrate all in-repo callers/tests/examples/docs.

**Non-Goals:**

- No change to runtime output/format/placement/rotation/retention/spool format,
  hot paths, `logging.json`/other settings schemas, 28 JSON schemas catalog,
  platform contracts (13), public header count (577/630), `source_cpp` (274) or
  CLI (23).
- No conversion of retained policy option value types or best-effort loader DTO
  fields to validated types in this change; no removal of settings diagnostics
  /partial loader contract or `suite_telemetry_profile` exception.
- No new public header/module/rank/target; no compatibility shims.

## Decisions

### D1. Builder API on validated types

Each validated type in its existing owner header gets nested `Builder`:

```cpp
class ValidatedFileLoggerConfig {
public:
    class Builder {
    public:
        Builder& set_app_name(std::string_view value);
        Builder& set_base_dir(std::string_view value);
        Builder& set_file_name(std::string_view value);
        Builder& set_policy(LoggerPolicyConfig value);
        Builder& set_throttle(ThrottleConfig value);
        Builder& set_file(FileLogPolicy value);
        Builder& set_worker_thread(runtime::ThreadSpec value);
        [[nodiscard]] core::Result<ValidatedFileLoggerConfig> build() const noexcept;
    private:
        // private staged values + defaults matching old raw DTOs
    };
    // existing private storage/read-only accessors/to_string + JSON factories
};
```

- Analogous nested builders for `ValidatedConsoleLoggerConfig`,
  `ValidatedIceoryx2LoggerConfig`, `ValidatedLogDaemonConfig`,
  `ValidatedMetricProviderConfig` (capacity option via `MetricCapacityConfig`
  or capacity setters), `ValidatedMetricDaemonConfig`,
  `ValidatedIceoryx2MetricSinkConfig`, `ValidatedTracerProviderConfig`,
  `ValidatedTraceDaemonConfig`, `ValidatedIceoryx2TraceSinkConfig`,
  `ValidatedProviderConfig`, `ValidatedTimeBaseDaemonConfig`,
  `ValidatedTelemetrySpoolConfig`, `ValidatedSupervisionSettings`,
  `ValidatedAppSettings`.
- Builders own private staged fields/defaults (same defaults as old DTOs),
  fluent setters returning `Builder&` for registered public fields, `build()`
  uses existing private validation unit/factory (same order/error tokens) and
  produces immutable validated value; no public data fields/setters on
  validated value; no new public headers (builders nested in existing types).
- Policy option value types (`LoggerPolicyConfig`, `FileLogPolicy`,
  `MetricCapacityConfig`, `HardwareDomainConfig`, `ThrottleConfig`,
  `RotationConfig`, `SpamProtectionConfig`, etc.) remain public option values
  used by builders/accessors, registered under role `policy-option`; they are
  not full raw construction configs.

### D2. JSON/settings factories on validated types; remove raw DTOs

- JSON contract:
  - `to_json(nlohmann::json&, const Validated*Config&)` emits the same
    registered dialect/legacy canonicalization as current raw
    `to_json(RawConfig)`.
  - Static validated factories/parse functions (e.g.
    `static core::Result<ValidatedFileLoggerConfig> from_json(const nlohmann::json&)`/
    module-scoped validated JSON loader) parse with existing generated schema
    validator/profile + projection/validation and return
    `InvalidArgument`/field token on malformed documents; atomic semantics
    unchanged; legacy keys (`background_cpus`, `bg_cpu_affinity`, `core_mask`,
    etc.) accepted exactly as before.
  - Raw `*Config` JSON functions/headers removed; existing 28 schemas/examples/
    field-coverage and parity/conformance tests migrate to validated JSON APIs
    without changing schema files/keys/bounds.
- Settings mapping:
  - Replace `apply_to(Settings, RawConfig&)` and raw settings factory overloads
    with `make_validated_*_config(const Settings&, ...)` returning
    `core::Result<Validated...>` directly (and validated loaders for daemon
    configs such as `load_validated_time_base_daemon_config`), preserving
    mapping/diagnostics/redaction/defaults.
  - Loader result DTOs (`logging::Settings`, `metrics::Settings`,
    `tracing::Settings`, `chrono::Settings`, `app::Settings`,
    `SupervisionSettings`) stay as documented best-effort result types with
    diagnostics/partial semantics; `suite_telemetry_profile` best-effort
    exception stays; these DTOs never accepted by construction APIs.
- Internal raw staging types (if needed for JSON parser implementation) move
  private into `src/<module>/`/private headers and are not installed/public; no
  new public header or `source_cpp` (reuse existing config `.cpp`/validation
  units).

### D3. Remove raw APIs across modules

- Logging: remove raw `FileLoggerConfig`/`ConsoleLoggerConfig`/
  `Iceoryx2LoggerConfig`/`LogDaemonConfig` public types and raw
  `initialize` overloads/constructors, `config_error`/`validate` wrappers,
  `apply_to`; validated `initialize(const Validated*Config&)` only; builders/
  JSON/settings factories replace them; move raw daemon parser to validated.
- Metrics: remove `MetricProviderConfig`/`MetricDaemonConfig`/
  `Iceoryx2MetricSinkConfig` raw types/constructors/loaders; validated provider/
  daemon/sink paths only; `MetricCapacityConfig` remains option value; bridge
  derive uses builder.
- Tracing: remove `TracerProviderConfig`/`TraceDaemonConfig`/
  `Iceoryx2TraceSinkConfig` raw types/constructors; validated provider/daemon/
  sink paths only; `nexigen-traced` loads validated JSON.
- Chrono: remove `ProviderConfig`/`TimeBaseDaemonConfig` raw public types;
  validated factories/builders; `load_validated_time_base_daemon_config`/
  validated JSON replaces raw loader; `HardwareDomainConfig` remains option
  value validated via parent builder; `chronod` uses validated accessors.
- Com: remove `TelemetrySpoolConfig` raw type/`open` overload; validated
  builder/JSON/factory + `open(ValidatedTelemetrySpoolConfig)` only; migrate
  sinks/bridge/tools.
- App/supervision: remove raw `resolve_supervision_channels(const
  SupervisionSettings&)` overload (validated overload only), keep
  `SupervisionSettings`/`Settings` best-effort loader DTOs and strict
  `load_validated_*`/factories/builders; startup uses validated values; raw
  constructors/overloads of validated types only.
- Migrate all in-repo callers (app policies, execution_manager, observe, phmd,
  chronod, sm, bridge, logd/recd/export, examples, tests); grep/gate ensures no
  removed raw names/overloads remain.

### D4. Guardrail v2 and compatibility preservation

- `quality/config-api.tsv` `# config_api 2`, columns
  `module header type member role adr`:
  - validated types rows `member=-`, role `validated-config`, ADR 0120 (or
    retain prior ADR for unchanged type? use ADR 0120 for changed/added rows
    with gate ADR rule; update all rows/ADRs as gate requires);
  - nested builder rows: `type=Validated*Config::Builder`, `member=<setter or
    build>`, roles `builder-setter`/`builder-build`, ADR 0120;
  - retained policy option types rows role `policy-option`; retained loader
    result DTOs rows role `loader-dto` (explicit exception);
  - raw top-level construction config rows removed.
- `cmake/check_config_api.py`:
  - extract public member functions/methods for registered builder types
    (qualified nested `Outer::Builder` supported; comments/strings masked),
    compare exact set with registry; verify validated types zero public data
    members/factories/builders;
  - reject public declarations of removed raw construction config types,
    raw compatibility overloads/methods (`initialize(const RawConfig&)`,
    `open(const RawConfig&)`, `apply_to(Settings, Raw&)`, `config_error`,
    raw `resolve_supervision_channels(const SupervisionSettings&)`) and shim/
    alias headers; update module rules table/fixture tests.
  - report modules/types/raw members/validated types/builders/headers.
- Preserve JSON schema contracts: `check_json_schema_compatibility` 28
  schemas/24 config/`migration_candidates=0`; update `to_json`/`from_json`
  references in tests/conformance/field coverage to validated APIs without
  changing schema files/examples/keys/bounds. Platform contracts 13 unchanged.
- Public surface budgets/header gates unchanged (577/630, ratio 1.136);
  `source_cpp` stays 274 (private staging headers only); CLI 23/modules 19.

### D5. Capability, ADR, docs and final verification

- Capability `quality/config-api-retirement` 5 requirements/20 scenarios;
  traceability/risk row (`standard`, floor 100.0, 20/20); ADR 0120
  (`0120-retire-raw-config-api.md`, Accepted, 2026-12-27) records BREAKING
  removal, prior ADR 0112-0119 as transitional deprecation window (2026-12-26
  to 2026-12-27), builder/JSON migration, loader-DTO exception, rejected
  alternatives (keep dual APIs forever, shim aliases, move policy types too in
  one change, change external JSON schemes) and verification; docs/agents/
  config-api.md + updates to all validated-config docs, specs, rule 7.9/8.4,
  AGENTS, quality-gates, architecture, glossaries, CHANGELOG, facts/overview/
  Russian doc/amendments.
- Final wave runs the full eight-cell `scripts/run-test-matrix.sh -j 64` once;
  expected facts: capabilities 237 -> 238, requirements 1 876 -> 1 881,
  scenarios 5 696 -> 5 716, ADRs 118 -> 119, archived 410 -> 411; headers 630
  (577+53), source_cpp 274, CLI 23 unchanged.

Post-archive fact refresh: see `amendment.md` for the refresh.
