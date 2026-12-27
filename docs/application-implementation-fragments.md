# Using nexigen::app::Application

Assignment: document `nexigen::app::Application<Policy>` — the explicit application runtime facade that owns the command-line and default settings, the optional embedded time base, the transport node, the `TelemetryCore` kernel, one meter with metric handles, up to sixteen event subscriptions, optional event outputs, and optional PHM/SM/EM supervision. Emphasize purpose, usage, and typical examples for building applications. Not the `TelemetryCore` internals (that is `docs/telemetry-core.md`), not the daemons.

---

Leading word — **it is the facade, not the kernel.** `Application` owns a `TelemetryCore` and adds everything a real `main` needs around it: the command line, the settings bootstrap, the time-base mode, the `com::Node`, metric handles, event inputs/outputs and optional supervision. The kernel stands up telemetry + time + signals; the facade turns that into an application with a readable `main`.

---

Leading word — **the sequence is `create → declare → run → shutdown`.** All declarations — instruments, subscriptions, outputs — happen between `create` and `run`. A declaration failure is retained as a `core::SettingsDiagnostic`, and `run` refuses to enter the loop when any recorded diagnostic is an error, so a partially declared application never starts.

---

Leading word — **`create` does everything cold, in one call, fail-fast.** CLI parse → settings load (or defaults) → identity check → time-base mode → `SIGPIPE` guard → `com::Node` → `TelemetryCore::initialize` → event consumer set → supervision. Each step fails `create` with an `ApplicationCreateError` and rolls back; nothing is half-built.

---

Leading word — **`app_id` is mandatory.** `create` requires a non-empty canonical identifier from `--app-id` or the suite manifest, and never falls back to the application name or a compiled tag. A missing identifier is `InvalidArgument` naming `--app-id`. The identifier stamps every log, metric, trace, and event header.

---

Leading word — **the time base is `External` by default, `Embedded` only on request.** `External` attaches to the published base and fails `create` when no usable base exists; `Embedded` publishes a local base for examples and tests, is selected explicitly, and is never an implicit fallback.

---

Leading word — **two run modes: subscription-driven and cyclic.** `run()` waits on the `EventConsumerSet` with a 100 ms timeout, so an idle application still observes a stop request; callbacks run on the `run()` thread. `run(tick)` drains subscriptions and invokes the tick each iteration with no wait — the tick owns pacing, so a cyclic application can also receive events.

---

Leading word — **sixteen subscriptions, one payload type each, all on the run thread.** `subscribe<T>(service, callback)` accepts any trivially copyable payload; a seventeenth subscription is a recorded diagnostic. Every callback executes serially on the `run()` thread, never on a transport worker, so callbacks must be short.

---

Leading word — **instruments are provider-owned; handles are borrowed.** `counter`, `gauge` and `histogram` return raw pointers owned by the provider; the meter is created lazily on the first request. A failed creation records a diagnostic naming the instrument and returns `nullptr`, and `run` refuses to start.

---

Leading word — **outputs carry the identity, inputs report loss.** `publish<T>(service)` returns a borrowed `EventProducer` whose headers carry the `app_id`; transport loss on an input is logged through the application logger by default, or through an explicit `on_loss` callback.

---

Leading word — **supervision is optional and enabled by the snapshot or environment.** `create` enables PHM/SM/EM supervision when the loaded snapshot `supervision.function_group` is non-empty (the snapshot group wins) or when the legacy `NEXIGEN_FUNCTION_GROUP` environment variable is non-empty; when both are empty no supervision handle is built and `supervised()` is false. With `NEXIGEN_RUN_ID` the channel names derive under `Nexigen/<run_id>/...` — `PHM/<app_id>`, `PHM/<app_id>/health`, `EM/State/<app_name>`, `SM/Status`, `SM/TriggerIn` — and non-empty `supervision.json` overrides outside that scope fail with `InvalidArgument`; standalone mode without a run scope keeps the unscoped names and explicit overrides.

---

Leading word — **supervision reporting is a handful of passthroughs.** `report_checkpoint(id)`, `report_health(state)`, `report_ready()`, `group_state()` and `trigger(target, requester)` forward to the PHM/SM/EM handles; each returns `com::Error::InvalidState` when supervision is disabled. The first three are non-blocking transport writes safe in a tick; `trigger` blocks up to its timeout.

---

Leading word — **heap-only, non-copyable, non-movable.** The `Application`'s address backs the WaitSet attachments and the borrowed producer handles returned by `publish`, so the object cannot move. The destructor calls `shutdown()` as a safety net; the explicit call is the way to observe flush failures.

---

Leading word — **`SIGPIPE` is ignored for the Application lifetime.** `create` sets `SIGPIPE` to `SIG_IGN` before the node, logger or ports exist, and `shutdown` restores the previous disposition after telemetry quiescence — a console write to a closed pipe reports `EPIPE` instead of killing the process.

---

Leading word — **exit codes come from the stop reason.** `app::exit_code(StopReason)` maps `Requested`/`Sigint`/`Sigterm`/`Sighup` to 0 and `TimeBaseLost` to 75; `None` maps to 1. `run()` returns the reason, and the caller turns it into the process exit code.

---

Code map:

- `include/nexigen/app/application.hpp` — the facade: `Application<Policy>`, the subscription/output type erasure, `create_supervision`, the two `run` overloads.
- `include/nexigen/app/telemetry_core.hpp` — the kernel it owns (see `docs/telemetry-core.md`).
- `include/nexigen/app/app_settings.hpp` / `app_settings_paths.hpp` — the six-subsystem `Settings` aggregate and its fixed six file locations (`logging.json`, `metrics.json`, `tracing.json`, `chrono.json`, `supervision.json`, `application.json`); the loader resolves `defaults -> snapshot files -> narrow env overrides -> CLI`, and immutable `ValidatedAppSettings`/`ValidatedSupervisionSettings` values with strict `load_validated_*` wrappers sit additively over the preserved best-effort loaders for startup (ADR 0119).
- `include/nexigen/app/command_line.hpp` — the standard application parser (`-s/--settings`, `-an/--app-name`, `-ai/--app-id`, `-lgl/--log-level`, `-h/--help`).
- `include/nexigen/app/time_base_mode.hpp` — `TimeBaseMode::{External, Embedded}`.
- `include/nexigen/app/supervision_channels.hpp` — the convention + override name resolver.
- `include/nexigen/app/policies/*` — the ready-made policies (`ConsolePolicy`, `FilePolicy`, `NullPolicy`, `Iceoryx2Policy`).
- `examples/app/ex_app_quickstart.cpp` — the canonical minimal application.
- `openspec/specs/app/runtime/spec.md` — the normative contract (Application runtime).
