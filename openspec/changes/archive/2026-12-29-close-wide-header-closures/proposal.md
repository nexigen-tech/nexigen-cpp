# Proposal

## Why

After ADR 0131 the installed public surface is zero-row (494 public headers,
`public-surface.tsv` header-only), but `quality/build-budget.tsv` still pins
`header_closure_over_50 = 2`. The two remaining public headers over 50 project
headers are:

- `app/application_events.hpp` — closure **63** (25 com, 11 core, 9 tracing,
  6 app, 6 metrics, 4 contracts, 1 chrono, 1 phm); template event bodies pull
  the event transport graph plus, through `app/application.hpp`, the whole
  `tracing/tracer.hpp` graph, `metrics/meter.hpp` graph and
  `core/settings_diagnostic.hpp` chain;
- `logging/iceoryx2_logger.hpp` — closure **61** (24 logging, 16 com, 14 core,
  5 runtime, 2 chrono); the logger template needs `LoggerCore`/`Iceoryx2Sink`,
  while configuration declarations and cold-start helpers additionally pull the
  `logging/settings.hpp` tree, `logger_options.hpp`, `run_scope.hpp`,
  `service_naming.hpp` and the unused `logger_cold_path.hpp`.

These are the only two remaining public headers above the threshold. Closing
both to at most 49 project headers lets `header_closure_over_50` lower **2 → 0**,
register both facades at 49 in `header-closure-budget.tsv`, move the
public-surface criterion to its strict maximum, and turn the closure budget into
a zero-exceedance invariant. This directly follows ADR 0131's explicit
follow-up ("closure wave") and aligns with the long-lived compile-surface
programme.

## What Changes

- **Trim `app/application.hpp` façade includes and event convenience includes.**
  - Extend the existing forward-declaration blocks in
    `app/telemetry_identity.hpp` with `tracing::Tracer` and the metrics
    instrument templates `Counter`, `Gauge`, `ExplicitBucketHistogram` (already
    allowed by that header's existing module-namespace exception rows; no new
    exception row). Forward-declare the metric policy enum names opaquely there
    (and `core::ConcurrencyPolicy` in `core/enum_engine.hpp`) instead of
    including the metrics policy enum headers, so the policy declaration
    header closure budgets stay unchanged.
  - In `app/application.hpp` replace `tracing/tracer.hpp` with
    `app/telemetry_identity.hpp`, remove `metrics/meter.hpp` and replace
    `core/settings_diagnostic.hpp` with `core/settings_source.hpp`; add a
    forward declaration `struct SettingsDiagnostic;` to
    `core/settings_source.hpp` (core module namespace; no new exception).
  - Remove the unused `application_templates.hpp` include from
    `app/application_events.hpp`; TUs using `Application::run(Tick)`/`logger()`
    include `application_templates.hpp` explicitly. Update explicit
    `core/settings_diagnostic.hpp` includes where diagnostic fields/size are
    consumed.
  - Expected: `app/application.hpp` closure 37 → **24**;
    `app/application_events.hpp` closure 63 → **49**.
- **Encapsulate the iceoryx2 logger configuration and cold helpers.**
  In `include/nexigen/logging/iceoryx2_logger.hpp`:
  - move `ValidatedIceoryx2LoggerConfig` and nested `Builder` private storage
    behind private `Impl` pointers declared in the header and defined in
    existing `src/logging/iceoryx2_logger_config.cpp`; keep public value
    semantics, accessors, builder setters/build and JSON/settings factories
    unchanged (copy/move declared where needed);
  - move builder default construction (including `com::run_scoped_service`
    default service name) out-of-line into that compiled unit;
  - declare and implement a compiled capacity-check helper so inline
    `initialize(const Settings&)` no longer includes `logging/settings.hpp`,
    sharing the single capacity rule with the existing template
    `check_capacity`;
  - remove `logging/settings.hpp`, `logging/logger_options.hpp`,
    `logging/logger_cold_path.hpp`, `logging/concepts/logger_concept.hpp`,
    `com/pubsub/run_scope.hpp` and `com/pubsub/service_naming.hpp` from the
    logger header (forward-declare `LoggerPolicyConfig`, `ThrottleConfig`,
    `Settings` in `nexigen::logging`); move the `concepts::Logger` static pin
    to `tests/logging/iceoryx2_logger_test.cpp` (same pattern as FileLogger,
    ADR 0077).
  - Expected: `logging/iceoryx2_logger.hpp` closure 61 → **49**; no new header,
    source unit, target or module edge.
