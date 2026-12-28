# Design

## Context

Baseline on clean `HEAD c0ddcea8` (ADR 0131): facts 19 modules, 548 headers
(494 public + 54 detail), 283 `source_cpp`, 23 CLI, 249 capabilities, 1 937
requirements, 5 938 scenarios, 130 ADRs, 422 archived changes;
`cmake/public-surface.tsv` header-only (0 rows); `quality/build-budget.tsv`:
`public_headers 494`, `header_ratio 0.946360153256705` (494/522),
`json_reach_share 1.4` (7/494), `json_direct_carriers 6`,
`header_closure_over_50 2`; `com-groups.tsv` 64 (33/31); definitions-support 12
(4 both, 8 com_only); JSON-free 219; header-size 0; closure-budget 40 rows;
generated JSON headers/units 390/5 426 lines; matrix 8/8 PASS (190 COM-free /
340 COM tests), wall sum 1 178 s; `quality/header-cost.tsv` has 49 headers
(max p95 1 319.2 ms from 2026-12-22) while the tracked
`quality/release-bar.tsv` is a stale 2026-12-16 30-header artifact (do not
treat it as the closure baseline; refresh header-cost after the change).

## Include-graph analysis

### `app/application_events.hpp` — baseline closure 63

Module breakdown: **com 25, core 11, tracing 9, app 6, metrics 6, contracts 4,
chrono 1, phm 1**. Direct includes (9):

| Direct include | Its closure |
|---|---:|
| `app/application.hpp` | 37 |
| `app/application_templates.hpp` | 38 |
| `app/application_ports.hpp` | 9 |
| `com/event/event_channel.hpp` | 30 |
| `com/event/event_consumer.hpp` | 23 |
| `com/event/event_header.hpp` | 4 |
| `com/event/event_producer.hpp` | 21 |
| `com/pubsub/loss_info.hpp` | 3 |
| `com/pubsub/service_name.hpp` | 3 |

Dominant non-event chain: `application.hpp` pulls 9 `tracing/*` headers via
`tracing/tracer.hpp` solely for a pointer return in `tracer_for`, 3 metrics
headers via `metrics/meter.hpp` (`meter`, `metric_identity`, `metric_kind`),
and `settings_diagnostic.hpp` → `settings_source.hpp` for a `span` return type.
The event-transport cluster itself is required by the template bodies
(`EventChannel`/`EventConsumer`/`EventProducer`); its union is what remains
after the façade chain is trimmed. `application_templates.hpp` is included only
for convenience (`run(Tick)`/`logger()` definitions are not used by the event
bodies) and adds one header.

Graph-measurement simulation on the authoritative header graph (excluding
the start header):

| Step | Headers removed from closure | Closure |
|---|---|---:|
| Baseline | — | 63 |
| Replace `tracing/tracer.hpp` chain with existing forward declarations in `app/telemetry_identity.hpp` | 9 tracing + chrono/timestamp + fault_injection; add `app/identity` + `app_id` | 55 |
| Drop `metrics/meter.hpp` (forward instrument templates in existing metrics forward block) | `meter`, `metric_identity`, `metric_kind` | 52 |
| Replace `settings_diagnostic.hpp` with `settings_source.hpp` + core forward declaration | `settings_diagnostic` | 50 |
| Drop transitive `application_templates.hpp` convenience include | `application_templates` | **49** |

Forward declarations fit existing rules with **no new module-namespace
exception rows**:
- `app/telemetry_identity.hpp` already owns the `nexigen::metrics` and
  `nexigen::tracing` namespace exception rows (ADR 0046); extend those blocks
  with `template <std::size_t, std::size_t> class Tracer;` and
  `Counter`/`Gauge`/`ExplicitBucketHistogram` declarations;
- `core/settings_source.hpp` is a core header, so adding
  `struct SettingsDiagnostic;` inside `nexigen::core` is in-module and legal;
  `std::span<const core::SettingsDiagnostic>` accepts an incomplete element
  in the declaration (verified with a C++23 `-fsyntax-only` probe);
- no new public header is introduced; `app/application.hpp` closure becomes
  **24** (37 → 24).

Decomposition options for `application_events.hpp`:

