# Design

## Context

See `proposal.md` — Why. `AsyncWorker<Producer, Sink>` already separates the
consumer sink from the producer, and `core::concepts::LifecycleSink` already
defines the sink contract. What remains duplicated is the shell around them:
`Producer`, `AsyncWorker`, record methods, level control, meter binding,
flush/quiescence, drop snapshots, and writer diagnostics. The three loggers
differ in configuration, validation, sink start arguments, and a few extra
accessors.

## Goals / Non-Goals

**Goals:**

- One implementation of the shared logger shell and its public surface.
- New sink cost reduced to sink + config + a short `initialize`.
- Exact behavior, public API, initialization order, and hot-path cost preserved.
- Keep `Iceoryx2Sink<Producer>` and its drop-delta behavior unchanged.
- Keep COM, metrics, and tracing out of the shared core.

**Non-Goals:**

- Runtime sink selection or an `ILoggerSink`/virtual interface.
- Unifying sink-specific configuration types.
- Changing `Producer`, `AsyncWorker`, `NullLogger`, or `CompositeLogger`.
- Adding any other public API beyond the two shared diagnostics accessors.
- Changing logging requirements.

## Decisions

### D1: Internal `LoggerCore` base, no runtime polymorphism

Add `detail::LoggerCore<Sink, ShardCapacity, MessageCapacity, MaxThreads, M>` in
`include/nexigen/logging/detail/logger_core.hpp`. The concrete loggers inherit it
publicly so their existing methods remain callable; the base lives in `detail`
and is not a supported extension point. No virtual functions.

*Alternative rejected:* an `ILoggerSink` interface or a `std::variant` sink. Both
add per-record dispatch or a large runtime object without removing the logger
type from `App`, `synchro`, or `canopen`, and neither addresses duplication.

### D2: Core parameters are sink + capacities + meter; config stays derived

The core knows only what the shell needs:

```cpp
template <class Sink, std::size_t ShardCapacity, std::size_t MessageCapacity,
          std::size_t MaxThreads, core::concepts::MeterLike M>
class LoggerCore;
```

`Config`, validation, and sink settings stay in each logger because file,
console, and iceoryx2 initialization differ. The core does not branch on sink
type.

### D3: Move only exact duplicates

| Member | Core | Derived |
|---|---|---|
| `Producer producer_` | yes | — |
| `AsyncWorker<Producer, Sink> worker_` | yes | — |
| `capacity()`, `max_threads()`, `message_capacity()` | yes | — |
| `set_level()`, `level()` | yes | — |
| `bind_meter()` | yes | — |
| `log()` + six severity methods | yes | — |
| `flush()`, `quiesce()` | yes | — |
| `dropped()`, `pending()` | yes | — |
| `writer_started()`, `writer_start_code()`, `writer_thread_report()`, `writer_mask()` | yes | — |
| `to_string()` | shared prefix helper | name + sink suffix |
| `initialize()` | `prepare`/`start_worker` | validation, sink settings, node |
| `node_`, `diagnostic_` | no | Iceoryx2 |

`FileLogger` has no public member beyond the shared shell and its
`to_string()` suffix: rotation, size and path handling live in the sink
settings passed to `start_worker()` and in its private validation helpers.

Protected helpers:

```cpp
core::Status prepare(std::uint32_t poll_interval_us, core::LogLevel level,
                     const SpamProtectionConfig& spam,
                     const ThrottleConfig* throttle) noexcept;

template <class... SinkArgs>
core::Status start_worker(const core::ThreadSpec& thread,
                          SinkArgs&&... sink_args) noexcept;
```

Each derived `initialize()` calls the inherited `bind_meter()` first, then either
its own validation (file, iceoryx2) or `prepare` directly (console, whose thread
spec is validated inside `AsyncWorker::start`); the pre-extraction order is
therefore preserved exactly: bind meter -> level -> spam policy -> optional
throttle -> `Producer::initialize` -> worker tuning. `prepare` itself stores the
poll ceiling and never touches the sink. `start_worker` calls
`worker_.start(producer_, thread, args...)`, so the sink is still constructed on
the worker thread. Meter binding deliberately stays in the derived class rather
than moving into `prepare`, because file and iceoryx2 bind the meter before
rejecting an invalid configuration, and that ordering is observable.

`to_string` becomes a protected `core_to_string(std::string_view name)` that
renders level, capacities, pending, dropped, and writer-started fields; derived
classes append sink-specific fields and keep their exact current text.

