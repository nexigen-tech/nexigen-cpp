# Design

## Context

See `proposal.md` for the measured before/after. Facts that shape the approach:

- `Application<Policy>` is a template; the policy supplies logger, meter and trace-sink
  types and is chosen at compile time. The runtime body references `com::Node`,
  `TelemetryCore<Policy>`, `phm::SupervisedEntity`, `contracts::ApplicationStateReporter`,
  `com::EventConsumerSet<16>` and `com::FieldListener<...>` as members held by value
  (only `node_`, `infra_`, `embedded_` and `sigpipe_` are already `unique_ptr`). A
  declaration-only header therefore needs either complete types (parse cost stays) or an
  opaque member (parse cost drops).
- The facade's **public signatures** return `metrics::Counter*`, `metrics::Gauge*`,
  `metrics::Histogram*`, `com::EventProducer<T>*`, `com::Node&` and, by value,
  `com::Status`, `com::Result<contracts::GroupStatePayload>`,
  `com::Result<contracts::TriggerResponse>`, `phm::HealthState`,
  `std::span<const core::SettingsDiagnostic>`. Pointers and references need forward
  declarations only; the value types must be included. This is why the prototype floor is
  ~1.1 s, not "no includes at all".
- 12 TUs include the facade (6 CAN tools, 2 examples, 2 tests, 2 more). They already
  include `com`, `hw` and `chrono` for their own reasons, which is why the measured
  in-tree gain is small and uneven (0–18 % per TU, depending on policy and TU).
- The project PCH (`core/pch.hpp`) precompiles the `nlohmann` and cold std prelude only;
  it does not precompile `application.hpp`.
- `cmake_minimum_required(VERSION 3.25)`: `extern template`, `FILE_SET` and C++23 are
  available.
- The facade is cold path: created once per process, drives `signalfd`, WaitSet,
  background threads and `run`.

## Goals / Non-Goals

**Goals:**

- The facade's surface stops publishing the runtime: closure 193 → ≤ 50, standalone
  4.27 s → ≤ 2.1 s (prototype 1.32 s).
- `hw/can/com/can_client.hpp` stops embedding an application: closure 219 → ≤ 80.
- No behavior change, no test relaxation, and no printing from library headers.
- A mechanical budget so the surface cannot regrow.

**Non-Goals:**

- Making the facade non-template or type-erasing the policy.
- Promising a large full-rebuild saving in-tree (the measurement is 0–18 % per consumer TU, with custom-policy TUs neutral).
- Splitting `TelemetryCore` (closure 130) or `policies/` (138); follow-ups if measurements justify.
- Changing `app/runtime` behavior.

## Decisions

### D1. Opaque state plus forward-declared pointer types

The class keeps its public methods and `max_subscriptions` and replaces the 15 members
with `std::unique_ptr<detail::ApplicationImpl<Policy>>`. Pointer/reference return types
become forward declarations; only the value types above are included. Policy-independent
member templates (`run(Tick)`, the logger accessor) live in `application_templates.hpp`;
the event member templates live in `application_events.hpp`; non-template member
definitions are compiled from `src/app/application.cpp`.

Measured prototype cost of that declaration surface: **1.07 s** with forward declarations
and **1.53 s** if the metric/transport headers are included for their types. The
prototype actually compiled the full facade header: 4.27 s → **1.32 s**, closure
193 → **47**.

*Alternative:* move only the bodies into `detail/` and keep the members. Rejected: the
member types still require complete definitions, so the parse cost stays at ~4.2 s; the
prototype shows the opaque member is what buys the 3×.

*Cost:* one indirection per facade call (cold path) and one allocation in `create`.

### D2. Explicit instantiation per built-in policy

`app/application.hpp` ends with `extern template` declarations for the four built-in
policies; `src/app/application_<policy>.cpp` includes the compiled definitions unit
(`src/app/application.cpp`) plus the policy header and writes
`template class Application<policies::XPolicy>;`. `Iceoryx2Policy` is tag-parameterized:
only the canonical `<'I', 'C', 'E', 'X'>` tag is built in; another tag is a custom policy.
The destructor is defined in the compiled definitions unit where `Impl` is complete, so
`unique_ptr<Impl>` needs no inline deleter.

