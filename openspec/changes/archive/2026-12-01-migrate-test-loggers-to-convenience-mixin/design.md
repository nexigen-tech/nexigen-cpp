# Design

## Context

See proposal.md. `detail::LoggerConvenience<Derived>` (change
`extract-logger-convenience-mixin`) provides the six convenience methods as
forwards to `Derived::log`. The four test-support fake loggers all have the
exact mixin shape — each convenience method is `log(Level, fmt, forward(args)...)` —
so the mixin is a drop-in. `log_level_test.cpp` is deliberately excluded: its
model types are a concept-conformance test.

## Goals / Non-Goals

**Goals:**

- Remove the six hand-written convenience methods from the four files' fake
  loggers and inherit the mixin instead.
- Keep every fake's `log`, `set_level`, `level`, `flush` (and `quiesce`/
  `bind_meter` where present) exactly as-is.

**Non-Goals:**

- No edit to `log_level_test.cpp` (concept-conformance models).
- No library change.
- No change to any test's assertions, registered test names, or coverage.

## Decisions

### D1 — Inherit the mixin, drop the six methods

Each fake gains a base `LoggerConvenience<Derived>` and loses its six methods.
The existing `log` is untouched, so the mixin's `static_cast<Derived*>(this)->log(...)`
resolves exactly as the hand-written forwards did. For the template
`CountingQuiesceLogger<bool Fail>` the base is spelled with the full
instantiation `LoggerConvenience<CountingQuiesceLogger<Fail>>` (the same
injected-class-name rule as the library's `LoggerCore`).

Qualification: the fakes live in test namespaces; the mixin is spelled with the
same qualification the file already uses for `detail::format_param_t` (for
example `nexigen::logging::detail::LoggerConvenience<CaptureLogger>`).

Derived `FlushFailLogger : public CaptureLogger` inherits the mixin through
`CaptureLogger` and needs no edit.

### D2 — Exclude `log_level_test.cpp`

The model types there are the negative half of the concept contract
(`NoFatalModel`, `NoFlushModel`, `LevelNonconstModel`, `LogNotNoexceptModel`,
`LogReturnsStatusModel`, `InfoNeedsLocationModel`, ...). They are intentionally
hand-written — including broken ones — to prove `concepts::Logger` rejects a
missing or wrong member. Inheriting the mixin would add the very members those
`static_assert(!concepts::Logger<...>)` lines require to be absent.

### D3 — Preserve the conformance assertions

Each file already has `static_assert(concepts::Logger<T>)` (and, for
`SequencedLogger`/`CountingQuiesceLogger`, `QuiescableLogger`). These stay and
are the compile-time proof the migration preserved the surface.

## Risks / Trade-offs

- **Namespace qualification mismatch** → the fakes already fully-qualify
  `detail::format_param_t`; use the same prefix for `LoggerConvenience`.
- **A fake whose `log` signature differs** → all four verified to match the
  mixin's expected `log(LogLevel, format_param_t<Args...>, Args&&...)`; a
  mismatch is a compile error (the desired failure mode).
- **Reduced test coverage** → none: only the duplicated forwards are removed;
  the `log` bodies, assertions and `static_assert`s are unchanged.

## Migration Plan

None — test-only refactor. Rollback is a revert.
