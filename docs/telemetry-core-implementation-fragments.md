# Using nexigen::app::TelemetryCore

Assignment: document `nexigen::app::TelemetryCore` — the application-side telemetry + time + signal kernel that owns the logger, metric provider, tracer provider, time-base attachment and signal handling, and shuts them down in a fixed order. Not the `Application` facade (that is the owner), not the daemon internals (chronod/logd/metricsd/traced), not the individual telemetry modules. For a reader with no prior nexigen knowledge, layered so a contributor can go deeper.

---

Leading word — **it is the kernel, not the app.** `TelemetryCore` is the reusable, policy-driven part of an application: it owns the four telemetry/time components and the signal watcher, and nothing else. `Application` owns a `TelemetryCore` and adds the command line, settings, the `com::Node`, event channels and optional supervision. If you need only "stand up telemetry + time + signals", you use the kernel directly; if you need an application, `Application` wraps it. The split is the first thing to know, because every "which type do I instantiate" answer depends on it.

---

Leading word — **the policy is the only thing you choose; time is not a choice.** `TelemetryCore<Policy, 256, 8>` is templated on a stateless `Policy` that names three component types — `Logger`, `MetricsSink`, `TraceSink` — and three static `emplace_*` hooks. The time base is deliberately not a policy component: it is the mandatory daemon every application attaches to, and a missing or unusable base fails initialization before any logger or provider exists.

---

Leading word — **the build order is a lifetime contract, not a checklist.** `initialize` builds in one fixed order — attach time base, build logger, build metric provider, bind the `logging`/`1` meter, build tracer provider, start the signal watcher — and teardown is the reverse of declaration order. Each step depends on the previous: the logger exists before any provider so every later diagnostic can be logged, and the signal watcher starts last so no worker exists before the signals are blocked.

---

Leading word — **failure is rollback, not partial.** Any step that fails releases signal ownership, restores the previous signal mask, and tears down the components built so far in reverse dependency order, then returns the status. A `Required` thread-attribute failure starts no non-RT fallback; a `BestEffort` rejection is accepted and exposed in the worker's startup report.

---

Leading word — **the logger is the gate; before it, stderr.** The logger is configured right after the time base, and until it exists a `BootstrapDiagnostics` writes startup events synchronously to stderr through a fixed 256-byte stack buffer and `write(2)` — no rings, no worker, no allocation, never throws. Once the logger exists, a `DiagnosticForwarder` maps `DiagnosticEvent`s onto its severities and the bootstrap channel is never used again.

---

Leading word — **one process, one signal owner.** A non-template `alignas(64)` atomic `signal_owner` holds the address of the one initialized `TelemetryCore` (of any policy). A second `initialize` returns `Conflict`. This is why the constructor is private, the factory is the only construction path, and the object is non-copyable and non-movable: a stack `TelemetryCore` cannot exist, and the one owner is the one that blocks the signals.

---

Leading word — **signals are consumed by a dedicated watcher, never by application code.** `initialize` blocks `SIGINT`/`SIGTERM`/`SIGHUP` before any worker starts, then a `SignalWatcher` — a `signalfd` plus one `runtime::WorkerThread` — is the only consumer of those signals and translates each into a `StopReason`. The watcher polls every 100 ms and runs no application callback.

---

Leading word — **`StopReason`: the first cause wins.** `None` is the sentinel "no stop yet"; `request_stop` records the first cause through a single `compare_exchange_strong(acq_rel, relaxed)` and later requests never replace it. The enumerators are `None`, `Requested`, `Sigint`, `Sigterm`, `TimeBaseLost`, `Sighup`, and `TimeBaseLost` maps to exit code 75 so a supervisor can hold retries until the time-base daemon returns.

---

Leading word — **the run loop is your tick plus a health gate.** `run(Tick&&)` loops while no stop is requested: each iteration reads `Timestamp::now()` and calls `time_base_->on_tick(now)` — if that reports `Lost`, the loop requests `TimeBaseLost` and stops before calling the tick again. A bool-returning tick requests a host stop when it yields false. The loop performs no allocation and no lock, and signal delivery is observed through the watcher's atomic, not the caller's mask.

