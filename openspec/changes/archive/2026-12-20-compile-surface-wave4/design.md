# Design

## Context

See `proposal.md` for the measured baseline. Wave 3 removed the remaining JSON
parser reach; wave 4 targets the next-heavy support/private headers without
touching public API, JSON floors, packaging or module boundaries:

- `app/detail/application_impl_definitions.hpp` closure 148, median 1 594.0 ms;
- `app/detail/telemetry_core_impl.hpp` closure 94, median 942.8 ms;
- `synchro/detail/sync_generator_impl.hpp` 103, consumer 92, runner 100;
- `exec/control/detail/execution_time_monitor.hpp` 55 (702.4 ms),
  `exec/suite/detail/suite_runtime_state.hpp` 66 (771.7 ms);
- residual 3 public headers over closure 50 (`app/application_events.hpp` 55,
  `logging/iceoryx2_logger.hpp` 64, `hw/can/com/virtual_can_driver.hpp` 60)
  and 8 intentional JSON direct carriers are explicitly NOT targets here.

Measurement protocol from ADR 0060 applies: deterministic graph/closure metrics
are the acceptance authority; sampled timing is corroborating and only valid
when warmup/interleaved `runs`/`spread_pct` are recorded and unchanged control
headers drift ≤ 15 % between before/after on a quiet host. `quality/header-cost.tsv`
currently has protocol v1, 41 rows; max median 1 594.0 ms, max p95 1 602.7 ms,
worst spread 13.2 %.

## Goals / Non-Goals

**Goals:**

- Turn non-template support classes (`ApplicationSupervision`,
  `ExecutionTimeMonitor`) into declaration surfaces whose implementations live
  in existing compiled module units; do not add a header or `.cpp`.
- Reduce `ApplicationSupervision`'s transitive includes and, through it,
  `application_impl_state.hpp` (64 → target ≤ 50) and
  `application_impl_definitions.hpp` (148 → target ≤ 140); keep public
  declarations and behavior unchanged.
- Move cold-path synchro metric registration (`register_metrics`) out of
  `sync_generator_impl.hpp`/`sync_consumer_impl.hpp` into existing compiled
  synchro units so `metrics/detail/meter_impl.hpp` leaves those support
  headers; keep metric pointer/increment paths inline and latency unchanged.
- Trim `telemetry_core_impl.hpp` non-template helpers and any proven redundant
  includes while preserving Policy template semantics, signal order, ownership
  and factory behavior; record honest closure/timing residual if its concrete
  tracing/metrics provider includes are irreducible.
- Lower/add closure budgets at measured values; add seven heavy support/private
  headers to the 41-header sample (→48), re-measure with protocol v1, and
  update report-only `incremental_p95_ms` only if a stable Clang protocol run
  is available. Enforced build-budget rows/ratchets/exclusions stay unchanged.
- Record ADR 0062 and synchronize docs/traceability/CHANGELOG; no public
  header/support header/`.cpp`/module/target changes; no spec delta.

**Non-Goals:**

- No public API, behavior, diagnostics, formatter output, allocation profile
  on hot paths, event ordering, metrics values, or signal handling changes.
- Do not add new headers, support headers, `.cpp` files, CTest targets, modules,
  ranks, edges, packaging allowlist rows or exclusions.
- Do not change JSON reach/direct carrier floors, `header_closure_over_50`
  public count (3), or the 8 JSON keepers; do not chase public headers over 50
  in this wave.
- Do not optimize timing at the expense of synchro hot-path latency or the
  `ExecutionTimeMonitor` wait-free tick path; no timing-derived budgets except
  deterministic closure rows.

## Decisions

### D1. App: `ApplicationSupervision` declaration surface + telemetry helper out-of-line

`include/nexigen/app/detail/application_supervision.hpp` currently defines
non-template `ApplicationSupervision` inline with heavy includes
(`application_create_error`, supervision channels/settings, com field/client/
node/service, contracts payloads, phm health/entity, sm reporter). Change it
to a declaration surface:

- declare `class ApplicationSupervision` with the same public methods,
  signatures, noexcept and diagnostics; store `std::unique_ptr<Impl>` where
  `Impl` is forward-declared in the header; declare constructor/destructor
  (and move if currently movable is not needed; verify callers; likely
  non-movable as runtime state) and out-of-line method definitions in existing
  `src/app/supervision_channels.cpp` (or another existing `src/app` unit).
  Impl holds the supervised entity, reporter, field listener, trigger client
  and channel values. Keep `initialize` all-or-nothing rollback, `shutdown`
  reset order, `to_string` text and error mapping unchanged.
- Allocate `Impl` lazily only when supervision is active/initialized if the
  current disabled path is allocation-free; record the exact cold allocation
  delta (if any) in ADR 0062 and preserve zero allocations on run/query paths.
