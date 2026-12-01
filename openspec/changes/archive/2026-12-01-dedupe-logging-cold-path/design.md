# Design

## Context

See proposal.md for motivation. The three async loggers (`FileLogger`,
`ConsoleLogger`, `Iceoryx2Logger`) already share their producer/worker engine
through `detail::LoggerCore` (change `extract-logging-logger-core`). The
remaining duplication is cold-path: settings→config mapping, the
`initialize(const Settings&)` overload, throttle validation and the
`to_string()` suffix. `valid_required_text`/`valid_optional_text`/`copy_into`
already live in `detail::fixed_text.hpp` (change
`dedupe-logging-internals-and-sync-docs`); this change adds the next set of
shared cold-path helpers without touching any hot path.

Constraints that shape the approach:

- `LoggerCore` is a plain (non-CRTP) base templated on `Sink, ShardCapacity,
  MessageCapacity, MaxThreads, M`; it does not know the derived `Config` type.
- `detail::logger_core.hpp` must not gain a dependency on `nlohmann/json`
  (transitive via `settings.hpp`) — the producer/worker headers stay lean.
- `check_capacity` is a free function template in `nexigen::logging`
  (`settings.hpp`); the compile-time capacities are exposed by each logger as
  `static constexpr capacity()/max_threads()/message_capacity()`.
- Naming/style mandate 8; serialization mandates 9/11 are unaffected (no public
  type gains or loses a method).

## Goals / Non-Goals

**Goals:**

- Collapse the four duplicated cold-path blocks into single sites.
- Preserve the exact current behavior and the exact current `to_string()` text
  (so existing tests and diagnostics do not change).
- Keep `detail/logger_core.hpp` and `detail/async_worker.hpp` free of any new
  JSON or `settings.hpp` dependency.

**Non-Goals:**

- No change to the producer hot path, the worker drain loop, or the sinks.
- No consolidation of the triplicated convenience-method surface
  (`verbose`/`debug`/... in `LoggerCore`, `NullLogger`, `CompositeLogger`).
- No spec-level behavior change (the change opts out of specs).
- No change to `FileLogger`'s distinct `worker_thread` handling (see D1).

## Decisions

### D1 — Split the `apply_to` common prefix into two helpers

The three `apply_to` bodies do not share a uniform prefix:

- `ConsoleLoggerConfig::apply_to` and `Iceoryx2LoggerConfig::apply_to` are
  byte-identical (initial level, the worker-thread inherit/clear rule, poll
  ceiling, anti-spam).
- `FileLoggerConfig::apply_to` resets `out`, validates `log_root_directory`,
  sets `base_dir`/`max_file_size_bytes`, and copies `worker_thread` **directly**
  (no inherit/clear) — so its worker-thread semantics differ.

Decision: add two helpers in a new `detail/logger_cold_path.hpp`:

1. `apply_common_settings(const Settings&, core::LogLevel&, std::uint32_t& poll_us,
   SpamProtectionConfig&)` — the three scalar fields shared by all three
   (`initial_log_level`, `worker_poll_interval_us`, `spam_protection`).
2. `apply_canonical_worker_thread(const Settings&, core::ThreadSpec&)` — the
   inherit/clear-CPU rule shared by console and iceoryx2 only.

`FileLoggerConfig::apply_to` uses (1) and keeps its own `worker_thread` copy;
`ConsoleLoggerConfig::apply_to`/`Iceoryx2LoggerConfig::apply_to` use both (1)
and (2), becoming a two-call body.

Rationale: a single "common" helper would either silently change `FileLogger`'s
worker semantics or carry an `inherit` flag that reintroduces the split. Two
small helpers each name their exact policy.

Alternatives considered: a shared config base class — rejected (configs are
plain aggregates; inheritance would couple field layout and break aggregate
init); a single helper with a `bool canonical_worker` flag — rejected (flag
obscures the real difference).

### D2 — Fold `check_capacity` + `apply_to` into `detail::map_settings`

The three `initialize(const Settings&)` overloads share the sequence
`clear_startup_diagnostic → check_capacity → apply_to → initialize(cfg, meter)`.
A CRTP refactor of `LoggerCore` would reach the derived `initialize(cfg)`, but
that is a wide, high-churn change to the base for a 6-line body.

Decision: add a free function template

```cpp
template <std::size_t ShardCapacity, std::size_t MaxThreads, std::size_t MessageCapacity, class Config>
[[nodiscard]] core::Status map_settings(const Settings& settings, Config& out) noexcept;
```

