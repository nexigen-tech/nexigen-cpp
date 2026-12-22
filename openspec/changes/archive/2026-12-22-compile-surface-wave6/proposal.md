# Proposal

## Why

After `public-surface-and-definitions-shrink` the deterministic build budget
still reports **4** public headers over closure 50:

- `app/application_events.hpp` (70) — template event bodies, accepted residual
  floor (ADR 0065);
- `logging/iceoryx2_logger.hpp` (63) — full logger template/class body,
  accepted residual floor (ADR 0065);
- `hw/can/com/can_receiver.hpp` (55) and `hw/can/com/can_transmitter.hpp` (53)
  — raised above 50 by `shrink-module-namespace-exceptions` (ADR 0075) when
  they began including owning-module headers instead of opening foreign
  namespace blocks.

The two CAN bridge headers already keep most method bodies in compiled units
(`src/hw/can/com/can_receiver.cpp`, `can_transmitter.cpp`); their closures stay
above 50 only because private `Channel`, worker, ring, tracker and schema
announcer state still lives in the headers. Converting both to declaration
surfaces over a compiled `Impl` (the `VirtualCanDriver` pattern from ADR 0065)
restores the accepted floor of 2 public headers over 50 and lowers their
include closures below 50 without changing public API, behavior, diagnostics,
threading or module links.

Baseline after `compile-measurement-calibration` archives (expected:
77 ADRs, 361 archived changes, 1 528 requirements, 4 363 scenarios, headers
608 = 556 public + 52 detail, 249 `src/` `.cpp`, 20 CLI tools,
198 capabilities): `header_closure_over_50` 4/4 (ADR 0075), header-cost sample
47 headers with a calibrated baseline, `incremental_p95_ms` from the five
repaired fixed TUs. While the preceding changes are still active, task 0.1
rebases `expected-facts.tsv` `before` values after they archive; ADR **0079**
is reserved for this change.

## What Changes

- **Convert `CanReceiver` and `CanTransmitter` to declaration surfaces:**
  - `include/nexigen/hw/can/com/can_receiver.hpp`: keep public constructor,
    `start()`, `stop()`, `on_message()`, `to_string()`, free `to_string` and
    `std::formatter`; declare an out-of-line `~CanReceiver() noexcept`; move
    `Channel`, `publish_loop`, `flush_batch`, atomics, worker threads and
    schema announcers into `class CanReceiver::Impl` in existing
    `src/hw/can/com/can_receiver.cpp`; header holds one `std::unique_ptr<Impl>`.
    Keep public signatures, `ICanMessageSink` override, noexcept contracts,
    ring/batch/drop/status timing, schema announcement and diagnostics
    identical; one cold allocation for `Impl` replaces the inline state.
  - `include/nexigen/hw/can/com/can_transmitter.hpp`: keep public constructor,
    `start()`, `stop()`, `enqueue()`, `enqueue_batch()`, `submitted()`,
    `dropped()`, `rejected()`, `failed()`, `to_string()`, free `to_string` and
    `std::formatter`; declare out-of-line `~CanTransmitter() noexcept` and
    `submitted() const noexcept`; move `Channel`, `TrackingSink`, validation,
    submit loop/status publication, atomics, workers and schema announcer into
    `class CanTransmitter::Impl` in existing
    `src/hw/can/com/can_transmitter.cpp`; header holds one
    `std::unique_ptr<Impl>`. Preserve queue/validation/retry/counter/status
    behavior and diagnostics byte-for-byte; one cold allocation for `Impl`.
  - Trim both headers to only the includes needed by public declarations;
    remove unused private-state includes from the headers and add them to the
    compiled units. No new header, `.cpp`, target, module edge, namespace
    exception or support row.
- **Lower the closure concentration floor:** measured closures drop below 50
  (expected ~43 each; record exact `check_header_closure.py --report` values);
  add measured rows for `hw/can/com/can_receiver.hpp` and
  `hw/can/com/can_transmitter.hpp` to `cmake/header-closure-budget.tsv`
  (budget = measured, ≤50; 40 → 42 rows); set
  `quality/build-budget.tsv` `header_closure_over_50` from 4 to **2**, target
  **2**, date `-`, ADR cell `0079-compile-surface-wave6.md` (shrink-only
  lowering; no ADR-backed relaxation). The remaining two are the accepted
  template/class floors `app/application_events.hpp` (70) and
  `logging/iceoryx2_logger.hpp` (63).
