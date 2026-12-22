# Design

## Context

Baseline on clean `HEAD bf17f1d3` (after `scenario-traceability-wave6`):
19 modules, 608 headers (555 public + 53 detail), 249 `src/` `.cpp`, 20 CLI
tools, 198 capabilities, 1 532 requirements, 4 374 scenarios, 84 ADRs,
368 archived changes; `cmake/public-surface.tsv` 12 rows;
`cmake/definitions-support.tsv` 10 rows (3 `both`, 7 `com_only`);
`cmake/module-namespace-exceptions.tsv` 11 rows; `header_closure_over_50` 2
(`app/application_events.hpp` 70, `logging/iceoryx2_logger.hpp` 63);
`header_ratio` 1.391; JSON-free 241; JSON reach 1.8 % (10/555); scenario map
1 465 / 4 374 = 33.49 % (67 ratchet gates).

Route A retires six `public-surface.tsv` rows that are true header
moves/merges rather than namespace promotions or API expansion. The six
remaining rows (`com/error_mapping.hpp`, `com/event_sequence_tracker.hpp`,
`com/event_time_source.hpp`, `core/int128.hpp`, `core/json_field.hpp`,
`synchro/sync_faults.hpp`) and the definitions-support (10), namespace (11)
and closure > 50 (2) floors stay explicitly accepted; zero-exception
redesign is out of scope.

## Goals / Non-Goals

**Goals:**

- Retire six public-surface rows:
  - move `exec/control/start_report.hpp` to `exec/control/detail/`;
  - merge `logging/fixed_text.hpp` into `logging/logger_core.hpp`;
  - merge `logging/spam_protection.hpp` into `logging/producer.hpp`;
  - merge `metrics/thread_slot.hpp` into `metrics/sharded_scalar.hpp`;
  - merge `tracing/id_generator.hpp` into `tracing/span_context.hpp`;
  - merge `chrono/time_base_seqlock.hpp` into `chrono/time_base_block.hpp`.
- Lower public headers 555 → **549**, detail 53 → **54**, total 608 → **603**;
  public-surface rows 12 → **6**; `public_headers` 549 and `header_ratio`
  ceiling **1.376** (549/399 = 1.37594 rounded up at 3 decimals); JSON-free
  list stays 241; JSON reach 1.8 % (10/549); direct carriers 8; closure >50 2.
- Keep all behavior/API contracts unchanged; update the two authority-bound
  spec scenarios (`quality/public-surface` and `app/compile-surface`) from
  555 to 549; add ADR 0086 and sync docs/facts.
- Keep `quality/scenario-map.tsv` (1 465 / 33.49 %), `quality/ratchet.tsv`
  (67 gates), definitions-support/namespace-exception registries and
  header-cost sample unchanged.

**Non-Goals:**

- No namespace promotions/API expansion for `com/error_mapping`,
  `com/event_sequence_tracker`, `com/event_time_source`, `core/int128`,
  `core/json_field`, `synchro/sync_faults`; no attempt to remove the 10
  definitions-support rows, 11 namespace exceptions or 2 closure >50 floors.
- No production behavior, new public type, CMake target/rank/link/install-set
  semantics change, no test removal/relaxation, no threshold/ratchet/coverage/
  compile-budget/test-cycle-budget change.
- No shims for merged/demoted helper headers; all in-repo consumers update to
  the owning header/detail path.

## Decisions

### D1. Header moves/merges (six rows → six remaining)

Apply the following edits to main specs and delta files identically where
specs are affected (early-sync), preserving every requirement/scenario
heading and keeping requirement bodies ≤500 characters:

1. **`exec/control/start_report.hpp` → private detail**
   - Move `include/nexigen/exec/control/start_report.hpp` to
     `include/nexigen/exec/control/detail/start_report.hpp`.
   - Update `include/nexigen/exec/detail/sys_helpers.hpp`,
     `tests/exec/sys_helpers_test.cpp` and
     `tests/exec/execution_time_budgets_test.cpp` includes.
   - In `src/exec/CMakeLists.txt`, move the header from
     `nexigen_exec_manifest` public `FILE_SET HEADERS` to its `PRIVATE` file
     set; no target/link change.
   - Delete the `nexigen/exec/control/start_report.hpp` row from
     `cmake/public-surface.tsv`.
2. **`logging/fixed_text.hpp` → `logging/logger_core.hpp`**
   - Move the `nexigen::logging::detail` inline helpers (`valid_required_text`,
     `valid_optional_text`, `copy_into`, `utf8_safe_prefix`) and their std
     includes into `logger_core.hpp` before its detail classes; delete
     `fixed_text.hpp`.
   - Update `file_logger.hpp` and `iceoryx2_logger.hpp` (already include
     `logger_core.hpp`; remove `fixed_text.hpp`), replace the include in
     `console_sink.hpp` with `logger_core.hpp`, and update
     `tests/logging/fixed_text_test.cpp` to include `logger_core.hpp`.
   - Remove `fixed_text.hpp` from `src/logging/CMakeLists.txt` public file set.
   - Verify `console_sink.hpp`/`console_logger.hpp` closure stays below 50
     and no closure-budget/JSON-free entry changes; if console sink closure
     grows unexpectedly, use `logging/format_param.hpp` (already accepted
     detail-namespace) as the merge host instead and record the choice in
     ADR 0086.
