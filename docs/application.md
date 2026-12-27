# Using nexigen::app::Application

A real nexigen application is more than a logger and a metric. It needs a command line, settings, a time source, a transport node, metric handles, event inputs and outputs, and — when it runs under a suite — a health channel and a state-machine link. `nexigen::app::Application<Policy>` is the one type that owns all of that, in a fixed order, so a `main` stays small enough to read. Its contract is four verbs: **create → declare → run → shutdown**. Everything the application *does* is declared between `create` and `run`; everything it *reports* flows out through `shutdown`.

## Prerequisites

Written for two readers. A general C++ systems engineer needs: what a stateless policy is (a type naming types plus static hooks), that errors are `Result`/`Status` values rather than exceptions, and that telemetry is the four streams — logs, metrics, traces, recorded transport events — while **observability** is the wider umbrella. A nexigen contributor already knows `TelemetryCore` (the kernel this facade owns — see `docs/telemetry-core.md`), the policies, and the glossary's terms. Every term below is the glossary's.

## The facade and the kernel

`Application` is the facade; `TelemetryCore` is the kernel it owns. The kernel stands up telemetry + time + signals and nothing else. The facade adds what a `main` needs around it:

```
create  ── CLI ── settings ── time-base mode ── SIGPIPE ── com::Node
       ── lifecycle reporter ── TelemetryCore::initialize ── consumer set ── supervision
declare ── counter / gauge / histogram / subscribe / publish
run     ── the loop (subscription-driven or cyclic)
shutdown── drain telemetry, restore SIGPIPE
```

The split matters because the two types are reused differently: `TelemetryCore` is the reusable kernel a tool or test can own directly; `Application` is the full runtime an application uses.

## `create` does everything cold, in one call, fail-fast

```cpp
// include/nexigen/app/application.hpp — the factory
template <class Policy> class Application {
public:
    static constexpr std::size_t max_subscriptions = 16U;

    [[nodiscard]] static core::Result<std::unique_ptr<Application>, ApplicationCreateError>
    create(int argc, const char* const argv[], std::string_view app_name,
           TimeBaseMode mode = TimeBaseMode::External) noexcept;
```

`create` performs every cold-path step in order and returns an `ApplicationCreateError` on the first failure, so nothing is ever half-built:

1. parse the command line (or build defaults),
2. require a non-empty canonical `app_id`,
3. select the time-base mode,
4. install the `SIGPIPE` guard,
5. create the `com::Node`,
6. construct the best-effort lifecycle reporter and publish `Created`, then
   publish `Initializing` immediately before telemetry initialization,
7. initialize `TelemetryCore`,
8. prepare the event consumer set,
9. construct optional supervision.

A second live `Application` returns `Conflict` — `TelemetryCore` claims the process-global signal ownership, and a process has exactly one owner. The object is heap-owned and non-copyable and non-movable because its address backs the WaitSet attachments and the borrowed producer handles `publish` returns.

### Settings and their resolution order

Settings resolve in the fixed order
`built-in defaults -> snapshot/settings files -> documented narrow environment
overrides -> CLI overrides`. The `-s/--settings <dir>` directory is optional:
when present, `AppSettingsPaths` maps it to six fixed files — `logging.json`,
`metrics.json`, `tracing.json`, `chrono.json`, `supervision.json` and
`application.json`; when absent, all six locations stay empty. Without
`--settings`, the application still applies built-in defaults and the documented
narrow per-subsystem environment overrides (for example `NEXIGEN_LOG_LEVEL` or
`NEXIGEN_METRICS_COLLECT_INTERVAL_NS`); unrelated variables are ignored, and the
standalone metrics collection interval remains one second unless an override
selects another cadence. An explicit child `NEXIGEN_LOG_LEVEL` overrides the
snapshot value at load time, while CLI `--log-level` overrides both snapshot and
environment. `load_app_settings(paths, out, apply_environment)` supports
`apply_environment = false`, so the execution manager can build the snapshot
from files alone without its own process environment leaking in. Startup
validates loaded settings after CLI identity/level/pool overrides through
`ValidatedAppSettings` before constructing `TelemetryCore` policies or
supervision; the existing loaders stay best-effort and
`suite_telemetry_profile` keeps its documented partial/default exception
(ADR 0119).

### Identity is required