`message_capacity()` becomes a shared `static constexpr` member returning
`MessageCapacity`, and `writer_mask()` a shared `const noexcept` delegate to
`worker_.writer_mask()`. Both are cold-path diagnostics with no per-instance
state. Moving them widens the public surface of `ConsoleLogger` (both) and
`FileLogger` (`message_capacity()`) additively; `Iceoryx2Logger` already published
both, so its surface is unchanged. The affected specs never enumerate these
accessors, so no requirement changes.

### D4: `Iceoryx2Sink<Producer>` is solved with a producer alias

Define:

```cpp
template <std::size_t SC, std::size_t MC, std::size_t MT,
          core::concepts::MeterLike M>
using ProducerFor = Producer<SC, MC, MT, M>;
```

`Iceoryx2Logger` inherits:

```cpp
LoggerCore<Iceoryx2Sink<ProducerFor<SC, MC, MT, M>>, SC, MC, MT, M>
```

and passes `&this->producer_` and `&*node_` to `start_worker` exactly as today.
The sink remains a compile-time concrete type, retains its drop-delta behavior,
and does not need a function-pointer or virtual API.

*Alternative rejected:* type-erasing the drop source inside `Iceoryx2Sink`. It
would make the sink non-template but adds an indirect call per published frame
and changes a tested sink API for no structural gain.

### D5: Published surface is frozen; the two accessors are the only addition

- `ConsoleLogger`, `FileLogger`, and `Iceoryx2Logger` keep their names, template
  parameters, `Config` aliases, constructors, and public methods.
- One additive change only: `writer_mask()` and `message_capacity()` live in the
  shared core, so `ConsoleLogger` gains both and `FileLogger` gains
  `message_capacity()`. No existing signature, return type, ordering, or
  behavior changes; both accessors return exactly the values their File/Ice
  counterparts return today.
- `NullLogger` and `CompositeLogger` are unchanged; `NullLogger` stays empty and
  does not gain the diagnostics accessors.
- The loggers remain default-constructible, non-copyable, and non-movable.
- `bind_meter` stays part of the public surface through inheritance so
  `InfrastructurePolicy` is unaffected.
- No allocation, atomics, `std::memory_order`, or shard sizing changes occur.
  The existing `Producer` layout and `AsyncWorker` loop remain the hot/worker
  paths.

### D6: Core doc comments describe mechanics, specs stay with the loggers

The moved accessors get plain Doxygen in `LoggerCore` that describes what the
value means and where it comes from (`worker_.writer_mask()`, `MessageCapacity`),
without `@note Spec ...` references. Spec references stay on the derived classes'
`to_string()` and other sink-specific members, where the requirement is actually
about that logger. This keeps a shared header from citing a file-logger
requirement that would read wrong on the console logger.

### D7: Tests pin parity, not inheritance details

Existing logger tests remain the behavioral oracle. Add one generic
`tests/logging/logger_core_test.cpp` that exercises the shared surface on
`ConsoleLogger<>` and `FileLogger<>` (and `Iceoryx2Logger` in the COM suite):
level control, `bind_meter`, `dropped`/`pending`, writer diagnostics, the two
shared accessors, `flush`/`quiesce`, and non-empty `to_string`. Do not assert
`sizeof` or `is_base_of`; those would freeze implementation details rather than
behavior.

## Risks / Trade-offs

- **Initialization order drift** -> keep `prepare`/`start_worker` narrow and add
  failure-path tests (invalid config, meter capacity, required thread spec).
- **`Iceoryx2Sink<Producer>` alias complexity** -> one alias; keep the sink
  unchanged and verify COM tests.
- **`to_string` text drift** -> keep per-logger `to_string` and assert current
  prefixes/fields in existing tests.
- **Protected access/encapsulation** -> make only `producer_`, `worker_`, and the
  two helpers protected; everything else private. `LoggerCore` is `detail`.
- **Template diagnostics get deeper** -> shallow single-level inheritance and
  small derived `initialize` bodies; add static_asserts on `concepts::Logger`.
- **Widened Console/File surface** -> additive only; assert the accessors in the
  parity test so future drift is caught, and keep the doc comments identical
  across loggers.
- **No runtime sink selection** -> accepted non-goal; a later runtime logger can
  be designed separately without undoing this refactor.

## Migration Plan

1. Add `detail/logger_core.hpp` with the common shell and parity test.
2. Migrate `ConsoleLogger`; run logging tests.
3. Migrate `FileLogger`; run file/rotation/latency tests.
4. Migrate `Iceoryx2Logger`; run COM tests.
5. Run the full Debug/Release/TSan/ASan and COM matrices.
6. Rollback is deleting the core and restoring the three class bodies; no data
   or configuration migration.

## Open Questions

None. Runtime sink selection, plugin sinks, and config unification are
explicitly separate changes.
