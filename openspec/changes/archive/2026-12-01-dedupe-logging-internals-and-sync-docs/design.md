# Design

## Context

See `proposal.md` - Why. The concrete copies are:

- `FileLogger::copy_into` / `valid_path` / `valid_optional_text` and
  `Iceoryx2Logger::copy_into` / `valid_text`;
- `src/logging/settings.cpp`'s `env_value` and `parse_u64` next to identical
  `core::settings_io` helpers;
- `ConsoleSink::write_all`, which repeats the shared full-write loop only to add
  the `EPIPE`/`SIGPIPE` hook;
- sanitizer detection repeated in the logging latency/throughput tests.

The docs/spec drift is independent of these refactors and can be corrected in
the same pass because the change already touches the same surfaces.

## Goals / Non-Goals

**Goals:**

- One bounded-text helper for file and iceoryx2 configuration.
- One environment/`u64` parser implementation for logging settings.
- One full-write loop, with an optional failure observer for stream sinks.
- One sanitizer-detection definition for logging tests.
- Specs/comments match the code.

**Non-Goals:**

- Changing console truncation, dead counters, `on_batch_end` enforcement,
  `initialize` signatures, `nexigen-logd` exit codes or shard-pool overflow.
- Changing any hot-path instruction, ring sizing, batching, flush or settings
  semantics.

## Decisions

### D1: Shared fixed-text helper

Add `include/nexigen/logging/detail/fixed_text.hpp`:

```cpp
[[nodiscard]] inline bool valid_required_text(std::string_view value,
                                              std::size_t max) noexcept;
[[nodiscard]] inline bool valid_optional_text(std::string_view value,
                                              std::size_t max) noexcept;

template <std::size_t N>
void copy_into(std::string_view src, char (&dst)[N],
               std::size_t& len_out) noexcept;
```

`valid_required_text` is the current `valid_path`/`valid_text`: non-empty, fits
`max`, no embedded NUL. `valid_optional_text` drops the non-empty condition.
`copy_into` copies at most `N - 1` bytes, NUL-terminates and reports the copied
length. All three are inline, allocation-free and operate only on caller-owned
buffers.

`FileLogger` and `Iceoryx2Logger` include the header and call the free helpers;
their private copies are deleted. No public configuration type or behavior
changes.

### D2: Reuse the core settings vocabulary

`src/logging/settings.cpp` already includes `core/settings_io.hpp`. Replace its
private `env_value` and `parse_u64` with:

```cpp
using nexigen::core::settings_io::env_value;
using nexigen::core::settings_io::parse_u64;
```

The local `parse_u32` continues to build on `parse_u64`. The environment field
hooks, diagnostics and presence-flag behavior stay byte-identical; this is a
pure implementation swap.

### D3: Optional observer on the shared full-write loop

Add a template overload beside the existing three-argument function:

```cpp
template <class OnFailure>
[[nodiscard]] inline core::Status
write_all(int fd, const char* data, std::size_t bytes,
          OnFailure&& on_failure) noexcept {
    static_assert(std::is_nothrow_invocable_v<OnFailure&, int>);
    // same loop; on a failed write (negative, non-EINTR):
    //   on_failure(errno);
    //   return std::unexpected(core::ErrorCode::SystemError);
}
```

The three-argument overload delegates with a no-op observer, so every current
file-backed caller is unchanged. `ConsoleSink::write_all` is deleted; `on_event`
calls the shared loop with:

```cpp
[this](int error) noexcept {
    if (error == EPIPE) {
        drain_pending_sigpipe();
    }
}
```

The observer runs once on the failing `write` before the status is returned.
A zero-length return carries no `errno`, so it still returns `SystemError` but
does not call the observer (no errno value exists to report). The syscall count,
`EINTR` retry behavior and partial-write composition are unchanged; the only new
abstraction is the `noexcept` callback. `SIGPIPE` masking and `sigtimedwait`
consumption stay in `ConsoleSink`.

This is a cold-path API addition; no atomics, alignment or memory-order changes
are involved.

### D4: One sanitizer definition for logging tests

`tests/logging/logging_test_support.hpp` defines `NX_SANITIZER_BUILD` for
ASan/TSan using the existing compiler feature checks. `throughput_test.cpp`
drops its private copy; `latency_test.cpp` already includes the support header
and therefore sees the same definition. The app/tracing/metrics support headers
are outside this change.

### D5: Docs/spec sync

- `openspec/specs/logging/multi-producer/spec.md`: replace the runtime-sized
  wording and the stale default with compile-time `MaxThreads`/`ShardCapacity`
  parameters and defaults `max_producer_threads=32`,
  `spsc_ring_buffer_capacity=128`; an explicit request above the instantiation is
  rejected, not applied by resizing.
- `docs/articles/logging.md`: the `ConsoleSink` row says a write error is
  surfaced by the next `flush()`, not lost.
- `console_sink.hpp`: the line contains a monotonic timestamp, not epoch
  seconds.
- `shard_pool.hpp`: a free/unused shard contributes its current producer
  position; it is already satisfied because the consumer head equals the tail
  when the slot is free.

### D6: Tests

- `core_test`: the observer receives `EPIPE` on a closed-read-end pipe while the
  loop returns `SystemError`; the three-argument path still writes normally.
- `console_logger_test`: the existing closed-pipe test continues to report
  `EPIPE` through the next flush and the process survives.
- `file_logger_test` / `iceoryx2_logger_test`: configuration validation still
  rejects empty required text and accepts empty optional text after the helper
  move.
- Logging tests compile under the centralized sanitizer macro; the latency and
  throughput gates are unchanged.

## Risks / Trade-offs

- **Observer is a template** -> it is instantiated only by callers that pass one;
  file sinks pay no indirection. The `static_assert` keeps the cold path
  exception-free.
- **Console behavior must stay identical** -> the existing EPIPE/SIGPIPE tests
  are the regression guard; the observer receives `errno` before the status is
  returned.
- **Header move can change include sets** -> `fixed_text.hpp` owns
  `<cstring>`/`<string_view>`; file/ice drop private helpers but keep any
  remaining `memcpy` includes (iceoryx2 still copies `app_id`).
- **Docs changes are easy to miss** -> the multi-producer default is pinned by a
  spec scenario and the console row is checked by review; no runtime test can
  catch a stale prose table.

## Migration Plan

1. Add `fixed_text.hpp` and migrate file/ice configuration.
2. Replace the settings helpers with the core versions.
3. Add the write-loop observer and migrate `ConsoleSink`.
4. Centralize the logging sanitizer macro.
5. Sync specs/docs and run the full matrix.

Rollback is a revert; no persisted data, wire format or public logger signature
changes.

## Open Questions

None.