```cpp
// include/nexigen/app/application.hpp — the identity gate
if (settings.app_id.empty()) {
    std::fprintf(stderr, "app: --app-id is required (or launch through the suite manifest)\n");
    return std::unexpected(ApplicationCreateError{core::ErrorCode::InvalidArgument});
}
```

The `app_id` is the 16-byte code stamped into every telemetry frame and every event header. It comes from `--app-id` or the suite manifest, and there is no fallback to the application name or a compiled tag.

### The time base is `External` by default

`External` attaches to the published base and fails when none is usable; `Embedded` publishes a local base for examples and tests and must be selected explicitly. `SIGPIPE` is set to `SIG_IGN` before the node, logger or ports exist, and restored after shutdown, so a console write to a closed pipe reports `EPIPE` instead of killing the process.

### Explicit lifecycle phases and the early reporter

`ApplicationPhase` is the application lifecycle vocabulary: `Created`,
`Initializing`, `Initialized`, `Running`, `Terminating`, `Terminated`, and
`Failed`. `ApplicationLifecycleEvent` is a fixed 192-byte `Message` carrying the
bounded application name, `AppId`, pid, phase, sequence, `CLOCK_MONOTONIC_RAW`
timestamp, and bounded detail text.

After the transport node exists and **before** `TelemetryCore::initialize`,
`Application::create` creates `ApplicationLifecycleReporter` on
`Nexigen/<run_id>/EM/State/<app>` (or `Nexigen/EM/State/<app>` standalone). The
reporter owns a typed `Publisher<ApplicationLifecycleEvent>` and its companion
`EventNotifier`; creation publishes `Created`, and the bootstrap publishes
`Initializing` before telemetry workers start. Reporter construction or
publication failure is best-effort: it is logged/diagnosed and never blocks
startup or telemetry initialization.

Applications publish further phases explicitly:
`report_initialized()` emits `Initialized`, `report_ready()` emits `Running`
and then performs the existing readiness report, and `report_failed(detail)`
emits `Failed` with a bounded reason. `shutdown()` publishes `Terminating`,
drains telemetry, and then attempts `Terminated`. Each accepted publication
advances the event sequence and samples `CLOCK_MONOTONIC_RAW`; there is no
periodic phase heartbeat and no separate application liveness timer. The
Execution Manager consumes these events, updates its own `Nexigen/<run_id>/EM/Status`
snapshot rows, logs `event=app_phase`, and remains the sole owner of process
lifecycle, exit classification, attempt/restart accounting, and dependency
gating. Observers read phase from the EM status snapshot and logs, never by
subscribing directly to the app-to-EM channel.

## Two run modes

`run()` is the subscription-driven loop; `run(tick)` is the cyclic loop.

```cpp
// include/nexigen/app/application.hpp — run() and run(tick)
[[nodiscard]] core::Result<StopReason> run() noexcept {
    if (!infra_ || shutdown_done_) return std::unexpected(core::ErrorCode::NotInitialized);
    if (!diagnostics_.empty()) return std::unexpected(core::ErrorCode::InvalidArgument);
    // ... drives TelemetryCore::run, draining subscriptions and waiting 100 ms
}

template <class Tick> [[nodiscard]] core::Result<StopReason> run(Tick&& tick) noexcept {
    // ... drains subscriptions, then invokes tick(); no wait, the tick owns pacing
}
```

Both enter the loop only when no declaration recorded a diagnostic. `run()` waits on the consumer set with a 100 ms timeout, so an idle application still observes a stop request; `run(tick)` invokes `tick()` each iteration with no wait, so a cyclic application (a generator, a control loop) paces itself while still receiving events.

## Declaring instruments and ports

Between `create` and `run`, the application declares what it measures and what it exchanges. Every declaration that fails is retained as a diagnostic, and `run` refuses to start on any error — a partially declared application never runs.

```cpp
// include/nexigen/app/application.hpp — the declaration surface
[[nodiscard]] Counter*   counter(std::string_view name, std::string_view unit = {}) noexcept;
[[nodiscard]] Gauge*     gauge(std::string_view name, std::string_view unit = {}) noexcept;
[[nodiscard]] Histogram* histogram(std::string_view name, std::span<const double> bounds,
                                   std::string_view unit = {}) noexcept;
template <class T, class Callback> requires com::concepts::EventPayload<T>
bool subscribe(std::string_view service, Callback&& callback) noexcept;
template <class T> requires com::concepts::EventPayload<T>
[[nodiscard]] com::EventProducer<T>* publish(std::string_view service) noexcept;
```

