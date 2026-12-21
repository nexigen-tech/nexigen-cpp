# Tasks

Run heavy builds/tests/coverage/matrix sequentially with `-j 64`; never run two
heavy jobs concurrently (AGENTS.md). No new baseline/exception file, no
threshold/floor/exclusion relaxation, no new `.cpp` files or module-rank/target
changes. Baseline assumes `layering-review-rules-gate` is archived first
(post-layering facts: 75 ADRs / 359 archived changes, 1 527 requirements,
4 360 scenarios; ADR 0077 is the next free record).

## 0. Baseline and rebase

- [x] 0.1 Confirm `layering-review-rules-gate` is archived and the tree facts
  are: 19 modules, 620 headers (567 public + 53 detail), 249 `src/` `.cpp`,
  20 CLI tools, 198 capabilities, 1 527 requirements, 4 360 scenarios, 75 ADRs,
  359 archived changes; no other active changes. If it is still active, update
  `expected-facts.tsv` `before` row after it archives; keep `after` at the
  post-layering final values below (76 ADRs / 360 archived changes, 1 527
  requirements, 4 360 scenarios). Record current gate outputs:
  `public-surface: ok (567 public header(s), 28 listed)`,
  `definitions-support: ok (12 headers: 3 both, 9 com_only)`,
  `header-closure` 42 rows within budget, `check_layering`/`check_link_graph`/
  `check_detail_privacy` zero baseline rows, 64 ratchet gates.
- [x] 0.2 Record current target data before editing: public-surface rows 28;
  definitions-support rows 12 (3 `both`, 9 `com_only`); `public_headers` 567,
  `header_ratio` 1.422; closure rows for `app/detail/application_impl.hpp` 39,
  `application_impl_state.hpp` 55, `application_impl_definitions.hpp` 102,
  `application_instruments_definitions.hpp` 79 (budget 92),
  `application_supervision.hpp` 13; header-cost sample 49 headers /
  `quality/header-cost.tsv` 49 data rows; module total header counts app 37,
  logging 43, metrics 55, tracing 37, synchro 25 (total 620).

## 1. Public-surface shrink (28 → 13 rows, 567 → 556 public headers)

- [x] 1.1 App public headers (3 rows removed):
  move `include/nexigen/app/bootstrap_diagnostics.hpp` to
  `src/app/bootstrap_diagnostics.hpp` and update `src/app/telemetry_core.cpp`
  include; move `include/nexigen/app/embedded_time_base.hpp` to
  `include/nexigen/app/detail/embedded_time_base.hpp` and update
  `src/app/settings_bootstrap.cpp` and `examples/app/time_base_fixture.hpp`
  includes; merge `SigpipeGuard` from `app/sigpipe_guard.hpp` into
  `include/nexigen/app/detail/application_impl_definitions.hpp` (same
  `nexigen::app::detail` namespace, add `<csignal>`/`<cstring>`, remove old
  include) and delete `sigpipe_guard.hpp`. Update `src/app/CMakeLists.txt`
  (remove the three public headers, add `detail/embedded_time_base.hpp` as a
  private source). Update active docs
  (`docs/observability-embedding.md`,
  `docs/telemetry-core-implementation-fragments.md`).
- [x] 1.2 Logging public headers (3 rows removed): merge
  `logging/json_writer.hpp` and `logging/rotation.hpp` into
  `logging/file_sink.hpp` (same `nexigen::logging::detail` namespace; add
  `<nexigen/core/fixed_writer.hpp>` if not already included); update
  `src/logging/json_format.cpp`, `src/logging/rotation.cpp` and
  `tests/logging/logging_test_support.hpp`; delete both headers. Merge
  `logging/log_service_shape.hpp` into `logging/iceoryx2_logger.hpp` inside
  `nexigen::logging::detail`; update `tools/nexigen-logd/main.cpp` include;
  delete header. Remove all three from `src/logging/CMakeLists.txt` /
  `src/logging/com/CMakeLists.txt`.
