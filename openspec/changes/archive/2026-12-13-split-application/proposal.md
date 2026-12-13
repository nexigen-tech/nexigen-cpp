# Proposal

## Why

`app/application.hpp` is 1 466 lines and contains the whole runtime body of
`Application<Policy>`: `create`, `run`, `shutdown`, subscription/output plumbing and
17 `fprintf(stderr, ...)` calls. The facade is the widest public surface in the tree:
its include closure is **193 project headers**, and every consumer pays for it.

### Measured before/after (prototype, 2026-12-11)

The "after" column is a **measured prototype**, not an estimate: `include/` was copied
to a scratch tree, `application.hpp` was replaced by a declaration-only facade
(`unique_ptr<Impl<Policy>>`, all methods declared, pointer-returning methods keep only
forward declarations), and the same commands were replayed with the project's flags.

| Measurement | Before | After (prototype) |
|---|---:|---:|
| `#include <nexigen/app/application.hpp>` standalone | 4.27 s | **1.32 s** (−69 %) |
| `#include <nexigen/hw/can/com/can_client.hpp>` standalone | 4.13 s | **1.40 s** (−66 %) |
| `application.hpp` transitive closure | 193 | **47** |
| `can_client.hpp` transitive closure | 219 | **74** |
| `examples/app/ex_app_quickstart.cpp` (full TU, PCH) | 7.12 s | 6.46 s (−9 %) |
| `examples/app/ex_app_cli_settings.cpp` (full TU, PCH) | 6.85 s | 6.57 s (−4 %) |
| `tools/nexigen-canrx/main.cpp` (full TU, PCH) | 8.20 s | 7.91 s (−4 %) |
| `app/policies/console_policy.hpp` | 3.72 s | 3.68 s (unchanged) |
| Files including `app/application.hpp` | 12 | 12 |
| `fprintf(stderr, ...)` in `include/` | 17 (mostly this header) | 0 |

### What the numbers say

- The facade's own surface becomes **three times cheaper** and loses 146 of 193
  transitive headers. That is the real win, and it is what an installed consumer
  without a PCH pays.
- `hw/can/com/can_client.hpp` inherits the win, because a hardware adapter currently
  embeds the application facade (219 → 74 headers).
- **In-tree consumer TUs were estimated to improve 4–9 %** before implementation,
  because a CAN tool already includes `com`, `hw` and `chrono` itself. That estimate is
  superseded by ADR 0018's measurement: 0–18 % depending on policy, with custom-policy
  TUs neutral. A build-time claim of "tens of seconds saved" would be false and is not made.
- Policy headers are unaffected: their cost comes from `logging`, not the facade.

So the motivation is: a public facade that does not publish its whole runtime, an
adapter that stops embedding an application, a 4× smaller transitive surface for
external consumers, and the `fprintf` defect. Not a rebuild-speed project.

## What Changes

- Split the header into a **declaration surface** and a **compiled body**:
  - `app/application.hpp` declares `Application<Policy>` over an opaque
    `std::unique_ptr<detail::ApplicationImpl<Policy>>`; methods return pointers to
    forward-declared types (`metrics::Counter*`, `Gauge*`, `Histogram*`,
    `com::EventProducer<T>*`, `com::Node&`) and complete value types
    (`com::Status`, `com::Result<...>`, `contracts` payloads, `phm::HealthState`).
  - `app/detail/application_impl.hpp` holds the current bodies and state.
  - `src/app/application.cpp` defines the destructor and non-template pieces.
  - `src/app/application_<policy>.cpp` instantiate `Application<policy>` for the four
    built-in policies; the public header declares `extern template` for them.
- Keep the template shape: no virtual dispatch on the hot path, no policy type erasure.
  A user-defined policy includes `app/detail/application_impl.hpp` in its own TU
  (documented escape hatch, used by the examples with custom policies).
- Replace the 17 `fprintf(stderr, ...)` calls: failures travel in
  `ApplicationCreateError` and `core::SettingsDiagnostic`, and printing is the CLI
  layer's job.
- Add a **static closure budget** (`cmake/check_header_closure.py`,
  `cmake/header-closure-budget.tsv`) for `app/application.hpp` (≤ 50) and
  `hw/can/com/can_client.hpp` (≤ 80), so the surface cannot silently regrow.
- Record the measured table and the verification method in
  `docs/adr/0018-application-compile-surface.md`, and add the rule to
  `docs/agents/architecture-rules.md` (a public facade declares, it does not define).

Not changing: every requirement and scenario of `app/runtime`.

## Capabilities

### New Capabilities

- `app/compile-surface`: what a translation unit that includes the application facade
  compiles, which policies the library instantiates, the escape hatch for user
  policies, the rule that library headers do not print, and the closure budget.

### Modified Capabilities

None. `app/runtime` describes behavior and does not change.

## Impact

- **Performance / latency / memory:** no run-time change. `Application` is a cold-path
  lifecycle facade; one pointer indirection per call is unmeasurable against
  `signalfd`/WaitSet/syscall work. One extra allocation in `create`, where the facade
  already heap-allocates `Node`, `TelemetryCore`, the embedded time base and the signal
  guard.
- **Compile time (measured):** standalone facade 4.27 → 1.32 s, `can_client.hpp`
  4.13 → 1.40 s. The pre-implementation 4–9 % in-tree estimate is superseded by
  ADR 0018's measured 0–18 % range. The ADR records the method so the numbers are
  reproducible.
- **Observability:** none added. Removing `fprintf` moves cold-path failure text into the
  diagnostics the facade already returns; no meter, logger or `OBS-*` scenario is added.
- **APIs:** `Application<Policy>` keeps its methods and semantics. Source compatible for
  the four built-in policies; a custom policy includes the impl header (one line),
  documented in the header and the ADR.
- **Code:** `app/application.hpp`, new `app/detail/application_impl.hpp` and
  `src/app/application*.cpp`, `CMakeLists.txt`, the 17 `fprintf` sites,
  `cmake/check_header_closure.py` + budget file, `tests/CMakeLists.txt`,
  `examples/app/*` custom policies.
- **Docs:** ADR 0018, `docs/agents/architecture-rules.md`,
  `docs/agents/quality-gates.md`, `GLOSSARY.md` / `GLOSSARY_RUS.md`.
