# Using nexigen::app::TelemetryCore

An application needs four things before it can do real work, and they arrive in one fixed order: a time source, a logger, a metric provider, a tracer — plus a signal watcher that turns `SIGINT` into a clean shutdown. `nexigen::app::TelemetryCore` is the one place that stands all of them up, tears them down in reverse, and guarantees the order. Its whole point is to make the boundary between "cold startup, one time" and "hot path, zero allocation" impossible to get wrong, and to make a second `TelemetryCore` in the same process impossible at all.

## Prerequisites

This article is written for two readers. A general C++ systems engineer needs only: what a stateless policy is (a type that names types and static hooks), what `std::expected`-style `Result`/`Status` are (errors are values here, never exceptions), and the idea that a logger's arguments are packed on the producer and formatted on a consumer thread. A nexigen contributor already knows the glossary terms — **telemetry** (the four streams: logs, metrics, traces, recorded transport events) is not **observability** (the umbrella that also covers diagnostics, sinks and recording); **`TelemetryCore`** is the kernel; **`Application`** is the facade that owns it. Every term below is the glossary's, not this article's invention.

## The kernel and the facade

`TelemetryCore` is the kernel, not the application. It owns exactly five things and nothing else:

- the time-base attachment (`chrono::TimeBaseClient` + `chrono::TimeBaseClock`),
- the logger,
- the metric provider,
- the tracer provider,
- the signal watcher.

`Application` is a separate, higher type that owns a `TelemetryCore` and adds the command line, settings, the `com::Node`, event channels, and optional PHM/SM/EM supervision. If you need a full application, you use `Application`; if you need only "stand up telemetry + time + signals" — a tool, a test, a daemon-side shim — you use the kernel directly. The two are deliberately not the same type, because the kernel is reusable where the facade's lifecycle decisions are not.

## The policy is the only thing you choose

`TelemetryCore` is a template, and the template parameter is the one decision the caller makes: which *telemetry components* to use. A policy is a stateless type with three nested aliases and three static hooks:

```cpp
// include/nexigen/app/telemetry_core.hpp — the contract
template <class Policy>
concept TelemetryCorePolicy =
    requires(std::optional<typename Policy::Logger>& logger,
             std::optional<typename Policy::MetricsSink>& metrics_sink,
             std::optional<typename Policy::TraceSink>& trace_sink,
             const logging::Settings& logging_settings,
             const metrics::Settings& metrics_settings,
             const tracing::Settings& tracing_settings,
             const TelemetryIdentity& identity) {
        typename Policy::Logger;
        typename Policy::MetricsSink;
        typename Policy::TraceSink;
        { Policy::emplace_logger(logger, logging_settings, identity) } noexcept
            -> std::same_as<core::Status>;
        { Policy::emplace_metrics_sink(metrics_sink, metrics_settings, identity) } noexcept
            -> std::same_as<core::Status>;
        { Policy::emplace_trace_sink(trace_sink, tracing_settings, identity) } noexcept
            -> std::same_as<core::Status>;
        { logger->bind_meter(static_cast<metrics::Meter*>(nullptr)) } noexcept
            -> std::same_as<core::Status>;
    };
```

Notice what is *not* a policy component: the time base. Time is a mandatory start dependency, not a choice — every application attaches to the published base, and a missing or unusable base fails initialization before any logger or provider exists. Ready-made policies (`ConsolePolicy`, `FilePolicy`, `NullPolicy`, `Iceoryx2Policy`) live in `nexigen::app::policies`, so most applications never write one.

## The build order is a lifetime contract

`initialize(const Settings&)` builds in one fixed order, and each step exists so the next can fail safely:

```
claim signal ownership  →  block SIGINT/SIGTERM/SIGHUP
  → attach time base    (the foundation; fails first when the daemon is absent)
  → build logger        (so every later diagnostic can be logged)
  → build metric provider
  → bind logging/1 meter (self-metrics, before tracing)
  → build tracer provider
  → start signal watcher (last: no worker before the signals are blocked)
```

```cpp
// include/nexigen/app/telemetry_core.hpp — initialize
if (!detail::signal_owner.compare_exchange_strong(no_owner,
        static_cast<const void*>(this), std::memory_order_acq_rel,
        std::memory_order_relaxed)) {
    return std::unexpected(core::ErrorCode::Conflict);   // someone already owns it
}
sigset_t mask; /* SIGINT | SIGTERM | SIGHUP */
if (::pthread_sigmask(SIG_BLOCK, &mask, &previous_mask_) != 0) { /* release, SystemError */ }

if (const core::Status step = build_time_and_logging(settings); !step) return step;
if (const core::Status step = build_metrics(settings); !step) return step;
if (const core::Status step = bind_logging_meter(); !step) return step;
if (const core::Status step = build_tracing(settings); !step) return step;
if (const core::Status status = signals_.start(this, mask, settings.signal_thread); !status)
    return fail(status);
initialized_ = true;
```

