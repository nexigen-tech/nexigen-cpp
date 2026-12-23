# Proposal

## Why

Suite control-plane, status, telemetry, event, schema, and recorder channels still use global unscoped names such as `Nexigen/SM/TriggerIn`, `Nexigen/EM/State/<app>`, and optional fallback defaults, so concurrent suites collide on shared services and legacy fallbacks hide misconfiguration. The upcoming observability console and platform status snapshots require one authoritative run scope: `SuiteManifest.run_id` must be mandatory and every suite-owned channel must be strictly `Nexigen/<run_id>/...`.

## What Changes

- **Mandatory suite run identity.** `SuiteManifest.run_id` becomes a required non-empty safe identifier validated before launch; the execution manager derives one `com::RunScope` prefix and passes it to every suite process and generated configuration.
- **Canonical run-scoped channel contract.** A new `com/run-scoped-channels` capability defines `com::RunScope`, its `Nexigen/<run_id>/<stream_path>` grammar for nested and companion channels, validation of explicit overrides, and fail-fast behavior when a suite process lacks a valid scope.
- **All suite channels migrated under the suite prefix.** EM, SM, PHM, CHRN, RECD, application supervision, and status/observability channels move to `Nexigen/<run_id>/...`: `EM/Status`, `EM/State/<app>`, `EM/Health`, `EM/StateCommand*`, `EM/InitialRootStateTransitionResult`, `PHM/Status`, `PHM/<app_id>`, `PHM/<app_id>/health`, `PHM/Claim*`, `PHM/ExecutionState*`, `PHM/Recovery`, `SM/Status`, `SM/Health`, `SM/TriggerIn`, `SM/Preparation`, `SM/Recovery*`, `SM/RecoveryAck*`, `UCM/UpdateRequest`, `RecorderStatus*`, `Events`, `Schema`, `Log`, `Metrics`, `Tracing`, and `Video/<stream>`.
- **No global fallback in suite mode.** Suite components remove legacy unscoped name constants and fallback paths; configured overrides outside `Nexigen/<run_id>/...` are rejected with `InvalidArgument` instead of silently escaping or falling back. Standalone tools outside suite context may keep explicit/unscoped service names as before.
- **Recorder strictness.** A suite recorder requires a non-empty valid `run_id`; the suite `RecorderStatus`/`RecorderStatusEvent` channels have no `Nexigen/RecorderStatus*` fallback. Standalone recorder invocations without suite context may keep explicit configured service names.
- **Specification migration.** Existing capability requirements that name global channels are updated to the final run-scoped names, and `app/supervision` group state resolves through `Nexigen/<run_id>/SM/Status` (snapshot contract owned by `platform-status-snapshots`).
- **BREAKING:** All suite channels previously named `Nexigen/EM/...`, `Nexigen/SM/...`, `Nexigen/PHM/...`, `Nexigen/UCM/...`, `Nexigen/Log/nexigen`, `Nexigen/Metrics/nexigen`, `Nexigen/Tracing/nexigen`, and `Nexigen/RecorderStatus*` are replaced by `Nexigen/<run_id>/...` with no compatibility layer in suite mode; empty `SuiteManifest.run_id` is rejected; unscoped overrides are rejected in suite mode.

## Capabilities

### New Capabilities

- `com/run-scoped-channels`: canonical `Nexigen/<run_id>/...` naming, validation, nested stream derivation, override containment, no-fallback suite rules, standalone explicit naming, and `RunScope` diagnostics/serialization.

### Modified Capabilities

- `exec/app-suite`: mandatory safe manifest `run_id`, run-scoped suite channels and profile/recorder derivation, run-scoped EM health channel, uniqueness that keeps suite streams distinct, and run-scoped PHM recovery service.
- `app/supervision`: run-scoped checkpoint, health, readiness, `SM/Status` group-state, and trigger names; scoped explicit overrides; `SupervisionChannels` conversion set.
- `sm/ipc`: run-scoped current-state status channel, `TriggerIn`, transition preparation, UCM UpdateRequest, and RecoveryAck channels.
- `exec/root-function-group`: run-scoped initial machine transition result query service.
- `exec/state-client`: run-scoped suite StateClient control path and readiness inbox.
- `exec/process-lifecycle-events`: run-scoped EM lifecycle notification channel and paired wake event.
- `exec/application-state`: run-scoped readiness service helper and reporter channel.
- `phm/manifest`: run-scoped standard lifecycle channel and suite-scope validation of manifest checkpoint services.
- `phm/identity`: run-scoped claim channels (security-event publication stays owned by `platform-daemon-observability`).
- `phm/supervision`: run-scoped lifecycle channel diagnostics.
- `recorder/telemetry-capture`: mandatory suite `run_id`, scoped capture services, and no global `RecorderStatus` fallback in suite mode.
- `com/publish-subscribe`: suite mode derives all telemetry services from run identity without unscoped fallback; standalone explicit naming remains.
- `app/policies`: Iceoryx2 policy validates explicit sink overrides inside the suite scope when run-scoped.
- `logging/iceoryx2-logger`: suite-mode logger configuration rejects explicit service names outside the suite scope.
- `metrics/iceoryx2-metric-sink`: suite-mode metric sink configuration rejects explicit service names outside the suite scope.
- `tracing/iceoryx2-trace-sink`: suite-mode trace sink configuration rejects explicit service names outside the suite scope.

## Impact

- **Code and executables:** `com` adds `RunScope` and scoped resolution helpers; `app` supervision/settings bootstrap, `exec` suite/control host/logging/metrics, `sm` daemon/root lifecycle/state publication, `phmd`, `chronod`, `recd`, and status/observer channel definitions replace hardcoded global channel strings and fallback branches. `contracts::application_state_service` and `ApplicationStateReporter` require the run scope; `recorder` stays COM-free and carries `run_id` with derivation performed by the `nexigen-recd` tool.
- **APIs and artifacts:** `SuiteManifest.run_id` validation is mandatory; `com::RunScope` is a new public cold-path value type with `to_string`, `std::formatter`, and non-throwing `to_json`/`from_json`; generated `recd.json`, suite telemetry profiles, supervision snapshots, and process environment consistently carry the validated run scope. Suite launching with an empty/unsafe `run_id` or an out-of-scope explicit channel fails with `InvalidArgument` before transport open or process launch.
- **Performance/latency/allocation:** Channel names are validated and derived once during cold startup/configuration; per-message hot paths use unchanged pre-opened transport handles and precomputed service names with **0 ns added latency and 0 heap allocations** on producer/tick paths. Startup allocation increases only by the fixed `RunScope` prefix strings (typically < 128 bytes per component) and short-lived validation copies; no new threads, locks, or atomics are introduced. `std::string`/`nlohmann::json` conversion is cold-path diagnostics only.
- **Compatibility and migration:** **BREAKING** for suite mode: legacy unscoped names and fallback code paths are removed without a compatibility shim; mixed-version peers on old global names will not communicate with a suite. Standalone tools that explicitly manage no suite context keep their explicit/unscoped configuration behavior.
- **Tests and docs:** new `com` scope tests, updates to app/exec/sm/phm/recorder/logger/metrics/tracing tests and tool smoke/CLI tests, identity test scripts, scenario bindings, `docs/architecture.md` Mermaid diagrams, and platform docs/glossary terms for run scope and channel naming.
