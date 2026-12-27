# Design

## Context

See `proposal.md` — Why. Current app boundary on `HEAD 57dc2372`:

- `app::Settings` (`include/nexigen/app/app_settings.hpp`): public aggregate
  fields `app_name`, `logging::Settings`, `metrics::Settings`,
  `shared_ptr<const tracing::Settings> tracing_storage`, `chrono::Settings`,
  `runtime::CpuSet background_cpus`, `core::AppId app_id`,
  `SupervisionSettings supervision`; methods `tracing()`, `set_tracing()`,
  `to_string`; `load_app_settings` resets out, calls six subsystem/application
  loaders (`logging`, `metrics`, `tracing`, `chrono`, `supervision`,
  `application`) best-effort and aggregates status (`SystemError` > any
  `InvalidArgument` > OK); no `from_json`.
- `SupervisionSettings` (`include/nexigen/app/supervision_settings.hpp`):
  public fields `checkpoint_service`, `health_service`, nested `Claim
  {channel,event,interval}`, `function_group`, `trigger_service`, `loaded`,
  `diagnostics`; `from_json` strict all-or-nothing atomic with generated
  `supervision-config` partial schema validator; `load_supervision_settings`
  best-effort merge recording diagnostics; `resolve_supervision_channels`
  validates run-scope/overrides/conventions at resolution and returns
  `Result<SupervisionChannels>` with `InvalidArgument`; `Application` uses
  `load_app_settings`/diagnostics and `resolve_supervision_channels`.
- `suite_telemetry_profile.cpp::load_profile_settings` intentionally
  `static_cast<void>(app::load_app_settings(..., false))` to write
  partial/default profile snapshots; comment documents exception.
- Existing schemas `application-config` (background_cpus array, additional
  properties true) and `supervision-config` (lenient settings schema)
  registered/validated via generated validators (ADR 0107-0112).
- Unified guardrail `quality/config-api.tsv`/`check_config_api.py` (ADR 0114)
  currently handles flat type names; nested `SupervisionSettings::Claim`
  requires qualified nested type extraction; module `app` rows/rules added.

## Goals / Non-Goals

**Goals:**

- Add immutable `ValidatedSupervisionSettings`/`ValidatedAppSettings` values and
  factories in existing headers; strict fail-closed wrappers over preserved
  best-effort loaders; validated channel resolution/startup consumption; nested
  qualified type guardrail support; no new public headers/source files.
- Preserve all existing best-effort loader contracts/diagnostics/partial
  behavior and `suite_telemetry_profile` exception; no global tightening of
  subsystem loaders.

**Non-Goals:**

- No change to `load_app_settings`/`load_supervision_settings` best-effort
  behavior, diagnostics formats, `application-config`/`supervision-config`
  schemas, or CLI override precedence.
- No new public header/module/rank/target/CLI/`source_cpp`; no runtime
  hot-path changes; no removal of raw types/overloads; no validated subsystem
  `Settings` re-implementation (validated app value wraps/owns copies).

## Decisions

### D1. Validated types/factories

- `supervision_settings.hpp`:
  `class ValidatedSupervisionSettings` private copies of override strings/claim
  interval, accessors (`checkpoint_service()`, `health_service()`, `claim()`,
  `function_group()`, `trigger_service()`, `to_string()`), private ctor/friend
  factory:
  `core::Result<ValidatedSupervisionSettings>
  make_validated_supervision_settings(const SupervisionSettings&,
  std::string_view* failure_field = nullptr) noexcept`.
  Factory rejects `!settings.diagnostics.empty()`, validates override bounds
  consistent with resolution (`function_group` ≤ `kSmStatusNameBytes`, service
  override strings ≤250/non-NUL? preserve acceptance for strings later checked
  by run scope; never reject valid standalone explicit names), claim interval
  nonnegative/representable; field token e.g. diagnostic field or
  `supervision`. Empty/loaded=false defaults valid.
- `app_settings.hpp`:
  `class ValidatedAppSettings` private fields/copies (app_name, app_id,
  background_cpus, logging::Settings, metrics::Settings,
  shared_ptr<const tracing::Settings> or tracing::Settings copy, chrono::Settings,
  ValidatedSupervisionSettings supervision), accessors (`app_name()`, `app_id()`,
  `background_cpus()`, `logging()`, `metrics()`, `tracing()`, `chrono()`,
  `supervision()`, `to_string()`), private ctor/friend factories:
  `core::Result<ValidatedAppSettings>
  make_validated_app_settings(const Settings&,
  std::string_view* failure_field = nullptr) noexcept` and
  `core::Status validate_app_settings(const Settings&) noexcept` (returns
  `InvalidArgument` if any subsystem diagnostics exist or supervision factory
  fails; `SystemError` not applicable to already-populated Settings).
  Factory builds validated supervision via its factory and rejects any
  non-empty diagnostics in logging/metrics/tracing/chrono/supervision; copies
  clean settings; tracing accessor uses shared storage semantics preserving
  copy sharing.