3. **`logging/spam_protection.hpp` → `logging/producer.hpp`**
   - Move the `SpamProtection` class and `to_string` helper plus their
     required includes (`spam_shard_state.hpp`, `log_level.hpp`,
     `spam_protection_config.hpp`) into `producer.hpp`'s
     `nexigen::logging::detail` namespace before `Producer`; delete
     `spam_protection.hpp`.
   - Remove the `producer.hpp` include of `spam_protection.hpp`, update the
     comment reference, and update any test include (tests already use
     `producer.hpp`/logging support where appropriate; verify all includes).
   - Remove `spam_protection.hpp` from `src/logging/CMakeLists.txt` public file
     set.
4. **`metrics/thread_slot.hpp` → `metrics/sharded_scalar.hpp`**
   - Move `change_detection_active`, slot constants/functions and their std
     includes into `sharded_scalar.hpp` before `ShardedScalar`; delete
     `thread_slot.hpp`.
   - Replace `thread_slot.hpp` includes with `sharded_scalar.hpp` in
     `metrics/{counter,gauge,state_gauge,explicit_histogram,exponential_histogram,descriptive_statistics,seq_lock_bank}.hpp`,
     `src/metrics/provider.cpp`, `tests/metrics/latency_test.cpp` and
     `tests/metrics/metrics_test_support.hpp`; remove duplicate includes where
     `sharded_scalar.hpp` was already included.
   - Remove `thread_slot.hpp` from `src/metrics/CMakeLists.txt` public file
     set.
5. **`tracing/id_generator.hpp` → `tracing/span_context.hpp`**
   - Move `IdGenerator`, `next_id`/seed helpers and required std/POSIX includes
     into `span_context.hpp`'s `nexigen::tracing::detail` namespace; delete
     `id_generator.hpp`.
   - Remove `id_generator.hpp` includes from `tracer.hpp`,
     `tracer_provider.hpp` and `span_context.hpp` (the latter hosts it);
     remove the header from `src/tracing/CMakeLists.txt` public file set.
6. **`chrono/time_base_seqlock.hpp` → `chrono/time_base_block.hpp`**
   - Move the `nexigen::chrono::detail` seqlock helpers (`seqlock_*`,
     `time_base_read_attempts`, `TimeBaseWriter`, `TimeBaseReader`) and std
     includes into `time_base_block.hpp` after the public block definitions
     (keeping `time_base_block.hpp` backed by `TimeBaseBlock` in
     `time_base_client.hpp`/`time_base_publisher.hpp`); delete
     `time_base_seqlock.hpp`.
   - Update `time_base_client.hpp`/`time_base_publisher.hpp` (already include
     `time_base_block.hpp`; remove seqlock include),
     `time_base_access.hpp` (include `time_base_block.hpp`),
     `src/chrono/time_base_clock.cpp` and
     `tests/chrono/time_base_test.cpp`.
   - Remove `time_base_seqlock.hpp` from `src/chrono/CMakeLists.txt` public
     file set.
- Remove all six rows from `cmake/public-surface.tsv`; delete the headers from
  any `FILE_SET HEADERS`/public source lists; regenerate both configure
  baseline fixtures through `NEXIGEN_CONFIGURE_BASELINE` (never hand-edit).
- Update `quality/build-budget.tsv`: `public_headers` 555 → **549**,
  `header_ratio` 1.391 → **1.376** (target/date `-`/`-`); keep
  `json_reach_share` 1.8 %, `json_direct_carriers` 8,
  `header_closure_over_50` 2, `incremental_p95_ms` 669.3 unchanged. JSON-free
  list remains 241 (none of the six headers is listed; verify).

### D2. Spec truth updates and consistency test

- Update main specs + MODIFIED deltas:
  - `openspec/specs/quality/public-surface/spec.md` requirement
    `The installed surface is budgeted and shrink-only`, scenario
    `The reviewed ratio target is met`: `at most 555` → `at most 549`.
  - `openspec/specs/app/compile-surface/spec.md` requirement
    `The application runtime body separates declaration and optional
    definitions`, scenario `Built-in policies and library units stay linked`:
    `ceiling (555)` → `ceiling (549)`.
  Preserve every requirement/scenario heading and body except these values;
  counts stay 1 532 requirements / 4 374 scenarios.
- `tests/quality/spec_consistency_test.py` reads the current
  `public_headers` ceiling from `quality/build-budget.tsv` and checks both
  specs; it should pass unchanged after the spec updates. No new test,
  requirement or scenario is added.