- **Lower the closure ceiling and register zero-exceedance guards.**
  - `quality/build-budget.tsv`: `header_closure_over_50 2 2 → 0 0`, citing ADR
    0132; all other rows (494 public headers, ratio 0.946360153256705, JSON
    1.4 %, direct carriers 6) unchanged.
  - `cmake/header-closure-budget.tsv`: register
    `app/application_events.hpp` and `logging/iceoryx2_logger.hpp` at 49 each
    (rows 40 → 42), without raising any existing budget.
  - Update `app/compile-surface` policy scenario to `header_closure_over_50 is
    at most 0`, application closure measured value 38 → 24, and active
    docs/specs/glossaries/CHANGELOG to the new measured closures and zero
    ceiling.
- **Tests, header-cost measurement and records.**
  Refresh `quality/header-cost.tsv` on `build-release-com` (49 sampled headers,
  protocol v1, no hard-bound/spread threshold change; verify no regression above
  the 5 000 ms hard bound), update all active tests hardcoding `2 closure(s)`,
  `header_closure_over_50 2 2` or 40 closure rows, add capability
  `quality/wide-header-closure` (5 requirements / 20 scenarios) and
  `tests/quality/wide_header_closure_test.py`, ADR 0132, traceability/risk/
  scenario-map/facts and single-pass ledger closeout. After archive: modules 19,
  headers 548 (494 public + 54 detail), `source_cpp` 283, CLI 23, capabilities
  250, requirements 1 942, scenarios 5 958, ADRs 131, archived changes 423.

## Capabilities

### New Capabilities

- `quality/wide-header-closure`: decomposition of the last two public headers
  over closure 50 via app façade include forwarding/event include diet and
  logger configuration encapsulation, zero `header_closure_over_50`, registered
  closure-budget rows, behaviour/config/API preservation, refreshed header-cost
  evidence and final verification (5 requirements, 20 scenarios).

### Modified Capabilities

- `app/compile-surface`: `header_closure_over_50` ceiling moves from 2 to 0;
  `application.hpp` closure measurement moves from 38 to 24; the facade
  forward-declaration list includes `tracing::Tracer`; event header closure is
  at most 50 without new public headers.

## Impact

- **Performance/latency/memory:** no hot-path or runtime change. Event queue
  and producer pipeline stay allocation-free/lock-free; `Iceoryx2Logger` keeps
  `LoggerCore`/`Producer`/`AsyncWorker` inline hot paths unchanged; the
  configuration pimpl only adds cold config construction/copy ownership (no
  hot-path work), and `Header`/`LogFrame` layouts, capacities, timings and
  diagnostics remain unchanged. No new atomic/concurrency code; `alignas(64)`,
  shard sizing and `std::memory_order` untouched.
- **Public API/contracts:** no public signature, symbol, namespace, schema,
  platform contract, config-api row, event format or runtime behavior change.
  Source-level include migration only: `application_events.hpp` stops providing
  `application_templates.hpp` transitively and `application.hpp` only
  forward-declares `SettingsDiagnostic`/`Tracer`/metrics instrument templates;
  consumers using those definitions include `application_templates.hpp` or
  `core/settings_diagnostic.hpp` as appropriate. `public_headers` stays 494,
  total 548, public-surface rows 0; no shims, no new public/detail header.
- **Budgets/facts:** `header_closure_over_50` 2 → 0 (the only ceiling change;
  shrink-only), closure-budget rows 40 → 42 at 49 each, `header_ratio` 494/522
  unchanged, JSON reach 1.4 % (7/494), direct 6, JSON-free 219, definitions
  support 12, header-size 0, modules 19, `source_cpp` 283, CLI 23; new
  capability/ADR/record increments as above.
- **Verification:** architecture/docs/facts and quality summary gates,
  public-surface/closure/header-size/json-free/com-dependencies/layering/
  detail-privacy/config-api/schema gates, targeted app/logging/config/packaging
  tests, refreshed header-cost measurement, strict OpenSpec/spec/archive
  validation, sequential CI tier, both coverage tiers and final eight-cell
  matrix, followed by one-pass ledger closeout.
