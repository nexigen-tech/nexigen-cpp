# Design

## Context

See `proposal.md` for motivation. The repository already has `NEXIGEN_RUN_ID`, `com::run_scoped_service`, and suite telemetry defaults for `Log`/`Metrics`/`Tracing`, but the naming contract is partial and inconsistent:

- `SuiteManifest.run_id` exists but is optional; `validate_suite_manifest` does not require it, and `suite_telemetry_profile.cpp` has an empty-run-id branch returning unscoped `Nexigen/Log/nexigen` defaults.
- Hardcoded global channel names remain in `src/exec/control/control_host_com.cpp`, `src/sm/root_lifecycle.cpp`, `tools/nexigen-sm/main.cpp`, `tools/nexigen-phmd/main.cpp`, `include/nexigen/sm/state_publication.hpp`, `src/app/supervision_channels.cpp`, `include/nexigen/contracts/app_state.hpp`, and `include/nexigen/phm/supervised_entity.hpp`.
- `tools/nexigen-recd/main.cpp`, `tools/nexigen-sm/sm_telemetry.hpp`, `tools/nexigen-chronod/chronod_telemetry.hpp`, `tools/nexigen-phmd/main.cpp`, `src/exec/control/execution_manager_logging.cpp`, and `src/exec/control/execution_manager_metric_sink_com.cpp` have `Nexigen/RecorderStatus` or default-service fallback branches.
- `logging`, `metrics`, and `tracing` sink configs derive defaults from `NEXIGEN_RUN_ID` but accept explicit service names without checking that they stay inside a suite scope.
- `recorder` is COM-free and cannot include `com`; `contracts` is rank 1 and cannot include `com`; `chrono` is telemetry-free. `com::RunScope` must therefore stay in `com` and pure name formatting in `contracts` must take the validated run id explicitly.
- `platform-daemon-observability` already owns the schema-bearing `Events`/`Schema` migration, `RecorderStatus` heartbeat payload/publisher, and fail-open spool; `platform-status-snapshots` owns `EM/Status`, `PHM/Status`, `SM/Status`, application phase, checkpoint freshness, and snapshot payload layouts. This change owns only run-id validation and channel scoping/naming, including removing global fallbacks from suite mode.

## Goals / Non-Goals

**Goals:**

- Make `SuiteManifest.run_id` a mandatory safe identifier and one validated `com::RunScope` the single source of every suite channel name.
- Migrate all suite-owned control-plane, status, telemetry, event, schema, video, and recorder channels to `Nexigen/<run_id>/...`, including nested stream paths and companion event services.
- Reject configured overrides outside the active suite scope and remove global/unscoped fallback code paths from suite mode.
- Preserve standalone explicit/unscoped service naming only when no suite run scope is managed.
- Keep channel resolution cold-path and allocation-free on hot paths; add the project conversion set for new/changed public types.

**Non-Goals:**

- Defining or implementing `SuiteStatusSnapshot`, `PhmStatusSnapshot`, `SmStatusSnapshot`, `ApplicationPhase`, or `RecorderStatus` payload layouts (owned by `platform-status-snapshots` and `platform-daemon-observability`).
- Implementing `nexigen-observe` UI/API or `nexigen-probe`.
- Changing transport QoS, recorder file formats, `LogFrame`/`MetricFrame`/`SpanFrame` layouts, or telemetry spool internals.
- Keeping compatibility aliases or dual-publish/dual-subscribe behavior for old unscoped names in suite mode.
- Changing standalone default names of tools invoked without any suite scope.

## Decisions

### D1. `com::RunScope` is the single scope authority

Add `include/nexigen/com/pubsub/run_scope.hpp` and `src/com/pubsub/run_scope.cpp` in `com` (rank 2, COM-only; compiled unit matches the existing `com/compiled-units` pattern). The cold-path value type is:

```cpp
struct RunScope {
    std::string run_id{};  ///< validated safe id, <= kSafeIdMaxBytes (128)
    std::string prefix{};  ///< exactly "Nexigen/" + run_id

    [[nodiscard]] static core::Result<RunScope> create(std::string_view run_id) noexcept;
    [[nodiscard]] core::Result<std::string> channel(std::string_view stream_path) const;
    [[nodiscard]] core::Result<std::string> resolve_explicit(std::string_view service_name) const;
    [[nodiscard]] bool contains(std::string_view service_name) const noexcept;
    [[nodiscard]] std::string_view run_id_view() const noexcept;
    [[nodiscard]] std::string to_string() const;
};
```

