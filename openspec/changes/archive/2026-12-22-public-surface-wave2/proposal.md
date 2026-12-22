# Proposal

## Why

The public/installable surface is already mechanically gated and the packaging
contract is complete (`public-installable-closeout`, ADR 0082), but
`cmake/public-surface.tsv` still carries **12 rows for 555 public headers**.
Six of those rows are removable helper headers whose content can be merged into
already accepted detail-namespace headers of the same module, or whose header
is genuinely private:

- `exec/control/start_report.hpp` is used only by `exec/detail/sys_helpers.hpp`
  and two exec tests; it belongs under `exec/control/detail/` as a private
  header.
- `logging/fixed_text.hpp` contains cold-path bounded-text helpers shared by
  logging headers; it can live in the already accepted detail-namespace
  `logging/logger_core.hpp`.
- `logging/spam_protection.hpp` is included only by the already accepted
  detail-namespace `logging/producer.hpp`; merge the class into it.
- `metrics/thread_slot.hpp` is the per-thread slot helper included by metric
  headers; merge it into the already accepted detail-namespace
  `metrics/sharded_scalar.hpp`.
- `tracing/id_generator.hpp` is included by `tracing/span_context.hpp`,
  `tracer.hpp` and `tracer_provider.hpp`; merge it into `span_context.hpp`
  (already accepted and backed by `SpanContext`/`TraceId`/`SpanId`).
- `chrono/time_base_seqlock.hpp` is included by `time_base_client.hpp`,
  `time_base_access.hpp` and `time_base_publisher.hpp`; merge it into
  `time_base_block.hpp` (already accepted and backed by `TimeBaseBlock`).

This is Route A from the public-surface roadmap: a real reduction of installed
public headers and public-surface rows with no production behavior change,
no API expansion and no weakening of the gate. The remaining six rows are
structural accepted floors:

- `com/error_mapping.hpp`, `com/event_sequence_tracker.hpp`,
  `com/event_time_source.hpp`, `core/int128.hpp`, `core/json_field.hpp`,
  `synchro/sync_faults.hpp`.

Definitions-support (10 rows: 3 `both`, 7 `com_only`), namespace exceptions
(11 rows) and closure > 50 (2 headers: `app/application_events.hpp` 70,
`logging/iceoryx2_logger.hpp` 63) remain explicit accepted architectural
floors; eliminating them requires API/ABI/template redesign and is not part of
this change.

Baseline on clean `HEAD bf17f1d3` (after `scenario-traceability-wave6`):
19 modules, 608 headers (555 public + 53 detail), 249 `src/` `.cpp`, 20 CLI
tools, 198 capabilities, 1 532 requirements, 4 374 scenarios, 84 ADRs,
368 archived changes; `public-surface.tsv` 12 rows; `definitions-support.tsv`
10 rows; namespace exceptions 11; closure > 50 = 2; `header_ratio` 1.391;
JSON-free 241; JSON reach 1.8 % (10/555); scenario map 1 465 / 4 374 =
33.49 %; 67 ratchet gates.

## What Changes

- **Retire six public-surface rows by real header moves/merges:**
  1. move `include/nexigen/exec/control/start_report.hpp` to
     `include/nexigen/exec/control/detail/start_report.hpp` (private file set
     of `nexigen_exec_manifest`; update `exec/detail/sys_helpers.hpp` and
     exec tests; no shim);
  2. merge `logging/fixed_text.hpp` into `logging/logger_core.hpp` (update
     `file_logger.hpp`, `iceoryx2_logger.hpp`, `console_sink.hpp` and
     `tests/logging/fixed_text_test.cpp`; delete the old header);
  3. merge `logging/spam_protection.hpp` into `logging/producer.hpp` (move its
     includes and class before `Producer`, update comment/tests; delete old
     header);
  4. merge `metrics/thread_slot.hpp` into `metrics/sharded_scalar.hpp` (update
     metric headers, `src/metrics/provider.cpp` and metric tests to include
     `sharded_scalar.hpp`; delete old header);
  5. merge `tracing/id_generator.hpp` into `tracing/span_context.hpp` (remove
     its includes from `tracer.hpp`/`tracer_provider.hpp`; delete old header);
  6. merge `chrono/time_base_seqlock.hpp` into `chrono/time_base_block.hpp`
     (update `time_base_client.hpp`, `time_base_access.hpp`,
     `time_base_publisher.hpp`, `src/chrono/time_base_clock.cpp` and
     `tests/chrono/time_base_test.cpp`; delete old header).
  Update module `CMakeLists.txt` file sets and regenerate both
  `tests/quality/fixtures/configure-baseline-{com,nocom}.tsv` via
  `NEXIGEN_CONFIGURE_BASELINE`; remove the six rows from
  `cmake/public-surface.tsv` (12 → **6**).
