# ADR 0047 — Policy declaration surfaces, split `ApplicationImpl`, and optional application definitions

- **Status:** Accepted
- **Date:** 2026-12-17
- **Scope:** `include/nexigen/app/policies/*.hpp`,
  `include/nexigen/app/detail/*.hpp`, `include/nexigen/app/application_events.hpp`,
  `include/nexigen/app/application_ports.hpp`, `include/nexigen/logging/{console,file,iceoryx2}_logger.hpp`,
  `src/app/**`, `tests/app/compile_surface/**`, `tests/CMakeLists.txt`,
  `tests/packaging/{smoke_test.sh,consumer/*,public_headers/CMakeLists.txt}`,
  `cmake/{header-closure-budget.tsv,header-cost-sample.txt,module-namespace-exceptions.tsv}`,
  `quality/{build-budget.tsv,header-cost.tsv}`, docs, packaging and specs
- **Change:** `openspec/changes/app-compile-surface-wave2`
- **Specs:** `app/compile-surface`
- **Gates:** `cmake/check_header_closure.py`, `cmake/check_build_budget.py`,
  `cmake/check_module_namespace.py`, `cmake/check_detail_privacy.py`,
  `cmake/check_public_surface.py`, `cmake/check_layering.py`,
  `cmake/check_link_graph.py`, `cmake/check_header_prints.py`,
  `cmake/check_json_free.py`, `cmake/check_architecture_docs.py`,
  `scripts/run-quality-gates.sh`, `tests/packaging/smoke_test.sh`
- **Follows:** ADR 0015, ADR 0017, ADR 0018, ADR 0022, ADR 0030, ADR 0032,
  ADR 0042, ADR 0046

## Context

The remaining top include-cost headers were in `app` (2026-12-16 GCC 15.2,
release flags, standalone include): `app/detail/application_impl_definitions.hpp`
4212.0 ms / p95 4699.1 (closure 196), `app/policies/iceoryx2_policy.hpp`
4005.8 ms / 4022.5 (closure 140), `app/detail/application_impl.hpp` 3808.5 ms
/ 4093.8 (closure 153). The four public policy headers and `policies.hpp` were
implementation headers (closures 116–140), and `iceoryx2_policy.hpp` included
the full `<nlohmann/json.hpp>` parser for an inline template JSON pair even
when a consumer never serialized a policy. `application_impl.hpp` still held
every runtime body inline and included events, concrete metric instruments,
embedded time base, settings, supervision and the transport node.

## Decision

### D1. Policy headers declare; support headers define

`app/policies/policies.hpp` is the COM-free umbrella over the three declaration
headers. The shared forward declarations for the logging, metrics and tracing
component types live in `app/telemetry_identity.hpp` (justified `logging`,
`metrics` and `tracing` namespace rows in
`cmake/module-namespace-exceptions.tsv`), which every policy declaration header
already includes; this keeps direct policy includes and the umbrella acyclic.
The public console/file/null/iceoryx2 policy headers keep their paths, policy
structs, nested aliases, static hook declarations, `to_string`, formatter and
JSON declarations, but no longer include concrete logger/sink/settings headers
or `<nlohmann/json.hpp>`. Their closures are 7, 7, 7 and 10 headers (budget 7
each, iceoryx2 10); `policies.hpp` is 10.

Installed definitions support:

- `app/detail/policies_impl.hpp` (COM-free, installed in both COM modes, closure
  129) includes the concrete console/file/null loggers, metric/trace sinks,
  settings and `metrics/meter.hpp`, and defines the Console/File/Null hook
  bodies verbatim.
- `app/detail/iceoryx2_policy_impl.hpp` (COM-only, closure 141) includes the
  concrete Iceoryx2 logger/sinks, settings, transport node and JSON parser, and
  defines `iceoryx2_shared_node`, `SharedNodeProvider::get`, the three hooks
  and the template `to_json`/`from_json` pair verbatim.

The three public logger class templates' meter parameter is declared
`class M` with the `MeterLike` constraint still enforced on instantiation
through their `LoggerCore` base/static assertions, so the policy declaration
headers can name the concrete logger types while `metrics::Meter` is still
forward-declared. Built-in policy units and consumers calling hooks/serializing
include the appropriate policy support header; composition points that relied
on the removed transitive chrono include now include `chrono/timestamp.hpp`
directly. Diagnostics, formatters, JSON output and hook behavior are unchanged.

### D2. `ApplicationImpl` declaration surface and optional definitions

`app/detail/application_impl.hpp` declares `ApplicationImpl<Policy>` over an
opaque `std::unique_ptr<detail::ApplicationImplState<Policy>>` (closure 26,
budget 26; pre-split 153). The support split is:

