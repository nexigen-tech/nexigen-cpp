# Proposal

## Why

Chrono construction configs show the same deferred-validation/mutable-aggregate
shape with additional gaps:

- `chrono::ProviderConfig` (`provider_config.hpp`) is a 3-field public struct
  (`collect_interval`, `worker_thread`, `kind`); it has no `validate()` method;
  worker-thread/interval/kind behavior is checked implicitly in
  `ChronoWorker`/`Provider`/settings loader; JSON parsing accepts legacy
  `core_mask` placement key (`src/chrono/provider_config.cpp`);
- `chrono::TimeBaseDaemonConfig` (`time_base_daemon_config.hpp`) is a large
  mutable aggregate (15 fields including `thread_spec main_thread/bg_thread`,
  hardware domain vector, spool/history paths, sync/holdover thresholds); its
  validation lives in private `valid_config`/`from_json`/loader in
  `src/chrono/time_base_daemon_config.cpp` and is invoked only by
  `load_time_base_daemon_config`; `nexigen-chronod` starts all telemetry/clock
  machinery from the raw config;
- `HardwareDomainConfig` is a nested mutable value inside daemon domains;
- standalone provider and time-base-daemon JSON dialects are public
  `to_json`/`from_json` contracts but not in `quality/json-schemas.tsv`; only
  the `chrono-config` (`chrono.json` settings) schema is registered;
- `nexigen-chronod` can only detect invalid configs late in loader/startup.

Chrono is the third validation wave: smaller than metrics/tracing for provider
config but with a large, invariant-heavy daemon config and a missing external
JSON schema. It adds immutable validated provider/daemon configs/factories,
centralized invariants, validated provider/chronod consumption, two registered
chrono config JSON schemas with generated validators/coverage, and rows in the
unified guardrail from `config-api-guardrail`.

Baseline on clean `HEAD 57dc2372` (after `validated-logger-config`): 19
modules, 630 headers (577 public + 53 detail), 274 `source_cpp`, 23 CLI tools,
231 capabilities, 1 848 requirements, 5 584 scenarios, 112 ADRs, 404 archived
changes; scenario map 2 746 / 5 584 = 49.18 %; 13 contracts; 19 JSON schemas.

## What Changes

- **Immutable validated chrono configs in existing headers:**
  `ValidatedProviderConfig` (`provider_config.hpp`) and
  `ValidatedTimeBaseDaemonConfig` (`time_base_daemon_config.hpp`) with private
  storage/read-only accessors/factories `make_validated_provider_config`,
  `make_validated_time_base_daemon_config`; nested domains represented by
  validated/read-only access or validated copies; no new public headers.
- **Centralized private invariants:**
  `src/chrono/chrono_config_validation.hpp` extracts/declares provider rules
  (worker ThreadSpec validation, interval/kind acceptance) and daemon rules
  from `valid_config`/loader (publish interval >0, holdover ≥0, time-sync
  threshold bounds, spool budget >0, main/bg thread specs, non-empty hardware
  domain names/bounds), preserving existing `load_time_base_daemon_config`
  error codes (`NotFound`/`InvalidArgument`/`SystemError`) and output
  untouched-on-failure semantics.
- **Production integration:** `chrono::Provider` validated-config constructor
  overloads (public template + internal `SinkBinding`); raw `ProviderConfig`
  overloads delegate through factory preserving behavior; `nexigen-chronod`
  loads config then obtains `ValidatedTimeBaseDaemonConfig` via factory before
  applying runtime threads/telemetry/history/lock memory, preserving CLI errors;
  settings `apply_to`/loader map to raw config and validate as before.
- **JSON schema registration:** add `chrono-provider-config` and
  `time-base-daemon-config` config schemas (catalog count +2, measured at
  implementation) with ADR 0117, valid/invalid examples (legacy provider
  `core_mask` accepted), `partial` profiles, generated validators in existing
  `src/chrono/generated/`, production manifest updates, field coverage
  emitter/parser/parser-partial rows/probes/fixtures, conformance/parity tests;
  `chrono-config` unchanged.
- **Unified guardrail/traceability/docs:** add chrono rows (`ProviderConfig` 3,
  `TimeBaseDaemonConfig` 15, `HardwareDomainConfig` 6 raw members; 2 validated
  types) and module rules to `quality/config-api.tsv`/`check_config_api.py`
  (depends `config-api-guardrail`); capability `chrono/config-api` (5 req/20
  scenarios), traceability/risk row, ADR 0117, docs, specs, CHANGELOG, facts/
  overview/Russian doc/amendments.
- No runtime behavior/default/hot-path change; no new public header/module/
  target/CLI/`source_cpp`; contracts 13.

## Capabilities

### New Capabilities

- `chrono/config-api`: immutable validated provider/daemon configs and
  factories, centralized invariants, validated provider/chronod paths, two
  registered chrono config JSON schemas and unified guardrail/docs (5
  requirements, 20 scenarios).

### Modified Capabilities

_None in the new-capability delta; affected chrono specs are updated in place
for validated construction/JSON dialects as recorded in ADR 0117._

## Impact

- **Performance/latency/memory:** cold config/daemon load only; no hot-path
  allocation/latency or behavior change.
- **Code/build:** existing `include/nexigen/chrono/{provider_config,
  time_base_daemon_config,provider}.hpp`,
  `src/chrono/{provider_config,time_base_daemon_config,settings}.cpp`,
  `tools/nexigen-chronod/main.cpp`/`chronod_telemetry.hpp`, callers/tests;
  private `src/chrono/chrono_config_validation.hpp`; no new public header or
  `source_cpp`.
- **JSON schemas/gates:** `quality/json-schemas.tsv` (+2),
  `schemas/config/{chrono-provider-config,time-base-daemon-config}.schema.json`,
  examples, profiles (+2 partial), field coverage + probes/fixtures, generated
  validators/manifests, guardrail rows/rules, traceability/risk rows, scenario
  map/floors.
- **Specs/docs:** new `chrono/config-api` spec; ADR 0117; chrono specs/docs,
  architecture/thread docs, quality-gates, glossaries, CHANGELOG, facts/
  overview/Russian doc/amendments.
- **Gates:** `openspec validate chrono-config-validation --strict`;
  `check_config_api --report`; JSON schema compatibility/generated/field-
  coverage/enforcement gates; chrono/chronod tests; quality gates; sequential
  CI/coverage (full eight-cell matrix deferred to the final
  `app-settings-validation` wave).
- **Expected facts after archive (cumulative after guardrail + metrics +
  tracing + chrono):** modules 19; headers 630 (577+53); `source_cpp` 274; CLI
  23; capabilities **231 -> 235**; requirements **1 848 -> 1 867**; scenarios
  **5 584 -> 5 660**; ADRs **112 -> 116**; archived changes **404 -> 408**;
  contracts 13; schemas 19 -> +2 this wave.
