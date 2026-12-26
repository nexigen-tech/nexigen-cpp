# Design

## Context

See `proposal.md` — Why. Baseline facts on `HEAD 57dc2372`: 19 modules, 630
headers (577+53), 274 `source_cpp`, 23 CLI, 231 capabilities, 1 848
requirements, 5 584 scenarios, 112 ADRs, 404 archived changes; 19 schemas
(15 config), 13 contracts; scenario map 2 746/5 584=49.18 %; 70 gates/231 risk
floors.

Current chrono config surface:

- `ProviderConfig` (`include/nexigen/chrono/provider_config.hpp`):
  `std::chrono::nanoseconds collect_interval{0}`, `runtime::ThreadSpec
  worker_thread`, `ProviderKind kind{daemon}`; no `validate()`; JSON
  `to_json`/`from_json` in `src/chrono/provider_config.cpp` accepts
  `collect_interval_ns`, legacy `core_mask`, `worker_thread`, `kind`;
  `chrono::Provider` constructors accept `const ProviderConfig&` (template
  with `Sink`, private `SinkBinding` ctor); `ChronoWorker` validates
  `worker_thread` on start; settings `chrono-config` schema covers
  `chrono.json` fields (`loaded`, `collect_interval_ns`, `worker_thread`,
  `kind`, `segment_name`, `required_domains`, `stale_after_ns`,
  `holdover_ns`, `diagnostics`) and generated validator validates partial
  settings in `src/chrono/settings.cpp`.
- `TimeBaseDaemonConfig` (`include/nexigen/chrono/time_base_daemon_config.hpp`,
  ~180 lines): 15 public fields (`segment_name`, `publish_interval`,
  `max_residual_ns`, `publish_tsc`, `sync_mode`, `time_sync`,
  `holdover_window`, `record_session_path`, `history_path`,
  `telemetry_spool_path`, `telemetry_spool_max_bytes`, `domains`,
  `main_thread`, `bg_thread`, `lock_memory`); nested `HardwareDomainConfig`
  (6 public fields: name/uuid/access/nominal_hz/mode/simulate); validation in
  `src/chrono/time_base_daemon_config.cpp`: `valid_config` (publish interval
  >0, holdover_window ≥0, spool budget >0, time_sync max_step/max_rate/
  min_window ≥0, main/bg thread `validate()`, non-empty domain name), JSON
  field checks, `load_time_base_daemon_config` returns NotFound/InvalidArgument/
  SystemError and leaves out unchanged on failure; `nexigen-chronod` loads then
  passes raw config to telemetry/runtime helpers.
- Unified guardrail from `config-api-guardrail` (ADR 0114) prerequisite; chrono
  rows/rules extend it.

## Goals / Non-Goals

**Goals:**

- Immutable `ValidatedProviderConfig`, `ValidatedTimeBaseDaemonConfig` with
  factories in existing headers; private centralized invariant unit; validated
  provider/chronod paths while raw DTOs/overloads delegate compatibly.
- Register standalone provider and time-base daemon JSON dialects with
  schemas/examples/profiles/generated validators/field coverage/conformance.
- Preserve chrono loader/provider/daemon behavior, defaults, errors and hot
  paths; no new public headers.

**Non-Goals:**

- No new public header/module/rank/target/CLI/`source_cpp`; no change to
  `chrono-config`/`chrono.json` schema or platform contracts.
- No validation-rule tightening beyond rules currently enforced by
  worker/loader/time-base config; no removal of raw DTOs/overloads; no
  placement field renames; no validated `HardwareDomainConfig` public header
  (nested domains validated via parent/factory, raw `HardwareDomainConfig`
  remains value DTO).

## Decisions

### D1. Validated types/factories

- `provider_config.hpp`:
  `class ValidatedProviderConfig` private fields/accessors
  (`collect_interval()`, `worker_thread()`, `kind()`, `to_string()`), private
  ctor/friend factory:
  `core::Result<ValidatedProviderConfig>
  make_validated_provider_config(const ProviderConfig&,
  std::string_view* failure_field = nullptr) noexcept`.
- `time_base_daemon_config.hpp`:
  `class ValidatedTimeBaseDaemonConfig` with read-only accessors mirroring all
  15 fields/domain list and `to_string()`; private storage/ctor; factory
  `make_validated_time_base_daemon_config(const TimeBaseDaemonConfig&,
  std::string_view* failure_field = nullptr) noexcept`.
- Existing headers only; no new public headers/header count change; no JSON on
  validated types (serialization stays raw DTOs); validated values immutable
  and copyable/movable; `to_string()` matches raw diagnostics.

### D2. Centralized invariants

