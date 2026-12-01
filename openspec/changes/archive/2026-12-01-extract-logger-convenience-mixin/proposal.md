# Proposal

## Why

The six severity convenience methods (`verbose`, `debug`, `info`, `warning`,
`error`, `fatal`) are hand-written three times in the library — in
`detail::LoggerCore`, `NullLogger` and `CompositeLogger` — each a one-line
forward to `log(level, fmt, args...)` (or, for `LoggerCore`, to the equivalent
`producer_.emit(...)`). A change to the convenience surface (a new severity, a
signature tweak, a `[[nodiscard]]` note) must land in three places and can
drift. The three types already share the same `concepts::Logger` contract, so a
single CRTP mixin can own the six methods once.

## What Changes

- Add `detail::LoggerConvenience<Derived>`, a header-only CRTP mixin providing
  the six convenience methods, each forwarding
  `static_cast<Derived*>(this)->log(level, fmt, args...)`.
- Inherit the mixin from `detail::LoggerCore`, `NullLogger` and
  `CompositeLogger`, and delete the 18 hand-written methods.
- No public API change: the convenience methods keep the same names, signatures
  (`noexcept`, `void`, variadic `format_param_t<Args...>`), and call-site
  location semantics; the concrete loggers still satisfy `concepts::Logger`
  via the inherited members.

Explicitly out of scope (follow-up): the same six methods are also hand-written
in test-support fake loggers under `tests/` (`observability_test_support.hpp`,
`synchro_test_support.hpp`, `app_test_support.hpp`, `quiescence_test.cpp`,
`log_level_test.cpp`). Those are test fixtures with varied shapes; migrating
them is a separate, lower-risk change that can reuse the new mixin.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None.

Pure refactor: no spec-level behavior changes; opts out of specs
(`skip_specs: true`).

## Impact

- **Code:** new `include/nexigen/logging/detail/logger_convenience.hpp`; edits to
  `detail/logger_core.hpp`, `null_logger.hpp`, `composite_logger.hpp`.
- **Performance:** zero. The mixin methods are `noexcept` templates that inline
  through `Derived::log`; `LoggerCore::log` forwards to `producer_.emit`, so the
  hot path is unchanged. For `LoggerCore` the convenience path becomes
  `verbose -> log -> emit` instead of `verbose -> emit`, which is inlined away.
- **Latency:** no change to the producer hot path.
- **Memory/allocation:** no change.
- **APIs:** none.
- **Dependencies:** none.
