# App settings validation

This page documents the immutable validated application/supervision settings,
the additive strict fail-closed loader boundary and the preserved best-effort
policy recorded in **ADR 0119** and capability `app/validated-settings`.

## Policy

`app::Settings`, `app::SupervisionSettings` and
`SupervisionSettings::Claim` are immutable loader snapshots with private
storage, read-only accessors, nested builders and `with_*` update helpers;
loaders populate them through module-owned builders/staging while best-effort
merge semantics stay unchanged (ADR 0121). The strict boundary is layered on
top of them for startup consumers; it does **not** tighten the existing
`load_logging_settings`/`load_metrics_settings`/`load_tracing_settings`/
`load_chrono_settings`/`load_supervision_settings`/`load_app_settings`
contracts. Those loaders still return diagnostics and partial best-effort
values exactly as documented. `generate_suite_telemetry_profile` deliberately
uses best-effort `load_app_settings` to write partial/default snapshot
profiles and is the documented exception to strict startup validation.

## Validated types and factories

Both validated types live in the existing owning headers; no new public
header is added.

- `include/nexigen/app/supervision_settings.hpp`:
  `ValidatedSupervisionSettings` with private immutable copies and read-only
  accessors `checkpoint_service()`, `health_service()`, `claim()`,
  `function_group()`, `trigger_service()`, `loaded()`, plus `to_string()`,
  ADL `to_json` and `std::formatter`. Construction uses the nested `Builder`,
  static `from_json`, or
  `make_validated_supervision_settings(const SupervisionSettings&,
  std::string_view* failure_field = nullptr)`, returning
  `core::Result<ValidatedSupervisionSettings>`. The factory rejects non-empty
  diagnostics (the first non-empty diagnostic field, or `supervision`),
  a negative `claim.interval` (`claim.interval`) and a `function_group`
  longer than `kSmStatusNameBytes` (`function_group`) in that canonical
  order. Run-scoped override scope/length validation remains in
  `resolve_supervision_channels` because it requires the suite run id; this
  preserves valid standalone explicit names and the historical transport
  error paths for over-long service overrides.
- `include/nexigen/app/app_settings.hpp`: `ValidatedAppSettings` with
  private immutable copies of `app_name`, `logging`, `metrics`, shared
  `shared_ptr<const tracing::Settings>` storage, `chrono`, `background_cpus`,
  `app_id` and `ValidatedSupervisionSettings supervision`. Accessors are
  `app_name()`, `app_id()`, `background_cpus()`, `logging()`, `metrics()`,
  `tracing()`, `chrono()` and `supervision()`, preserving the tracing
  shared-storage/defaults semantics and copy sharing. Construction uses the
  nested `Builder`, static `from_json`/`to_json`, or the factory
  `make_validated_app_settings(const Settings&, std::string_view* failure_field
  = nullptr)`; the factory rejects any diagnostics in logging, metrics, tracing, chrono or
  supervision and delegates supervision invariants to the supervision factory;
  `validate_app_settings(const Settings&)` is the status-only spelling.
  Both types have `to_string()`, free `to_string`, `std::formatter` and ADL
  `to_json` parity with the best-effort loader `Settings` aggregate for clean
  settings (ADR 0120).

Builder build, validated `from_json` and settings factories return
`ErrorCode::InvalidArgument` on failure and leave no partially validated value.

## Strict fail-closed loaders

- `load_validated_supervision_settings(const core::SettingsPath&,
  ValidatedSupervisionSettings& out) noexcept -> core::Status` loads through
  the preserved best-effort `load_supervision_settings` into a local temporary,
  keeps missing-file default/empty/`loaded = false` semantics, propagates
  `SystemError` for unreadable files and `InvalidArgument` for malformed or
  diagnosed content, and validates through the factory before assigning `out`.
  Any failure leaves `out` unchanged.
- `load_validated_app_settings(const AppSettingsPaths&, bool apply_environment
  = true) noexcept -> core::Result<ValidatedAppSettings>` loads through
  `load_app_settings` into a local temporary, propagates its `SystemError` /
  `InvalidArgument` failures, validates through the factory and returns no
  partial validated value on failure.

## Startup and channel integration

- `resolve_supervision_channels(const ValidatedSupervisionSettings&, run_id,
  app_id, app_name, environment_function_group)` is the only public resolver
  and preserves the former resolver's convention, explicit override, run-scope,
  claim and error semantics; the raw `SupervisionSettings` overload is removed
  (ADR 0120).
