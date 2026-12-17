# Design

## Context

See `proposal.md` — Why. Measured facts at the start of this change (2026-12-17, clean tree at
`98ba134`):

- 19 modules, 68 direct edges, 32 targets, 0 cycles/rank violations/baseline; 612 headers (567
  public + 45 detail), 247 `src/` `.cpp`, header ratio 1.480, `header_closure_over_50 = 11`,
  `json_reach_share = 10.2 %`, `json_direct_carriers = 17`.
- Header cost (`quality/header-cost.tsv`): `app/detail/application_impl_definitions.hpp`
  4212.0 ms median / 4699.1 p95 (closure 196 = 153 `application_impl.hpp` ∪ 126
  `telemetry_core_impl.hpp` + 26 `application_templates.hpp`); `application_impl.hpp` 3808.5 /
  4093.8 ms (closure 153); `app/policies/iceoryx2_policy.hpp` 4005.8 / 4022.5 ms (closure 140);
  `application.hpp` 591.3 ms (closure 25); `telemetry_core.hpp` 414.7 ms (closure 7).
- Direct includes driving those closures:
  - `application_impl.hpp` includes `application_events.hpp` (57), `application_supervision.hpp`
    (40), `application_ports.hpp` (via events), `app_settings.hpp` (47), `embedded_time_base.hpp`
    (22), concrete `metrics/{counter,explicit_histogram,gauge,meter}.hpp` (25/25/25/35),
    `com/event/event_consumer_set.hpp` (19), `com/pubsub/node.hpp` (4), `phm/health_state.hpp`
    (1), plus small app/core headers. Moving events+metrics+embedded out of the core brings its
    union to ~87; keeping telemetry_core_impl in the custom definitions gives a ~173-header
    core union.
  - `iceoryx2_policy.hpp` includes `<nlohmann/json.hpp>`, `com/pubsub/node.hpp` (4),
    `logging/iceoryx2_logger.hpp` (64), `metrics/iceoryx2_metric_sink.hpp` (40),
    `metrics/meter.hpp` (35), `metrics/metrics_settings.hpp` (35),
    `tracing/iceoryx2_trace_sink.hpp` (36), `tracing/tracing_settings.hpp` (49),
    `logging/settings.hpp` (12), plus `telemetry_identity`/`result`/`thread_management`.
    Removing the implementation/settings/parser includes leaves a declaration header of ~18.
  - `console_policy.hpp`/`file_policy.hpp` closure 116, `null_policy.hpp` 88, `policies.hpp` 129
    (the same concrete component/settings includes). All five public policy headers are in the
    `header_closure_over_50` set; after declaration-surface split only six non-policy public
    headers remain >50.
- Existing compile-surface infrastructure: `application.hpp` is a declaration surface with
  opaque `ApplicationImpl<Policy>` (ADR 0018); `telemetry_core.hpp` is a declaration surface
  with opaque `detail::TelemetryCoreImpl` and definitions support `detail/telemetry_core_impl.hpp`
  (ADR 0046); `app/detail/{application_impl,application_impl_definitions,
  application_supervision,telemetry_core_impl}.hpp` are the four installed `app/detail/`
  definitions-support files (packaging allowlist, `check_detail_privacy` ceiling 0,
  `docs/agents/architecture-rules.md` rule 3.6); `app/application.hpp` is 25 closure / budget
  50; `cmake/header-closure-budget.tsv` gates 10 headers; `quality/header-cost.tsv` samples
  include the three heavy app headers; `quality/header-cost-sample.txt` names them.
- `app/CMakeLists.txt` owns COM-gated `application.hpp`, `application_events.hpp`,
  `application_create_error.hpp`, `application_ports.hpp`, `application_templates.hpp`,
  `policies/iceoryx2_policy.hpp` and the three application support headers as PRIVATE sources;
  root `CMakeLists.txt` explicitly installs the four support headers only in COM builds except
  `telemetry_core_impl.hpp` (COM-free). `src/app/application.cpp` includes
  `application_impl_definitions.hpp`; `src/app/application_<policy>.cpp` include
  `application.cpp` + the policy header; `src/app/telemetry_core*.cpp` instantiate built-in
  TelemetryCore; `policies_json.cpp` defines the COM-free policy JSON pairs.
- No concurrent/atomic/hot-path code is touched; `alignment`, shard sizing and
  `std::memory_order` decisions in `TelemetryCore`/`Application` remain unchanged.

