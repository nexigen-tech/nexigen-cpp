# Proposal

## Why

The `max_tracers` upper bound (`64`, the provider's tracer-pool capacity) is a magic number duplicated in three places, and the two settings hooks validate it inconsistently:

- `read_max_tracers` (JSON) reads with `io::read_uint(..., 64ULL, ...)` — upper bound only — and patches the lower bound manually, emitting **two different** diagnostics: `"expected an integer in range"` for `> 64` and `"expected 1..64"` for `0`.
- `apply_env_max_tracers` (environment) uses `io::read_env_range_u32(..., 1ULL, 64ULL, ...)` with the message `"expected an integer in 1..64"`.
- `TracerProvider::tracer_pool_capacity = 64` is a private constant that must stay equal to the loader's bound or the two silently drift.

The behavior is already correct (accept `1..64`, reject `0` and `> 64`), but the bound and the diagnostic are inconsistent and unshared.

## What Changes

- Introduce one named constant `max_tracers_limit` (64) as the single source of truth for the tracer-pool bound.
- Tie `TracerProvider::tracer_pool_capacity` to that constant.
- Rewrite `read_max_tracers` to a single `[1, max_tracers_limit]` range check with one diagnostic message (`"expected an integer in 1..64"`), matching the environment hook.
- Point `apply_env_max_tracers` at the shared constant instead of the literal `64ULL`.

No accepted/rejected value changes; only the `> 64` JSON diagnostic text unifies from `"expected an integer in range"` to `"expected an integer in 1..64"`.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `tracing/tracing-settings`: the "Invalid input degrades to best effort" requirement gains the shared named bound and a zero-rejection scenario.

## Impact

- **Code:** `include/nexigen/tracing/tracer_provider_config.hpp` (new constant), `include/nexigen/tracing/tracer_provider.hpp` (tie `tracer_pool_capacity`), `src/tracing/tracing_settings.cpp` (`read_max_tracers`, `apply_env_max_tracers`); a regression test in `tests/app/app_settings_test.cpp`.
- **Performance / latency:** none — settings loading is cold-path.
- **Memory allocation:** none added.
- **APIs / wire formats:** none.