The instruments are provider-owned; the returned pointers are borrowed and stay valid until the `Application` is destroyed. The meter is created lazily on the first instrument request. A subscription accepts any trivially copyable payload, runs its callback on the `run()` thread (serially, so callbacks must be short), and reports transport loss through the logger by default or an explicit `on_loss` callback. `publish` returns a producer whose headers carry the `app_id`; there are overloads for an explicit `com::ChannelConfig` and a loss callback.

## Supervision is optional and enabled by the snapshot or environment

The Execution Manager writes the application Function Group into the generated
`supervision.json` as `function_group`. `create` enables supervision when the
loaded snapshot carries a non-empty `supervision.function_group` **or** the
legacy `NEXIGEN_FUNCTION_GROUP` environment variable is non-empty; when both
are set, the snapshot group takes precedence over the environment. When both
are empty, no PHM/SM/EM handles are built and the application behaves as a
plain unsupervised runtime. With a suite run scope (`NEXIGEN_RUN_ID`) the
channel names are derived through `com::RunScope` —
`Nexigen/<run_id>/PHM/<app_id>`,
`Nexigen/<run_id>/PHM/<app_id>/health`,
`Nexigen/<run_id>/EM/State/<app_name>`,
`Nexigen/<run_id>/SM/Status`, and
`Nexigen/<run_id>/SM/TriggerIn`; a present-but-empty or malformed run id, or a
non-empty `supervision.json` override outside `Nexigen/<run_id>/...`, fails
`Application::create` with `InvalidArgument`. Standalone supervision without a
run id keeps its explicit/unscoped names. The reporting surface is a handful of
passthroughs:

```cpp
// include/nexigen/app/application.hpp — supervision reporting
[[nodiscard]] bool supervised() const noexcept;
[[nodiscard]] com::Status report_checkpoint(std::uint32_t checkpoint_id) noexcept;
[[nodiscard]] com::Status report_health(phm::HealthState state) noexcept;
[[nodiscard]] com::Status report_initialized() noexcept;
[[nodiscard]] com::Status report_ready() noexcept;
[[nodiscard]] com::Status report_failed(std::string_view detail = {}) noexcept;
[[nodiscard]] com::Result<nexigen::contracts::GroupStatePayload> group_state() const noexcept;
[[nodiscard]] com::Result<sm::TriggerResponse>
    trigger(std::string_view target_state, std::string_view requester_id,
            std::chrono::milliseconds timeout = std::chrono::milliseconds{100}) noexcept;
```

The first three are non-blocking transport writes safe in a tick; `group_state()` reads the State Manager's single `Nexigen/<run_id>/SM/Status` `SmStatusSnapshot` Field through a cached listener without polling; `trigger()` blocks up to its timeout, so it does not belong in a real-time tick. Each returns `com::Error::InvalidState` when supervision is disabled. A group-state read reports unavailable (`InvalidState`) when the snapshot is absent, the group is missing, or the last heartbeat is older than the 3 s TTL; it never returns a stale state as current. `report_ready()` publishes the EM readiness once and also reports the explicit `Running` lifecycle phase when the phase reporter is available.

## Typical examples

### 1. Minimal standalone application

The smallest useful `main`: embedded time base (no daemon needed), identity from the command line, one metric, one subscription, one output.

```cpp
// a subscription-driven receiver
#include <nexigen/app/application.hpp>
#include <nexigen/app/policies/iceoryx2_policy.hpp>

using Policy = nexigen::app::policies::Iceoryx2Policy<'Q', 'S', 'T', 'R'>;
using Signal = /* a trivially copyable payload */;

int main(int argc, char** argv) {
    auto created = nexigen::app::Application<Policy>::create(
        argc, argv, "quickstart", nexigen::app::TimeBaseMode::Embedded);
    if (!created) return 1;      // error: bad options / missing --app-id
    if (!*created) return 0;     // --help printed, successful null
    auto app = std::move(*created);

    auto processed = app->counter("signals_processed");
    auto output    = app->publish<Signal>("Nexigen/Example/Quickstart/Out");
    auto logger    = app->logger();

    app->subscribe<Signal>("Nexigen/Example/Quickstart/In", [&](const Signal& in) {
        static_cast<void>(output->publish_now(Signal{in.sequence, in.value * 2.0}, 0x2001U));
        processed->inc();
        (*logger)->info("seq={} in={} out={}", in.sequence, in.value, in.value * 2.0);
    });

    const auto reason = app->run();
    if (!reason) { static_cast<void>(app->shutdown()); return 1; }
    const auto status = app->shutdown();
    return status ? nexigen::app::exit_code(*reason) : 1;
}
```

