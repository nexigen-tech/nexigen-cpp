# Design

## Context

Today the application side is three layers:

- `Infrastructure<Policy>` (telemetry + time + signals, fixed build order + rollback) — the reusable kernel.
- `App<Policy>` (CLI → settings → embedded time base → SIGPIPE → `com::Node` → event channels → metric handles) wrapping `Infrastructure`.
- Example-only boilerplate (`sim_common.hpp::PlatformLink`, `ex_app_phm_heartbeat.cpp`) that hand-wires `com::Node` + `phm::SupervisedEntity` + `exec::ApplicationStateReporter` + service names.

Constraints that shape this design (see `proposal.md` for motivation):

- ADR 0005 / `docs/observability-embedding.md`: the runtime/service layer owns the logger and meter; data-plane stays telemetry-free. The telemetry + time kernel is the "deep module" that keeps this boundary.
- GLOSSARY: "telemetry" ≠ "observability"; "runtime" is already overloaded (`LsmRuntime`, `DaemonRuntime`, `CoNodeRuntime`); "Infrastructure" is itself an overloaded word (the daemons are infrastructure too).
- `validate_unique_app_ids` (src/exec/suite_manifest.cpp) makes `app_id` unique within a suite — the invariant the channel-name convention leans on.
- `phm`, `sm`, `exec` are COM-gated (`NEXIGEN_ENABLE_COM`).

## Goals / Non-Goals

**Goals:**

- One `Application` "place" where a leaf application initializes telemetry, time, communications, and optional supervision in a single `create()`.
- A reusable `TelemetryCore` kernel that stays independently usable and testable.
- Supervision that is optional, convention-first (zero config in the common case), with an explicit override escape hatch.

**Non-Goals:**