| Option | Closure / cost | Verdict |
|---|---|---|
| **A1 — façade include trim + forward declarations + drop convenience template include** | **49**, no new header/API, no exception growth; update explicit includes for `application_templates`/`settings_diagnostic` consumers | **Selected** |
| A2 — split subscribe and publish definitions into two public headers | Input-only **56**, output-only **57** without A1 (shared `application.hpp` dominates); also requires a new public header/net-zero swap and call-site migration | Rejected |
| A3 — move event definitions behind an opaque compiled helper/type erasure | Large template/API/hot-path redesign; allocations/indirection on the event path | Rejected |
| A4 — keep 63 and renew accepted floor/raise ceiling | Keeps `header_closure_over_50 = 2`; violates the goal and no-budget-raise rule | Rejected |

The selected A1 migration is include-only for consumers:
`application_events.hpp` no longer transitively supplies
`application_templates.hpp` (`run(Tick)`/`logger()`), and `application.hpp`
only forward-declares `SettingsDiagnostic`/`Tracer`/metric instruments;
translation units that dereference those complete types add the owning include
(`application_templates.hpp`, `core/settings_diagnostic.hpp`) — all in-repo
sites are updated and packaging/compile-surface fixtures verify the documented
includes.

### `logging/iceoryx2_logger.hpp` — baseline closure 61

Module breakdown: **logging 24, com 16, core 14, runtime 5, chrono 2**.
Direct includes (16) with own-union contribution:

| Direct include | Closure | Unique contribution |
|---|---:|---:|
| `logging/logger_core.hpp` | 30 | 18 |
| `logging/iceoryx2_sink.hpp` | 25 | 12 |
| `logging/logger_cold_path.hpp` | 17 | 1 (unused in this header) |
| `logging/settings.hpp` | 16 | 6 (settings + 5 transitive) |
| `logging/logger_options.hpp` | 9 | 2 (`logger_options`, `shard_state`) |
| `com/pubsub/run_scope.hpp` | 6 | 1 (`run_scope`; pulls `service_naming`) |
| `com/pubsub/service_naming.hpp` | 5 | 1 (shared with run_scope) |
| `core/app_id.hpp` | 4 | 1 |
| `logging/throttle_config.hpp` | 4 | shared |
| `com/pubsub/node.hpp` / `service_name.hpp` | 3 each | shared |
| `core/result.hpp` / `core/log_level.hpp` | 3 / 1 | shared |
| `runtime/thread_management.hpp` | 2 | shared |
| `logging/concepts/logger_concept.hpp` | 6 | 1 |
| `logging/log_service_options.hpp` | 1 | shared |

The config-only declaration closure is 23 headers; the logger template's
irreducible base (`logger_core` + `iceoryx2_sink` + node/service/spool) is 48
headers. The reducible config/cold-start set is 12 headers: `settings` tree
(6), `run_scope`+`service_naming` (2), `logger_cold_path` (1),
`logger_options`+`shard_state` (2), and the `logger_concept` header (1; its
static assertion can move to the existing COM test as FileLogger did per ADR
0077). Removing all 12 yields **49** headers with zero added headers.

Decomposition options for `logging/iceoryx2_logger.hpp`:

| Option | Closure / cost | Verdict |
|---|---|---|
| **L1 — pimpl the non-template validated config/builder + compiled cold helpers + explicit include diet + move concept pin to test** | **49**, no new header/cpp/target, config API/value semantics/accessors preserved, no hot-path change | **Selected** |
| L2 — split `ValidatedIceoryx2LoggerConfig` into a new public config header | Config closure 23 + logger base 48; if logger includes config closure stays ~61; adds/swaps a public header and contradicts validated-config owner rule | Rejected |
| L3 — pimpl/compile the `Iceoryx2Sink` transport state instead of config pimpl | Could remove event/publisher/spool chains (base 48) but touches per-record worker path and is a larger compile-surface redesign; leave for a later wave if needed | Rejected for this change |
| L4 — pimpl config but keep `logger_cold_path`/`logger_options`/settings includes | Closure remains 50–55; does not reach target | Rejected |
| L5 — keep 61 and leave ceiling 2 | Fails strict zero-exceedance goal | Rejected |