`src/chrono/chrono_config_validation.hpp` (private inline helpers included by
existing `src/chrono/*.cpp`; no new `source_cpp`):
- Provider: `worker_thread.validate()` (CPU-only/empty semantics as current
  ChronoWorker); `collect_interval` bounds if any existing validator enforces
  (zero allowed disables worker; negative invalid); `kind` valid enum value;
  field tokens `worker_thread`/`collect_interval`/`kind`. Preserve behavior of
  `ChronoWorker`/tests.
- Daemon: exact rules from `valid_config` plus parser type/field checks:
  segment name non-empty/absolute? preserve existing `from_json`/`valid_config`
  acceptance; publish_interval >0, holdover_window ≥0, telemetry_spool_max_bytes
  >0, time_sync fields ≥0, main_thread/bg_thread `validate()`, domain names
  non-empty (plus existing uuid/access/mode bounds if validated in loader);
  failure tokens mapped to fields; `load_time_base_daemon_config`/legacy
  `from_json` behavior identical (missing/wrong types keep defaults/unchanged
  as current tests assert).
- Factories return `InvalidArgument`/optional field token; legacy helpers
  delegate; equivalence tests over existing valid/invalid corpus including
  defaults, domains, legacy provider `core_mask` JSON.

### D3. Provider/daemon integration

- `chrono::Provider` add `const ValidatedProviderConfig&` constructor overloads
  matching public template and private `SinkBinding` ctor; validated path uses
  accessors without re-running config invariants; raw `ProviderConfig`
  overloads validate through factory and preserve existing behavior
  (constructor may not return Status; preserve current behavior for invalid
  provider via worker start path; validated path skips only config
  revalidation, worker `ThreadSpec` still applied as before).
- `nexigen-chronod`: config loading path obtains
  `ValidatedTimeBaseDaemonConfig` via factory after `load_time_base_daemon_config`
  (or add `load_validated_time_base_daemon_config` helper preserving
  Status/out semantics); runtime/telemetry helpers/accessors consume validated
  fields; preserve NotFound/InvalidArgument/SystemError exits, `--settings`
  behavior, best-effort/required logs.
- Settings `apply_to`/`load_chrono_settings` unchanged (produce raw
  ProviderConfig); chronod/other callers may validate immediately before
  Provider construction.
- `HardwareDomainConfig` stays raw nested value; daemon factory validates
  domain names/rules and stores domains copied into validated value.

### D4. JSON schema registration and coverage

Add catalog rows (`quality/json-schemas.tsv`, `schemas_version 1`, kind
`config`, owner `chrono`, version 1, status `stable`, consumers
`chrono,clients`, ADR `0117-chrono-config-api.md`):
- `chrono-provider-config` -> `schemas/config/chrono-provider-config.schema.json`
  (keys `collect_interval_ns`, `worker_thread`, `kind`, legacy `core_mask`
  accepted; additionalProperties true matching current ignore/partial semantics)
- `time-base-daemon-config` -> `schemas/config/time-base-daemon-config.schema.json`
  (daemon keys/bounds/domains/thread specs; matching parser types/accepted
  values; additionalProperties true where unknown ignored; verify exact strictness).
+2 catalog rows (config +2); golden valid/invalid examples; partial profiles
(+2); generated validators in existing `src/chrono/generated/` (+2 validators);
production manifests/drift/enforcement updates; field coverage manifest/probe
registry/fixtures emitter/parser/parser-partial for all properties; conformance/
parity tests including legacy `core_mask`; `chrono-config` unchanged and
`migration_candidates=0`.

### D5. Guardrail, capability, traceability, docs

- Prerequisite `config-api-guardrail`; add chrono rows to `quality/config-api.tsv`:
  `ProviderConfig` 3 members, `TimeBaseDaemonConfig` 15 members,
  `HardwareDomainConfig` 6 members, validated `ValidatedProviderConfig`/
  `ValidatedTimeBaseDaemonConfig` (`member=-`, role `validated-config`,
  ADR 0117); chrono module rules in `check_config_api.py` (validated factory
  checks; any nested/hardware constraints) + fixture tests.
- Capability `chrono/config-api` 5 requirements/20 scenarios; traceability/
  risk row (`standard`, floor 100.0, 20/20); ADR 0117
  (`0117-chrono-config-api.md`) recording validated provider/daemon, invariant
  extraction, schema registration, rejected alternatives (new headers, removing
  raw DTOs, tightened validation, validated HardwareDomainConfig type) and
  verification; docs/agents/chrono-config-api.md + chrono specs/docs/quality-
  gates/architecture/thread docs/glossaries/CHANGELOG/facts/overview/Russian
  doc/amendments.
- Expected facts after archive (cumulative): capabilities 231 -> 235,
  requirements 1 848 -> 1 867, scenarios 5 584 -> 5 660, ADRs 112 -> 116,
  archived 404 -> 408; headers 630 (577+53), `source_cpp` 274, CLI 23
  unchanged.
