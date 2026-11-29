# Proposal

## Why

`ConsoleLogger`, `FileLogger`, and `Iceoryx2Logger` each re-implement the same
producer/worker shell: `Producer`, `AsyncWorker`, record methods, level control,
`flush`/`quiesce`, `bind_meter`, drop/pending snapshots, and writer diagnostics.
The three copies drift whenever a cross-cutting change lands (the recent
`bind_meter` addition had to be repeated three times), and a new sink currently
starts from a ~400-line logger. The duplication is structural, not behavioral.

## What Changes

- Add an internal `detail::LoggerCore<Sink, ShardCapacity, MessageCapacity,
  MaxThreads, Meter>` that owns the shared `Producer` and
  `AsyncWorker<Producer, Sink>` plus the common logger surface.
- Derive `ConsoleLogger`, `FileLogger`, and `Iceoryx2Logger` from that core;
  keep each derived class responsible only for its config, validation,
  sink construction arguments, sink-specific state, and `to_string` suffix.
- Preserve the exact public API, initialization order, object lifetime, and
  hot-path code: inheritance replaces duplicated wrappers but adds no virtual
  functions, heap allocation, or per-record indirection.
- Solve `Iceoryx2Sink<Producer>` without changing the sink: a
  `detail::ProducerFor<...>` alias forms the producer type before the logger
  base class. No sink API change and no type erasure.
- Move `writer_mask()` and `message_capacity()` into the shared core so every
  logger publishes the same cold-path diagnostics.
- Leave `NullLogger` and `CompositeLogger` untouched.

No **BREAKING** changes. The only public-surface change is additive: the two
diagnostics accessors become available on `ConsoleLogger` (both) and
`FileLogger` (`message_capacity()`), where `Iceoryx2Logger` already exposed both.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None. This is an internal implementation refactor; externally observable
logging behavior is unchanged and the affected specs never enumerate the
diagnostics accessors. The change declares `skip_specs: true`.

## Impact

- **Code:** new `include/nexigen/logging/detail/logger_core.hpp`; edits to
  `console_logger.hpp`, `file_logger.hpp`, `iceoryx2_logger.hpp`; a new
  `tests/logging/logger_core_test.cpp` parity suite.
- **Performance:** no hot-path change. `Producer::emit` and the worker drain
  loop are untouched; the sink stays a concrete compile-time type, so direct
  calls and inlining remain. No vtable, no virtual dispatch, no allocation.
- **Latency:** unchanged; Release logging gates (accepted <=20 ns, metered path
  <=20 ns) remain the acceptance criteria.
- **Memory:** same `Producer` and `AsyncWorker` objects; fields only move into a
  base subobject. `NullLogger` remains empty.
- **APIs:** no signature or behavior change for existing members. One
  intentional additive change: `writer_mask()` and `message_capacity()` move
  into the shared core, so `ConsoleLogger` gains both and `FileLogger` gains
  `message_capacity()`; `Iceoryx2Logger` already exposed both. The accessors are
  cold-path diagnostics, return the same `worker_`/`MessageCapacity` values as
  today, and add no state. `LoggerCore` itself stays a `detail` implementation
  class, not a supported extension point.
- **Dependencies:** none added. `Iceoryx2Logger` stays the only COM-dependent
  logger; the core is COM-free and metrics-free.
- **Docs:** Doxygen on the new core and touched loggers; architecture diagram
  update only if the current diagrams depict logger internals.