- **Calibrated timing evidence:** append `hw/can/com/can_receiver.hpp` and
  `hw/can/com/can_transmitter.hpp` to `cmake/header-cost-sample.txt` (47 → 49)
  and, after the code change, run
  `measure_header_cost.py --build-dir build-release-com --runs 5 --warmup 1`
  to update `quality/header-cost.tsv` (49 rows) and record the before/after
  values, control drift and ADR 0060 verdict in ADR 0079. Deterministic graph
  metrics decide; timing is corroborating evidence only and no timing/spread
  threshold or hard bound changes.
- **Records/docs:** add
  `docs/adr/0079-compile-surface-wave6.md`; update
  `docs/agents/architecture-rules.md` rule 7.3 (`header_closure_over_50` met
  at 2/2 after ADR 0079, history ADR 0065/0075) and Refinement log;
  `docs/agents/quality-gates.md` build-budget/header-closure/header-cost
  current values, sample 49, accepted residual floors (2 public headers >50;
  CAN bridge closures recorded; other floors retained);
  `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview*.md` compile-surface summaries; `quality/traceability.tsv`
  notes; `CHANGELOG.md`; generated facts regions after archive. No spec delta
  (`skip_specs: true`): behavior and contracts are unchanged and existing
  `hw/can` specs already cover receiver/transmitter behavior and diagnostics.

## Capabilities

### Modified Capabilities

- None. This is an internal compile-surface refactor with unchanged public API
  and behavior; `skip_specs: true` records that no normative requirement or
  scenario changes.

## Impact

- **Production headers/sources:** `include/nexigen/hw/can/com/can_receiver.hpp`,
  `include/nexigen/hw/can/com/can_transmitter.hpp`,
  `src/hw/can/com/can_receiver.cpp`, `src/hw/can/com/can_transmitter.cpp`.
  No header count, `source_cpp`, module rank, target, link edge, support
  registry, public-surface row or namespace exception changes.
- **Budgets/quality:** `cmake/header-closure-budget.tsv` (+2 measured rows),
  `quality/build-budget.tsv` (`header_closure_over_50` 4 → 2, target 2),
  `cmake/header-cost-sample.txt` (47 → 49), `quality/header-cost.tsv`
  (remeasured 49-row baseline), `quality/traceability.tsv` notes.
- **Docs/records:** `docs/adr/0079-compile-surface-wave6.md`,
  `docs/agents/{architecture-rules,quality-gates}.md`,
  `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md`, `CHANGELOG.md`,
  generated facts regions. No spec delta; no ratchet/coverage/threshold/baseline
  changes.
- **Gates:** `openspec validate compile-surface-wave6 --strict`;
  `python3 cmake/check_header_closure.py --root . --report` (42 rows; CAN
  headers below 50); `python3 cmake/check_build_budget.py --root .`
  (`header_closure_over_50` 2); `python3 cmake/check_public_surface.py --root .`;
  `python3 cmake/check_layering.py --root .`;
  `python3 cmake/check_link_graph.py --root .`;
  `python3 cmake/check_detail_privacy.py --root .`;
  `python3 cmake/check_definitions_support.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/check_ratchet.py --root .`; `scripts/run-quality-gates.sh`;
  targeted `nexigen_hw_can_bridge_tests`, `nexigen_hw_can_transport_tests`,
  `nexigen_can_client_tests`, `nexigen_configure_equivalence`,
  `nexigen_install_surface_test`, packaging smoke (COM and COM-free);
  `scripts/validate.sh --tier ci --j 64`; canonical coverage tiers; full
  sequential eight-cell `scripts/run-test-matrix.sh -j 64`.
- **Expected facts after archive (post-calibration baseline: 77 ADRs /
  361 archived changes, 1 528 requirements, 4 363 scenarios, headers
  608/556/52):** modules 19, headers 608 (556 public + 52 detail),
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 528,
  scenarios 4 363, ADRs **77 → 78**, archived changes **361 → 362**.