- **Lower budgets and update spec-bound values:** public headers 555 → **549**,
  detail headers 53 → **54**, total headers 608 → **603** (five merged headers
  deleted + one moved to detail); `quality/build-budget.tsv` `public_headers`
  555 → **549** and `header_ratio` ceiling 1.391 → **1.376** (549/399 =
  1.37594, rounded up at 3 decimals); `json_reach_share` remains 1.8 %
  (10/549), `json_direct_carriers` 8 and `header_closure_over_50` 2 stay
  unchanged; JSON-free list stays 241. Update `quality/public-surface` and
  `app/compile-surface` spec scenarios (at most 555 → **549**, recorded
  public-header ceiling 555 → **549**) via MODIFIED deltas so
  `spec_consistency_test.py` remains truthful; requirement/scenario counts
  stay 1 532 / 4 374.
- **ADR 0086 and documentation:** add
  `docs/adr/0086-public-surface-wave2.md` (Accepted, 2026-12-22) recording the
  six retirements, the six remaining structural rows and accepted floors,
  rejected alternatives (promoting helper namespaces / expanding public API,
  forcing definitions-support/namespace/closure zero, weakening the gate) and
  verification. Add its row to `docs/adr/README.md`; update
  `docs/agents/quality-gates.md` (Public surface 6 rows / 549 headers, build
  budget values 549/1.376/1.8 % (10/549)/8/2, JSON-free 241, Accepted
  residual floors), `docs/agents/architecture-rules.md` rule 7.4 555 → 549 and
  Refinement log, active current-state docs (architecture/brief/overview/
  overview-rus + paired `.doc`), `CHANGELOG.md`, and generated facts regions
  after archive. Scenario map/ratchet stay unchanged (1 465 / 33.49 %,
  67 gates).

## Capabilities

### Modified Capabilities

- **`quality/public-surface`** — MODIFIED installed-surface scenario records
  the lower public-header ceiling 549; no new requirement/scenario.
- **`app/compile-surface`** — MODIFIED declaration/optional-definitions
  scenario records the lower public-header ceiling 549; no new
  requirement/scenario.

## Impact

- **Headers/CMake/tests:** move/merge six helper headers as above; update
  module `CMakeLists.txt` file sets; regenerate configure-baseline fixtures;
  update affected includes in `include/nexigen/`, `src/`, `tests/`,
  `benchmarks/`; no production behavior/API logic change and no new CMake
  target.
- **Registries/budgets:** `cmake/public-surface.tsv` 12 → 6 rows;
  `quality/build-budget.tsv` `public_headers` 549, `header_ratio` 1.376;
  `cmake/configure-baseline` fixtures; no definitions-support/namespace/
  closure/ratchet/coverage/scenario-map changes.
- **Specs/docs/records:** `quality/public-surface` and `app/compile-surface`
  MODIFIED deltas; ADR 0086 + `docs/adr/README.md`; `docs/agents/{quality-gates,
  architecture-rules}.md`, active overview/brief/architecture docs and paired
  `.doc`; `CHANGELOG.md`; generated facts regions after archive.
- **Gates:** `openspec validate public-surface-wave2 --strict`;
  `openspec validate --specs --strict` (198/0);
  `python3 cmake/check_public_surface.py --root .` (549 public, 6 listed);
  `python3 cmake/check_json_free.py --root .` (241);
  `python3 cmake/check_build_budget.py --root .`;
  `python3 cmake/check_header_closure.py --root .`;
  `python3 cmake/check_layering.py --root .`;
  `python3 cmake/check_link_graph.py --root .`;
  `python3 cmake/check_detail_privacy.py --root .`;
  `python3 cmake/check_definitions_support.py --root .`;
  `python3 cmake/check_module_namespace.py --root .`;
  `python3 cmake/check_header_prints.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `python3 tests/quality/spec_consistency_test.py`;
  `python3 tests/quality/install_surface_test.py`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/gen_scenario_map.py --root . --check` (unchanged
  1 465 / 33.49 %, 67 gates); `scripts/run-quality-gates.sh`; affected
  logging/metrics/tracing/chrono/exec tests in COM and COM-free builds;
  canonical coverage tiers sequentially with `-j 64`; full sequential
  eight-cell `scripts/run-test-matrix.sh -j 64`.
- **Expected facts after archive:** modules 19; headers **603** (**549 public
  + 54 detail**); `source_cpp` 249; CLI tools 20; capabilities 198;
  requirements 1 532 unchanged; scenarios 4 374 unchanged; ADRs **84 → 85**;
  archived changes **368 → 369**.
