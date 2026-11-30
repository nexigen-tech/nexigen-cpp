# Proposal

## Why

The logging module still keeps several private copies of cold-path helpers:

- `copy_into` and the required/optional bounded-text checks are duplicated in
  `FileLogger` and `Iceoryx2Logger`;
- `settings.cpp` carries its own `env_value` and `parse_u64` although the shared
  `core::settings_io` versions are identical;
- `ConsoleSink` keeps a private write loop only to consume `SIGPIPE` on `EPIPE`,
  while every other sink uses the shared full-write loop;
- logging tests repeat sanitizer detection.

At the same time, the durable docs/specs contain stale statements: the
multi-producer spec still says `max_producer_threads` defaults to 64 and that the
shard array is sized at runtime, the console table says write errors are lost,
and two comments describe behavior the code no longer has.

## What Changes

- Add one logging detail helper for bounded text: required/optional validation
  and the fixed-buffer `copy_into`, used by both file and iceoryx2 logger
  configuration.
- Use the shared `core::settings_io::env_value` and `parse_u64` in the logging
  settings loader; remove the private copies.
- Extend the shared full-write loop with an optional failure observer invoked
  with the failing `errno`; the default observer is a no-op. `ConsoleSink` uses
  it to consume a pending `SIGPIPE` on `EPIPE` instead of keeping a private loop.
- Centralize logging-test sanitizer detection in `logging_test_support.hpp`.
- Sync the docs/specs:
  - `logging/multi-producer`: compile-time shard sizing, defaults 32/128;
  - `docs/articles/logging.md`: console write failures are surfaced by flush;
  - `console_sink.hpp` and `shard_pool.hpp`: correct timestamp and flush-target
    comments.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `core/sink-plumbing`: the shared write loop gains an optional, no-throw failure
  observer used by stream sinks.
- `logging/multi-producer`: the pre-allocated shard requirement states the real
  compile-time sizing and current defaults.

## Impact

- **Code:** a new `include/nexigen/logging/detail/fixed_text.hpp`;
  `file_logger.hpp`, `iceoryx2_logger.hpp`, `src/logging/settings.cpp`,
  `console_sink.hpp`, `core/sink_io.hpp`, and the logging test support.
- **Performance:** cold path only. The helpers are inline and allocation-free;
  the console write loop performs the same syscalls and still consumes
  `SIGPIPE` on `EPIPE`. Producer/worker instructions are unchanged.
- **Memory/allocation:** no new dynamic allocation; the text helper operates on
  caller-owned fixed buffers, and the failure observer is a stateless lambda or
  `this` capture.
- **APIs:** additive `write_all` observer overload; no logger signature change.
  File/ice private helpers disappear.
- **Dependencies:** none.
- **Docs:** the logging article, the multi-producer spec, and two header
  comments.

## Non-Goals

- Changing console truncation/overflow behavior.
- Removing the dead `FileSink::malformed_` counter or changing its diagnostics.
- Tightening `on_batch_end` to enforce `noexcept`.
- Changing `initialize(Config)` signatures or startup diagnostics.
- `nexigen-logd` exit codes or the shard-pool registry overflow.
- Throughput tuning, flush behavior, or settings semantics.