- [x] 1.3 Metrics/tracing/synchro public headers (5 rows removed): merge
  `metrics/json_writer.hpp` into `metrics/json_file_metric_sink.hpp` using
  `<nexigen/core/fixed_writer.hpp>`/`core::FixedWriter` and a private static
  `constexpr` scratch constant in `JsonFileMetricSink` (do not add a
  `namespace detail` block to that public-namespace header); update
  `tests/metrics/metrics_test_support.hpp` and
  `tests/metrics/serialization_test.cpp` to `core::FixedWriter`; delete
  header. Merge `metrics/change_detection.hpp` atomic into
  `metrics/thread_slot.hpp`; update the eight metric headers,
  `src/metrics/provider.cpp`, `tests/metrics/latency_test.cpp` (add
  `thread_slot.hpp` to `state_gauge.hpp` and `seq_lock_bank.hpp`); delete
  header. Merge `tracing/fnv1a_64.hpp` and the `json_scratch_capacity`
  constant of `tracing/json_writer.hpp` into `tracing/span_record.hpp`;
  update `tracing/iceoryx2_trace_sink.hpp`, `tracing/json_file_trace_sink.hpp`,
  `tracing/chrome_trace_sink.hpp`, `tracing/detail/attribute_format.hpp`,
  `src/tracing/{chrome_trace_sink,sink_format}.cpp`,
  `tests/tracing/{span_frame_test.cpp,iceoryx2_trace_sink_test.cpp,record_format_test.cpp,tracing_test_support.hpp}`
  to include `<nexigen/core/fixed_writer.hpp>` and use `core::FixedWriter`
  directly; delete both headers. Merge `synchro/sync_clock.hpp` into
  `synchro/sync_faults.hpp`; update the three synchro support headers to
  include `sync_faults.hpp`; delete header. Remove the deleted headers from
  `src/metrics/CMakeLists.txt`, `src/tracing/CMakeLists.txt`,
  `src/synchro/CMakeLists.txt`.
- [x] 1.4 Remove nested `namespace detail` misclassification in
  `core/integrity/crc32c.hpp`, `core/integrity/crc64.hpp` (CRC tables become
  private `static constexpr` class members), `core/integrity/digest_compare.hpp`
  (`fold_hex` becomes a local lambda) and `com/e2e/e2e_codec.hpp` (CRC tables
  become private `static constexpr` members of `Crc32P4`/`Crc16`; compute
  `offsetof(E2eHeader, crc)` inline). Remove each block and its closing
  `// namespace detail` comment (the gate scans raw text including comments).
  No public names/signatures/wire behavior change.
- [x] 1.5 Delete the 15 removed rows from `cmake/public-surface.tsv` (retain
  the 13 rows: `chrono/time_base_seqlock`, `com/error_mapping`,
  `com/event_sequence_tracker`, `com/event_time_source`, `core/int128`,
  `core/json_field`, `exec/process/sys_helpers`, `logging/fixed_text`,
  `logging/spam_protection`, `metrics/thread_slot`, `recorder/video_drain`,
  `synchro/sync_faults`, `tracing/id_generator`). Run
  `python3 cmake/check_public_surface.py --root .` and confirm
  `public-surface: ok (556 public header(s), 13 listed)`.

## 2. Definitions-support shrink (12 → 10 rows, app/detail 8 → 6)

- [x] 2.1 Merge `include/nexigen/app/detail/application_impl.hpp` and
  `include/nexigen/app/detail/application_supervision.hpp` into
  `include/nexigen/app/detail/application_impl_state.hpp`: keep
  `ApplicationImplState` forward, `ApplicationSupervision` + `to_string`,
  `ApplicationImpl<Policy>` and `ApplicationImplState<Policy>` in
  `nexigen::app::detail`; add supervision's direct includes to state; remove
  the old includes; update `application_impl_definitions.hpp` (remove
  `sigpipe_guard.hpp` include, include `<csignal>`/`<cstring>`),
  `application_instruments_definitions.hpp` (remove `application_impl.hpp`
  include), `src/app/settings_bootstrap.cpp` (remove
  `application_supervision.hpp` include); delete both old headers; remove
  them from `src/app/CMakeLists.txt` private COM support sources.
