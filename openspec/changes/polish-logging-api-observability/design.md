# Design

## Context

See `proposal.md` - Why. The concrete gaps are:

- `ConsoleLogger::initialize(Config cfg = Config{}, ...)` differs from the
  `const Config&` initializer of `FileLogger`/`Iceoryx2Logger`;
- `startup_diagnostic()` exists only on `Iceoryx2Logger`;
- `FileSink::malformed_` is written but unreadable, while `ConsoleSink`
  silently truncates long messages/lines;
- `FileLoggerConfig::max_file_size_bytes` defaults to `0` while
  `LoggerOptions::max_file_size_bytes` defaults to 100 MiB;
- `AsyncWorker::call_batch_end` accepts a non-`noexcept` hook although the
  multi-producer spec says `on_batch_end() noexcept`.

## Goals / Non-Goals

**Goals:**

- One config initializer shape across the three async loggers.
- Every async logger can explain a rejected initialization.
- File skips and console truncations are cumulative, third-thread-readable
  snapshots.
- Console truncation reaches the existing `flush()` failure surface.
- File config and settings defaults agree.
- The batch hook contract matches the spec.

**Non-Goals:**

- `nexigen-logd` exit codes, shard-pool registry overflow, or a `flush()` reason
  string.
- Changing file/console record formats, throughput, batching or settings
  loading.

## Decisions

### D1: Uniform config initializer

`ConsoleLogger` becomes:

```cpp
[[nodiscard]] core::Status initialize(const Config& cfg,
                                      M* meter = nullptr) noexcept;
```

with no default argument. `FileLogger` and `Iceoryx2Logger` already use that
shape. Callers pass `ConsoleLoggerConfig{}` explicitly. All three retain
`using Config = ...` and the separate `initialize(const Settings&, M*)`
overload.

A compile-time test pins `requires { logger.initialize(Config{}); }` for all
three and `!requires { console.initialize(); }`.

### D2: One startup diagnostic surface

`LoggerCore` gains a cold-path view and helpers:

```cpp
std::string_view startup_diagnostic_{};

void clear_startup_diagnostic() noexcept { startup_diagnostic_ = {}; }
void set_startup_diagnostic(std::string_view text) noexcept { startup_diagnostic_ = text; }

[[nodiscard]] core::Status fail(core::Status status,
                                std::string_view reason = {}) noexcept {
    if (!status) {
        startup_diagnostic_ = reason.empty() ? core::to_string(status.error()) : reason;
    }
    return status;
}

public:
[[nodiscard]] std::string_view startup_diagnostic() const noexcept {
    return startup_diagnostic_;
}
```

Each `initialize()` clears the view at entry and returns failures through
`fail()`:

- `FileLogger`/`Iceoryx2Logger` gain a `config_error()` returning a specific
  literal (`base_dir`, `file_name`, `app_name`, `service_name`, `app_id`,
  `throttle`, `rotation`, `worker_thread`) or an empty view.
- A `worker_thread.validate()` failure returns `fail(status, "worker_thread")`.
- Other failures fall back to `core::to_string(status.error())`.
- `Iceoryx2Logger` keeps its fixed `diagnostic_` buffer for the incompatible
  service shape and sets the base view to that buffer after formatting; its
  existing accessor is replaced by the inherited one. The buffer is a member, so
  the view remains valid for the logger's lifetime.
- File/console literals and `core::to_string` point to static storage.

No allocation is introduced: every reason is a literal or a stable enum-table
view; the iceoryx2 shape text is formatted into its existing fixed buffer.

### D3: Skipped-record snapshots

`FileSink` changes `malformed_` to
`std::atomic<std::uint64_t> malformed_{0}` and exposes:

```cpp
[[nodiscard]] std::size_t skipped_records() const noexcept {
    return static_cast<std::size_t>(malformed_.load(std::memory_order_relaxed));
}
```

The overflow path increments with a relaxed `fetch_add`; the existing
`pending_write_error_` latch and `flush()` report are unchanged.

