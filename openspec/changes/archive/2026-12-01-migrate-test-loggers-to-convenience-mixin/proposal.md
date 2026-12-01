# Proposal

## Why

`detail::LoggerConvenience<Derived>` now owns the six severity convenience
methods for the library's loggers (change
`extract-logger-convenience-mixin`), but the test-support fake loggers under
`tests/` still hand-write the same six one-line forwards to `log`. Those fakes
are the natural second half of that dedup: every new fake logger copies the six
methods, and the mixin already exists for exactly this shape.

## What Changes

- Migrate the test-support fake loggers to inherit
  `nexigen::logging::detail::LoggerConvenience<Derived>` and delete their
  hand-written `verbose`/`debug`/`info`/`warning`/`error`/`fatal`:
  - `tests/canopen/observability/observability_test_support.hpp` — `CaptureLogger`
  - `tests/synchro/synchro_test_support.hpp` — `CaptureLogger`
  - `tests/app/app_test_support.hpp` — `CaptureLogger` and `SequencedLogger`
    (`FlushFailLogger` inherits `CaptureLogger` and needs no edit)
  - `tests/logging/quiescence_test.cpp` — `CountingQuiesceLogger<Fail>`
- No behavior change: each fake still satisfies `concepts::Logger` via the
  inherited methods, and the existing `static_assert(concepts::Logger<T>)`
  lines keep passing.

Explicitly out of scope: `tests/logging/log_level_test.cpp`. Its model types are
a concept-conformance test — several are deliberately broken (`NoFatalModel`,
`NoFlushModel`, `LogReturnsStatusModel`, ...) to verify the concept rejects them.
Giving them the mixin would supply the members the test exists to detect as
missing.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None.

Pure test refactor: no spec-level behavior changes; opts out of specs
(`skip_specs: true`).

## Impact

- **Code:** four files under `tests/` (plus includes). No library change.
- **Performance:** zero — test-only.
- **Memory/allocation:** no change.
- **APIs:** none (test-support types are internal to the suites).
- **Dependencies:** the mixin is already public in `nexigen::logging::detail`.
