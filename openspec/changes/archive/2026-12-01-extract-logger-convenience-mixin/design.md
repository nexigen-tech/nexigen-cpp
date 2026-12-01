# Design

## Context

See proposal.md. The six convenience methods are a one-line-per-severity forward
in three library types. The contract is pinned by `core::concepts::Logger` and
the spec requirement "Convenience methods carry call-site location": each
convenience method must record the caller's location, captured by
`FormatWithLocation`'s `consteval` constructor at the convenience call site —
never a wrapper location.

## Goals / Non-Goals

**Goals:**

- Own the six convenience methods in one place (`detail::LoggerConvenience`).
- Keep the exact call shape (`noexcept`, `void`, variadic `format_param_t<Args...>`).
- Preserve the call-site-location guarantee.

**Non-Goals:**

- No change to the six methods' observable behavior or the `concepts::Logger`
  contract.
- No migration of the test-support fake loggers (separate follow-up).
- No change to `log`, `set_level`, `flush`, or the producer/sink path.

## Decisions

### D1 — CRTP mixin `detail::LoggerConvenience<Derived>`

New header `include/nexigen/logging/detail/logger_convenience.hpp`:

```cpp
template <class Derived>
class LoggerConvenience {
public:
    template <class... Args>
    void verbose(detail::format_param_t<Args...> fmt, Args&&... args) noexcept {
        static_cast<Derived*>(this)->log(core::LogLevel::Verbose, fmt,
                                         std::forward<Args>(args)...);
    }
    // debug, info, warning, error, fatal identically
};
```

Each method forwards the already-constructed `FormatWithLocation` to
`Derived::log`. Because `fmt` carries the `source_location` captured at the
*convenience* call site (it was converted from a literal there, before the
forward), no new location layer is introduced — the spec's "call-site location"
requirement holds. `log`'s `format_param_t<Args...>` parameter is the same type,
so the forward copies the wrapper without re-capturing.

Rationale: a CRTP base is the idiomatic way to share member-method
implementations across types with a duck-typed `log` and no common base.

Alternatives considered:

- A macro — rejected: the codebase avoids macros for structure; a template is
  type-checked per severity and keeps overload resolution clean.
- A non-template base with a `log` indirection — rejected: `log` is variadic and
  templated per argument pack, so a non-template base cannot call it without
  type erasure (which would cost and break `noexcept`-inlining).
- Leaving the three copies — rejected: this is the change's whole point.

### D2 — Apply the mixin to the three library types

- `detail::LoggerCore<Sink, ...> : public LoggerConvenience<LoggerCore>` and
  delete its six methods. Its `log(level, fmt, args...)` already forwards to
  `producer_.emit(...)`, so `verbose -> log -> emit` is identical to the old
  `verbose -> emit` after inlining.
- `NullLogger : public LoggerConvenience<NullLogger>` and delete its six
  methods; `NullLogger::log` discards, exactly as before.
- `CompositeLogger<...> final : public Fanout<...>, public
  LoggerConvenience<CompositeLogger>` and delete its six methods; its `log`
  short-circuits on the composite level and fans out, exactly as before.

Each type keeps its own `log`, `set_level`, `level`, `flush`, and (for the async
loggers) the `LoggerCore` surface. The existing `static_assert(concepts::Logger<T>)`
lines keep passing because the inherited methods satisfy the requires-clauses.

### D3 — Location and inline guarantees

- The mixin is header-only and every method is `noexcept`; `-O1` and above
  inline the `static_cast` and the forward, so there is no added frame in
  `source_location` and no added cost.
- `LoggerCore`'s convenience path changes from `verbose -> emit` to
  `verbose -> log -> emit`; `log` is a template and inlines, so the producer
  hot path is byte-equivalent. This is verified by the existing
  location/throughput tests passing unchanged.

## Risks / Trade-offs

- **CRTP + duck-typed concept** → the mixin is only valid for types that expose
  `log(LogLevel, FormatWithLocation<Args...>, Args&&...)`; misapplying it is a
  compile error, which is the desired failure mode.
- **`LoggerCore` is already a base of the concrete loggers** → adding
  `LoggerConvenience<LoggerCore>` as a base of `LoggerCore` (not of the concrete
  loggers) keeps the hierarchy single-inheritance for `FileLogger`/`ConsoleLogger`/
  `Iceoryx2Logger`; only `CompositeLogger` gains a second base.
- **`CompositeLogger` is `final`** → `final` forbids being a base, not having
  bases; the extra `LoggerConvenience<CompositeLogger>` base is fine.
- **Test fixtures still duplicate the methods** → explicitly out of scope; the
  mixin is reusable by them in a follow-up.

## Migration Plan

None — internal refactor, no runtime/config/format change. Rollback is a revert.