`ConsoleSink` gains:

```cpp
bool line_truncated_{false};                         // worker-only, per record
std::atomic<std::uint64_t> truncated_{0};            // third-thread snapshot
```

`append_char()`/`append_sv()` set `line_truncated_` when they cannot place the
whole value. `on_event()` resets the flag, captures `rec.render_truncated()`
after rendering, and after assembling the line does:

```cpp
if (line_truncated_ || render_truncated) {
    truncated_.fetch_add(1U, std::memory_order_relaxed);
    pending_write_error_ = true; // next flush reports once
}
```

The line is still written (truncated) so console diagnostics remain useful. The
counter is relaxed because it is a cumulative diagnostic snapshot; `flush()`
already provides the ordering for the error report.

`AsyncWorker` gains a sink-agnostic snapshot:

```cpp
[[nodiscard]] std::size_t skipped_records() const noexcept {
    if (!sink_.has_value()) return 0;
    if constexpr (requires { sink_->skipped_records(); }) {
        return sink_->skipped_records();
    }
    return 0;
}
```

`LoggerCore` exposes `skipped_records()` by forwarding to the worker. The sink
object is constructed before the thread starts and is not replaced while it
runs; the counters themselves are atomic, so a third-thread read is safe. A sink
without the hook (iceoryx2) reports zero.

### D4: File config default

`FileLoggerConfig::max_file_size_bytes` becomes `104857600ULL` to match
`LoggerOptions`. `0` remains the explicit unlimited request. The
execution_manager still overrides the value to `0` when
`Settings::max_file_size_set` is false, so its own unlimited default is
preserved.

### D5: Batch-hook noexcept

`call_batch_end` becomes:

```cpp
if constexpr (requires { { sink.on_batch_end() } noexcept; }) {
    sink.on_batch_end();
}
```

A non-`noexcept` hook is treated as absent instead of being called from a
`noexcept` worker and terminating. This matches the multi-producer spec.

### D6: Tests

- `logger_concept`/`console_logger`: compile-time initializer shape; runtime
  startup diagnostic for an empty `base_dir`, success clearing, and the existing
  iceoryx2 shape text.
- `file_logger`: a scratch-overflow record increments `skipped_records()` and
  still makes the next flush fail once.
- `console_logger`: a long message/line writes truncated text, increments
  `skipped_records()`, and makes the next flush fail once; a clean logger and an
  iceoryx2 logger report zero.
- `file_logger_config`/`logger_options`: default size is 100 MiB; explicit zero
  stays unlimited.
- `async_worker`: a sink with a non-`noexcept` `on_batch_end` is compiled as
  having no hook (counter stays zero).
- Existing latency/throughput/flush suites remain green.

## Risks / Trade-offs

- **Console initializer break** -> no in-tree zero-argument caller; callers pass
  `ConsoleLoggerConfig{}`. The spec pins the new shape.
- **Console truncation now fails the next flush** -> intended visibility change;
  the line is still written, and the error is reported once. Tests pin the
  one-shot behavior.
- **File default changes** -> direct `FileLoggerConfig{}` users now segment at
  100 MiB; explicit `0` remains unlimited and the execution_manager override is
  unchanged.
- **Startup view lifetime** -> literals and the core enum table are static; the
  iceoryx2 view points at its fixed member buffer and survives reinitialization.
- **Skipped counter reads** -> `std::atomic<uint64_t>` relaxed loads; no
  alignment or memory-order requirement beyond the diagnostic snapshot.
- **Non-noexcept `on_batch_end` sinks** -> the hook becomes absent rather than
  terminating; this is the documented contract.

## Migration Plan

1. Add `LoggerCore` diagnostic state and migrate the three initializers.
2. Add sink counters and the worker/logger snapshots.
3. Make console truncation latch and report.
4. Change the file default and tighten `on_batch_end`.
5. Update specs/docs and run the full matrix.

Rollback is a revert; no persisted data or wire format changes.

## Open Questions

None.
