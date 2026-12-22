# Design

## Context

After `public-surface-and-definitions-shrink` and
`compile-measurement-calibration` archive (expected baseline: 19 modules,
headers 608 = 556 public + 52 detail, 249 `src/` `.cpp`, 20 CLI tools,
198 capabilities, 1 528 requirements, 4 363 scenarios, 77 ADRs, 361 archived
changes):

- `check_build_budget.py` reports `header_closure_over_50` 4 (ceiling 4,
  target 4, ADR 0075): `app/application_events.hpp` 70,
  `logging/iceoryx2_logger.hpp` 63, `hw/can/com/can_receiver.hpp` 55 and
  `hw/can/com/can_transmitter.hpp` 53.
- `hw/can/com/can_receiver.hpp` / `can_transmitter.hpp` already implement
  their methods in existing compiled units, but their private `Channel`
  structs, rings/trackers, atomics, workers and schema announcers force heavy
  headers (`com/event/event_producer.hpp`, `com/schema/schema_announcer.hpp`,
  `can_transport.hpp`, schemas, `can_message_ring.hpp`, etc.) into the public
  closure.
- `VirtualCanDriver` (ADR 0065) shows the accepted pattern: a declaration
  surface over a compiled `Impl` in the existing `.cpp`; its closure is 16 and
  it is in the header-cost sample.
- `compile-measurement-calibration` repaired the incremental sample (five
  present TUs), added a calibration test and recorded a 47-header header-cost
  baseline; the closure-budget table has 40 rows after the public-surface shrink; header-cost sample
  has 47 rows.

## Goals / Non-Goals

**Goals:**

- Turn `CanReceiver` and `CanTransmitter` into declaration surfaces over
  compiled `Impl` classes in their existing `.cpp` files, preserving public
  signatures, behavior, diagnostics, formatter output, threading, queueing and
  counters; drop both closures below 50 (expected ~43 each; measure exact
  values).
- Lower `header_closure_over_50` 4 → 2 (target 2, ADR 0079), add measured
  closure-budget rows for the two headers (40 → 42 rows), append both headers
  to the header-cost sample (47 → 49), and record calibrated after timings
  against the calibration baseline under ADR 0060.
- Update active docs, residual-floor record and ADR 0079; no spec delta
  (`skip_specs: true`), no threshold/floor/coverage change.

**Non-Goals:**

- Do not split `app/application_events.hpp` or `logging/iceoryx2_logger.hpp`
  (wave-5 audited and accepted them as template/full-class floors; splitting
  would add support headers or change public contracts).
- Do not change `telemetry_core_impl.hpp` 74, `application_impl_definitions.hpp`
  99, `application_impl_state.hpp` 53, `application_instruments_definitions.hpp`
  76, synchro support 86/75/84 or exec support 17/20 floors; no new
  definitions-support/public-surface/namespace-exception rows or baseline rows.
- Do not change `CanReceiver`/`CanTransmitter` public API, method names,
  noexcept, return types, diagnostics or queue/ring capacities; no new `.cpp`,
  target, link edge, module rank, CMake target change or configure-baseline
  change.
- Do not change measurement protocol v1, add a timing/spread gate, relax the
  5 000 ms hard bound, or compare recorded medians in the release bar.

## Decisions

### D1. `CanReceiver` declaration surface over compiled `Impl`

- `include/nexigen/hw/can/com/can_receiver.hpp` keeps:
  - constructor signature `(CanDriver&, com::Node&, std::span<const
    CanChannelConfig>, std::span<com::EventProducer<wire::can::CanMessageBatch,
    core::NullMeter>*>, std::span<com::EventProducer<wire::can::CanChannelStatus,
    core::NullMeter>*> = {}) noexcept`;
  - `start()`, `stop()`, `on_message(const CanMessage&) noexcept override`,
    `to_string() const`, free `to_string(const CanReceiver&)`, and the
    `std::formatter<CanReceiver>` specialization;
  - an explicit `~CanReceiver() noexcept` declaration (defined out of line),
    private `class Impl;` and `std::unique_ptr<Impl> impl_`.
- Move `Channel`, `publish_loop`, `flush_batch`, `driver_`/channels/workers/
  counters/schema announcers and the per-channel ring/batch/tracker state into
  `class CanReceiver::Impl` in existing `src/hw/can/com/can_receiver.cpp`;
  move private-state includes there and keep only public-signature includes in
  the header. `to_string()` keeps the exact `CanReceiver(channels=N,
  published=M)` text via `Impl`; `on_message` forwards to `Impl` with no
  allocation/lock and the same ring/drop/channel-id logic; `start`/`stop`
  preserve open/rollback/worker join/close semantics and noexcept contracts.
- Construction allocates `Impl` once on the cold path (same allocation class as
  the previous vectors/schema announcers); worker/tick/publish paths remain
  allocation-free. Header closure is expected ≤50 (measure and record exact
  value; ~43 from the union of public-signature includes).

### D2. `CanTransmitter` declaration surface over compiled `Impl`

- `include/nexigen/hw/can/com/can_transmitter.hpp` keeps:
  - constructor signature `(CanDriver&, com::Node&, std::span<const
    CanChannelConfig>, std::span<com::EventProducer<wire::can::CanChannelStatus,
    core::NullMeter>*> = {}) noexcept`;
  - `start()`, `stop()`, `enqueue()`, `enqueue_batch()`, `submitted()`,
    `dropped()`, `rejected()`, `failed()`, `to_string()`, free `to_string`,
    and `std::formatter<CanTransmitter>`;
  - out-of-line `~CanTransmitter() noexcept` and
    `submitted() const noexcept`, private `class Impl;` and
    `std::unique_ptr<Impl> impl_`.