### D3. ADR 0086, docs and closeout

- Add `docs/adr/0086-public-surface-wave2.md` (Accepted, 2026-12-22) recording
  the six header moves/merges, remaining six structural rows, accepted floors
  (6 public-surface rows, 10 definitions-support, 11 namespace exceptions, 2
  closure > 50), rejected alternatives (namespace promotion/API expansion,
  forcing definitions-support/namespace/closure zero, weakening the gate,
  shims) and verification. Add its row to `docs/adr/README.md` (area map and
  ADR index).
- Update `docs/agents/quality-gates.md`: Public surface section 6 rows / 549
  public headers, accepted floors, JSON-free 241; Build budget values
  `public_headers` 549, `header_ratio` ceiling 1.376/measured 1.376 (549/399),
  JSON reach 1.8 % (10/549), direct carriers 8, closure >50 2.
  Update `docs/agents/architecture-rules.md` rule 7.4 555 → 549 and append a
  dated Refinement-log entry; update active docs
  (`docs/architecture.md`, `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md` + paired `.doc`) current counts 555/53/608 →
  549/54/603, ratio 1.391 → 1.376, rows 12 → 6; add `CHANGELOG.md` entry.
- Closeout ordering: `expected-facts.tsv` is `before` 84 ADRs / 368 archived
  changes, `after` 85 / 369. Add ADR 0086 and its README/docs links in the
  archive closeout after pre-archive static gates; if added earlier, rebase
  `expected-facts.tsv` `before` `adrs` 84 → 85 (after stays 85).

### D4. Verification

- Static/behavior checks sequentially: `openspec validate
  public-surface-wave2 --strict`; `openspec validate --specs --strict`
  (198/0); `openspec validate --archived --strict`; `python3
  cmake/check_public_surface.py --root .` (549 public, 6 listed) and
  `--self-test`; `python3 cmake/check_json_free.py --root .` (241);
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
  `python3 cmake/check_ratchet.py --root .`; `python3
  cmake/gen_scenario_map.py --self-test` and `--root . --check` (unchanged
  1 465 / 33.49 %, 67 gates); `scripts/run-quality-gates.sh`.
- Because public headers/CMake file sets change, run affected
  logging/metrics/tracing/chrono/exec tests in COM and COM-free builds, then
  the canonical sequential eight-cell `scripts/run-test-matrix.sh -j 64` and
  both coverage tiers with `-j 64` (never parallel); verify
  `nexigen_configure_equivalence`, `nexigen_install_surface_test` and packaging
  smoke in both COM modes.
- Archive closeout: `graphify update .`; archive; refresh generated facts
  regions twice with `check_architecture_docs.py --root . --write`; verify
  facts: 19 modules, 603 headers (549 public + 54 detail), `source_cpp` 249,
  CLI tools 20, capabilities 198, requirements 1 532, scenarios 4 374, ADRs
  85, archived changes 369; scenario map unchanged 1 465 / 33.49 %, 67 gates;
  regenerate `docs/project-overview-rus.doc`; append same-commit amendments to
  predecessor archives for changed actual facts (`headers_total: 603`,
  `headers_public: 549`, `headers_detail: 54`, `adrs: 85`,
  `archived_changes: 369`) with exact references where missing; verify
  `--check-change-facts`; confirm `docs/adr/README.md` lists all 85 ADRs and
  `openspec list` empty.

## Risks / Trade-offs

- **Merging into already accepted detail-namespace hosts**: `logger_core.hpp`,
  `producer.hpp`, `sharded_scalar.hpp`, `span_context.hpp` and
  `time_base_block.hpp` must remain accepted by `check_public_surface.py`
  (backed names or public namespace). Verify the gate and closure after each
  merge; do not introduce new detail namespace into a header that would become
  unbacked.
- **Include/closure changes**: replacing helper includes with the host header
  must not raise any budgeted closure or push a public header over 50; verify
  `check_header_closure.py`, `check_build_budget.py` and
  `check_json_free.py` after the merges. Keep `console_sink.hpp` closure below
  50; if not, use `logging/format_param.hpp` as the merge host as noted.
- **Configure baselines**: removing/moving headers changes target file sets;
  regenerate `tests/quality/fixtures/configure-baseline-{com,nocom}.tsv` via
  CMake and pass `nexigen_configure_equivalence` in both modes.
- **Public-surface/compile-surface specs**: update both values to 549 in the
  same change so `spec_consistency_test.py` stays green; no new
  requirements/scenarios and no scenario-map change.
- **Archive facts/amendments**: header counts and ADR/archive counts move;
  add append-only `amendment.md` entries for all affected predecessors in the
  same commit and verify `--check-change-facts`.

## No production concurrency/atomic component

No production concurrency, atomic layout, telemetry or OBS behavior change.
The only code moves are inline helper declarations into their owning headers
and one private header relocation; no runtime logic change.