- Keep `application_impl_state.hpp` include of supervision; after the header
  becomes light, its closure target is ≤ 50 (prototype ~49 with lightweight
  include set; actual measured recorded). Keep `application_impl_state.hpp`
  fields/methods unchanged.
- `application_impl_definitions.hpp` closure target ≤ 140 (prototype with
  supervision trimmed ~135; telemetry includes dominate the rest); lower its
  budget to measured final value. Do not move Policy template bodies out of
  this header.
- `telemetry_core_impl.hpp`: move non-template `SignalWatcher` implementation
  and any legal non-template bootstrap/forwarding helper bodies to existing
  `src/app/telemetry_core.cpp`/`supervision_channels.cpp` (or existing app
  source) via pimpl/declarations inside the existing support header; no new
  header. Keep all template definitions in the support header, same
  `SignalWatcher` ordering, mask ownership, signalfd polling and status
  behavior. Prototype decides which includes (`runtime/worker_thread.hpp`,
  poll/signalfd, helper headers) can legally leave; if concrete
  `TracerProvider`/`MetricProvider`/`TimeBaseClient` members keep closure at
  94, record that as residual floor rather than weakening template correctness.
  Avoid new allocation on hot paths; factory allocation count unchanged.

### D2. Synchro: compiled metric registration, inline increment hot path

- In `sync_generator_impl.hpp` and `sync_consumer_impl.hpp`, move the
  `SyncMetrics` struct(s) and static `register_metrics(metrics::Meter&)` bodies
  out of the template class into namespace-scope non-template declarations:
  - keep a non-template `SyncGeneratorMetrics` / `SyncConsumerMetrics` struct
    with the same raw concrete instrument pointer types so hot-path accessors
    (`metrics_.cycles->increment()`, gauges/histograms) remain inline and
    unchanged in latency/allocation;
  - declare free functions
    `register_sync_generator_metrics(metrics::Meter&) noexcept` and
    `register_sync_consumer_metrics(metrics::Meter&) noexcept` returning the
    corresponding `SyncResult<...>` (or equivalent unchanged failure
    type/order), and define them in existing `src/synchro/endpoint_stats.cpp`
    (or existing `src/synchro` unit) where `metrics/detail/meter_impl.hpp` is
    included.
  - remove `metrics/detail/meter_impl.hpp` from all three synchro support
    headers; remove any other direct include proven unused after the move
    (`sync_runner_impl.hpp` must not pull `metrics/meter.hpp` merely to pass a
    reference; forward-declare `metrics::Meter` where legal).
- Keep creation failure diagnostics/order, metric names/units, meter borrowing,
  handler registration and all synchro behavior identical. No new support
  header or source; public `synchro/*` surfaces unchanged (≤50 closures stay
  28/34/36). Shell/probe tests compile with declaration-only/support paths
  unchanged.
- Closure targets: generator 103 → ≤ 97, consumer 92 → ≤ 86, runner 100 → ≤ 94
  (prototype removing `meter_impl` yields those reductions; if further legal
  trims exist, lower more and record actual). If no reduction in the runner is
  possible beyond transitive consumer gains, record measured value in ADR 0062.

### D3. Exec: monitor declaration surface and runtime-state include trim

- Convert `exec/control/detail/execution_time_monitor.hpp` to a declaration
  surface over an `Impl` in existing
  `src/exec/control/execution_time_monitor.cpp`: keep method declarations and
  `to_string`/formatter behavior; implement `initialize`, `sample`, `tracks`,
  `throttled`, `throttled_usec`, `has_tick_jitter`,
  `record_tick_duration_us`, `tick_jitter_snapshot`, `tick_jitter_record`,
  `group_count` out-of-line in the `.cpp`, using `ThrottleTracker`,
  `ExecutionManagerMetrics`, `CpuStat`, `SuiteManifest` only there. Keep
  `sample` and `record_tick_duration_us` wait-free/allocation-free (no lazy
  allocation in sample/record; allocate Impl/initialize state only on cold
  construction/initialize as proven); preserve edge logging, probe ordering,
  metric registration failure diagnostics and snapshot contents byte-identical.
- Keep `ExecutionManagerMetrics::RegistrationFailure` return type exact;
  forward-declare `SuiteManifest` and any result/snapshot types where legal;
  leave `execution_manager_metrics.hpp` included only if the public nested
  failure type requires it in the header (prototype checks; if retained, record
  actual closure floor). Target `execution_time_monitor.hpp` 55 → ≤ 45.
- `exec/suite/detail/suite_runtime_state.hpp` includes the monitor and
  `ControlHost`/`ChildProcess`/`SuiteManifest`/etc only for `RuntimeSuite`
  fields. After monitor header trim, remove proven unnecessary includes/forward
  declare where legal; keep private struct/method/benchmark seam semantics
  identical. Target `suite_runtime_state.hpp` 66 → ≤ 55; record actual if
  types remain inherently complete (e.g., value members).
- No new source/header; no production behavior changes outside existing
  compiled definitions.