- `create` reuses `com::is_safe_id` rules (`[A-Za-z0-9._-]`, non-empty, no `..`, <= 128 bytes) and rejects ids that cannot fit the 250-byte service-name budget after adding the required prefix and nested suffix room. Invalid input returns `core::ErrorCode::InvalidArgument`; no `.value()`/abort path is used.
- `channel(stream_path)` requires a non-empty `/`-separated path where each segment is a safe id (nested paths allowed, e.g. `EM/Status`, `EM/State/<app>`, `PHM/<app_id>/health`, `SM/TriggerIn`, `RecorderStatus`, `Events`, `Schema`, `Video/<stream>`). It rejects empty segments, `.`/`..`, leading/trailing `/`, a path already beginning with `Nexigen/`, and results over 250 bytes. Companion events append `"Event"` to the returned service name under the same prefix (e.g. `Nexigen/<run_id>/RecorderStatusEvent`), keeping the 250-byte base budget plus 5-byte suffix within the transport limit used by the sink configs.
- `contains` is an allocation-free exact boundary check: prefix match and next byte is `/` with a non-empty valid path segment sequence.
- `resolve_explicit(service_name)` validates an absolute `Nexigen/<run_id>/...` name using the same grammar and returns it unchanged; anything else is `InvalidArgument` with no fallback to `channel`.
- `to_string`, free `to_string`, `std::formatter<RunScope>`, and ADL `to_json`/`from_json` under `JSON_NOEXCEPTION=1` are provided. JSON carries `run_id` and `prefix`; `from_json` validates through `create` and leaves the destination unchanged on hostile input.

Alternatives considered: (a) adding only string helpers in `com::run_scoped_service` — rejected because it cannot distinguish strict suite mode from standalone fallback and repeats validation at every call site; (b) putting the type in `contracts` — rejected because `contracts` cannot depend on `com` and the type is a COM service-naming concept; (c) per-component private scope parsing — rejected because it would multiply grammar and validation drift.

### D2. Scope acquisition and suite-vs-standalone mode

Each component resolves its scope once during cold startup, before opening transport:

1. **Suite supervisor/EM:** validates `SuiteManifest.run_id` (mandatory, non-empty, `RunScope::create` must succeed) during `validate_suite_manifest`; constructs `RunScope` and derives the suite telemetry profile service names, generated `recd.json` service names/run id, supervision snapshot overrides, and control-host channel names from it. Single-instance `nexigen-exec` CLI commands without a suite manifest are standalone and do not require a run id.
2. **Suite children:** the EM continues to export `NEXIGEN_RUN_ID` as a reserved identity variable for every child. A component treats the environment variable as suite context whenever it is **present** (including present-but-empty); an empty or invalid value fails startup with `InvalidArgument`. A variable that is absent means no suite context was managed; only tools/components that support standalone operation may keep explicit/unscoped behavior. Suite-managed applications always have the variable set by the EM; no path silently downgrades.
3. **Recorder (`nexigen-recd`):** suite mode is active when config `run_id` is non-empty or `NEXIGEN_RUN_ID` is present. If both are present they must match; otherwise startup fails with `InvalidArgument`. With a run id, all services derive through `RunScope` and empty/invalid run id fails before session creation. Only a standalone invocation with neither config run id nor the environment variable may use explicitly configured unscoped service names. The `recorder` library remains COM-free and carries plain `run_id`/service-name strings; `com::RunScope` validation and derivation happen in the `nexigen-recd` tool.
4. **`chronod`, `sm`, `phmd`:** non-empty/inherited `NEXIGEN_RUN_ID` selects strict suite scope; present-but-invalid fails startup; absent permits only the existing standalone/explicit behavior when launched directly as a standalone tool. In suite mode, all hardcoded control channels and RecorderStatus subscriptions derive from the scope.
5. **Applications:** `NEXIGEN_RUN_ID` present selects strict suite supervision naming; invalid fails `Application::create`; absent preserves standalone supervision explicit/unscoped behavior. `resolve_supervision_channels` gains an explicit `run_id` parameter (passed by `settings_bootstrap` from the app identity) so it does not re-read the environment inconsistently.

