# Tasks

## 1. Named constant

- [x] 1.1 Add `inline constexpr std::size_t max_tracers_limit = 64;` to `include/nexigen/tracing/tracer_provider_config.hpp` (namespace `nexigen::tracing`, beside `TracerProviderConfig::max_tracers`).

## 2. Tie the provider pool capacity

- [x] 2.1 Change `TracerProvider::tracer_pool_capacity` to `= max_tracers_limit;` in `include/nexigen/tracing/tracer_provider.hpp`.

## 3. Unify the JSON hook

- [x] 3.1 Rewrite `read_max_tracers` in `src/tracing/tracing_settings.cpp` to a single `[1, max_tracers_limit]` range check via `io::unsigned_value` + `add_diagnostic("expected an integer in 1..64")`.

## 4. Point the environment hook at the constant

- [x] 4.1 Replace the literal `64ULL` with `max_tracers_limit` in `apply_env_max_tracers`.

## 5. Regression test

- [x] 5.1 Add an assertion in `tests/app/app_settings_test.cpp` that an out-of-range `max_tracers` (0 and 65) produces a diagnostic whose message names the `1..64` range.

## 6. Verification

- [x] 6.1 Build (`cmake --build build -j 64`) and run the full tracing + app settings suites; verify 0 failures.
