# Proposal

## Why

The logging subsystem's cold path — initialization, validation and
`to_string()` diagnostics — still carries four hand-duplicated blocks across
its three async loggers (`FileLogger`, `ConsoleLogger`, `Iceoryx2Logger`): the
settings→config mapping (`apply_to`), the `initialize(const Settings&)`
overload, the throttle-policy validation, and the `to_string()` suffix. Each is
an exact or near-exact copy, so a future cross-cutting fix must land in three
places and can drift. The producer/worker engine was already consolidated into
`detail::LoggerCore`; this change finishes the same consolidation for the
surrounding cold-path code, with no observable behavior change.

## What Changes

- Extract `detail::apply_common_settings(...)` from the byte-identical
  `apply_to` bodies of `ConsoleLoggerConfig` and `Iceoryx2LoggerConfig`, and
  reuse it as the common prefix of `FileLoggerConfig::apply_to`.
- Replace the three hand-written `initialize(const Settings&)` overloads with
  one shared `detail::initialize_from_settings<Logger, Config>(...)` helper.
- Extract `detail::throttle_error(const ThrottleConfig&)` from the duplicated
  throttle validation in `FileLogger::config_error` and
  `Iceoryx2Logger::config_error`.
- Add `LoggerCore::finish_to_string(name, include_writer)` and route the three
  `to_string()` methods through it, removing the duplicated
  `skipped`/`startup`/`writer_started` suffix.
- Add `static_assert(sizeof(FlushCell) == 64)` in `detail::async_worker.hpp` to
  pin the padded flush cell (its `pad_[47]` already assumed exactly one cache
  line but was never asserted).

All changes are internal to `nexigen::logging`. Public types keep the same
names, template parameters, method signatures and behavior. **No BREAKING
changes.**

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None.

Pure refactor: no spec-level behavior changes, so the change opts out of specs
(`skip_specs: true`).

## Impact

- **Code:** new shared helpers under `include/nexigen/logging/detail/`; edits to
  `file_logger.hpp`, `console_logger.hpp`, `iceoryx2_logger.hpp`,
  `file_logger_config.hpp` / `src/logging/file_logger_config.cpp`,
  `console_logger_config.hpp`, `iceoryx2_logger_config.hpp`,
  `detail/logger_core.hpp`, `detail/async_worker.hpp`. Source behavior is
  unchanged.
- **Performance:** zero. Every touched site is cold path (initialization,
  validation, `to_string`). The producer hot path and the worker drain loop are
  untouched — no instruction, branch, or data-layout change on any hot path.
  The added `static_assert` is compile-time only.
- **Latency:** no change; all edits are outside the hot path.
- **Memory/allocation:** no change. No new dynamic allocation; the helpers
  operate on caller-owned buffers and existing values. `to_string()` keeps its
  existing (allocating, cold-path) contract.
- **APIs:** none. Public type names, template parameters and method signatures
  are unchanged.
- **Dependencies:** none.
