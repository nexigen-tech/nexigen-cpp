# Chrono config API

Public chrono construction configurations are cold-path value aggregates in
their owning chrono headers. The authoritative registry is the module `chrono`
rows of the unified `quality/config-api.tsv`; the deterministic gate is
`cmake/check_config_api.py`; rule 7.9 in
`docs/agents/architecture-rules.md`, **ADR 0117** and **ADR 0114** record the
policy. See `docs/agents/config-api.md` for the cross-module schema and
`MODULE_RULES` extension workflow.

## Validated types and factories

Each raw chrono config with invariants has an immutable counterpart in its
existing owning header (no new public header):

| Raw DTO | Validated type | Factory | Owning header |
|---|---|---|---|
| `ProviderConfig` | `ValidatedProviderConfig` | `make_validated_provider_config` | `chrono/provider_config.hpp` |
| `TimeBaseDaemonConfig` | `ValidatedTimeBaseDaemonConfig` | `make_validated_time_base_daemon_config` | `chrono/time_base_daemon_config.hpp` |

Each validated class has private immutable storage, a private default
constructor, copy/move value semantics, read-only accessors
(`collect_interval()`, `worker_thread()`, `kind()`, the fifteen daemon field
accessors plus `domains()`) and `to_string()` plus free `to_string` and
`std::formatter`. Factories return `core::Result<Validated*Config>` and accept
an optional `std::string_view* failure_field` sink: success preserves every
field, default, nested `HardwareDomainConfig` and diagnostic text; failure
returns `ErrorCode::InvalidArgument`, writes the canonical field token and
produces no partial value. `HardwareDomainConfig` remains the raw nested JSON
DTO and is validated/copied with its parent.

## Single invariant unit

`src/chrono/chrono_config_validation.hpp` is private to `src/chrono/*.cpp` (not
installed, never included by a public header, no new `source_cpp`) and is the
single definition of chrono config invariants:

- provider: `collect_interval >= 0` (zero disables the worker),
  `worker_thread.validate()` (CPU-only/empty placement remains valid) and a
  known `ProviderKind` enumerator; field tokens `collect_interval`,
  `worker_thread` and `kind`;
- daemon: `publish_interval > 0`, `holdover_window >= 0`,
  `telemetry_spool_max_bytes > 0`, non-negative `time_sync` thresholds
  (`max_step_ns`, `max_rate_ppm`, `min_window_ns`), valid
  `main_thread`/`bg_thread` `ThreadSpec` and non-empty `domains[].name` in the
  historical `valid_config` order, with corresponding field tokens.

Raw `ProviderConfig::validate()` and `TimeBaseDaemonConfig::validate()`
delegate to this unit. `load_time_base_daemon_config` keeps its
`NotFound`/`InvalidArgument`/`SystemError` codes and untouched-output
semantics; `load_validated_time_base_daemon_config` returns the immutable
validated value with the same error distinctions.

## Provider, publisher and chronod integration

- `chrono::Provider` exposes validated-config constructor overloads (public
  template and private `SinkBinding`) that copy accessors without re-running
  config invariants. Raw `ProviderConfig` overloads validate through the
  factory first and preserve the legacy behavior where an invalid provider
  fails through `ChronoWorker::start()`.
- `TimeBasePublisher` exposes a validated-config constructor overload that
  copies accessors without re-running daemon invariants; the raw constructor
  remains compatible.
- `tools/nexigen-chronod` applies settings-file and CLI overrides, then obtains
  `ValidatedTimeBaseDaemonConfig` through the factory before runtime thread
  application, memory locking, telemetry/spool startup, history writing and
  device binding. Missing/malformed/invalid file errors and CLI messages stay
  unchanged. `chronod_telemetry` has a validated `start` overload; the raw
  overload validates through the factory.
- `load_chrono_settings`/`apply_to` remain unchanged and produce raw
  `ProviderConfig` values accepted unchanged by the validated factory.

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
emitted in `src/chrono/generated/json_schema_validation.hpp` and consumed by
the provider/daemon `from_json` and daemon loader before projection.
`quality/json-schema-field-coverage.tsv`,
`tests/contracts/fixtures/field-coverage-probes.tsv` and conformance/parity
tests cover every property path with `emitter`, `parser` and `parser-partial`
directions. `chrono-config` (`chrono.json`) stays unchanged.

## Registry rows and gate

`quality/config-api.tsv` (`# config_api 1`) registers module `chrono`:

- raw `ProviderConfig` (3 members), `TimeBaseDaemonConfig` (15 members) and
  nested `HardwareDomainConfig` (6 members);
- validated types `ValidatedProviderConfig` and
  `ValidatedTimeBaseDaemonConfig` with `member = -`, role
  `validated-config`, ADR `0117-chrono-config-api.md`.

`cmake/check_config_api.py` `MODULE_RULES["chrono"]` requires nested
`time_sync`/`domains` policy members on `TimeBaseDaemonConfig` and forbids
flattened placement duplicates (`core_mask` on provider; `bg_cpu_affinity` and
`background_cpus` on daemon); the shared validated-type checks enforce private
immutable storage, zero public fields, no setters and matching factory
declarations. Fixture tests cover the chrono rules and failure modes.

## Review checklist

- [ ] New/changed chrono config fields go through raw DTO + validated factory;
      invariants live only in `src/chrono/chrono_config_validation.hpp`.
- [ ] Raw configs keep JSON keys/defaults/diagnostics; validated types stay
      private-storage, public-data/setter-free and declare their factories in
      the owning headers; registry rows use `member = -`.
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

- `docs/adr/0117-chrono-config-api.md`
- `docs/adr/0114-config-api-guardrail.md`
- `docs/agents/architecture-rules.md` rules 7.9 and 8.7
- `docs/agents/config-api.md`
- `docs/agents/json-schemas.md`, `docs/agents/json-schema-production-validation.md`,
  `docs/agents/json-schema-enforcement.md`
- `openspec/specs/chrono/config-api/spec.md`
- `quality/config-api.tsv` (module `chrono` rows)