Honest effect: this removes duplicate code generation and makes "one definition" true, but
it is **not** where the measured wins come from (the body instantiation costs ~0.3 s in a
consumer TU). It is kept because a declaration-only header needs the body compiled
somewhere, and one place is better than twelve.

*Alternative:* non-template `Application` with a runtime policy factory. Rejected: the
policy is a compile-time type and the change would touch every telemetry user.

### D3. Custom policies include the definitions unit

`detail/application_impl_definitions.hpp` is documented as the integration point for a
user-defined policy. It brings the installed definitions unit
(`application_impl.cpp`, the copy of `src/app/application.cpp`). Examples that instantiate
`Application` with a custom policy include it. Omitting it yields undefined references,
which the header doc comment explains.

*Alternative:* instantiate only built-ins and reject unknown policies. Rejected: the
platform is meant to be extended, and the examples demonstrate exactly that.

### D4. `fprintf` moves out of the library

The 17 `fprintf(stderr, ...)` calls become `ApplicationCreateError` text plus
`core::SettingsDiagnostic` entries; `create` already returns the error, and tools already
print what they receive. `tests/app` gains a case that a failed bootstrap yields a
diagnostic with the same text and writes nothing to `stderr`.

### D5. Closure budget as a static gate

`cmake/check_header_closure.py` computes the transitive project-include closure of the
headers listed in `cmake/header-closure-budget.tsv` and fails when a count grows. Initial
rows: `app/application.hpp` ≤ 50 (prototype 47), `hw/can/com/can_client.hpp` ≤ 80
(prototype 74). It runs with the other static gates and needs no build tree.

*Alternative:* compile-time measurement in CI. Rejected as the primary gate: noisy on
shared runners; the closure count is the deterministic cause, not the symptom. The
timing numbers stay in the ADR as evidence, not as a gate.

## Risks / Trade-offs

- **[The in-tree speedup is small and the change is invasive]** → accepted explicitly: the
  measured range is 0–18 % for a consumer TU (custom-policy TUs are neutral). The
  justification is the public surface, the adapter, external consumers and the `fprintf`
  defect. If those are not worth it, the
  change can stop after group 2 (the extraction), which is harmless on its own.
- **[External consumers rely on the header to provide telemetry types]** → they now include
  the `com`/`metrics` header they name; source compatible for code that only uses
  `Application`. Recorded in the ADR.
- **[Custom policy users break]** → documented escape hatch and a link error naming the
  symbols; the examples are the acceptance test.
- **[Closure budget blocks legitimate growth]** → the budget file is data; raising a row is
  a reviewed edit with a reason, like the ratchet.
- **[`fprintf` removal changes tool output]** → tools print the diagnostics they already
  receive; output-asserting tests are updated in the same commit and the diff reviewed for
  user-visible text.
- **[Opaque member hides state from debuggers]** → `ApplicationImpl` is a named type in the
  installed `detail/` header, so a debugger and the tests can still inspect it.

## Migration Plan

1. Record the baseline and the prototype numbers (repository, flags, date) in the ADR draft.
2. Extract `detail/application_impl.hpp` with the current bodies and members; `application.hpp`
   includes it (temporary umbrella). All trees green, no behavior change. **This step alone is
   a safe stop point.**
3. Introduce the opaque member, the out-of-line declarations and the explicit instantiations;
   build all trees.
4. Move `fprintf` to diagnostics.
5. Add the closure gate, re-measure, write ADR 0018, update docs.
6. Rollback: step 2 is a pure extraction; reverting 3–5 restores today's header with no residue.

## Open Questions

- Whether `TelemetryCore<Policy>` follows the same pattern (closure 130, included by the
  facade and by tests). Measured decision after this change.
- Whether the impl header stays installed or becomes build-only with a public alias.
  Keeping it installed is simpler and does not change the package.
