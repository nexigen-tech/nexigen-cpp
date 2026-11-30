# Design

## Context

See `proposal.md` - Why. The concrete inconsistencies are:

- `CompositeLogger` exposes no aggregated `dropped()`/`pending()`; members are
  reached through `get<>()`.
- `ConsoleLogger::initialize(Settings)` duplicates `apply_to` and cannot bind a
  meter; `Iceoryx2Logger` has no Settings overload; only console has
  `using Config`.
- `ConsolePolicy` and `Iceoryx2Policy` skip `check_capacity`; `FilePolicy`
  hard-codes `128` instead of `Logger::message_capacity()`.
- `LoggerOptions` defaults `65536/64` do not fit the default logger templates
  `128/32`, so copying the documented defaults into a settings file fails.

All affected paths are cold configuration/diagnostic code; the producer and
worker hot paths do not change.

## Goals / Non-Goals

**Goals:**

- One Settings-to-config path for all three loggers.
- One capacity-check path for all three policies.
- Aggregated composite diagnostics with compile-time availability.
- Defaults that fit the default logger instantiations.
- Keep existing valid configurations working.

**Non-Goals:**

- Aligning `FileLoggerConfig::max_file_size_bytes` with
  `LoggerOptions::max_file_size_bytes`.
- Changing settings status/`loaded` semantics or app/suite error handling.
- Changing flush semantics or throughput.

## Decisions

### D1: Composite aggregation is a constrained fold

`DroppedStats` gains:

```cpp
constexpr DroppedStats& operator+=(const DroppedStats& other) noexcept {
    rate_limited += other.rate_limited;
    buffer_full += other.buffer_full;
    slot_exhausted += other.slot_exhausted;
    throttled += other.throttled;
    return *this;
}
```

`CompositeLogger` gains methods constrained by the member snapshots:

```cpp
[[nodiscard]] DroppedStats dropped() const noexcept
    requires (requires(const Loggers& lg) {
        { lg.dropped() } noexcept -> std::same_as<DroppedStats>;
    } && ...)
{
    DroppedStats total{};
    this->for_each([&total](const auto& lg) noexcept { total += lg.dropped(); });
    return total;
}

[[nodiscard]] std::size_t pending() const noexcept
    requires (requires(const Loggers& lg) {
        { lg.pending() } noexcept -> std::same_as<std::size_t>;
    } && ...)
{
    std::size_t total = 0;
    this->for_each([&total](const auto& lg) noexcept { total += lg.pending(); });
    return total;
}
```

The empty pack satisfies both requires-expressions vacuously and returns zero.
`NullLogger` implements `dropped()` returning `DroppedStats{}` and `pending()`
returning `0`, so `CompositeLogger<NullLogger>` works. A custom member without
the snapshots keeps the rest of the logger surface but makes the aggregate call
a compile-time error.

`get<>()` remains the way to inspect an individual member's pending cells; the
composite only exposes the cumulative public snapshots.

### D2: One Settings mapping per logger

`apply_to(Settings, Iceoryx2LoggerConfig&)` is added beside the existing console
and file helpers. It maps:

- `initial_log_level`;
- the canonical worker spec when `worker_thread_set` (clearing CPUs when the
  canonical spec did not set them, same rule as console);
- `worker_poll_interval_us`;
- `spam_protection`.

It preserves `service_name`, `app_id`, `max_subscribers`, `history_size`,
`throttle`, and `rotation` fields already present in the destination. The policy
sets service/identity before calling it.

All three loggers expose the same shape:

```cpp
[[nodiscard]] core::Status initialize(const Settings& settings,
                                      M* meter = nullptr) noexcept;
```

The implementation is the same three steps: `check_capacity`, `apply_to` into a
local config, `initialize(config, meter)`. The console's hand-written mapping is
deleted. `FileLogger` and `Iceoryx2Logger` gain `using Config = ...;` for
symmetry with `ConsoleLogger`.

### D3: Every policy uses the logger's own capacity limits

`ConsolePolicy::emplace_logger` calls `Logger::initialize(settings)` (which
already runs `check_capacity` and `apply_to`) instead of building the config
manually. `FilePolicy` and `Iceoryx2Policy` call:

```cpp
check_capacity<Logger::capacity(), Logger::max_threads(),
               Logger::message_capacity()>(settings)
```

before constructing a config or touching a node/subscriber. The hard-coded
`128` is removed. All three policies return `InvalidArgument` before starting a
worker or creating transport resources.

### D4: Capacity defaults match the default logger

`LoggerOptions` changes:

```text
spsc_ring_buffer_capacity: 65536 -> 128
max_producer_threads:       64    -> 32
message_capacity:           128   -> 128 (unchanged)
```

These are request defaults only. The settings loader leaves the presence flags
false when a field is absent, so runtime behavior for existing files is
unchanged; users who copy the documented defaults now pass `check_capacity` for
the default logger instantiations instead of being rejected.

### D5: Tests

- `composite_logger_test`: two members with different drops/pending sum;
  empty and `NullLogger` composites return zero; a member with no snapshots
  makes `dropped()`/`pending()` a compile-time error (negative compile test
  already exists for other APIs; use a `requires` expression).
- `settings_test`/`console_logger_test`/`file_logger_test`: all three
  `initialize(Settings)` overloads accept the same valid settings; capacity
  excess returns `InvalidArgument`.
- `iceoryx2_logger_test` (COM): Settings overload starts and publishes; the
  policy/apply_to path preserves service/identity.
- `app` policy tests: console/ice excess capacity rejected before worker/node;
  file uses the actual message capacity.
- `logger_options_test`: updated defaults and explicit-default acceptance.

## Risks / Trade-offs

- **Public defaults change** -> `to_string()` and explicit copies change; absent
  settings behavior is unchanged. This is an intentional ergonomics fix.
- **Conditional composite methods** -> a custom logger without snapshots can
  still be composed; only the aggregate call is unavailable, which is better
  than a runtime zero or a hard requirement on every `Logger`.
- **Policies become stricter** -> a configuration that previously silently
  ignored an excess capacity now fails before start; this matches the documented
  capacity contract.
- **Ice Settings overload has no identity argument** -> it uses the config
  defaults; the policy still applies service/identity before calling the config
  overload. The `apply_to` helper preserves identity when used explicitly.

## Migration Plan

1. Add `DroppedStats::operator+=`, composite methods, NullLogger snapshots.
2. Add ice `apply_to` and Settings overload; refactor console.
3. Add `using Config`, policy capacity checks, and update defaults.
4. Update tests/docs; run Debug/Release/TSan/ASan and
   `openspec validate --strict`.

Rollback is a revert; no persisted data or file format changes.

## Open Questions

None.