- Move `Channel`, `TrackingSink`, validation/normalization, submit loop,
  status publication, ring/batch queue, counters and schema announcer into
  `class CanTransmitter::Impl` in existing
  `src/hw/can/com/can_transmitter.cpp`; preserve all-or-nothing packet
  admission, per-message drop/reject/fail accounting, retry/backpressure and
  status timing; `to_string()` keeps the exact `CanTransmitter(channels=N,
  submitted=M)` text; formatter output unchanged. Cold construction allocates
  `Impl` once; submit/driver-callback/status paths remain allocation-free and
  lock-free as before. Header closure expected ≤50 (measure/record; ~43).

### D3. Budgets, sample, measurements, ADR and docs

- `cmake/header-closure-budget.tsv`: add rows
  `hw/can/com/can_receiver.hpp` and `hw/can/com/can_transmitter.hpp` with
  budget equal to the measured closures (≤50; expected ~43 each), notes naming
  ADR 0079 and the declaration-surface split; total rows 40 → 42. Do not add
  or raise any other row; `check_header_closure.py --report` must show all
  rows within budget.
- `quality/build-budget.tsv`: lower `header_closure_over_50` from
  `4 4 - 0075-shrink-module-namespace-exceptions.md` to
  `2 2 - 0079-compile-surface-wave6.md` (shrink-only lowering; target lowered
  with the ceiling). Keep `public_headers` 556, `header_ratio` 1.394,
  `json_reach_share` 1.8 (target 1.8), `json_direct_carriers` 8 (target 8)
  and report-only `incremental_p95_ms` unchanged from calibration.
- `cmake/header-cost-sample.txt`: append
  `hw/can/com/can_receiver.hpp` and `hw/can/com/can_transmitter.hpp` with
  reasons (wave-6 public >50 closure audit: declaration surface over compiled
  Impl), 47 → 49 rows. After the code change run
  `python3 cmake/measure_header_cost.py --build-dir build-release-com --runs 5
  --warmup 1` sequentially on a quiet host; update `quality/header-cost.tsv`
  (49 rows, protocol v1, date 2026-12-21). Compare unchanged controls against
  the calibration baseline under ADR 0060 (≤15 % median drift and stable
  spread required to cite timing; otherwise record inconclusive and re-run);
  deterministic closures decide either way. Record values/verdict in ADR 0079,
  `docs/agents/quality-gates.md` and `quality/traceability.tsv`.
- Add `docs/adr/0079-compile-surface-wave6.md` (Accepted, 2026-12-21)
  recording baseline/final closures (55 → measured, 53 → measured), the
  `header_closure_over_50` 4 → 2 lowering, added closure-budget rows, header-cost
  sample 47 → 49 and measured values/control drift, public API/behavior
  preservation and cold-allocation delta, rejected alternatives (splitting
  `application_events.hpp`/`iceoryx2_logger.hpp`, moving headers to detail,
  adding support headers, widening budgets/gates) and verification.
- Update `docs/agents/architecture-rules.md` rule 7.3 (`header_closure_over_50`
  met at 2/2 with no target date after ADR 0079; history ADR 0065/0075) and
  Refinement log; `docs/agents/quality-gates.md` current build-budget row
  (2/2, ADR 0079), closure-budget rows/section (42 rows, CAN headers measured),
  header-cost sample 49 and current values, accepted residual floors (2 public
  headers >50: `app/application_events.hpp` 70, `logging/iceoryx2_logger.hpp`
  63; other measured floors retained); `docs/architecture.md`,
  `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md` compile-surface/wave-6 summaries;
  `quality/traceability.tsv` notes; `CHANGELOG.md`; run
  `check_architecture_docs.py --root . --write` twice after archive.

### D4. Verification and archive

- Pre-archive: `openspec validate compile-surface-wave6 --strict`;
  `python3 cmake/check_header_closure.py --root . --report`;
  `python3 cmake/check_build_budget.py --root .`;
  `python3 cmake/check_public_surface.py --root .`;
  `python3 cmake/check_layering.py --root .`;
  `python3 cmake/check_link_graph.py --root .`;
  `python3 cmake/check_detail_privacy.py --root .`;
  `python3 cmake/check_definitions_support.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/check_ratchet.py --root .`; `scripts/run-quality-gates.sh`.
- Targeted tests: `nexigen_hw_can_bridge_tests` (behavior, counters, to_string,
  formatter, retry/drop/reject paths), `nexigen_hw_can_transport_tests`,
  `nexigen_can_client_tests`, `nexigen_configure_equivalence` both modes,
  `nexigen_install_surface_test`, packaging smoke in COM and COM-free modes,
  `nexigen_hw_can_bridge_tests` in COM tree; then `scripts/validate.sh --tier
  ci --j 64` (or canonical tiers), canonical coverage tiers and full sequential
  eight-cell `scripts/run-test-matrix.sh -j 64` with `-j 64`; all pass with
  existing named skips only; no floors/exclusions/budgets changed beyond the
  approved shrink rows. Do not commit generated logs.
- Archive: `graphify update .`, archive the change, run
  `check_architecture_docs.py --root . --write` twice (second clean), verify
  facts: modules 19, headers 608 (556 public + 52 detail), `source_cpp` 249,
  CLI tools 20, capabilities 198, requirements 1 528, scenarios 4 363,
  ADRs 77 → 78, archived changes 361 → 362 (rebase `before` values after
  calibration if needed). Run `--check-change-facts` on the new archive and all
  predecessor archives with `expected-facts.tsv`; append
  `requirements: 1528`, `scenarios: 4363`, `adrs: 78`,
  `archived_changes: 362` corrections to their `amendment.md` files (exact
  references where missing) in the same commit; verify
  `scripts/run-quality-gates.sh` green, `openspec list` empty and `git status`
  clean after commit.
