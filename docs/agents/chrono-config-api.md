# Chrono config API

Public chrono construction configurations are immutable validated values in
their owning chrono headers. The authoritative registry is the module `chrono`
rows of the unified `quality/config-api.tsv`; the deterministic gate is
`cmake/check_config_api.py`; rule 7.9 in
`docs/agents/architecture-rules.md`, **ADR 0117**, **ADR 0114**,
**ADR 0120** and **ADR 0121** record the policy. See `docs/agents/config-api.md` for the
cross-module schema and `MODULE_RULES` extension workflow.

## Validated types and factories

The former raw `ProviderConfig` and `TimeBaseDaemonConfig` DTOs and their
compatibility overloads are retired (ADR 0120); no alias or shim header
remains. Each validated type lives in its existing owning header (no new public
header):

| Validated type | Construction entry points | Owning header |
|---|---|---|
| `ValidatedProviderConfig` | nested `Builder`, static `from_json`/`to_json`, `make_validated_provider_config(const Settings&, ...)` | `chrono/provider_config.hpp` |
| `ValidatedTimeBaseDaemonConfig` | nested `Builder`, static `from_json`/`to_json`, `load_validated_time_base_daemon_config(path)` | `chrono/time_base_daemon_config.hpp` |

Each validated class has private immutable storage, a private default
constructor, copy/move value semantics, read-only accessors
(`collect_interval()`, `worker_thread()`, `kind()`, the fifteen daemon field
accessors plus `domains()`) and `to_string()` plus free `to_string` and
`std::formatter`. `Builder::build(...)`, static `from_json(...)` and the
validated loader/factory return `core::Result<Validated*Config>` and accept an
optional `std::string_view* failure_field` sink where applicable: success
preserves every field, default, nested `HardwareDomainConfig` and diagnostic
text; failure returns `ErrorCode::InvalidArgument`, writes the canonical field
token and produces no partial value. `HardwareDomainConfig` is an immutable `validated-policy` class with private
storage, read-only accessors (`name()`, `uuid()`, `access()`, `nominal_hz()`,
`mode()`, `simulate()`), a nested `Builder`, static `from_json`/`to_json` and
`with_*` helpers; it is validated with its parent daemon config (ADR 0121).
The best-effort loader result types (`chrono::Settings`, `Settings::Options`)
are immutable snapshots with read-only accessors, nested builders and private
`src/chrono/settings_staging.hpp` staging/friend helpers preserving partial
values/diagnostics (ADR 0121).

## Single invariant unit

`src/chrono/chrono_config_validation.hpp` is private to `src/chrono/*.cpp` (not
installed, never included by a public header; its generated validator pair is
compiled in the owner generated unit) and is the single definition of chrono
config invariants:

- provider: `collect_interval >= 0` (zero disables the worker),
  `worker_thread.validate()` (CPU-only/empty placement remains valid) and a
  known `ProviderKind` enumerator; field tokens `collect_interval`,
  `worker_thread` and `kind`;
- daemon: `publish_interval > 0`, `holdover_window >= 0`,
  `telemetry_spool_max_bytes > 0`, non-negative `time_sync` thresholds
  (`max_step_ns`, `max_rate_ppm`, `min_window_ns`), valid
  `main_thread`/`bg_thread` `ThreadSpec` and non-empty `domains[].name` in the
  historical `valid_config` order, with corresponding field tokens.

Nested builders and validated `from_json` factories delegate to this unit.
`load_validated_time_base_daemon_config` keeps its
`NotFound`/`InvalidArgument`/`SystemError` codes and returns the immutable
validated value with the same error distinctions; the former raw
`load_time_base_daemon_config` entry point is removed.

## Provider, publisher and chronod integration

- `chrono::Provider` accepts only validated config values (public template and
  private `SinkBinding` paths) and copies accessors without re-running config
  invariants; the former raw `ProviderConfig` overloads are removed.
- `TimeBasePublisher` accepts only `const ValidatedTimeBaseDaemonConfig&` and
  copies accessors without re-running daemon invariants; the former raw
  constructor is removed.
- `tools/nexigen-chronod` applies settings-file and CLI overrides, obtains
  `ValidatedTimeBaseDaemonConfig` through validated JSON/builder/factory before
  runtime thread application, memory locking, telemetry/spool startup, history
  writing and device binding. Missing/malformed/invalid file errors and CLI
  messages stay unchanged. `chronod_telemetry` exposes only the validated
  `start(const ValidatedTimeBaseDaemonConfig&, ...)` overload.
- `load_chrono_settings` remains a best-effort loader producing the
  `chrono::Settings` DTO; `make_validated_provider_config(const Settings&)`
  converts it to a validated provider value (the former raw `apply_to` path is
  removed).

## Registered JSON schemas and coverage