in `detail/logger_cold_path.hpp`, which runs `check_capacity<...>` then
`apply_to(settings, out)` (found by ADL on `Config`). Each logger's overload
shrinks to:

```cpp
this->clear_startup_diagnostic();
Config cfg{};
if (const core::Status mapped = detail::map_settings<ShardCapacity, MaxThreads, MessageCapacity>(settings, cfg); !mapped)
    return this->fail(mapped);
return initialize(cfg, meter);
```

`clear_startup_diagnostic()`/`fail()` stay on the base (already factored), and
the logger passes its own compile-time capacities explicitly. This keeps
`logger_core.hpp` free of `settings.hpp`/JSON (the helper lives in the new
detail header, which is included only by logger/config translation units that
already include `settings.hpp`).

Alternatives considered: a CRTP base so the base can call the derived
`initialize(cfg, meter)` — rejected (changes all three base-clause declarations
for negligible gain); a protected `LoggerCore` method — rejected (would drag
`settings.hpp` into `logger_core.hpp`).

### D3 — Extract `detail::throttle_error`

`config_error` in `file_logger.hpp` and `iceoryx2_logger.hpp` duplicate the
throttle check verbatim. Add

```cpp
[[nodiscard]] std::string_view throttle_error(const ThrottleConfig&) noexcept;
```

returning `"throttle"` when `enabled` and a zero quota, else `{}`. Both
`config_error` bodies call it. Placed in `detail/logger_cold_path.hpp` alongside
the other cold-path helpers (it is validation used only by the loggers, not a
public API).

### D4 — Add `LoggerCore::finish_to_string`

The three `to_string()` methods share the `skipped`/`startup` suffix (and
File/Iceoryx2 add `writer_started`). Add a protected member on `LoggerCore`:

```cpp
[[nodiscard]] std::string finish_to_string(std::string_view name, bool include_writer) const;
```

that appends `writer_started` (when `include_writer`), `skipped`, the optional
`startup` diagnostic, and the closing `)`, after `core_to_string(name)`.
`FileLogger`/`Iceoryx2Logger` call it with `include_writer = true`,
`ConsoleLogger` with `false`. The produced text is byte-identical to today's.

Alternatives considered: folding everything into `core_to_string` — rejected
(the callers currently place `writer_started` before `skipped`, and the split
keeps each logger's prefix name explicit).

### D5 — Pin `FlushCell` to one cache line

`detail::async_worker.hpp` defines `FlushCell` as `alignas(64)` with
`requested`(8) + `drained`(8) + `sync_error`(1) + `pad_[47]`(47) = 64 bytes.
Add `static_assert(sizeof(FlushCell) == 64)`. The `alignas(64)` guarantees the
size is a multiple of 64, so the assert is meaningful only as an overflow guard:
it fails if a future edit adds a member or grows `pad_` past one cache line
(→ 128). It does not change any layout or memory order. The existing ordering
(relaxed `sync_error` store before the release `drained` store; acquire loads on
the waiter) is unchanged.

## Risks / Trade-offs

- **Behavior drift from over-unification** → the two-helper split in D1 is
  deliberately conservative; `FileLogger`'s worker handling is left untouched.
  Existing `to_string()`/`initialize()` output is kept byte-identical, so the
  logging test suite should pass without edits.
- **New `settings.hpp` dependency in a detail header** → `logger_cold_path.hpp`
  includes `settings.hpp` (for `Settings` and `check_capacity`), which pulls
  `nlohmann/json.hpp`. This is cold-path-only and confined to the logger/config
  translation units that already include `settings.hpp`; `logger_core.hpp`,
  `producer.hpp`, and `async_worker.hpp` gain no such dependency.
- **Helper granularity** → a few helpers each ~5 lines. Accepted: each names a
  distinct policy (canonical worker rule vs. scalar copy vs. throttle
  validation), which is the point of the dedup.
- **`static_assert` noise** → the D5 assert is a guard, not a behavior change;
  it cannot fail on the current layout and adds no runtime cost.

## Migration Plan

Pure internal refactor; no runtime migration. Order the tasks so the shared
helpers land first, then each logger is switched over one at a time, building
and running the logging suite after each switch. Rollback is a plain revert of
the change (no persisted state, no config, no on-disk format change).

## Open Questions

None — the scope is fully specified and the behavior-preserving refactor has no
deferred unknowns.