- [x] 2.2 Remove both rows from `cmake/definitions-support.tsv` (10 rows: 3
  `both`, 7 `com_only`); remove their rows from
  `cmake/header-closure-budget.tsv` and lower
  `app/detail/application_impl_state.hpp` 55 → 53,
  `app/detail/application_impl_definitions.hpp` 102 → 99 and
  `app/detail/application_instruments_definitions.hpp` 92 → 77 (verify with
  `python3 cmake/check_header_closure.py --root . --report`; update to the
  measured values if they differ by 0). Remove
  `app/detail/application_impl.hpp` and
  `app/detail/application_supervision.hpp` from
  `cmake/header-cost-sample.txt` and their two rows from
  `quality/header-cost.tsv` (49 → 47 data rows). Update
  `tests/quality/definitions_support_test.py` (`EXPECTED` 10 rows, counts 3
  `both`/7 `com_only`, CLI string `definitions-support: ok (10 headers: 3
  both, 7 com_only)`) and the `tests/packaging/public_headers/CMakeLists.txt`
  comment. Run `python3 cmake/check_definitions_support.py --root .` and
  `--self-test`, and `python3 tests/quality/definitions_support_test.py`.

## 3. Budgets, fixtures and specs/docs

- [x] 3.1 Update `quality/build-budget.tsv`: `public_headers` 567 → 556,
  `header_ratio` 1.422 → 1.394; keep `json_reach_share` 1.8,
  `json_direct_carriers` 8, `header_closure_over_50` 4 and
  `incremental_p95_ms` unchanged. Run
  `python3 cmake/check_build_budget.py --root .`.
- [x] 3.2 Regenerate `tests/quality/fixtures/configure-baseline-com.tsv` and
  `configure-baseline-nocom.tsv` via the canonical configure-baseline
  mechanism (`cmake -DNEXIGEN_CONFIGURE_BASELINE=<file>`), sequentially, after
  all CMake file-set/source edits; verify `nexigen_configure_equivalence` in
  both COM and COM-free configurations. Update any test/tool/example include
  paths and run affected suites; run
  `python3 cmake/gen_scenario_map.py --check` and commit only regenerated
  line numbers in `quality/scenario-map.tsv` (1 046 / 4 360 = 23.99 %,
  floor 23.92 unchanged; no heading changes).
- [x] 3.3 Add spec deltas (MODIFIED requirements only, keep all existing
  scenario headings): `specs/app/compile-surface/spec.md` (six app/detail
  support headers; `application_impl_state.hpp` carries
  `ApplicationImpl`/`ApplicationImplState`/`ApplicationSupervision`; closure
  budgets 55/180/110 measured 53/99/77; public header count 556),
  `specs/packaging/spec.md` (ten definitions-support rows: 3 `both`, 7
  `com_only`; COM-free three, COM build ten),
  `specs/metrics/metric-provider/spec.md` (ten documented support headers).
  Verify `openspec validate public-surface-and-definitions-shrink --strict`.
- [x] 3.4 Add `docs/adr/0077-public-surface-and-definitions-shrink.md`
  (Accepted, 2026-12-21) with the 15 removed public-surface rows / 11 public
  headers, 2 merged definitions-support headers, retained rows and reasons,
  budget/closure changes, rejected alternatives and verification. Update
  `docs/agents/architecture-rules.md` (rule 3.6 10 rows: 3 `both`, 7
  `com_only`; rule 7.2 remove `application_impl.hpp`/`application_supervision.hpp`
  and update state/definitions/instruments closures; refinement log),
  `docs/agents/quality-gates.md` (detail-privacy counts, closure rows,
  header-cost sample 47, public-surface current 13 rows), `docs/architecture.md`,
  `docs/project-brief.md` (app definitions-support 10 rows: 3 `both` + 7
  `com_only`; module header counts app 33, logging 40, metrics 53, tracing
  35, synchro 25), `docs/project-overview.md`/`docs/project-overview-rus.md`
  module header counts, `GLOSSARY.md`/`GLOSSARY_RUS.md` (six app/detail
  headers, ten total rows, package-surface counts),
  `docs/observability-embedding.md`,
  `docs/telemetry-core-implementation-fragments.md` (`src/app/bootstrap_diagnostics.hpp`),
  `docs/metrics-implementation-fragments.md` and
  `docs/metrics-deep-dive-implementation-fragments.md` (`thread_slot.hpp`
  instead of `change_detection.hpp`), and `CHANGELOG.md` Unreleased section.
  Remove/update any active-doc backticked paths that no longer exist.