- `application_impl_state.hpp` (closure 66) owns the runtime state identifiers
  and small shared accessors; the destructor and lifecycle/supervision/node/
  logger/tracer/diagnostics/attachment bodies live in the core definitions
  header where their pointed-to types are complete.
- `application_impl_definitions.hpp` (COM-only, closure 180 = budget) includes
  the state, `application_templates.hpp`, `telemetry_core_impl.hpp`, settings,
  embedded time base, SIGPIPE guard, event consumer set and node; it defines the
  core lifecycle/supervision/node/logger/tracer/diagnostics/bookkeeping facade
  members and never defines `counter`/`gauge`/`histogram` or events.
- `application_instruments_definitions.hpp` (COM-only, closure 92, budget 92)
  includes the state and concrete `metrics/{counter,explicit_histogram,gauge,meter}.hpp`
  and defines the instrument facade/impl/state members and lazy meter.
- `application_events.hpp` remains the public event definitions header; custom
  policies using `subscribe`/`publish` include it explicitly. Its event
  ownership templates moved from `application_ports.hpp`, which now only holds
  the two type-erased attachment bases (closure 0 via a forward-declared
  `com::IEventConsumer` row).

Built-in library units (`src/app/application*.cpp`, `telemetry_core*.cpp`)
include every definitions/policy support header they instantiate.

### D3. Packaging, installation and public surface

The installed definitions-support set grows from four to eight `app/detail/`
headers: `application_impl.hpp`, `application_impl_definitions.hpp`,
`application_impl_state.hpp`, `application_instruments_definitions.hpp`,
`application_supervision.hpp`, `telemetry_core_impl.hpp`, `policies_impl.hpp`
and `iceoryx2_policy_impl.hpp`. `telemetry_core_impl.hpp` and `policies_impl.hpp`
install in both COM modes; the other six are COM-only. All are excluded from
every public `FILE_SET HEADERS`; the public surface stays 567 headers, total
headers grow 612 → 616 (567 public + 49 detail), app headers 33 → 37, and
`src/**/*.cpp` stays 247. Root `CMakeLists.txt` install rules, `src/app/CMakeLists.txt`
PRIVATE sources, `tests/packaging/smoke_test.sh`, `install_surface_test.py`,
rule 3.6 and the GLOSSARY name all eight.

### D4. Compile-surface probes and budgets

New probes cover policy declaration-only compilation, lifecycle-only custom
policy (core definitions only), optional instrument and event positive
consumers, and negative missing-instrument, missing-event and missing-policy-
support builds. `cmake/header-closure-budget.tsv` gains ten rows (five policy
declaration surfaces, `application_impl.hpp`, the two definitions support
headers and the two policy support headers). `quality/build-budget.tsv` lowers
the shrink-only ceilings from measurement: `header_closure_over_50` 11 → 6,
`json_direct_carriers` 17 → 16, `json_reach_share` 10.2 → 9.3 %, `public_headers`
stays 567 and `header_ratio` stays 1.481 (measured 1.480, within the reference
tolerance); root `CMakeLists.txt` stays ≤ 400 lines.

## Prototype and measurements

The prototype split was validated on a scratch copy of `include/` and landed
as the final declaration/support split after compile-surface probes confirmed
direct include orders and behavior. Closure counts (project headers) before
and after:

| Header | Before closure | After closure | Budget |
|---|---:|---:|---:|
| `app/policies/policies.hpp` | 129 | 10 | 10 |
| `app/policies/console_policy.hpp` | 116 | 7 | 7 |
| `app/policies/file_policy.hpp` | 116 | 7 | 7 |
| `app/policies/null_policy.hpp` | 88 | 7 | 7 |
| `app/policies/iceoryx2_policy.hpp` | 140 | 10 | 10 |
| `app/detail/application_impl.hpp` | 153 | 26 | 26 |
| `app/detail/application_impl_definitions.hpp` | 196 | 180 | 180 |
| `app/detail/application_instruments_definitions.hpp` | — (in impl) | 92 | 92 |
| `app/detail/policies_impl.hpp` | — | 129 | 129 |
| `app/detail/iceoryx2_policy_impl.hpp` | — | 141 | 141 |

Measured standalone include cost (`cmake/measure_header_cost.py`, 3 runs,
2026-12-17; before values from `quality/header-cost.tsv` 2026-12-16; two
post-change runs are shown because the shared machine's desktop load varied
between runs; `quality/header-cost.tsv` records the final run):