## Goals / Non-Goals

**Goals:**

- Make all four policy headers declaration surfaces with concrete definitions support headers:
  `app/detail/policies_impl.hpp` (COM-free) and `app/detail/iceoryx2_policy_impl.hpp` (COM);
  keep every policy type, alias, hook signature, diagnostic, formatter and JSON result
  identical. Reduce each policy header closure to ≤ 30, `policies.hpp` closure to ≤ 30,
  `json_direct_carriers` 17 -> 16 and `header_closure_over_50` 11 -> 6 (measured).
- Make `app/detail/application_impl.hpp` a declaration surface (opaque
  `ApplicationImplState<Policy>`, closure ≤ 50) and split `application_impl_definitions.hpp`
  into core lifecycle definitions (≤ 180 closure) plus optional
  `application_instruments_definitions.hpp` (≤ 110 closure); keep event definitions in
  `app/application_events.hpp` and require custom policies to include only the optional
  definitions they use. Preserve all `app/runtime`, `app/application`, `app/policies` and
  `app/compile-surface` behavior/scenarios.
- Lower measured standalone include cost of the three sampled app headers with a prototype
  before committing: target median reductions ≥ 50 % for `application_impl.hpp`, ≥ 60 % for
  `iceoryx2_policy.hpp`, ≥ 15 % for `application_impl_definitions.hpp`, with no regression in
  any other sampled header. Record the reproducible before/after table in ADR 0047.
- Keep the public header count 567 and zero new module edges/targets/ranks; add only detail
  support headers (+4 detail: app headers 33 -> 37, total 612 -> 616 = 567 + 49), update
  budget/gates/packaging/docs/facts coherently.

**Non-Goals:**

- No change to policy behavior, telemetry sink/logger behavior, `Application` lifecycle,
  supervision, event API, JSON/text/formatter output, thread/affinity/signal behavior or
  public signatures.
- No new public header or public facade; no change to `metrics/meter.hpp` (separate
  `metrics-meter-compile-surface` change) and no line-by-line reduction of
  `telemetry_core_impl.hpp` beyond what documentation/forward declarations in this change
  safely allow; its 126-header closure is the accepted floor for custom
  `Application`/`TelemetryCore` definitions and a recorded follow-up.
- No change to built-in policy set, `extern template` shape or library target layout; no
  shim headers (no path moves except new support headers; existing public policy paths stay).

## Decisions

### D1. Policy headers declare; support headers define

- `app/policies/policies.hpp` becomes the shared COM-free declaration/umbrella header:
  forward-declare the component types and settings named by `ConsolePolicy`, `FilePolicy`,
  `NullPolicy` and `Iceoryx2Policy` (logging/metrics/tracing namespaces; justified rows in
  `cmake/module-namespace-exceptions.tsv`), then include the three COM-free policy headers.
  Each policy header includes `policies.hpp` for the shared declarations (include-order-safe
  with `#pragma once`; verify direct include of each header and `policies.hpp` compiles).
  `iceoryx2_policy.hpp` additionally keeps the small `com/pubsub/node.hpp` include or
  forward-declares `com::Node` with a justified row; no logger/sink/settings/parser includes.
  Keep `Iceoryx2Policy` template JSON functions and `SharedNodeProvider::get` declared here,
  with definitions in the support header.
- New installed support `app/detail/policies_impl.hpp` (COM-free, both COM modes): includes
  concrete `console_logger`/`file_logger`/`null_logger`, console/json-file metric/trace sinks,
  logging/metrics/tracing settings and capacity helpers; defines inline
  `emplace_logger`/`emplace_metrics_sink`/`emplace_trace_sink` for `ConsolePolicy`,
  `FilePolicy` and `NullPolicy` matching current bodies exactly. `policies_json.cpp` keeps
  the non-template JSON pairs. No policy behavior/diagnostics change.
- New installed support `app/detail/iceoryx2_policy_impl.hpp` (COM-only): includes
  `iceoryx2_policy.hpp`, concrete Iceoryx2 logger/metric/trace sinks, settings, com node and
  `<nlohmann/json.hpp>`; defines `iceoryx2_shared_node`, `SharedNodeProvider::get`, the three
  Iceoryx2 hook bodies and template `to_json`/`from_json` exactly. Built-in policy units
  (`src/app/application_iceoryx2.cpp`, `src/app/telemetry_core_iceoryx2.cpp`) and any custom
  Iceoryx2 tag/policy tests include it; COM-free policy units (`application_console/file/null.cpp`,
  `telemetry_core.cpp`, `policies_json.cpp`) include `policies_impl.hpp` where needed.