The order is not a suggestion — it is what makes the shutdown guarantees hold. The logger is built second so a metric or tracing failure can be *logged* rather than printed. The signal watcher starts last so no worker thread exists before the signals are blocked (workers inherit the blocked mask and cannot consume `SIGINT` themselves).

## Failure is rollback, not partial

If any step fails, the kernel releases signal ownership, restores the previous mask, and tears down everything built so far in reverse dependency order, then returns the status. There is no "half-initialized but running" state:

```cpp
// include/nexigen/app/telemetry_core.hpp — the failure path
[[nodiscard]] core::Status fail(core::Status status) noexcept {
    rollback();          // signals → tracer → sink → diagnostics → logger → metrics → time base
    return status;
}
```

A subtle distinction: a worker whose thread spec is `Required` must apply its attributes or initialization fails (no non-RT fallback); a `BestEffort` rejection is accepted and surfaced in the worker's startup report instead.

## One process, one signal owner

The kernel is heap-only, non-copyable, and non-movable for a structural reason: a process can have exactly one signal owner, tracked by a single cache-line-aligned atomic.

```cpp
// include/nexigen/app/telemetry_core.hpp — the process-global guard
alignas(64) inline std::atomic<const void*> signal_owner{nullptr};
```

A second `initialize` — of any policy — returns `Conflict`. That is why the constructor is private and `make_telemetry_core` is the only construction path; a stack or static `TelemetryCore` cannot exist.

```cpp
// include/nexigen/app/telemetry_core.hpp — the factory
template <class Policy, std::size_t TracerCapacity = 256, std::size_t TracerThreads = 8>
[[nodiscard]] core::Result<std::unique_ptr<TelemetryCore<Policy, TracerCapacity, TracerThreads>>>
make_telemetry_core() noexcept {
    Type* const raw = new (std::nothrow) Type{};
    if (raw == nullptr) return std::unexpected(core::ErrorCode::SystemError);
    return std::unique_ptr<Type>{raw};
}
```

The tracer capacities are template defaults, not a knob the app reaches for. `256` spans × `8` traced lanes is the value every real consumer uses; a heavy tracer raises it explicitly.

## Signals become a stop reason

Signals are never handled by application code. A dedicated `SignalWatcher` owns a `signalfd` and one worker thread, polls every 100 ms, and translates each signal into a `StopReason`. `SIGPIPE` is handled by the `Application` layer, not here.

```cpp
// include/nexigen/app/telemetry_core.hpp — detail::SignalWatcher::run
template <class Target> void run(Target* target, std::stop_token token) noexcept {
    while (!token.stop_requested()) {
        pollfd descriptor{fd_, POLLIN, 0};
        const int ready = ::poll(&descriptor, 1, 100);
        if (ready <= 0) continue;                 // timeout: re-check the stop token
        signalfd_siginfo info{};
        if (::read(fd_, &info, sizeof info) != sizeof info) continue;
        if (info.ssi_signo == SIGINT)  target->request_stop(StopReason::Sigint);
        else if (info.ssi_signo == SIGTERM) target->request_stop(StopReason::Sigterm);
        else if (info.ssi_signo == SIGHUP)  target->request_stop(StopReason::Sighup);
    }
}
```

`StopReason` has one rule: **the first cause wins.** `None` is the sentinel, and `request_stop` records the first cause through a single CAS, so a later request can never overwrite it:

```cpp
// include/nexigen/app/telemetry_core.hpp — request_stop
void request_stop(StopReason reason) noexcept {
    if (reason == StopReason::None) return;
    StopReason expected = StopReason::None;
    static_cast<void>(stop_reason_.compare_exchange_strong(
        expected, reason, std::memory_order_acq_rel, std::memory_order_relaxed));
}
```

`TimeBaseLost` is the one reason with a distinct exit code — `75` — so a supervisor can tell "the time source died" apart from an ordinary self-exit and hold retries until the daemon returns.

## The run loop is your tick plus a health gate

`run(Tick&&)` is the kernel's loop, and it does two things per iteration: read the time and check that the time base is still healthy, then call your tick.