- Any daemon-side behavior change (`phmd`, `sm`, `em`, `chronod`, `logd`, `metricsd`, `traced`). Making the PHM manifest `service_name` optional/derived is a **separate future change** (see Open Questions).
- `exec::ExecutionManager` (the suite supervisor's fork/exec tool) into `Application` — `Application` is a leaf-app runtime.
- Auto-heartbeat: `Application` constructs the supervision channels but the application drives them (`report_checkpoint(id)` needs ids the app owns, from the PHM manifest).
- Run-scoping of channel names (`run_id`/`suite_id`) — recorded as future work, not in this change.

## Decisions

### D1 — One `Application` absorbing `App`, plus a reusable `TelemetryCore`

`Application<Policy>` absorbs `App` and adds optional supervision; `TelemetryCore<Policy>` (renamed `Infrastructure`) stays the telemetry + time + signal kernel that `Application` owns.

- **Alternatives considered**: (a) keep `App` and add a third supervised-runtime layer above it — rejected: two near-identical facades (CLI/settings/events) would fork maintenance; (b) fold everything into a monolith — rejected: loses the reusable, independently-tested kernel and forces supervision-awareness onto the CAN tools; (c) put PHM/SM/EM into `Infrastructure` directly — rejected: those are not "telemetry policy" concerns and would erode the ADR-0005 boundary.

### D2 — Naming: `Infrastructure` → `TelemetryCore`, `App` → `Application`

Both stay in `nexigen::app`. Companion renames: `InfrastructurePolicy` → `TelemetryCorePolicy`, `make_infrastructure` → `make_telemetry_core`, and `InfrastructureStopReason` → `StopReason` (exact spelling settled in the `app/application` delta).

- **Alternatives considered**: "ObservabilityRuntime/ObservabilityCore" — rejected (GLOSSARY keeps telemetry ≠ observability; `nexigen::canopen::observability` already exists); "Runtime" — rejected (overloaded). "TelemetryCore" names the kernel by its real job and no longer implies "all the infrastructure".

### D3 — Optional supervision via a `supervision` settings block + convention

`app::SupervisionSettings` becomes a member of `app::Settings`; `supervision.json` is the fifth fixed settings file (alongside logging/metrics/tracing/chrono), loaded by the same delegating loader. The enablement gate is the presence of `NEXIGEN_FUNCTION_GROUP` in the environment (set by the EM from the suite manifest); a standalone app has no such variable, so supervision stays off and `Application` behaves exactly like today's `App`.

- **Alternatives considered**: a builder step `create().with_supervision(cfg)` — rejected (more API surface, splits one init path); env-based run-identity detection — rejected (run identity must not dictate behavior); a mandatory `supervision.json` written by the suite pipeline — rejected (moves the write-path into the suite for the common case, and the names are derivable).

### D4 — Convention-derived channel names with explicit override

Resolution for each channel, in order (mirrors the `app/telemetry-layout` rule "explicit → derived → empty"):

| Channel | Convention (default) | Override field (`Settings.supervision`) |
|---|---|---|
| checkpoint | `Nexigen/PHM/<app_id>` | `checkpoint_service` |
| health | `Nexigen/PHM/<app_id>/health` | `health_service` |
| function group | env `NEXIGEN_FUNCTION_GROUP` | `function_group` |
| trigger | `Nexigen/SM/TriggerIn` (fixed) | `trigger_service` |
| claim (identity) | none (off) | `claim` (`SupervisionSettings::Claim`) |
| EM readiness | `Nexigen/EM/State/<app_name>` (always derived) | — |

Non-empty explicit fields win; otherwise the convention applies; otherwise that part of supervision is left off. This mirrors how EM readiness and SM group-state are already derived (PHM checkpoint/health were the outlier carrying explicit names). The override exists for two cases only: non-standard naming schemes and migration of existing explicit `service_name` values.

The `claim` override is stored as the app-local `SupervisionSettings::Claim` (channel, event, interval) rather than a raw `phm::ClaimConfig`. The app settings aggregate is part of the COM-free `nexigen_app` surface, while `phm::ClaimConfig` carries `com::ServiceName` values; `Application::create` therefore converts the app-local value into a `phm::ClaimConfig` once, on the cold path, when it opens the supervision handles.

### D5 — `Application` is a leaf-app runtime; EM interaction is `ApplicationStateReporter` only

`Application` constructs `exec::ApplicationStateReporter` (readiness on `Nexigen/EM/State/<app>`), `phm::SupervisedEntity` (checkpoint/health/claim), and the SM group-state reader + `com::Client<sm::TriggerRequest, sm::TriggerResponse>`. `exec::ExecutionManager` (fork/exec, instance layout) is the suite supervisor's tool and stays out.

### D6 — Both run entries: `run()` and `run(tick)`

`run()` stays subscription-driven (dispatch callbacks, bounded wait, observes stop/time-base). `run(tick)` is the cyclic entry: subscriptions are drained first, then `tick()` is invoked, and the loop performs no wait, so the tick owns pacing. This is the chosen interleaving (drain → tick, no wait); a cyclic application can therefore also receive events while pacing itself.

### D7 — `app_id` uniqueness grounds the convention

Because `validate_unique_app_ids` rejects duplicate `app_id` within a suite, `Nexigen/PHM/<app_id>` cannot collide within a suite. The earlier "two instances of the same `app_id`" case is therefore not an override case (it is a manifest error); override is reserved for non-standard naming and migration.

### D8 — Supervision lifecycle joins the existing fixed order

Handles are created on the already-created `com::Node` after `TelemetryCore::initialize` succeeds; any handle-creation failure rolls back and fails `create` (fail-fast, consistent with the telemetry path). The failure is an `ApplicationCreateError` that maps the control-flow code and preserves the original `com::Error`. Teardown is reverse order: supervision handles release after telemetry quiescence and before the node.

### D9 — No new concurrent/atomic component

This change introduces no new atomic or shared-mutable state. The unchanged `TelemetryCore` atomics keep their current layout and orders: `detail::signal_owner` (`alignas(64)`, CAS `acq_rel`/`relaxed`, release store on teardown) and `stop_reason_` (`alignas(64)`, CAS `acq_rel`/`relaxed`, acquire load). The supervision handles (`SupervisedEntity`, `ApplicationStateReporter`) are cold-path constructed and single-writer on the hot path, exactly as their specs already require.

### D10 — Single tracer-capacity default

The tracer capacities are inconsistent today: `App` hard-codes `make_infrastructure<Policy, 256, 8>()`, the examples also pass `<256, 8>` (tests use `<64, 4>`), while the header default is `<1024, 32>` and is never exercised. Unify: `TelemetryCore`'s template defaults become `TracerCapacity = 256, TracerThreads = 8` (the value every real consumer already uses), and `Application` instantiates `TelemetryCore<Policy>` with the defaults instead of hard-coding. Explicit overrides (e.g. the tests' `<64, 4>`) stay allowed — only the *default* is unified.