This is the canonical shape — `examples/app/ex_app_quickstart.cpp` — and it exercises the whole surface: identity, a counter, an output, a logger, a subscription, `run`, `shutdown`, and the `exit_code` mapping.

### 2. A cyclic application

A generator that produces work on its own pace uses `run(tick)` instead of `run()`:

```cpp
int main(int argc, char** argv) {
    auto created = nexigen::app::Application<Policy>::create(argc, argv, "generator");
    if (!created || !*created) return 1;
    auto app = std::move(*created);

    auto* out = app->publish<Sample>("Nexigen/Example/Samples");
    auto* produced = app->counter("samples_produced");

    const auto reason = app->run([&] {           // the tick owns pacing
        out->publish_now(next_sample());         // domain work
        produced->inc();
        // a bool-returning tick requests a stop when it returns false
    });

    (void)app->shutdown();
    return reason ? nexigen::app::exit_code(*reason) : 1;
}
```

The cyclic entry drains subscriptions each iteration and then calls the tick with no wait, so the application both receives events and paces its own work.

### 3. A supervised application

Under a suite, the same `create` also builds supervision from the snapshot
`supervision.json` `function_group` (the legacy `NEXIGEN_FUNCTION_GROUP` is
only a fallback) — no hand-wiring of the node or the health channel:

```cpp
int main(int argc, char** argv) {
    auto created = nexigen::app::Application<Policy>::create(argc, argv, "sim_receiver");
    if (!created || !*created) return 1;
    auto app = std::move(*created);

    (void)app->report_ready();                  // after own init + pinning

    app->subscribe<Vector>("Nexigen/Simulation/Vectors", [&](const Vector& v) {
        (void)app->report_checkpoint(2);        // alive/logical/deadline progress
    });

    const auto reason = app->run([&] {
        if (auto state = app->group_state(); state && std::string_view(state->state) == "SafeState")
            (void)app->report_health(nexigen::phm::HealthState::Warning);
    });

    (void)app->shutdown();
    return reason ? nexigen::app::exit_code(*reason) : 1;
}
```

The checkpoint/health/readiness channels are derived from `app_id` and the active run scope (`Nexigen/<run_id>/...` under a suite, explicit/unscoped only in standalone mode); `report_checkpoint` and `report_health` are non-blocking and safe in the tick, `report_ready` publishes the EM readiness once, and `group_state()` reads the State Manager's published `Nexigen/<run_id>/SM/Status` snapshot without polling. The lifecycle reporter publishes `Created` and `Initializing` before telemetry starts and exposes `report_initialized()`/`report_failed()` without adding a periodic heartbeat or changing EM/PHM lifecycle ownership.

### 4. A console-only application

For a tool or an offline check, a COM-free policy keeps the link light:

```cpp
#include <nexigen/app/application.hpp>
#include <nexigen/app/policies/console_policy.hpp>

using Policy = nexigen::app::policies::ConsolePolicy;

int main(int argc, char** argv) {
    auto created = nexigen::app::Application<Policy>::create(argc, argv, "check");
    if (!created || !*created) return 1;
    auto app = std::move(*created);

    auto logger = app->logger();
    (*logger)->info("check starting");
    const auto reason = app->run();
    (void)app->shutdown();
    return reason ? nexigen::app::exit_code(*reason) : 1;
}
```

`ConsolePolicy`, `FilePolicy` and `NullPolicy` are the COM-free ready-made policies; `Iceoryx2Policy` lives in its own header and needs `NEXIGEN_ENABLE_COM`.

## The shape to carry away

An `Application` is an explicit sequence: **create → declare → run → shutdown**. `create` is the one cold call that stands everything up; `declare` is where the application says what it measures and exchanges; `run` is the loop, event-driven or cyclic; `shutdown` drains and returns the reason. The diagnostics gate between `declare` and `run` is what makes a partially declared application impossible — it either declares everything it needs or it never starts.
