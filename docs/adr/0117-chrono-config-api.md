# ADR 0117: Chrono config API — validated construction, centralized invariants and registered schemas

- **Status:** Accepted
- **Date:** 2026-12-27
- **Change:** `chrono-config-validation`
- **Specs:** `chrono/config-api`, `chrono/provider`, `chrono/time-base`,
  `chrono/chrono-settings`, `chrono/chronod-observability`
- **Decision:** Apply parse-don't-validate to chrono construction configs: add
  immutable `ValidatedProviderConfig` and `ValidatedTimeBaseDaemonConfig`
  values plus `make_validated_provider_config` and
  `make_validated_time_base_daemon_config` factories in the existing owning
  headers (`provider_config.hpp`, `time_base_daemon_config.hpp`), backed by one
  private invariant unit `src/chrono/chrono_config_validation.hpp`. The shared
  unit owns provider interval/thread/kind rules and the existing daemon
  interval, threshold, spool budget, thread-spec and hardware-domain-name rules
  without behavior drift. `chrono::Provider`, `TimeBasePublisher` and
  `nexigen-chronod` accept validated configs through validated constructor/load
  paths while raw DTOs and overloads delegate through the factories. Register
  the standalone provider and time-base daemon JSON dialects as
  `chrono-provider-config` and `time-base-daemon-config` in
  `quality/json-schemas.tsv` under `json-schema-contracts` with golden
  examples, partial profiles, generated validators in
  `src/chrono/generated/json_schema_validation.hpp`, field coverage and
  conformance/parity tests. Extend `quality/config-api.tsv` and
  `cmake/check_config_api.py` with the chrono raw/nested/validated rows and
  module rules without growing public headers, `source_cpp`, modules, CLI
  tools, platform contracts or contracts; runtime output, defaults,
  diagnostics and hot paths stay unchanged. This record names
  `chrono/config-api`, `chrono/provider`, `chrono/time-base`,
  `chrono/chrono-settings`, `chrono/chronod-observability`,
  `chrono-provider-config`, `time-base-daemon-config`, `json-schema-contracts`,
  `config-api`, `public_headers` and `header_ratio`.
