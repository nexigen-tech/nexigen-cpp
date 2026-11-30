# Design

## Context

See `proposal.md` - Why. The settings sanitizers set presence flags before
validation (`src/logging/settings.cpp:127` and the environment equivalent), and
`AsyncWorker::start` replaces the sink before checking whether a worker is
already running (`include/nexigen/logging/detail/async_worker.hpp:298-299`).
Both paths are cold, but both can turn a recoverable configuration mistake into
a failed startup or a destroyed live sink.

## Goals / Non-Goals

**Goals:**

- A malformed capacity value behaves like an absent one: diagnostic, default
  value, no capacity rejection.
- A malformed canonical worker spec does not set canonical presence flags.
- A repeated `initialize()` while the consumer runs returns `Conflict` without
  touching the live sink, producer calibration or transport node.
- Keep valid startup behavior and valid reconfiguration unchanged.

**Non-Goals:**

- Changing `LoggerOptions` defaults `65536/64` (explicit-defaults ergonomics is
  a separate decision).
- Making the settings loader or the application strict at the boundary.
- Changing record-path, drop accounting or sink behavior.

## Decisions

### D1: Presence flags are a result of successful parsing

`Settings::ring_capacity_set`, `max_threads_set` and `message_capacity_set`
SHALL become true only inside the success branch of the field sanitizer or the
environment parser:

```cpp
if (unsigned_value(*it, value) && value > 0 && value <= UINT32_MAX) {
    clean[key] = static_cast<std::uint32_t>(value);
    set_flag = true;               // accepted value only
} else {
    add_diagnostic(...);           // flag stays as it was
}
```

The environment parser follows the same rule. A field that is present but
invalid is diagnosed and leaves the previous/default value and the previous
flag state; if no earlier source supplied a valid value, the flag remains
false. This is exactly the “default capacities are never checked” behavior.

`sanitize_worker_thread_field` parses into a local `ThreadSpec` first. Only on
success does it set `worker_thread_set` and, when the object contains `cpus`,
`worker_cpus_set`. A malformed spec cannot leave a partially applied canonical
worker or a flag that makes `apply_to` overwrite the console placement.

### D2: Initialization is guarded before any side effect

`LoggerCore` gains:

```cpp
[[nodiscard]] core::Status ensure_not_running() const noexcept {
    if (worker_.running()) {
        return std::unexpected(core::ErrorCode::Conflict);
    }
    return {};
}
```

Each concrete `initialize()` starts with this guard, before `bind_meter`,
`prepare`, sink construction, node creation or validation side effects:

- `ConsoleLogger::initialize(Config, M*)`
- `FileLogger::initialize(FileLoggerConfig, M*)`
- `Iceoryx2Logger::initialize(Iceoryx2LoggerConfig, M*)`

The guard uses `AsyncWorker::running()`, which is true only while the worker
thread is joinable. A never-started logger and a logger quiesced via
`quiesce()` both have a non-joinable worker, so initialization after quiescence
is not blocked. The running logger is untouched; the second call returns
`Conflict`.

`AsyncWorker::start` adds a defense-in-depth check:

```cpp
if (worker_.joinable()) {
    return std::unexpected(core::ErrorCode::Conflict);
}
sink_.emplace(...);
```

so a future caller that bypasses the logger-level guard cannot destroy a live
sink.

*Alternative rejected:* only guarding `AsyncWorker::start`. The second call
would already have run `bind_meter`/`prepare`, re-calibrating per-slot stamp
state and possibly creating a new iceoryx2 node; `Conflict` must be decided
before those side effects.

### D3: Tests pin both startup paths

- `settings_test`: a malformed file value and a malformed environment value for
  each capacity field leave `*_set` false, `check_capacity` returns OK, and a
  default `ConsoleLogger<>` can initialize from the merged settings.
- `settings_test`: a malformed `worker_thread` leaves both worker flags false;
  `apply_to(settings, ConsoleLoggerConfig)` does not apply a partial spec.
- `logger_core_test`/`file_logger_test`: initialize a logger, call initialize a
  second time, assert `ErrorCode::Conflict`; then log and flush through the
  first worker and assert the record reaches the sink. This proves the second
  call did not replace the sink or stop the worker.
- Existing valid settings/initialization tests remain unchanged.

### D4: Scope boundary

The `LoggerOptions` defaults `65536/64` and the file-logger
`max_file_size_bytes=0` vs settings `100 MiB` asymmetry are not changed here.
They are documented defaults, not presence flags; changing them would alter a
public value type and is better handled as a separate ergonomics change.

## Risks / Trade-offs

- **Rejected explicit capacity now falls back to compile-time limits** -> this
  is the documented best-effort behavior; a diagnostic still names the field.
- **Repeated initialize returns Conflict** -> callers that accidentally called
  it twice now get an explicit error instead of a partially reinitialized logger.
  The running logger is preserved.
- **Quiesced logger restart** -> `ensure_not_running()` only checks a joinable
  worker; after `quiesce()` initialization remains possible, preserving the
  existing lifecycle. If restart is later declared unsupported, that is a
  separate lifecycle decision.
- **Settings loader still returns `InvalidArgument` when diagnostics exist** ->
  direct callers that ignore the status can initialize from the merged defaults;
  callers that stop on the status retain their current behavior. That boundary
  policy is out of scope.

## Migration Plan

1. Move the flag assignments in `settings.cpp`; update/adjust the settings tests.
2. Add `ensure_not_running` and call it from the three initializers; add the
   `AsyncWorker::start` guard.
3. Add double-initialize tests; run the logging suite.
4. Full Debug/Release/TSan/ASan matrix, clang-format/tidy, and
   `openspec validate --strict`.

Rollback is a revert; no persisted data changes.

## Open Questions

None.