- Public declarations keep `std::formatter` specializations and `to_string()` (trivial,
  string-only) available from the policy header; JSON and hook bodies need the support header.
  Update docs/comments (policy headers, `policies.hpp`, `app/policies` spec if wording
  references includes), examples/tests/probes/packaging consumers that call hooks/serialize
  or `static_assert(TelemetryCorePolicy<...>)` to include the support header.
- Budgets: add closure rows `app/policies/policies.hpp` ≤ 30,
  `app/policies/{console,file,null,iceoryx2}_policy.hpp` ≤ 30 (measured after prototype; lower
  if smaller), and support rows `app/detail/policies_impl.hpp` ≤ 145,
  `app/detail/iceoryx2_policy_impl.hpp` ≤ 150 to prevent support regrowth. Expected measured
  closure: policy headers ~10–20, `policies.hpp` ~15. `header_closure_over_50` drops 11 -> 6
  (the remaining six are the three `synchro` headers, `logging/iceoryx2_logger.hpp`,
  `hw/can/com/virtual_can_driver.hpp` and `app/application_events.hpp`).

### D2. `ApplicationImpl` declaration surface and optional definitions

- `app/detail/application_impl.hpp` declares `ApplicationImpl<Policy>` (constructor, destructor,
  all public methods matching current signatures, including `counter`/`gauge`/`histogram`,
  `node`, `logger`, `tracer_for`, diagnostics/to_string, input/output store/attach/log,
  supervision delegates and `initialize`/`run`/`run_cycle`/`shutdown`) over
  `std::unique_ptr<detail::ApplicationImplState<Policy>>`; no member state and no runtime-body
  includes (only standard `<memory>`, `<string>`, `<string_view>`, `<functional>`, `<span>`,
  `<chrono>` and the declaration headers already needed by return types via
  `application.hpp`; target closure ≤ 50, expected ~30).
- New installed support `app/detail/application_impl_state.hpp` defines
  `ApplicationImplState<Policy>` with the current state fields (now including the owned
  `metrics::Meter*`, `ApplicationSupervision`, `EventConsumerSet<16>`, attachments, diagnostics,
  embedded-time-base/SIGPIPE handles, etc.) and the core lifecycle bodies
  (`initialize`, `run`, `run_cycle`, `shutdown`, supervision delegates, node/logger/tracer,
  diagnostics, event attachment/bookkeeping). It includes the core dependencies
  (`app_settings`, `command_line`, `embedded_time_base`, `sigpipe_guard`,
  `application_supervision`, `application_ports`, `com/event/event_consumer_set`,
  `com/pubsub/node`, `telemetry_core`, `phm/health_state`) but **not**
  `application_events.hpp`, concrete metric instrument headers or `telemetry_core_impl.hpp`.
  Small accessors used by event/instrument definitions remain declared here and defined in
  the core definitions support.
- `app/detail/application_impl_definitions.hpp` (COM-only, custom-policy core) includes
  `application_impl.hpp`, `application_impl_state.hpp`, `application_templates.hpp`,
  `telemetry_core_impl.hpp` and defines the core `Application<Policy>` facade member
  definitions (create/destructor/run/supervised/report_*/group_state/trigger/shutdown/node/
  logger_erased/tracer_for/diagnostics/to_string/subscription_count/channel_config/
  identity_text/record_failure/attach_input/log_input_loss/store_input/store_output/
  initialized/shutdown_done/has_diagnostics/drain_inputs/run_cycle). It does not define
  `counter`/`gauge`/`histogram` or subscribe/publish; its closure target is ≤ 180 (measured
  expected ~173, from the union of the slim core support with `telemetry_core_impl.hpp`).
- New installed support `app/detail/application_instruments_definitions.hpp` (COM-only)
  includes `application_impl_definitions.hpp`/state plus
  `metrics/{counter,explicit_histogram,gauge,meter}.hpp` and defines the `Application<Policy>`
  `counter`/`gauge`/`histogram` facade members and the `ApplicationImpl`/state instrument
  methods (`ensure_meter`, `record_failure` helpers); target closure ≤ 110. Custom policies
  using instruments include this header after core; built-in library units include both.