### D4. Budgets, sample set, measurements and ADR 0062

- `cmake/header-closure-budget.tsv`: add rows for
  `app/detail/application_impl_state.hpp` (target ≤50),
  `app/detail/application_supervision.hpp` (≤20),
  `exec/control/detail/execution_time_monitor.hpp` (≤45),
  `exec/suite/detail/suite_runtime_state.hpp` (≤55), and lower
  `app/detail/application_impl_definitions.hpp` (148→measured ≤140),
  `app/detail/telemetry_core_impl.hpp` (94→measured; retain if irreducible),
  `synchro/detail/sync_generator_impl.hpp` (103→measured ≤97),
  `synchro/detail/sync_consumer_impl.hpp` (92→measured ≤86),
  `synchro/detail/sync_runner_impl.hpp` (100→measured ≤94). Every budget is
  set from measured closure, no stale higher values; all must pass
  `check_header_closure.py`.
- `cmake/header-cost-sample.txt`: append
  `app/detail/application_impl_state.hpp`,
  `app/detail/application_supervision.hpp`,
  `exec/control/detail/execution_time_monitor.hpp`,
  `exec/suite/detail/suite_runtime_state.hpp`,
  `synchro/detail/sync_generator_impl.hpp`,
  `synchro/detail/sync_consumer_impl.hpp`,
  `synchro/detail/sync_runner_impl.hpp` as recorded heavy support samples
  (41 → 48), update existing closure notes; update docs count text.
- Re-measure `quality/header-cost.tsv` with
  `python3 cmake/measure_header_cost.py --build-dir build-release-com
  --runs 5 --warmup 1 --output quality/header-cost.tsv` on a quiet host;
  record before/after closure/median/p95/spread for every touched/sampled
  header and check the ADR 0060 rule (unchanged control medians ≤15 % drift;
  no sample max ≥5 000 ms). If timing drift exceeds the bound, record timing as
  inconclusive and rely on deterministic graph results. Remeasure report-only
  `incremental_p95_ms` on a Clang compile database with
  `measure_build_budget.py --samples 5 --warmup 1` and update only that row if
  stable; record old/new and per-TU spreads. Keep every enforced
  `quality/build-budget.tsv` row unchanged.
- Write ADR 0062 (`docs/adr/0062-compile-surface-wave4.md`, Accepted,
  2026-12-20) with baseline/prototype, decisions D1–D4, exact measured
  closures/timings/allocation evidence, sample count 41→48, residual floors
  (especially telemetry_core_impl and any irreducible includes), and matrix/
  coverage/gates evidence. Update `docs/agents/quality-gates.md` header-cost
  sample count/list and closure/support notes,
  `docs/agents/architecture-rules.md` refinement log, `docs/architecture.md`
  app/synchro/exec notes, project overviews/brief if quality facts change,
  `quality/traceability.tsv` `quality/header-cost` note/tests, `CHANGELOG.md`,
  and paired Russian `.doc` if changed. No spec delta (`skip_specs: true`).
  No changes to `quality/ratchet.tsv`, exclusions, definitions-support
  registry, packaging allowlist, or public surface.

## Verification

- `openspec validate compile-surface-wave4 --strict` (skip_specs).
- `cmake/check_header_closure.py --root .`, `check_build_budget.py --root .`,
  `check_json_free.py --root .`, `check_public_surface.py --root .`,
  `check_detail_privacy.py --root .`, `check_definitions_support.py --root .`,
  `check_layering.py --root .`, `check_link_graph.py --root .`,
  `check_rtti_policy.py --root .`, `check_complexity.py --threshold 15`,
  `check_architecture_docs.py --root .`, `check_traceability.py`,
  `check_docs_links.py`, `check_vocabulary.py`, `scripts/run-quality-gates.sh`.
- Targeted app/telemetry/synchro/exec tests + compile-surface probes +
  packaging smoke COM/COM-free + `nexigen_configure_equivalence` both modes;
  verify no new headers/`.cpp`/support rows/targets/edges, behavior and
  allocation contracts unchanged.
- Re-measured `quality/header-cost.tsv` under protocol v1 and report-only
  incremental row evidence; `< 5000 ms` hard bound respected; record actuals
  and any timing-inconclusive decisions.
- Both canonical coverage tiers sequentially with `-j 64`
  (`scripts/validate.sh --tier coverage` and `--tier coverage-com`) and full
  sequential eight-cell matrix `scripts/run-test-matrix.sh -j 64` (all PASS,
  zero failures, named skips only). Record evidence in ADR 0062/CHANGELOG;
  no generated logs committed.
- After archive, `check_architecture_docs.py --root . --write` clean on second
  pass; `--check-change-facts` green; facts after: requirements 1 524,
  scenarios 4 347 unchanged, ADRs 60 → 61, archived changes 339 → 340;
  modules 19, headers 620 (567 + 53), `source_cpp` 249, CLI tools 20,
  capabilities 198 unchanged.
