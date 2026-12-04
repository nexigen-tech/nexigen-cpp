# Design

## Context

`max_tracers` is validated by two settings hooks (JSON `read_max_tracers`, environment `apply_env_max_tracers`) against the provider's pool capacity (`TracerProvider::tracer_pool_capacity = 64`), but the bound `64` is duplicated as a literal and the two hooks disagree on the diagnostic message.

## Goals / Non-Goals

**Goals:**

- One named bound for the tracer-pool limit, shared by both settings hooks and the provider.
- One diagnostic message for an out-of-range `max_tracers`.

**Non-Goals:**

- No change to which values are accepted (`1..64`) or rejected (`0`, `> 64`).
- No change to the provider's clamp-at-use (`min(config.max_tracers, tracer_pool_capacity)`).

## Decisions

### D1 — Named constant `max_tracers_limit` in `tracer_provider_config.hpp`

Add a public constant in the `nexigen::tracing` namespace:

```cpp
inline constexpr std::size_t max_tracers_limit = 64;
```

It lives beside `TracerProviderConfig::max_tracers` (whose comment already says "effective pool limit (≤ 64)"), and `tracer_provider.hpp` already includes `tracer_provider_config.hpp`, so both the provider and the settings loader can reference it.

### D2 — Tie `TracerProvider::tracer_pool_capacity` to the constant

Change `static constexpr std::size_t tracer_pool_capacity = 64;` to `= max_tracers_limit;` so the physical pool size and the config limit can no longer drift.

### D3 — Rewrite `read_max_tracers` to one range check and one message

Replace the `read_uint` + manual lower-bound pattern with a single check:

```cpp
const auto it = document.find(key);
if (it == document.end()) {
    return;
}
std::uint64_t value = 0;
if (!io::unsigned_value(*it, value) || value < 1ULL || value > max_tracers_limit) {
    add_diagnostic(diagnostics, source, key, "expected an integer in 1..64");
    return;
}
out.options.max_tracers = static_cast<std::uint32_t>(value);
```

`io::unsigned_value` rejects non-unsigned JSON (negative, float, string, bool), so the full `[1, max_tracers_limit]` contract is enforced in one place with one message, byte-matching the environment hook.

### D4 — Point `apply_env_max_tracers` at the constant

Replace the literal `64ULL` in the `read_env_range_u32` call with `max_tracers_limit`; the helper and its existing `"expected an integer in 1..64"` message stay unchanged.

## Risks / Trade-offs

- **Diagnostic text change for `> 64`** → Intended: unifies `"expected an integer in range"` with `"expected an integer in 1..64"`. No test asserts the old `> 64` message; the spec only requires "a diagnostic is recorded".
- **`std::size_t` vs `std::uint64_t` bound** → On this platform both are 64-bit unsigned; the constant converts implicitly into `read_env_range_u32`'s `std::uint64_t` parameter and the `value > max_tracers_limit` comparison without warning.