```cpp
// include/nexigen/app/telemetry_core.hpp — run
template <class Tick> [[nodiscard]] StopReason run(Tick&& tick) noexcept {
    while (!stop_requested()) {
        const core::Result<chrono::Timestamp> now = chrono::Timestamp::now();
        if (!now || !time_base_ ||
            time_base_->on_tick(now->nanoseconds()) == chrono::ClientState::Lost) {
            request_stop(StopReason::TimeBaseLost);
            break;
        }
        if constexpr (std::is_invocable_r_v<bool, Tick&>) {
            if (!tick()) { request_stop(StopReason::Requested); break; }
        } else {
            tick();
        }
    }
    return stop_reason();
}
```

The loop performs no allocation and no lock. A bool-returning tick requests a host stop when it yields false; a void tick runs until a signal or an explicit `request_stop`.

## Shutdown drains twice

`shutdown()` is the mirror of `initialize`, and it is idempotent — the destructor calls it as a safety net, and repeated calls do nothing after the first.

```cpp
// include/nexigen/app/telemetry_core.hpp — shutdown
if (!initialized_) return {};
bool expected = false;
if (!shutdown_started_.compare_exchange_strong(expected, true)) return {};
signals_.stop();
core::Status first{};
if (logger_) {
    capture_first(first, logger_->flush());
    log_shutdown_reason();                 // exactly one final record
    capture_first(first, logger_->flush());
}
quiesce_telemetry(first);                  // tracing → metrics → logger (last)
chrono::TimeBaseClock::detach();           // time base after the last sink delivery
time_base_.reset();
::pthread_sigmask(SIG_SETMASK, &previous_mask_, nullptr);
detail::signal_owner.store(nullptr, std::memory_order_release);
```

The logger is drained both before and after the final record — that double drain is what makes the "every accepted record is flushed" guarantee hold even for a full ring. Tracing is quiesced before metrics so its final counter updates land in the metrics' final harvest, and the logger is quiesced last so every failure can still be logged.

## Storage survives shutdown

A subtle but load-bearing property: `shutdown()` does not destroy storage. Every sink, ring, and provider stays alive until the `TelemetryCore` object itself is destroyed, so a handle issued before shutdown remains memory-safe. What changes is the *accessor gate*:

```cpp
// include/nexigen/app/telemetry_core.hpp — accessor gate
[[nodiscard]] core::Result<Logger*> logger() noexcept {
    if (!initialized_) return std::unexpected(core::ErrorCode::NotInitialized);
    return &*logger_;
}
```

`logger()`, `metrics()`, `meter()`, `tracer_for()` all return `NotInitialized` before initialization and after shutdown begins. The `chrono()` accessor is the documented exception: it has no failure channel, and the returned time-base handle is valid only after a successful `initialize` and stops being usable at shutdown.

## The declaration order is the teardown order

The member declarations are the lifetime contract, so a reader never has to guess who outlives whom:

```cpp
// include/nexigen/app/telemetry_core.hpp — declaration order
std::optional<chrono::TimeBaseClient> time_base_{};      // no dependencies
std::optional<Logger> logger_{};                         // built first
std::optional<detail::DiagnosticForwarder<Logger>> diagnostics_{};
std::optional<MetricsSink> metrics_sink_{};
std::optional<metrics::MetricProvider> metrics_{};       // over the sink
std::optional<TraceSink> trace_sink_{};
std::optional<TracerProvider> tracer_{};                 // over the sink
detail::SignalWatcher signals_{};                        // stopped first
```

Reverse-declaration teardown releases each provider before its sink, and the logger before the provider whose counters it borrows — a quiesced logger never holds a pointer into a destroyed registry.

## A complete example

The minimal kernel use has no application class and no settings files — one `main` that creates the kernel, initializes it with defaults, logs, records a metric, runs a few ticks, and shuts down:

```cpp
// examples/app/ex_app_lifecycle.cpp — the direct kernel flow
auto created = app::make_telemetry_core<SimplePolicy, 256, 8>();
if (!created) return fail("make_telemetry_core failed");
auto core = std::move(*created);

app::Settings settings{};
settings.chrono.segment_name = time_base.name();     // a local published base in the example
if (!core->initialize(settings)) return fail("initialize failed");

(*core->logger())->info("telemetry core ready");

auto meter = core->meter("demo", "1.0");
auto ticks = (*meter)->create_counter<metrics::ConcurrencyPolicy::SingleThreaded,
                                      metrics::AccessPolicy::Readable>("ticks");

const app::StopReason reason = core->run([&] { (*ticks)->inc(); if (++count == 3)
    core->request_stop(app::StopReason::Requested); });

if (!core->shutdown()) return fail("shutdown reported a flush failure");
```

The shape you should carry away: **create → initialize → run → shutdown**, with the kernel owning the order at both ends and `StopReason` telling you why it ended.