- **Gates:** `openspec validate chrono-config-validation --strict`,
  `openspec validate --specs --strict`, `openspec validate --archived --strict`,
  `python3 cmake/check_config_api.py --root . --report`,
  `python3 tests/quality/config_api_gate_test.py`,
  `python3 cmake/check_json_schema_compatibility.py --root . --report`,
  `python3 cmake/check_json_contract_generated.py --root . --report`,
  `python3 cmake/check_json_schema_field_coverage.py --root . --report`,
  `python3 cmake/check_json_schema_enforcement.py --root . --report`,
  `python3 cmake/check_contract_compatibility.py --root . --report`,
  `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/gen_scenario_map.py --root . --check`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_docs_links.py --root .`,
  `scripts/run-quality-gates.sh`, sequential `scripts/validate.sh --tier ci
  --j 64` and both coverage tiers; the full eight-cell matrix is deferred to the
  final `app-settings-validation` wave.
- **Follows:** ADR 0098, ADR 0100, ADR 0101, ADR 0103, ADR 0104, ADR 0107,
  ADR 0109, ADR 0110, ADR 0111, ADR 0112, ADR 0113, ADR 0114, ADR 0115,
  ADR 0116

## Context

Chrono construction configs repeated the deferred-validation shape with
chrono-specific gaps:

- `chrono::ProviderConfig` was a mutable three-field aggregate
  (`collect_interval`, `worker_thread`, `kind`) with no `validate()` method;
  worker-thread and interval checks lived implicitly in `ChronoWorker::start()`
  and JSON parsing accepted the legacy `core_mask` placement key.
- `chrono::TimeBaseDaemonConfig` was a fifteen-field mutable aggregate with a
  nested `HardwareDomainConfig`; `valid_config`, JSON field checks and
  `load_time_base_daemon_config` privately enforced the daemon invariants, and
  `nexigen-chronod` started telemetry, history, device backends, RT placement
  and memory locking directly from the raw value.
- Standalone provider and time-base daemon JSON dialects were public
  `to_json`/`from_json` contracts but only the `chrono-config` (`chrono.json`)
  settings schema was registered.

## Decision

### D1. Immutable validated types and factories in existing headers

`provider_config.hpp` declares `ValidatedProviderConfig` with private
immutable storage, copy/move value semantics, read-only accessors
`collect_interval()`, `worker_thread()`, `kind()` and `to_string()`;
`time_base_daemon_config.hpp` declares `ValidatedTimeBaseDaemonConfig` with
private storage and read-only accessors for all fifteen daemon fields plus
`domains()`, plus `to_string()`. Each type has a private default constructor,
no public data members or setters and a `std::formatter` specialization.
`make_validated_provider_config` and `make_validated_time_base_daemon_config`
return `core::Result<Validated*Config>` and accept an optional
`std::string_view* failure_field` sink. Success preserves every field,
default, nested hardware domain and diagnostic text; failure returns
`ErrorCode::InvalidArgument`, writes the canonical field token and produces no
partial value. No new public header is added; public headers stay 577 / 630.

### D2. One private invariant unit and legacy compatibility

`src/chrono/chrono_config_validation.hpp` is private to `src/chrono/*.cpp` (not
installed, never included from a public header, no new `source_cpp`) and is the
single authority for:

- provider: non-negative `collect_interval` (zero disables the worker),
  `worker_thread.validate()` (CPU-only/empty placement semantics), and a known
  `ProviderKind` enumerator (`collect_interval`, `worker_thread`, `kind`
  tokens);
- daemon: `publish_interval > 0`, `holdover_window >= 0`,
  `telemetry_spool_max_bytes > 0`, non-negative `time_sync` thresholds,
  valid `main_thread`/`bg_thread` thread specs and non-empty names on every
  declared hardware domain (`publish_interval`, `holdover_window`,
  `telemetry_spool_max_bytes`, `time_sync.max_step_ns`,
  `time_sync.max_rate_ppm`, `time_sync.min_window_ns`, `main_thread`,
  `bg_thread`, `domains` tokens) in the historical `valid_config` order.

`ProviderConfig::validate()` and `TimeBaseDaemonConfig::validate()` delegate to
this unit. `load_time_base_daemon_config` keeps its
`NotFound`/`InvalidArgument`/`SystemError` error codes and unchanged-output
semantics, validates the generated partial schema before projection and the
centralized invariants through the factory. `load_validated_time_base_daemon_config`
returns the immutable value with the same error distinctions.

### D3. Provider, publisher and chronod integration

`chrono::Provider` gains validated-config constructor overloads (public
template and private `SinkBinding` paths) that consume the accessors without
re-running invariants; raw `ProviderConfig` overloads validate through the
factory first while keeping the raw fallback so an invalid provider still
surfaces through `ChronoWorker::start()` as before. `TimeBasePublisher` gains a
validated constructor overload copying accessors without re-running invariants;
the raw constructor stays compatible. `nexigen-chronod` obtains
`ValidatedTimeBaseDaemonConfig` through the factory after applying settings
file and CLI overrides and consumes its accessors for runtime thread setup,
memory locking, telemetry/spool startup, history path, device backends and
publisher construction; missing/malformed/invalid file errors and CLI messages
are preserved. `chronod_telemetry` gains a validated `start` overload while the
raw overload validates through the factory. `load_chrono_settings`/`apply_to`
stay unchanged and produce raw `ProviderConfig` values accepted by the
validated factory.

### D4. Registered chrono JSON schemas, validators and coverage

`quality/json-schemas.tsv` gains two config rows under owner `chrono`, version
1, status `stable`, consumers `chrono,clients`, ADR `0117-chrono-config-api.md`:

- `chrono-provider-config` →
  `schemas/config/chrono-provider-config.schema.json` (keys
  `collect_interval_ns`, `worker_thread`, `kind`, legacy `core_mask`;
  `additionalProperties: true`);
- `time-base-daemon-config` →
  `schemas/config/time-base-daemon-config.schema.json` (all daemon keys,
  nested `time_sync`, `hardware_domain` and `thread_spec` definitions;
  `additionalProperties: true`).

The catalog grows 25 → 27 schemas (config 21 → 23); `json-schema-catalog` and
`platform-contracts` stay at 13 contracts. Golden valid/invalid examples live
under `schemas/examples/<schema>/`; each schema has a `partial` profile in
`quality/json-schema-profiles.tsv`; generated validators/profile functions are
emitted in `src/chrono/generated/json_schema_validation.hpp` and consumed by
the provider/daemon `from_json` and daemon loader before projection.
`quality/json-schema-field-coverage.tsv`,
`tests/contracts/fixtures/field-coverage-probes.tsv` and conformance/parity
tests cover every property path with emitter, parser and parser-partial
directions; `chrono-config` (`chrono.json`) stays unchanged.

### D5. Guardrail, traceability and docs

`quality/config-api.tsv` registers `ProviderConfig` (3 members),
`TimeBaseDaemonConfig` (15 members), `HardwareDomainConfig` (6 members) and the
two validated types (`member = -`, role `validated-config`, ADR 0117).
`cmake/check_config_api.py` `MODULE_RULES["chrono"]` requires the nested
`time_sync`/`domains` policy members and forbids flattened placement
duplicates (`core_mask`, `bg_cpu_affinity`, `background_cpus`). Traceability
and risk rows bind `chrono/config-api` at 20/20 scenarios with floor 100.0;
`docs/agents/chrono-config-api.md`, chrono specs/docs, architecture/thread
docs, quality-gates, glossaries, CHANGELOG, facts and amendments record the
wave.

## Rejected alternatives

- **New public config headers for validated types:** rejected; adding headers
  raises the public-header budget and breaks the existing-header ownership
  rule. Validated values live beside their raw DTOs.
- **Removing raw DTOs/overloads:** rejected; existing consumers, settings
  mapping and JSON serialization use the mutable aggregates and must keep
  compiling unchanged.
- **Tightening validation beyond current loader rules:** rejected; validation
  preserves the existing `valid_config`/parser acceptance and error codes so
  defaults, tests and CLI behavior do not drift.
- **A separate validated `HardwareDomainConfig` public type:** rejected;
  nested domains are validated with their parent and copied into the validated
  daemon value while raw `HardwareDomainConfig` stays the JSON DTO.

## Verification

Sequential gates listed above, chrono/chronod unit and contract tests,
generated-validator/field-coverage/enforcement gates, guardrail fixture tests
and both coverage tiers verify the decision; the full eight-cell matrix is
deferred to the final `app-settings-validation` wave.