Alternatives considered: introducing a second `NEXIGEN_SUITE_MODE` environment variable — rejected because `SuiteManifest.run_id` and the already-injected `NEXIGEN_RUN_ID` are sufficient; EM launch validation guarantees presence in suite children. Treating present-but-empty `NEXIGEN_RUN_ID` as unset — rejected because that would hide misconfiguration and violate no-fallback.

### D3. Canonical channel migration inventory and fallback removals

Every table row uses `Nexigen/<run_id>/<stream>` in suite mode; the old column names are forbidden to open/publish/subscribe/probe in suite mode. Standalone fallback names survive only at standalone boundaries where explicitly allowed.

| Area | Old / global names | Run-scoped names | Code/removal |
|---|---|---|---|
| Telemetry | `Nexigen/Log/nexigen`, `Nexigen/Metrics/nexigen`, `Nexigen/Tracing/nexigen` + companion `Event` | `Nexigen/<run_id>/Log`, `/Metrics`, `/Tracing` (+`LogEvent`, `MetricsEvent`, `TracingEvent`) | `service_naming.hpp`, logging/metric/trace configs, `suite_telemetry_profile.cpp`, `execution_manager_logging.cpp`, `execution_manager_metric_sink_com.cpp`; remove empty-run-id fallback in suite paths |
| Events/schema/video | `Nexigen/Events`, `Nexigen/PHM/Security*`, `Nexigen/Video` | `Nexigen/<run_id>/Events`, `Nexigen/<run_id>/Schema`, `Nexigen/<run_id>/Video/<stream>` | `phmd` event producer, `recd` event/schema/video subscriptions, `schema_announcer`, video producers; legacy security publisher/notifier already removed by `platform-daemon-observability` and must not be reintroduced |
| Recorder status | `Nexigen/RecorderStatus`, `Nexigen/RecorderStatusEvent` | `Nexigen/<run_id>/RecorderStatus`, `Nexigen/<run_id>/RecorderStatusEvent` | `recd` publisher/subscriber paths, `execution_manager_logging.cpp`, `execution_manager_metric_sink_com.cpp`, `sm_telemetry.hpp`, `chronod_telemetry.hpp`, `tools/nexigen-phmd/main.cpp`; no fallback when scope active |
| EM control/status | `Nexigen/EM/StateCommand`, `Nexigen/EM/StateCommandEmergency`, `Nexigen/EM/InitialRootStateTransitionResult`, `Nexigen/EM/State/<app>`, `Nexigen/EM/Health`, `Nexigen/EM/Status` | `Nexigen/<run_id>/EM/StateCommand`, `/EM/StateCommandEmergency`, `/EM/InitialRootStateTransitionResult`, `/EM/State/<app>`, `/EM/Health`, `/EM/Status` | `control_host_com.cpp`, `src/sm/root_lifecycle.cpp`, `contracts::application_state_service`, `ApplicationStateReporter`, `state_client`, `app` supervision/bootstrap; new status channel follows `platform-status-snapshots` |
| SM control/status | `Nexigen/SM/TriggerIn`, `Nexigen/SM/Health`, `Nexigen/SM/Preparation`, `Nexigen/SM/Recovery`, `Nexigen/SM/RecoveryEvent`, `Nexigen/SM/RecoveryAck`, `Nexigen/SM/RecoveryAckEvent`, `Nexigen/SM/State/<group>`, `Nexigen/SM/Status` | `Nexigen/<run_id>/SM/TriggerIn`, `/SM/Health`, `/SM/Preparation`, `/SM/Recovery`, `/SM/RecoveryEvent`, `/SM/RecoveryAck`, `/SM/RecoveryAckEvent`, `/SM/Status` | `tools/nexigen-sm/main.cpp`, `src/sm/root_lifecycle.cpp`, `include/nexigen/sm/state_publication.hpp`, `sm_telemetry.hpp`, `phm/supervised_entity.hpp`, `app` supervision; remove per-group `SM/State/<group>` services/readers in suite mode |
| PHM control/status | `Nexigen/PHM/Claim`, `Nexigen/PHM/ClaimEvent`, `Nexigen/PHM/ExecutionState`, `Nexigen/PHM/ExecutionStateEvent`, `Nexigen/PHM/Recovery`, `Nexigen/PHM/Status`, `Nexigen/PHM/<app_id>`, `Nexigen/PHM/<app_id>/health` | `Nexigen/<run_id>/PHM/Claim`, `/PHM/ClaimEvent`, `/PHM/ExecutionState`, `/PHM/ExecutionStateEvent`, `/PHM/Recovery`, `/PHM/Status`, `/PHM/<app_id>`, `/PHM/<app_id>/health` | `tools/nexigen-phmd/main.cpp`, `control_host_com.cpp`, `phm/supervised_entity.hpp`, `app/supervision_channels.cpp`, supervision snapshot generation; validate manifest checkpoint `service_name` against scope |
| UCM | `Nexigen/UCM/UpdateRequest` | `Nexigen/<run_id>/UCM/UpdateRequest` | `tools/nexigen-sm/main.cpp` |
| Integration/examples | `Nexigen/UCM/UpdateRequest`, test/smoke hardcoded channels (`identity_test.sh`, `nexigen-em/smoke_test.cpp`, CLI scripts) | run-scoped names for suite scenarios; standalone scripts may keep explicit names only when no scope is set | update tests/scripts and identity checks to assert no legacy services are opened |