- `app/application_events.hpp` keeps the public event member templates unchanged; custom
  policies using `subscribe`/`publish` include it explicitly (already documented for
  `Application` callers). Remove `application_events.hpp` from the core definitions include
  chain; built-in `src/app/application.cpp`/policy units include it so explicit instantiations
  of all members see the event definitions. No event behavior/closure budget change.
- Docs/spec/packaging update to the split definitions unit:
  `application_impl_definitions.hpp` (core) + `application_instruments_definitions.hpp`
  (optional instruments) + `application_events.hpp` (optional events) +
  `application_supervision.hpp` / `telemetry_core_impl.hpp` as before. Omission of an optional
  header produces a compile/link error naming the missing member/definition; add/update
  negative probes and custom-policy consumer compile tests. Add `application_impl_state.hpp`
  and `application_instruments_definitions.hpp` to CMake PRIVATE support sources, root COM
  install list and packaging smoke allowlist (four -> eight documented `app/detail/` files:
  `application_impl.hpp`, `application_impl_definitions.hpp`, `application_supervision.hpp`,
  `application_impl_state.hpp`, `application_instruments_definitions.hpp`,
  `telemetry_core_impl.hpp`, `policies_impl.hpp`, `iceoryx2_policy_impl.hpp`; with
  `telemetry_core_impl.hpp` and `policies_impl.hpp` installed in both COM modes and the other
  six COM-only). Update `docs/agents/architecture-rules.md` rule 3.6, `docs/architecture.md`
  app section/header count, and packaging comments/checks.

### D3. Prototype-first measurements and budget updates

Before editing production headers, run a scratch prototype (copy include tree, apply the D1/D2
declaration/support split, compile the three sampled headers with `cmake/measure_header_cost.py`
flags) and record the measured closure/time/max in ADR 0047. Acceptance:
- `app/detail/application_impl.hpp` closure ≤ 50 and median ≥ 50 % lower than 3808.5 ms;
- `app/policies/iceoryx2_policy.hpp` closure ≤ 30 and median ≥ 60 % lower than 4005.8 ms;
- `app/detail/application_impl_definitions.hpp` closure ≤ 180 and median ≥ 15 % lower than
  4212.0 ms (the 126-header `telemetry_core_impl` floor is explicitly recorded);
- policy headers `console/file/null/iceoryx2` and `policies.hpp` closure ≤ 30 each; measured
  individual `header_closure_over_50 = 6`, `json_direct_carriers = 16`, `json_reach_share`
  measured lower than 10.2 % (iceoryx2 header no longer includes the parser);
- no sampled header median/p95 regresses; update `quality/header-cost.tsv` via
  `cmake/measure_header_cost.py` and lower `quality/build-budget.tsv` shrink-only rows to the
  measured values in the same change. If a target is unreachable, stop and report the measured
  prototype in ADR 0047 rather than weakening behavior or hiding includes in detail support.

### D4. Verification, ownership, budget and documentation close-out

- Update `cmake/header-cost-sample.txt` reasons/closure descriptions if needed, add
  `cmake/header-closure-budget.tsv` rows listed in D1/D2 (budget values set to measured
  prototype/after values), add the three justified `app/policies/policies.hpp` namespace rows
  (logging/metrics/tracing) to `cmake/module-namespace-exceptions.tsv` (and a `com` row only
  if `iceoryx2_policy.hpp` forward-declares `com::Node`), and ensure `check_detail_privacy`
  remains clean (all new headers live under `detail/`, no public header includes detail).
- Update CMake ownership: list new support headers in `src/app/CMakeLists.txt` PRIVATE
  target_sources (COM gate where COM-only; `policies_impl.hpp` unconditionally); root
  `CMakeLists.txt` install list; `tests/packaging/smoke_test.sh` allowlist and presence rules;
  packaging consumers include the right support header; add/adjust compile-surface probes for
  policy declaration headers and core/optional Application definitions (positive and negative
  link/compile probes as existing `builtin_policy_probe`, `custom_policy_without_impl`,
  `telemetry_core_custom_without_impl` patterns). Keep `check_public_surface` at 567 public
  headers, `check_layering`/`check_link_graph` at 68 edges/32 targets/0 baseline.