L1 implementation details:
- `ValidatedIceoryx2LoggerConfig` and `Builder` keep their public names,
  nested `Builder`, accessors, setters, `build`, `from_json`/`to_json`,
  settings factory and immutability; private storage becomes an opaque
  `Impl`/`State` owned through a pointer with out-of-line special members in
  existing `src/logging/iceoryx2_logger_config.cpp` (value copy/move semantics
  preserved; cold-only ownership cost). `LoggerPolicyConfig`, `ThrottleConfig`
  and `Settings` are forward-declared in `nexigen::logging` (same module; no
  module-namespace exception row).
- `Builder()` is declared in the header and defined in the compiled unit so
  `com::run_scoped_service` and its default values live where they are needed;
  `run_scope.hpp`/`service_naming.hpp` leave the public header.
- The inline `initialize(const Settings&)` template calls one compiled
  capacity-check helper taking runtime capacities and a forward-declared
  `Settings`; the single capacity rule remains shared with the existing
  `check_capacity` template (implemented once in an existing compiled logging
  unit). No behavior/diagnostic/order changes.
- Remove unused `logger_cold_path.hpp` and `logging/concepts/logger_concept.hpp`
  from this header; add `static_assert(logging::concepts::Logger<logging::Iceoryx2Logger<>>, ...)`
  to `tests/logging/iceoryx2_logger_test.cpp` (COM test, alongside the existing
  `QuiescableLogger` pin; FileLogger precedent in ADR 0077). The logger still
  structurally satisfies the concept; only where the compile pin lives changes.
- `LoggerCore`, `Producer`, `AsyncWorker`, `Iceoryx2Sink`, log-frame layout and
  hot-path operations are untouched; `source_cpp` stays 283.

## Decisions

### D1 — Apply A1 for `app/application_events.hpp` (63 → 49)

Extend `app/telemetry_identity.hpp` existing forward blocks and declare the
metric policy enum names opaquely (`AccessPolicy`, `ResetPolicy`, plus
`using core::ConcurrencyPolicy`) while adding the single
`enum class ConcurrencyPolicy : std::uint8_t;` forward declaration to
`core/enum_engine.hpp`; this keeps the policy declaration header closure
budgets unchanged without adding include edges. Add
`struct SettingsDiagnostic;` to `core/settings_source.hpp`; update
`app/application.hpp` includes as above; remove `application_templates.hpp`
from `app/application_events.hpp`. Add explicit includes where complete
`SettingsDiagnostic`/`Application` template members are used
(`detail/application_impl_state.hpp`, `detail/application_impl_definitions.hpp`,
tools/tests that inspect diagnostic fields, consumers using
`run(Tick)`/`logger()`). Expected: app closure 24, events closure 49.

### D2 — Apply L1 for `logging/iceoryx2_logger.hpp` (61 → 49)

Implement pimpl config/builder in existing `src/logging/iceoryx2_logger_config.cpp`;
keep config declarations in `iceoryx2_logger.hpp`; remove direct config/cold
includes; forward declare same-module types; move `Logger` static_assert pin to
`tests/logging/iceoryx2_logger_test.cpp`; preserve exact config API/JSON/
diagnostics/threading behavior and COM-free compilation of the config-only
header path. No new headers, `.cpp`, targets, modules or edges.

### D3 — Lower `header_closure_over_50` to zero and register guards

Update `quality/build-budget.tsv` `header_closure_over_50` value/target 2 → 0
with ADR 0132; all other rows unchanged (no ceiling raised). Append two rows to
`cmake/header-closure-budget.tsv` for `app/application_events.hpp` 49 and
`logging/iceoryx2_logger.hpp` 49 (rows 40 → 42), notes cite ADR 0132 and
measured values; keep `app/application.hpp` budget 50 (measured 24; no raise).
Update `app/compile-surface` policy scenario to `header_closure_over_50 is at
most 0`, update application closure measured 38 → 24 in the supervision
requirement/scenario, and update active docs/specs that state closure >50 or
40 rows. No existing ceiling/floor/ratchet is relaxed.

### D4 — Refresh header-cost evidence and preserve contracts