Fallback removal rules:

- Remove hardcoded global constants from suite components and replace them with values passed from the component's resolved `RunScope` (or a precomputed name passed through configuration). Do not add `if (run_id.empty()) legacy` branches inside message/tick paths; standalone behavior is decided once during startup mode resolution.
- `com::run_scoped_service` / `run_id_from_env` remain available only for standalone default construction or legacy explicit standalone paths; suite components MUST NOT use their fallback overload after a scope is active.
- `recd` `scoped_service` becomes scope-aware: with a valid `RunScope` it always returns the derived scoped name; with no suite scope it may return configured standalone names. Empty/invalid suite run id fails before session creation.
- Remove `Nexigen/SM/State/<group>` creation and reads from suite paths; `app` and `phm::SupervisedEntity` resolve `Nexigen/<run_id>/SM/Status` (payload/reader semantics owned by `platform-status-snapshots`). Do not add a compatibility reader for the old per-group services.
- Remove `Nexigen/RecorderStatus` fallback branches from `exec`, `sm`, `chronod`, `phmd`, and `recd`; they subscribe/publish only the scoped pair when suite scope is active and treat absence of the scoped channel as unavailable/buffering, never as readiness.
- `contracts::application_state_service` becomes `application_state_service(std::string_view run_id, std::string_view app_name)`; `contracts` stays independent of `com` and only formats validated inputs, returning an empty string if `run_id` or `app_name` is empty. `ApplicationStateReporter::create` takes/derives the validated run id and rejects missing/invalid suite scope before creating the notifier; standalone mode may pass an explicit service name via a separate standalone factory.

### D4. Override validation and conversion set

- Every explicit service-name source validates through `RunScope::resolve_explicit` before opening a transport: `supervision.json` checkpoint/health/trigger/claim names, `sinks.iceoryx2.service_name` in logging/metrics/tracing settings, `RecorderDaemonConfig` service fields, event/video service lists, manifest PHM checkpoint service names, and CLI overrides. Validation failure returns `InvalidArgument` and aborts startup with no partial grants/handles; no derived-name substitution occurs.
- With no suite run id, explicit/unscoped names are accepted through the standalone path unchanged (including `Nexigen/custom/*` and configured defaults); the presence of suite context never silently falls back to standalone.
- `RunScope`, `SupervisionChannels`, and `ApplicationStateReporter` provide member/free `to_string`, `std::formatter`, and non-throwing ADL `to_json`/`from_json` under `JSON_NOEXCEPTION=1`; hostile JSON leaves the destination unchanged. Existing `SuiteManifest`, `RecorderDaemonConfig`, and sink config conversions continue to round-trip run id and service names.
- Layering: `com::RunScope` is rank 2; `logging`/`metrics`/`tracing` rank 3 include `com`; `app`/`exec` include `com`; `phm`/`sm` remain COM-gated; `recorder` and `contracts` do not include `com`. `chrono` stays telemetry-free; `chronod` tool wiring uses `com` in the executable adapter.

### D5. Concurrency, memory layout, and ordering

This change introduces no concurrent or atomic component, no sharded queue, and no shared cache-line-aligned state. Therefore no new `alignas(64)` layout, shard sizing, or `std::memory_order` contract is added by this change.