- **Alternatives considered**: keep `1024/32` as the default — rejected (unexercised, 4× the ring/lane memory, contradicts the pre-allocate-just-enough ethos); make `Application` a template on the capacities too — rejected (surface noise; the application does not care about tracer internals).

## Risks / Trade-offs

- [Convention/manifest drift] The app derives `Nexigen/PHM/<app_id>`, but `phmd` still listens on the manifest's explicit `service_name`; if the manifest uses a non-convention name without a matching override, checkpoints are silently lost. → Mitigation: document the convention as the deployment rule; the override is the escape hatch; deriving `service_name` on the daemon side is the deferred fix (Open Questions).
- [Cross-suite collision] `app_id` is unique per suite, not machine-wide; two suites on one machine can collide. → This is pre-existing (EM/SM channels already aren't run-scoped), not introduced here; resolved separately via run-scoping (Open Questions).
- [Breaking rename churn] `Infrastructure`→`TelemetryCore`, `App`→`Application` touch the CAN tools, `can_client.hpp`, tests, and examples. → Mechanical rename; in-tree consumers migrate in the same change; no persisted state, so rollback is a revert.
- [One-class optionality] Optional supervision inside one `Application` means internal `std::optional` slots and a `supervised()` predicate. → Accepted: cheaper than two facades; the slots are cold-path only.
- [Gate granularity] `NEXIGEN_FUNCTION_GROUP` gates all of supervision, so a PHM-only (no SM) app still needs the variable. → The EM sets it for every suite-launched app; acceptable. An explicit `enabled` field remains available if needed later.

## Migration Plan

1. Mechanical rename with in-tree consumer updates in one change: `Infrastructure`→`TelemetryCore`, `App`→`Application`, and the companion names.
2. Migrate the CAN tools, `hw/can/com/can_client.hpp`, tests, and examples to the new names (no behavior change for unsupervised apps).
3. Update `GLOSSARY.md`/`GLOSSARY_RUS.md` ("Infrastructure", "App Runtime" entries) and `docs/architecture.md`.
4. No data/settings migration: `supervision.json` is additive; its absence means the current behavior.
5. Rollback: revert the change; there is no persisted state to unwind.

## Open Questions

### Future work: run-scoping of channel names (`run_id` / `suite_id`)

- **Problem**: `app_id` is unique within a suite (enforced), but not machine-wide. Two different suites running concurrently on one machine can contain an application with the same `app_id`, colliding on `Nexigen/PHM/<app_id>` — and, already today, on `Nexigen/EM/State/<app>` and `Nexigen/SM/State/<group>`.
- **Status**: not new; EM/SM channels are already un-scoped, so the PHM convention inherits the existing model rather than creating it.
- **Candidate fixes (unresolved)**: (1) inject a run segment into channel names (`Nexigen/<run_id>/PHM/<app_id>`) — touches EM/SM/phmd names at once; (2) fold `NEXIGEN_INSTANCE_ID`/`NEXIGEN_RUN_ID` into the derived name; (3) document "one suite per machine" as the platform's current limit.
- **Deferred because**: it would change daemon-side channel resolution and the EM/SM naming contract, outside this change's scope.

### Future work: derive PHM manifest `service_name` from `app_id`

Making `phmd` derive `Nexigen/PHM/<app_id>` (with `service_name` optional/overridable) removes the last manual name synchronization and matches how EM/SM already resolve channels. Deferred as a daemon-side coordination change, not part of this app-side change.
