# Tasks

Header moves/merges, CMake file-set updates, spec truth deltas, ADR and docs
only: no production behavior/API logic, no new CMake target, no threshold/
ratchet/coverage/compile-budget/test-cycle-budget change, no test removal,
no shim for merged/demoted headers, and no scenario-map change.

## 0. Baseline

- [x] 0.1 Confirm clean baseline at `HEAD bf17f1d3` (after
  `scenario-traceability-wave6`): 19 modules, 608 headers (555 public + 53
  detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 532
  requirements, 4 374 scenarios, 84 ADRs, 368 archived changes;
  `cmake/public-surface.tsv` 12 rows; `cmake/definitions-support.tsv` 10 rows
  (3 `both`, 7 `com_only`); namespace exceptions 11; closure >50 2;
  `header_ratio` 1.391; JSON-free 241; JSON reach 1.8 % (10/555); scenario
  map 1 465 / 4 374 = 33.49 %; 67 ratchet gates; `openspec list` empty;
  `git status` clean. Stop if another active change exists.
- [x] 0.2 Confirm the six target headers and their consumers:
  - `exec/control/start_report.hpp`: `exec/detail/sys_helpers.hpp` and two
    exec tests;
  - `logging/fixed_text.hpp`: `file_logger.hpp`, `console_sink.hpp`,
    `iceoryx2_logger.hpp`, `tests/logging/fixed_text_test.cpp`;
  - `logging/spam_protection.hpp`: `logging/producer.hpp` only (plus tests
    through producer/logging support);
  - `metrics/thread_slot.hpp`: metric headers, `src/metrics/provider.cpp`,
    metric tests/support;
  - `tracing/id_generator.hpp`: `tracer.hpp`, `span_context.hpp`,
    `tracer_provider.hpp`;
  - `chrono/time_base_seqlock.hpp`: `time_base_client.hpp`,
    `time_base_access.hpp`, `time_base_publisher.hpp`,
    `src/chrono/time_base_clock.cpp`, `tests/chrono/time_base_test.cpp`.
  Confirm the remaining six rows stay: `com/error_mapping.hpp`,
  `com/event_sequence_tracker.hpp`, `com/event_time_source.hpp`,
  `core/int128.hpp`, `core/json_field.hpp`, `synchro/sync_faults.hpp`.

## 1. Retire six public-surface rows

- [x] 1.1 **`start_report.hpp` → private detail:** move
  `include/nexigen/exec/control/start_report.hpp` to
  `include/nexigen/exec/control/detail/start_report.hpp`; update
  `include/nexigen/exec/detail/sys_helpers.hpp`,
  `tests/exec/sys_helpers_test.cpp` and
  `tests/exec/execution_time_budgets_test.cpp`; in `src/exec/CMakeLists.txt`
  move it from `nexigen_exec_manifest` public `FILE_SET HEADERS` to its
  `PRIVATE` file set.
- [x] 1.2 **`fixed_text.hpp` → `logger_core.hpp`:** move the
  `nexigen::logging::detail` helpers (`valid_required_text`,
  `valid_optional_text`, `copy_into`, `utf8_safe_prefix`) and required std
  includes into `include/nexigen/logging/logger_core.hpp`; delete
  `fixed_text.hpp`; remove its include from `file_logger.hpp` and
  `iceoryx2_logger.hpp`, replace it with `logger_core.hpp` in
  `console_sink.hpp` and `tests/logging/fixed_text_test.cpp`; remove the
  header from `src/logging/CMakeLists.txt` public file set. Verify
  `console_sink.hpp`/`console_logger.hpp` closure stays below 50 (if not, use
  `logging/format_param.hpp` as merge host and record in ADR 0086).
- [x] 1.3 **`spam_protection.hpp` → `producer.hpp`:** move `SpamProtection`
  and `to_string` plus their includes (`spam_shard_state.hpp`,
  `log_level.hpp`, `spam_protection_config.hpp`) into
  `include/nexigen/logging/producer.hpp`'s `nexigen::logging::detail`
  namespace before `Producer`; delete `spam_protection.hpp`; remove the
  include and update the comment reference in `producer.hpp`; update any
  test include; remove the header from `src/logging/CMakeLists.txt` public
  file set.
- [x] 1.4 **`thread_slot.hpp` → `sharded_scalar.hpp`:** move
  `change_detection_active`, slot constants/functions and std includes into
  `include/nexigen/metrics/sharded_scalar.hpp` before `ShardedScalar`; delete
  `thread_slot.hpp`; replace its includes with `sharded_scalar.hpp` in
  `metrics/{counter,gauge,state_gauge,explicit_histogram,exponential_histogram,descriptive_statistics,seq_lock_bank}.hpp`,
  `src/metrics/provider.cpp`, `tests/metrics/latency_test.cpp` and
  `tests/metrics/metrics_test_support.hpp` (remove duplicate includes);
  remove the header from `src/metrics/CMakeLists.txt` public file set.
- [x] 1.5 **`id_generator.hpp` → `span_context.hpp`:** move `IdGenerator`,
  seed/`next_id` helpers and required std/POSIX includes into
  `include/nexigen/tracing/span_context.hpp`'s
  `nexigen::tracing::detail` namespace; delete `id_generator.hpp`; remove
  its includes from `span_context.hpp`, `tracer.hpp` and
  `tracer_provider.hpp`; remove the header from `src/tracing/CMakeLists.txt`
  public file set.
- [x] 1.6 **`time_base_seqlock.hpp` → `time_base_block.hpp`:** move the
  `nexigen::chrono::detail` seqlock helpers (`seqlock_*`,
  `time_base_read_attempts`, `TimeBaseWriter`, `TimeBaseReader`) and std
  includes into `include/nexigen/chrono/time_base_block.hpp` after the
  public block definitions; delete `time_base_seqlock.hpp`; update
  `time_base_client.hpp`/`time_base_publisher.hpp` (remove seqlock include,
  keep `time_base_block.hpp`), `time_base_access.hpp` (include
  `time_base_block.hpp`), `src/chrono/time_base_clock.cpp` and
  `tests/chrono/time_base_test.cpp`; remove the header from
  `src/chrono/CMakeLists.txt` public file set.
- [x] 1.7 Remove all six rows from `cmake/public-surface.tsv` (12 → 6) and
  verify no public header still includes a removed path. Regenerate
  `tests/quality/fixtures/configure-baseline-com.tsv` and
  `configure-baseline-nocom.tsv` via the canonical
  `NEXIGEN_CONFIGURE_BASELINE=...` configure mechanism (do not hand-edit);
  verify `nexigen_configure_equivalence` in both modes.

## 2. Budgets and spec truth

- [x] 2.1 Update `quality/build-budget.tsv`: `public_headers` 555 → **549**,
  `header_ratio` ceiling 1.391 → **1.376** (549/399 = 1.37594 rounded up at 3
  decimals); keep `json_reach_share` 1.8 % (10/549), `json_direct_carriers` 8,
  `header_closure_over_50` 2 and `incremental_p95_ms` 669.3 unchanged. Verify
  `cmake/json-free-headers.txt` stays 241 entries and
  `cmake/header-cost-sample.txt`/`quality/header-cost.tsv` unchanged.
- [x] 2.2 Update main specs + MODIFIED deltas early-sync:
  - `openspec/specs/quality/public-surface/spec.md` requirement
    `The installed surface is budgeted and shrink-only`, scenario
    `The reviewed ratio target is met`: `at most 555` → `at most 549`;
  - `openspec/specs/app/compile-surface/spec.md` requirement
    `The application runtime body separates declaration and optional
    definitions`, scenario `Built-in policies and library units stay linked`:
    `ceiling (555)` → `ceiling (549)`.
  Keep requirement/scenario headings/counts unchanged; update the change
  delta files under `specs/quality/public-surface/spec.md` and
  `specs/app/compile-surface/spec.md` identically. Verify
  `openspec validate public-surface-wave2 --strict`,
  `openspec validate --specs --strict` (198/0) and
  `python3 tests/quality/spec_consistency_test.py` pass.

## 3. ADR, docs and records

- [x] 3.1 Add `docs/adr/0086-public-surface-wave2.md` (Accepted, 2026-12-22)
  recording the six header moves/merges, remaining six structural rows and
  accepted floors (6 public-surface rows, 10 definitions-support, 11
  namespace exceptions, 2 closure > 50), rejected alternatives (namespace
  promotion/API expansion, forcing definitions-support/namespace/closure
  zero, weakening the gate, shims) and verification. Add its row to
  `docs/adr/README.md` (area map and ADR index). If added before closeout,
  update `expected-facts.tsv` `before` `adrs` 84 → 85 (after stays 85).
- [x] 3.2 Update `docs/agents/quality-gates.md`: Public surface section 6 rows
  / 549 public headers, accepted floors, JSON-free 241; Build budget current
  values 549, ceiling 1.376 measured 1.376 (549/399), JSON reach 1.8 %
  (10/549), direct carriers 8, closure >50 2. Update
  `docs/agents/architecture-rules.md` rule 7.4 555 → 549 and append a dated
  Refinement-log entry.
- [x] 3.3 Update active current-state docs (`docs/architecture.md`,
  `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md` + regenerate paired
  `docs/project-overview-rus.doc` with `python3 scripts/regenerate-rus-docs.py`)
  for 549 public / 54 detail / 603 total, ratio 1.376, public-surface rows 6,
  JSON reach 10/549, JSON-free 241; add `CHANGELOG.md` entry. Keep
  definitions-support 10 / namespace 11 / closure 2 counts current. Do not
  touch scenario map/ratchet counts (1 465 / 33.49 %, 67 gates).

## 4. Verification, full matrix and archive

- [x] 4.1 Run static checks sequentially: `openspec validate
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
  `python3 cmake/check_ratchet.py --root .`;
  `python3 cmake/gen_scenario_map.py --self-test` and `--root . --check`
  (unchanged 1 465 / 33.49 %, 67 gates); `scripts/run-quality-gates.sh`.
- [x] 4.2 Because public headers/CMake file sets changed, run affected
  logging/metrics/tracing/chrono/exec tests in COM and COM-free builds, then
  the canonical sequential eight-cell `scripts/run-test-matrix.sh -j 64` and
  both coverage tiers with `-j 64` (never parallel). Verify
  `nexigen_configure_equivalence`, `nexigen_install_surface_test`, packaging
  smoke in COM and COM-free trees, and unchanged test names/counts.
- [x] 4.3 Archive closeout: add ADR 0086 and its README/docs links if not
  already added (after pre-archive gates; otherwise rebase `before` `adrs`
  84 → 85); `graphify update .`; archive; refresh generated facts regions
  with `python3 cmake/check_architecture_docs.py --root . --write` twice
  (second clean); verify facts: 19 modules, **603 headers (549 public + 54
  detail)**, `source_cpp` 249, CLI tools 20, capabilities 198, requirements
  1 532, scenarios 4 374, ADRs 85, archived changes 369; scenario map
  unchanged 1 465 / 33.49 %, 67 gates; regenerate
  `docs/project-overview-rus.doc`.
- [x] 4.4 Run `--check-change-facts` on the new archive and every predecessor
  archive carrying `expected-facts.tsv`; append same-commit `amendment.md`
  entries for changed actual facts (`headers_total: 603`,
  `headers_public: 549`, `headers_detail: 54`, `adrs: 85`,
  `archived_changes: 369`, plus earlier corrections as needed) with exact
  `amendment.md` references where missing; re-verify. Confirm
  `docs/adr/README.md` lists all 85 ADRs, run final `openspec validate --specs
  --strict`, `openspec validate --archived --strict`,
  `scripts/run-quality-gates.sh`, and verify `openspec list` empty and
  `git status` clean after commit (or report uncommitted if no commit was
  requested).