---

Leading word — **shutdown drains twice.** `shutdown()` stops the watcher, flushes the logger, logs exactly one final record carrying the stop reason, flushes again, then quiesces tracing → metrics → logger (last). The logger is drained both before and after the final record, which is what makes "every accepted record is flushed" hold even for a full ring. It is idempotent: the destructor repeats it safely.

---

Leading word — **storage survives shutdown; the destructor releases.** `shutdown()` keeps every sink, ring and provider alive — handles issued before the call remain memory-safe until the object is destroyed. Accessors (`logger()`, `metrics()`, `meter()`, `tracer_for()`) return `NotInitialized` before initialization and once shutdown has begun; the `chrono()` accessor has no failure channel and is valid only after a successful initialize.

---

Leading word — **the declaration order is the lifetime contract.** The members are declared `time_base_ → logger_ → diagnostics_ → metrics_sink_ → metrics_ → trace_sink_ → tracer_ → signals_`, and reverse-declaration teardown releases each provider before its sink and the logger before the provider whose counters it borrows. The time base is a read-only mapping: it is detached only after the last sink delivery.

---

Leading word — **heap-only, and the factory reports allocation failure.** The constructor is private; `make_telemetry_core<Policy, 256, 8>()` is the only construction path, allocates once with `new (std::nothrow)`, and returns `core::Result<std::unique_ptr<...>>` — `SystemError` on allocation failure, never `std::terminate`.

---

Leading word — **self-metrics bind late.** After the metric provider starts and before tracing, the kernel obtains the `logging`/`1` meter and binds it to the logger, which then publishes `accepted`, the three `dropped.*`, `suppressed_repeat_total` and `suppressed_rate_total`. Records emitted before the binding stay uncounted; a binding failure fails initialization and rolls back.

---

Leading word — **the settings are a six-subsystem aggregate.** `app::Settings` carries `logging`, `metrics`, `tracing` (the `tracing()` accessor and `set_tracing`), `chrono`, `supervision` and `application` (`background_cpus`) members plus `app_name` and `app_id`. `load_app_settings(const AppSettingsPaths&, Settings&)` delegates to the six subsystem loaders, `load_app_settings(const CommandLineOptions&, Settings&)` maps the directory, loads and applies CLI overrides, and the aggregate has `to_json` but no `from_json` — it is reconstructed by the loader, and a compile-time assertion pins that contract. The command-line `TelemetryCore` initialize path validates the final aggregate through `ValidatedAppSettings`/`validate_app_settings` before policies while the explicit raw `initialize(const Settings&)` overload keeps its documented degraded-startup opt-in (ADR 0119).

---

Leading word — **the tracer capacity is a template default, not a knob the app reaches for.** `TracerCapacity = 256, TracerThreads = 8` are template defaults that `Application` leaves alone; a consumer that traces more than eight threads or wants more than 256 in-flight spans passes explicit arguments. The defaults were unified from the old split of `256/8` (facade) versus `1024/32` (unexercised header default).

---

Code map:

- `include/nexigen/app/telemetry_core.hpp` — the kernel: `TelemetryCore<Policy, TracerCapacity, TracerThreads>`, the `TelemetryCorePolicy` concept, `detail::SignalWatcher`, `detail::signal_owner`, `make_telemetry_core`.
- `include/nexigen/app/stop_reason.hpp` — `StopReason`, `exit_code`, the `EnumTraits` vocabulary table, `to_string`/`from_string`/`to_json`/`from_json`.
- `src/app/bootstrap_diagnostics.hpp` — pre-logger stderr writer.
- `include/nexigen/app/diagnostic_forwarder.hpp` — `DiagnosticEvent` → policy logger adapter.
- `include/nexigen/app/app_settings.hpp` / `app_settings_paths.hpp` — the six-subsystem `Settings` aggregate and its six file locations.
- `include/nexigen/app/application.hpp` — the `Application` facade that owns a `TelemetryCore`.
- `openspec/specs/app/application/spec.md` — the normative contract (16 requirements).