`RunScope` is a cold-path, startup-only immutable value aggregate of two owning `std::string`s (`run_id`, `prefix`) created once before transport open and read-only thereafter; it may be passed by const reference during startup resolution and is not shared across threads for concurrent mutation. Existing concurrent structures owned by other changes (telemetry spool shards/indices in `platform-daemon-observability`, status snapshot publication in `platform-status-snapshots`) keep their documented `alignas(64)` layouts, shard counts, acquire/release/relaxed ordering, and `seq_cst` lease transitions unchanged. If a component caches resolved names in its runtime state, the cache is populated during initialization before threads start, is never resized or written on hot paths, and requires no lock or atomic.

### D6. Diagnostics, errors, and performance

- All new/changed public types and functions use `core::Result`/`core::Status`; failures map to `InvalidArgument` for malformed scope/path/override and preserve transport errors on endpoint creation. No exceptions, RTTI, `.value()`, or throwing JSON paths.
- The changed diagnostic path uses `std::string`/`std::format`/`nlohmann::json` only on cold configuration and error reporting; no formatting or JSON runs in producer/tick loops.
- Performance/latency: channel validation and derivation allocate a handful of short `std::string`s once at startup; hot path resolution is **0 ns** extra with **0 heap allocations** because names/handles are precomputed. No new threads, locks, or atomic operations are introduced.

## Risks / Trade-offs

- **Breaking mixed-version suite traffic** → Update all suite components, generated configs, test scripts, identity checks, and docs in one atomic change; do not ship dual-publish or compatibility aliases. Standalone tools keep their explicit path.
- **Scope mismatch between EM-generated config and daemon env** → `RunScope` validates non-empty safe ids; `recd` rejects config/env run-id mismatch; suite launch sets `NEXIGEN_RUN_ID` and config run id from the same validated `SuiteManifest.run_id`.
- **Coordination with active changes** → Do not edit `platform-daemon-observability` or `platform-status-snapshots`; implement strict no-fallback `RecorderStatus` and `SM/Status` naming as prerequisite, consuming snapshot payloads when `platform-status-snapshots` lands. Specs already state final names.
- **Long run ids / nested names exceeding transport limits** → Pre-validate 250-byte service-name budget and segment safe ids in `RunScope`, failing before transport creation; cover overlong cases in `com` tests.
- **Standalone scripts relying on old global names** → Explicitly preserve standalone behavior when no suite context exists; suite scenarios assert legacy names are never opened. Update tests only where they claim suite behavior.
- **Layering regressions** → Keep `RunScope` in `com`, pure formatting in `contracts`, and run `cmake/check_layering.py`; `recorder` stays COM-free.

## Migration Plan

1. Add `com::RunScope` with validation, derivation, override containment, conversion set, and unit tests; add strict helpers/strict mode to service naming and sink validation.
2. Make `SuiteManifest.run_id` mandatory in parsing/validation and create one scope in the EM; derive telemetry profile, generated `recd.json`, supervision snapshots, and all launched component channel names from it; remove suite empty-run-id fallback branches.
3. Migrate hardcoded channels in `exec` control host/logging/metrics, `sm` lifecycle/state publication/telemetry, `phmd`/`chronod`/`recd`, `app` supervision/bootstrap, and `contracts::application_state_service`; remove legacy fallback paths and old per-group state creation.
4. Validate explicit overrides in settings/supervision/manifest/recorder/sink configs and fail with `InvalidArgument` when outside the suite scope; preserve standalone explicit mode.
5. Update tests, scenario bindings, tool CLI/smoke/identity scripts, and docs (`docs/architecture.md` Mermaid diagrams and channel tables, recorder/PHM/SM/app/supervision docs, `GLOSSARY.md`/`GLOSSARY_RUS.md`); run targeted tests, quality gates, coverage/sanitizer matrix and latency gates.

Rollback: revert the change set atomically. No storage format migration is required; old `.nxrec` sessions remain readable by the exporter because channel topics are metadata. After cutover, mixed old/new suite peers are intentionally unsupported in suite mode.

## Open Questions

- The exact `SmStatusSnapshot` payload and reader migration timing are owned by `platform-status-snapshots`; this design fixes the channel name `Nexigen/<run_id>/SM/Status` and removes per-group service naming from suite mode, while the snapshot payload itself follows that separate change.