| Header | Before median / p95 | After median / p95 (run 1) | After median / p95 (final) |
|---|---:|---:|---:|
| `app/detail/application_impl.hpp` | 3808.5 / 4093.8 ms | 517.1 / 614.3 ms | 514.5 / 523.8 ms |
| `app/policies/iceoryx2_policy.hpp` | 4005.8 / 4022.5 ms | 762.6 / 772.3 ms | 667.6 / 678.3 ms |
| `app/detail/application_impl_definitions.hpp` | 4212.0 / 4699.1 ms | 4009.7 / 4058.6 ms | 4536.1 / 4564.0 ms |

`application_impl.hpp` and `iceoryx2_policy.hpp` drop ~86 % and ~81–83 % in
median. The `application_impl_definitions.hpp` median target of ≥ 15 % is
**not met** in either run (4009.7 ms and 4536.1 ms) and is recorded as measured
rather than weakened or hidden. Its closure is the 180-header union of the
slim application state with the accepted 126-header `telemetry_core_impl.hpp`
floor, whose `MetricProvider`/`metrics/meter.hpp` include tree dominates parse
time (same-session before measurement 4340.7–4437.0 ms; `telemetry_core_impl.hpp`
alone is ~3887 ms, and `metrics/meter.hpp` alone ~3162–3270 ms). Reducing that
floor requires the separate `telemetry_core_impl`/`metrics-meter-compile-surface`
follow-up; no behavior or include was hidden to fake the reduction. All policy headers and
`application_impl.hpp` exceed their targets, `header_closure_over_50` is 6
(remaining: three `synchro` headers, `logging/iceoryx2_logger.hpp`,
`hw/can/com/virtual_can_driver.hpp`, `app/application_events.hpp`),
`json_direct_carriers` is 16 and `json_reach_share` is 9.3 % (53/567). Other
sampled headers show only run-to-run/environment drift on the shared desktop
machine (the final run measured ~5–10 % slower across the board, including
unchanged headers); closure counts are deterministic and every closure target
is met.

## Consequences

- Policy headers and the `ApplicationImpl` declaration surface are cheap:
  consumers that only name policies or the runtime facade no longer parse the
  JSON parser, concrete sinks/settings, event transport or metric instruments.
- Custom-policy translation units now include the core lifecycle definitions
  and explicitly opt into `application_instruments_definitions.hpp` and/or
  `application_events.hpp`; omitting an optional header produces a diagnosable
  compile/link error, verified by negative probes. Omitting the core header
  remains a diagnosable error.
- The runtime behavior, lifecycle order, supervision, rollback, diagnostics,
  telemetry output, thread/affinity/signal handling and latency are unchanged;
  the opaque state adds one cold-path `ApplicationImplState` allocation in
  `ApplicationImpl` construction and no hot-path allocation or lock.
- The definitions-support exception grows from four to eight installed
  `app/detail/` files, with packaging allowlist, install tests, rule 3.6,
  GLOSSARY and specs updated in the same change. `telemetry_core_impl.hpp` and
  `metrics/meter.hpp` remain the recorded app/metrics compile-cost floor and
  follow-up.

### Verification

- Static gates: closure budgets, build budget, module namespace, detail
  privacy, public surface (567), layering, link graph (68 edges / 32 targets,
  0 baseline), json-free, header prints, architecture docs, traceability and
  vocabulary are green.
- Tests: app unit/COM policy/compile-surface/negative/positive probes, all
  built-in policy and `TelemetryCore` link probes, CAN tool/common tests and
  app examples pass in COM and COM-free builds. Packaging smoke passes in both
  COM and COM-free modes.
- Both coverage tiers pass all tests and their ratchets with no
  `quality/ratchet.tsv` changes: COM-free `app` 96.3 % (1093/1135), total
  95.7 % (27581/28827) (`scripts/validate.sh --tier coverage`); COM `app`
  94.8 % (1835/1936), total 95.1 % (39594/41644)
  (`scripts/validate.sh --tier coverage-com`). The earlier COM-free
  `nexigen_tracing_tests` failure was fixed in the parallel tracing-test session
  and the rerun is green.
- Tidy (`scripts/validate.sh --tier tidy` with the pinned clang-tidy 19.1.0.1)
  is green. The intentional missing-definition negative probes compile from
  generated copies under the build tree so clang-tidy's selected source corpus
  does not report their expected diagnostic as a header finding; two no-op
  `std::move` calls on the trivially copyable `RegistrationFailure` in
  `src/exec/control/execution_time_monitor.cpp` were removed and the stale
  `performance-move-const-arg` baseline row was deleted.