Run `cmake/measure_header_cost.py --root . --build-dir build-release-com
--runs 5 --warmup 1` after the implementation; update `quality/header-cost.tsv`
49 rows with the new protocol-v1 measurement, verify every row <5 000 ms hard
bound and record any control drift/round notes per ADR 0060; do not change the
hard bound, sample set, protocol or spread policy. Note that tracked
`quality/release-bar.tsv` is stale (2026-12-16, 30 headers) — do not use its
old 4 078 ms p95 as a current baseline; optionally refresh it only if all
artifact gates can be produced honestly (never fabricate SKIP→PASS). Keep all
public headers 494, total 548, ratio 0.946360153256705, JSON 1.4 % (7/494),
direct 6, JSON-free 219, definitions-support 12, header-size 0, `source_cpp`
283, modules 19, CLI 23; no new namespaces exception, shim, contract, schema or
config-api row.

### D5 — Capability, tests, records and verification

Add capability `quality/wide-header-closure` (5 requirements / 20 scenarios,
standard/100.0) and `tests/quality/wide_header_closure_test.py` (<=500 lines,
exactly 20 `@scenario quality/wide-header-closure#...` annotations; CTest
`nexigen_wide_header_closure_test` in both Python branches, quality label,
timeout 120, skip-77). Test covers include graph/closures 49/49, app forward
declarations/consumer includes, logger pimpl config/API/COM-free behavior,
zero `header_closure_over_50`, 42 closure-budget rows, 0 budgets raised,
header-cost sample boundary, negative fixtures for new >50 closure/stale
registry row/heavy include, active tests updates, docs/ADR 0132 and final
verification. Add ADR 0132 and README row, CHANGELOG, traceability/risk row
(`standard`, 100.0, measured 20/20), update active tests hardcoding 2 closure
counts/40 rows/`public_surface` docs; after archive facts 250 capabilities /
1 942 requirements / 5 958 scenarios / 131 ADRs / 423 archived changes;
regenerate scenario map/floors, facts, quality summary and one-pass ledger
closeout with successor `close-wide-header-closures`/date 2026-12-29.

## Risks / Trade-offs

- **Forward declarations and include migration:** application event TUs that
  accessed `SettingsDiagnostic` fields or instantiated `run(Tick)`/`logger()`
  via `application_events.hpp` must include the owning header explicitly.
  Compile every configuration, packaging/consumer smoke, and compile-surface
  fixtures; no public signature/semantic changed.
- **Pimpl config cold cost/ABI:** `ValidatedIceoryx2LoggerConfig` and Builder
  gain pointer storage and out-of-line special members in the cold config path;
  no hot path, log-frame layout, JSON/schema, config-api row or accessor
  signature changes. Verify config-api gate, value copy/move/immutability,
  COM-free config compilation, defaults/diagnostics and all logging tests.
- **Static assertion placement:** moving the `Logger` concept pin from the
  header to `tests/logging/iceoryx2_logger_test.cpp` follows FileLogger's
  ADR 0077 precedent; without a test pin the concept guarantee could regress.
  Keep an explicit test pin and verify `logging/logger-concept` checks.
- **Closure at 49/49:** only one header of headroom; both facades are
  registered at 49 in `header-closure-budget.tsv` and the global ceiling is
  0, so any regression above 50 fails. If an implementation needs a new
  compile dependency, remove another dependency instead of raising a budget.
- **Header-cost measurement noise:** timings drift; deterministic closure
  counts decide the change. Refresh the recorded sample after the code change
  and keep the hard bound/protocol untouched; stale `quality/release-bar.tsv`
  must not be cited as current.
- **No public API behavior change:** `application_events.hpp` still provides
  all event member definitions; `application.hpp` still declares all members;
  `iceoryx2_logger.hpp` still declares config and logger class. Only transitive
  include convenience and cold config storage change.

## Migration and verification

1. Apply D1/D2 include/forward-declaration/pimpl edits in existing files;
   update explicit includes and test/consumer sites; target closures 49/49 and
   app 24.
2. Apply D3/D4 budgets/spec/docs/tests/header-cost refresh; verify all static
   gates and negative fixtures.
3. Add capability test/CTest, ADR 0132, traceability/risk records; run strict
   OpenSpec validation and `check_architecture_docs --check-change-facts`.
4. Run sequential `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier
   ci --j 64`, both coverage tiers and final eight-cell
   `scripts/run-test-matrix.sh -j 64`; archive, append one ledger snapshot via
   `record_archive_fact_corrections.py --write --successor
   close-wide-header-closures --date 2026-12-29`, regenerate scenario
   map/floors/facts/quality summary, run `graphify update .`, confirm clean
   final tree. No behavior/schema/contract/hot-path change.
