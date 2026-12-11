# ADR 0018 — Application compile surface

- **Status:** Accepted
- **Date:** 2026-12-11
- **Change:** `openspec/changes/split-application` (spec `app/compile-surface`)
- **Gate:** `cmake/check_header_closure.py` + `cmake/header-closure-budget.tsv`,
  registered as `nexigen_header_closure_gate` and run by
  `scripts/run-quality-gates.sh` and CI. The no-print rule is
  `cmake/check_header_prints.py` (`nexigen_header_prints_gate`).

## Context

`app/application.hpp` was a 1 466-line header that carried the whole runtime of
`Application<Policy>`: state, bootstrap, run loop, event plumbing and 17
`fprintf(stderr, ...)` calls. Its transitive project-include closure was 193
headers, and `hw/can/com/can_client.hpp` inherited 219 because it included the
facade. Every consumer paid for a body it never needed to parse more than once.

Measurements below were taken on 2026-12-11 with GCC 15.2.0
(`c++ (Ubuntu 15.2.0-16ubuntu1) 15.2.0`), release flags from
`build-release-com/compile_commands.json` (`-std=c++23 -O3 -DNDEBUG
-fno-exceptions -fno-rtti -frtti`, no ccache), as the minimum of 3 runs for a
standalone include and 2 runs for a full translation unit.

## Decision

1. `app/application.hpp` is a **declaration surface**. It declares
   `Application<Policy>` over `std::unique_ptr<detail::ApplicationImpl<Policy>>`
   and defines no member body. The policy-independent template bodies
   (`run(Tick)` and the logger accessor) live in
   `app/application_templates.hpp`; the runtime state lives in
   `app/detail/application_impl.hpp`; the member definitions are compiled from
   `src/app/application.cpp`.
2. The pointer-returned event API lives in `app/application_events.hpp`. A TU
   that calls `subscribe`, `subscribe_with_config` or `publish` includes it;
   it also includes `application_templates.hpp`. `detail/application_impl.hpp`
   includes both for custom-policy users. This is what keeps `application.hpp`
   itself under the closure budget while the payload and callback types still
   instantiate in the consumer.
3. Value types stay in the facade (`ApplicationCreateError`, `com::Status`,
   `com::Result<contracts::...>`, `phm::HealthState`,
   `core::SettingsDiagnostic`). Pointer/reference types are forward declared
   (`metrics::Counter/Gauge/Histogram`, `com::Node`, `com::EventProducer<T>`);
   only the small concept/default-meter headers are included.
4. The library compiles one explicit instantiation per built-in policy in
   `src/app/application_{console,file,iceoryx2,null}.cpp`; the facade declares
   the non-template members with `extern template`. `Iceoryx2Policy` has a
   canonical tag (`'I','C','E','X'`); a user-chosen tag is a custom policy.
5. A user-defined policy includes
   `nexigen/app/detail/application_impl_definitions.hpp` (which brings the
   installed copy of `src/app/application.cpp`) in the TU that instantiates
   `Application<Policy>` (documented in the impl header).
6. Cold-path failures travel in `ApplicationCreateError::message` and
   `core::SettingsDiagnostic`; the CLI layer prints `user_message()`. No header
   under `include/nexigen/` calls `fprintf`, `printf`, `puts` or `std::cerr`.

## Measured before/after

| Measurement | Before | After | Ratio |
|---|---:|---:|---:|
| `#include <nexigen/app/application.hpp>` standalone | 6.88 s | 1.29 s | 0.19 |
| `#include <nexigen/hw/can/com/can_client.hpp>` standalone | 6.95 s | 1.44 s | 0.21 |
| `app/application.hpp` project closure | 193 | 26 | 0.13 |
| `hw/can/com/can_client.hpp` project closure | 219 | 72 | 0.33 |
| `examples/app/ex_app_quickstart.cpp` (custom `Iceoryx2Policy` tag) | 8.87 s | 8.86 s | 1.00 |
| `examples/app/ex_app_cli_settings.cpp` (no facade include) | 7.67 s | 7.33 s | 0.95 |
| `tools/nexigen-canrx/main.cpp` (built-in `ConsolePolicy`) | 8.87 s | 7.30 s | 0.82 |
| `app/policies/console_policy.hpp` standalone | 6.63 s | 6.88 s | 1.04 |

All rows: GCC 15.2.0, release flags (`-std=c++23 -O3 -DNDEBUG -fno-exceptions
-fno-rtti -frtti`), 2026-12-11, no ccache. Ratios are the reproducible claim;
the proposal's 4.27 s baseline was measured on a faster host, so absolute times
here are ~60 % higher while the after/before ratio is at least as good.

The prototype numbers in the proposal (4.27 → 1.32 s, 4.13 → 1.40 s) reproduce
in direction and magnitude: the measured after/before ratios are 0.19 and 0.21,
better than the prototype's ~0.31. They are not within ±10 % of that ratio on
this host; the absolute wall time differs because this host is slower. The
deterministic, reproducible claim is the closure count, and that is gated.

**Honest reading.** Standalone facade and adapter inclusion drop by ~80 %. The
in-tree facade consumers do not show a uniform 4–9 % win: the two examples that
name `Application` are custom-policy TUs and must include the impl header, so
they are neutral; a built-in-policy tool (`nexigen-canrx`) improved 18 %, and a
TU that does not include the facade (`ex_app_cli_settings`) is noise. The
justification is the public surface, the adapter, external consumers and the
`fprintf` defect, not a build-time promise.

The prototype is committed as `tests/app/compile_surface/declaration_only.hpp`
plus an `OBJECT` fixture; its Ninja dependency list is 46 project headers
(≤ 60). The behaviour oracle is
`tests/app/compile_surface/behaviour_guard_test.cpp` (identity, time-base mode,
supervision established before `run`).

## Budget and escape hatch

`cmake/header-closure-budget.tsv` currently holds:

```
app/application.hpp        50
hw/can/com/can_client.hpp  80
```

The gate fails when a closure grows past its row or a row names a missing
header; raising a row is a reviewed edit with a reason, like the ratchet.
`app/compile-surface` fixes the rule; `nexigen_header_closure_gate` and
`nexigen_header_closure_gate_selftest` make it mechanical.

Omitting the definitions wrapper for a custom policy is a diagnosable link error:
the facade's non-template members are declared but not defined in the public
header, and the impl header's doc comment names the fix. The built-in
`ConsolePolicy`, `FilePolicy`, `NullPolicy` and canonical `Iceoryx2Policy` link
without it.

## Consequences

- `Application<Policy>` behavior is unchanged; `app/runtime` scenarios pass with
  the existing suite plus the new guard.
- One pointer indirection per facade call and one allocation in `create`; the
  facade is cold path.
- Consumers that call metric handles include the metric header they name
  (`metrics/counter.hpp`, `gauge.hpp`, `explicit_histogram.hpp`); consumers that
  call `subscribe`/`publish` include `app/application_events.hpp`.
- No header under `include/nexigen/` calls `fprintf`, `printf`, `puts` or
  `std::cerr`. The recorder's pre-existing video-drain warning moved to
  `src/recorder/video_drain_warning.cpp`; its user-visible text is unchanged.