## 4. Verification and archive

- [x] 4.1 Run static gates sequentially: `openspec validate
  public-surface-and-definitions-shrink --strict`; `python3
  cmake/check_public_surface.py --root .`; `python3
  cmake/check_definitions_support.py --root .` and `--self-test`; `python3
  cmake/check_header_closure.py --root . --report`; `python3
  cmake/check_build_budget.py --root .`; `python3 cmake/check_layering.py
  --root .`; `python3 cmake/check_link_graph.py --root .`; `python3
  cmake/check_detail_privacy.py --root .`; `python3 cmake/check_json_free.py
  --root .`; `python3 cmake/check_com_dependencies.py --root .`; `python3
  cmake/check_header_prints.py --root .`; `python3
  cmake/check_architecture_docs.py --root .`; `python3
  cmake/check_docs_links.py --root .`; `python3 cmake/check_vocabulary.py
  --root .`; `python3 cmake/check_complexity.py --threshold 15`; `python3
  cmake/check_traceability.py --root .`; `python3 cmake/check_ratchet.py
  --root .`; `python3 tests/quality/definitions_support_test.py`; `python3
  tests/quality/validate_script_test.py`; `python3
  cmake/gen_scenario_map.py --check`; `scripts/run-quality-gates.sh`;
  `python3 cmake/report_test_cycle.py --self-test`; `openspec validate
  --archived --strict` (359 passed / 0 failed before archive after layering
  closeout).
- [x] 4.2 Run affected unit suites in COM and COM-free trees, packaging smoke
  and install-surface tests (COM), `scripts/validate.sh --tier ci --j 64` (or
  canonical tiers), canonical coverage tiers and the full sequential
  eight-cell `scripts/run-test-matrix.sh -j 64`; all PASS, zero failures,
  existing named skips only; no floors/exclusions/budgets changed beyond the
  approved shrink ceilings; do not commit generated logs.
- [x] 4.3 Inspect `git diff --name-status` for planned files only (headers and
  sources listed in sections 1–2, per-module CMakeLists, configure fixtures,
  registries `cmake/{public-surface,definitions-support,header-closure-budget}.tsv`,
  `cmake/header-cost-sample.txt`, `quality/{header-cost,build-budget,scenario-map}.tsv`,
  tests/docs/specs listed in sections 1–3, new ADR 0077, new change dir,
  generated facts regions). Run `graphify update .`, archive the change
  (merging the three MODIFIED spec deltas into `openspec/specs/`), run
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean), verify facts: modules 19, `headers_total` 608, `headers_public`
  556, `headers_detail` 52, `source_cpp` 249, `cli_tools` 20, capabilities
  198, requirements 1 527, scenarios 4 360, ADRs 76, archived changes 360
  (post-layering baseline; rebase before/after if layering has not archived).
  Run `--check-change-facts` on the new archive and all predecessor archives
  with `expected-facts.tsv`; append `requirements: 1527`, `scenarios: 4360`,
  `adrs: 76`, `archived_changes: 360` corrections to their `amendment.md`
  files (exact references where missing) in the same commit.
- [x] 4.4 Run `scripts/run-quality-gates.sh` and `openspec validate
  --archived --strict`; verify green with
  `public-surface: ok (556 public header(s), 13 listed)`,
  `definitions-support: ok (10 headers: 3 both, 7 com_only)`,
  `build-budget` public headers 556 / ratio 1.394, scenario map 1 046 / 4 360
  = 23.99 %, `openspec list` empty and `git status` clean after commit.