The two standalone chrono config dialects are registered in
`quality/json-schemas.tsv` under owner `chrono`, version 1, kind `config`,
consumers `chrono,clients`, ADR `0117-chrono-config-api.md`:

- `chrono-provider-config` →
  `schemas/config/chrono-provider-config.schema.json`
- `time-base-daemon-config` →
  `schemas/config/time-base-daemon-config.schema.json`

The schemas describe the current keys, types, bounds and
`additionalProperties: true` lenient parsers; legacy provider `core_mask` is
accepted. Golden valid/invalid examples live under
`schemas/examples/<schema>/`; each schema has a `partial` profile in
`quality/json-schema-profiles.tsv`. Generated validators/profile functions are
emitted in the paired private `src/chrono/generated/json_schema_validation.{hpp,cpp}`
outputs and consumed by
the validated provider/daemon `from_json` functions and validated loader before
projection. `quality/json-schema-field-coverage.tsv`,
`tests/contracts/fixtures/field-coverage-probes.tsv` and conformance/parity
tests cover every property path with `emitter`, `parser` and `parser-partial`
directions. `chrono-config` (`chrono.json`) stays unchanged.

## Registry rows and gate

`quality/config-api.tsv` (`# config_api 3`) registers module `chrono`
(10 types, 44 rows, 0 raw rows, 3 headers):

- immutable `validated-loader` snapshots: `Settings`,
  `Settings::Options` with nested builders (ADR 0121);
- immutable `validated-policy`: `HardwareDomainConfig` with nested builder
  (ADR 0121);
- validated types `ValidatedProviderConfig` and
  `ValidatedTimeBaseDaemonConfig` with `member = -`, role `validated-config`,
  and their nested builders (`builder-setter`/`builder-build` rows), ADR 0120.

`cmake/check_config_api.py` `MODULE_RULES["chrono"]` requires validated,
policy and loader types with nested builders and exact methods; the shared
checks enforce private immutable storage, zero public fields, no setters,
exact builder methods and rejection of old raw member rows and raw config
types/overloads/shims. Fixture tests cover the chrono rules and failure modes.

## Review checklist

- [ ] New/changed chrono config fields are exposed through the validated
      type's nested `Builder`, `from_json` and (where applicable) validated
      loader/factory; invariants live only in
      `src/chrono/chrono_config_validation.hpp`.
- [ ] JSON keeps existing keys/defaults/diagnostics and legacy `core_mask`
      acceptance; validated types stay private-storage,
      public-data/setter-free.
- [ ] `HardwareDomainConfig` remains a registered immutable
      `validated-policy` and no raw `ProviderConfig`/`TimeBaseDaemonConfig`
      DTO, overload or shim returns.
- [ ] JSON dialect changes update the catalog row, schema, examples, partial
      profile, generated validators, coverage/probes/fixtures and all schema
      gates; `chrono.json`/platform contracts stay untouched unless justified.
- [ ] Run `python3 cmake/check_config_api.py --root . --report`,
      `python3 tests/quality/config_api_gate_test.py`,
      `python3 cmake/check_json_schema_compatibility.py --root . --report`,
      `python3 cmake/check_json_contract_generated.py --root . --report`,
      `python3 cmake/check_json_schema_field_coverage.py --root . --report`,
      `python3 cmake/check_json_schema_enforcement.py --root . --report`,
      and `scripts/run-quality-gates.sh`; heavy builds/tests stay sequential
      with `-j 64`.

## Related records

- `docs/adr/0120-retire-raw-config-api.md`
- `docs/adr/0117-chrono-config-api.md`
- `docs/adr/0114-config-api-guardrail.md`
- `docs/agents/architecture-rules.md` rules 7.9 and 8.7
- `docs/agents/config-api.md`
- `docs/agents/json-schemas.md`, `docs/agents/json-schema-production-validation.md`,
  `docs/agents/json-schema-enforcement.md`
- `openspec/specs/chrono/config-api/spec.md`
- `quality/config-api.tsv` (module `chrono` rows)

## Shared validation runtime (ADR 0123)

The generated validators/profile helpers mentioned above are thin tables,
aliases and wrappers over the single private runtime
`nexigen::core::detail::json_schema` declared in existing
`include/nexigen/core/json_field.hpp` and compiled once in
`src/core/json_field.cpp`; generated owner headers are declaration-only and
paired with compiled `src/<owner>/generated/json_schema_validation.cpp` units
(`engine_copies=0`, 390 header lines ≤ 800 and 5 426 unit lines ≤ 8 000;
manifest `# production_descriptors 3`, ADR 0126).
`quality/json-schema-profiles.tsv` is the versioned `json-schema-profiles`
platform contract (14 contracts) with baseline-aware semantic enforcement in
`check_json_schema_enforcement.py`; public headers stay 500/553/53 and
`source_cpp` is 283.