- No new public header; private fields/ctors/no setters; immutable copy/move;
  raw `Settings`/`SupervisionSettings` remain loader DTOs with public fields.

### D2. Strict loaders and preserved best-effort contract

- Add `load_validated_supervision_settings(const core::SettingsPath&,
  ValidatedSupervisionSettings& out) noexcept -> core::Status`: call existing
  best-effort `load_supervision_settings` into local, map missing file/default
  valid; if status fails return status without assigning out; else factory
  validate and assign only on success.
- Add `core::Result<ValidatedAppSettings>
  load_validated_app_settings(const AppSettingsPaths&, bool apply_environment = true) noexcept`:
  call existing `load_app_settings` into local temp; if status failure return
  it (preserve `SystemError`/`InvalidArgument`) and discard temp; else factory
  validate and return/error; no partial validated value.
- Existing `load_app_settings`/`load_supervision_settings` unchanged
  (best-effort partial + diagnostics) for diagnostics consumers and
  `suite_telemetry_profile`; document suite profile exception in design/ADR/
  docs and test it remains best-effort.
- Decision recorded: do **not** make best-effort loaders fail-closed; strict
  boundary is additive. If future policy wants stricter default loaders, it
  requires separate ADR/spec migration.

### D3. Startup/channel integration

- `supervision_channels`: add
  `resolve_supervision_channels(const ValidatedSupervisionSettings&, run_id,
  app_id, app_name, env_function_group)` overload mapping validated accessors
  into existing resolution logic; raw `SupervisionSettings` overload remains
  compatible and unchanged for existing callers/tests (or delegates for
  diagnostic-free inputs with identical results).
- `Application`/`ApplicationSupervision`/`settings_bootstrap`: after existing
  `load_app_settings`/CLI identity/level overrides (which preserve diagnostics
  text on failure), construct `ValidatedAppSettings` (or use
  `load_validated_app_settings` where diagnostics text not needed) before
  constructing supervision/policies; preserve exact error codes/messages for
  failed settings; `ApplicationSupervision::initialize` uses validated
  supervision accessors. `TelemetryCore` receives validated app settings or
  keeps Settings copy validated at boundary; no hot-path changes.
- `execution_manager`/`suite_telemetry_profile`: execution_manager already
  fails on load status; keep behavior (can use validated path);
  `suite_telemetry_profile` keeps best-effort as documented exception.

### D4. Guardrail, schema compatibility, tests

- Extend `quality/config-api.tsv` module `app`: `Settings` 8 raw members
  (app_name/logging/metrics/tracing_storage/chrono/background_cpus/app_id/
  supervision), `SupervisionSettings` 7 raw members, `SupervisionSettings::Claim`
  3 raw members; `ValidatedSupervisionSettings`/`ValidatedAppSettings` rows
  `member=-` role `validated-config` ADR 0119.
- Extend `cmake/check_config_api.py` type extraction/pattern to allow qualified
  nested type names (`Outer::Inner`) by locating nested struct/class bodies
  safely (comment/string masked); module app rules require nested `claim`
  member in SupervisionSettings and validated factories; fixture tests update.
- Existing `application-config`/`supervision-config` JSON schemas unchanged
  (`migration_candidates=0`); generated validators/profiles/field coverage
  remain current; strict validation consumes same contract; no new schema rows.
- Tests: strict/validated factory equivalence (clean settings), diagnostics
  rejection, invalid override bounds/claim atomic failure, strict loader
  no-partial-output vs best-effort partial behavior, `resolve_supervision_channels`
  parity raw vs validated, Application startup error/diagnostic preservation,
  suite profile exception, immutability/copy sharing, serialization/to_json/
  toString parity.

### D5. Capability, traceability, ADR/docs, final verification

- Capability `app/validated-settings` 5 requirements/20 scenarios; traceability
  row/test ids + risk row (`standard`, floor 100.0, 20/20); ADR 0119
  (`0119-app-settings-validation.md`) recording strict boundary vs preserved
  best-effort decision, rejected alternatives (globally fail-closed loaders,
  removing diagnostics/loaded fields, new public headers, immutable copy of all
  subsystem validated configs) and verification; docs/agents/
  app-settings-validation.md; update app/settings & loader docs/specs,
  architecture rules/AGENTS, quality-gates, architecture, glossaries,
  CHANGELOG, facts/overview/Russian doc/amendments.
- Final wave runs full eight-cell `scripts/run-test-matrix.sh -j 64` once after
  all prior waves; earlier waves run static gates/targeted/CI/coverage only.
- Expected facts after archive (cumulative final): modules 19; headers 630
  (577+53); source_cpp 274; CLI 23; capabilities 231 -> 237; requirements
  1 848 -> 1 876; scenarios 5 584 -> 5 696; ADRs 112 -> 118; archived changes
  404 -> 410; contracts 13.