- `src/app/settings_bootstrap.cpp` validates loaded settings after CLI
  identity/level overrides, carries the immutable `ValidatedAppSettings` into
  `Application`, and `ApplicationSupervision::initialize` consumes the
  validated supervision accessors. Its internal detail convenience overload
  taking `SupervisionSettings` validates through
  `make_validated_supervision_settings` and delegates to the validated overload.
  `Application` consumes that validated value before `TelemetryCore::initialize`
  and supervision construction, preserving exact error codes/messages. The
  `TelemetryCore` command-line `initialize` path validates after mapping/CLI
  overrides. The retained `TelemetryCore::initialize(const Settings&)` and
  logger `initialize(const Settings&)` convenience overloads are documented
  best-effort settings conveniences: they map and validate internally through
  subsystem builders/factories (or preserve the documented degraded startup),
  and are not raw construction-config APIs.
- `src/exec/control/execution_manager.cpp` validates the final snapshot
  settings; `src/exec/suite/suite_telemetry_profile.cpp` keeps the documented
  best-effort exception for partial/default profile generation.

## Config API guardrail and schemas

`quality/config-api.tsv` registers module `app` rows:

- immutable `validated-loader` snapshots (ADR 0121): `Settings`,
  `SupervisionSettings` and nested `SupervisionSettings::Claim` with nested
  builders (`Settings::Builder`, `SupervisionSettings::Builder`,
  `SupervisionSettings::Claim::Builder`) and read-only accessors;
- validated `ValidatedSupervisionSettings` and `ValidatedAppSettings`
  (`member = -`, role `validated-config`) with their nested builders
  (`builder-setter`/`builder-build` rows), all with ADR 0120;
- **0 raw rows**; module report is 10 types, 42 rows, 2 validated
  configs, 0 policy types, 3 loader type records, 5 builders and 2 headers.

`cmake/check_config_api.py` extracts qualified nested type definitions
(`Outer::Inner`) and nested builder methods using its comment/string-safe scan,
and `MODULE_RULES["app"]` requires nested `claim` on `SupervisionSettings`,
forbids flattened `claim_channel`/`claim_event`/`claim_interval` fields and
verifies validated immutability/factories and exact builder rows. The fixture
suite in `tests/quality/config_api_gate_test.py` exercises nested extraction,
reintroduced raw APIs/shims, builder drift and stale-row failures.

`application-config` and `supervision-config` remain registered in
`quality/json-schemas.tsv` with unchanged schemas, examples, profiles,
generated validators and field coverage; no new schema row or platform
contract is added.

## Verification

Run:

```sh
python3 cmake/check_config_api.py --root . --report
python3 tests/quality/config_api_gate_test.py
python3 cmake/check_json_schema_compatibility.py --root . --report
python3 cmake/check_json_contract_generated.py --root . --report
python3 cmake/check_json_schema_field_coverage.py --root . --report
python3 cmake/check_json_schema_enforcement.py --root . --report
python3 cmake/check_traceability.py --root .
python3 cmake/gen_scenario_map.py --root . --check
python3 cmake/check_ratchet.py --root .
scripts/run-quality-gates.sh
```

The final wave then runs sequential `scripts/validate.sh --tier ci --j 64`,
both coverage tiers `-j 64` and the canonical full eight-cell
`scripts/run-test-matrix.sh -j 64`. Targeted suites are
`nexigen_app_tests`, `nexigen_app_runtime_com_tests`,
`nexigen_exec_telemetry_tests` and the config API gate/selftest.

## Related records

- `docs/adr/0120-retire-raw-config-api.md`
- `docs/adr/0119-app-settings-validation.md`
- `docs/adr/0114-config-api-guardrail.md`
- `docs/adr/0113-validated-logger-config.md`
- `docs/adr/0115-metrics-config-api.md`
- `docs/adr/0116-tracing-config-api.md`
- `docs/adr/0117-chrono-config-api.md`
- `docs/adr/0118-com-spool-config-api.md`
- `docs/agents/config-api.md`
- `docs/agents/architecture-rules.md` rule 7.9
- `docs/agents/quality-gates.md`
- `quality/config-api.tsv` (module `app` rows)
- `openspec/specs/app/validated-settings/spec.md`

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
`check_json_schema_enforcement.py`; public headers stay 497/551/54 and
`source_cpp` is 283.