- Behavioral oracle: `nexigen_app_tests`, `nexigen_app_policies_com_tests`,
  `nexigen_app_compile_surface_tests`, `nexigen_telemetry_core_*` probes, examples
  (`ex_app_quickstart`, `ex_app_wait_loop*`, `ex_app_cli_settings`, `ex_logging_file_policy`,
  `ex_app_phm_heartbeat`, etc.) and packaging consumers run unchanged in behavior; no
  production hot path/latency change.
- Docs/specs: add/modify `openspec/specs/app/compile-surface/spec.md` via delta; update
  `docs/architecture.md` app section and module table (`app` headers 33 -> 37), four
  project-overview/brief tables, `docs/agents/architecture-rules.md` rule 3.6 eight support
  headers and rule 1.7/7.2 notes, `docs/agents/quality-gates.md` packaging/allowlist text,
  `GLOSSARY.md`/`GLOSSARY_RUS.md` if new support-header terminology warrants, ADR 0047,
  `CHANGELOG.md`; run `check_architecture_docs.py --write` for generated facts (headers_total
  612 -> 616, headers_detail 45 -> 49, public unchanged 567, source_cpp 247 unless a compiled
  unit is measured/added; requirements/scenarios/ADR/archive deltas from delta spec and
  archive), then check mode and idempotence.

## Risks / Trade-offs

- **Forward declarations in public policy headers require module-namespace exception rows and
  can break direct includes.** → Keep a single shared declaration block in `policies.hpp`,
  verify each header compiles standalone and in all include orders, and add only justified
  rows. If a forward declaration cannot express a template default/alias, keep the smallest
  real header include and lower the closure target accordingly rather than widening the
  exception list.
- **Optional definitions split changes custom-policy include requirements.** → No release tag;
  document exact headers in `app/compile-surface`, examples, packaging consumer, ADRs, and
  add negative/positive compile/link probes. The core header remains sufficient for
  lifecycle/supervision; instruments/events are explicit opt-ins. Missing optional support
  produces a diagnosable compile/link error.
- **`ApplicationImplState` pimpl adds one cold-path allocation/indirection.** → `create` is
  cold path; one `make_unique<ApplicationImplState<Policy>>` allocation in `ApplicationImpl`
  constructor, no hot-path allocation/lock changes; allocation/latency tests remain green.
  If prototype shows ABI/size concerns, store state by `unique_ptr` only in `ApplicationImpl`
  (already behind facade opaque pointer) and keep method signatures unchanged.
- **Definition-support list growth (four -> eight files) widens packaging exception.** →
  Keep all under `app/detail/` installed only as documented definitions support; update
  packaging smoke allowlist/presence/count checks and rule 3.6; no detail header becomes
  public or installed in a COM-free package if COM-only.
- **`telemetry_core_impl` 126 closure limits `application_impl_definitions` reduction.** →
  Explicitly record the floor and target ≥ 15 % closure/time reduction for the definitions
  header; schedule further telemetry-core include reduction as a separate future change if
  measurements justify it. Do not fake a reduction by moving required headers out of the
  custom-policy include chain without preserving diagnoseable errors.
- **Budget/JSON/tidy/coverage drift.** → Re-measure `quality/header-cost.tsv`, lower
  `header_closure_over_50`/`json_direct_carriers`/`json_reach_share` ceilings after
  measurement; run both coverage tiers/tidy and update only measured rows with ADR 0047;
  run full static gates, packaging smoke both modes, Debug/Release/TSan/ASan matrices and
  the latency selftests.

## Migration Plan

1. Build the scratch prototype from D1/D2, measure closures and standalone times, and record
   the numbers/targets in ADR 0047; confirm no behavior/includes change is hidden.
2. Split policy headers + support headers; update policy library units, tests, probes,
   examples, packaging consumers, CMake/install/allowlist, namespace exceptions and closure
   budgets; build COM and COM-free and verify policy tests/format/JSON diagnostics.
3. Split `application_impl.hpp` into declaration/state; split core vs instruments/events
   definitions; update built-in library units, custom-policy examples/consumers/tests/probes,
   packaging allowlist, closure budgets and docs; verify `app` tests/examples/compile-surface
   behavior unchanged.
4. Re-measure header cost, update build-budget ceilings and architecture facts/docs, sync
   the spec, run the full gates/test matrices, `graphify update .`, `openspec validate
   app-compile-surface-wave2 --strict`, and archive. Rollback is a single revert; no runtime
   or data migration.
