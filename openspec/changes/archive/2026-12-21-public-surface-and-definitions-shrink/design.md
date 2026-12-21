# Design

## Context

Current baseline while `layering-review-rules-gate` is active: 19 modules,
620 headers (567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools,
198 capabilities, 1 526 requirements, 4 356 scenarios, 75 ADRs (ADR 0076
already exists), 358 archived changes. `layering-review-rules-gate` is
expected to archive first (post-archive facts: 75 ADRs, 359 archived changes,
1 527 requirements, 4 360 scenarios); task 0.1 rebases `expected-facts.tsv`
and confirms ADR 0077 is the next free number.

Current shrink-only registries:

- `cmake/public-surface.tsv`: 28 rows; `check_public_surface.py` reports
  `ok (567 public header(s), 28 listed)`.
- `cmake/definitions-support.tsv`: 12 rows (3 `both`, 9 `com_only`);
  `check_definitions_support.py` reports `ok (12 headers: 3 both, 9 com_only)`.

`check_public_surface.py` treats a public-path header as a promoted helper
when its own text contains `namespace detail` or
`namespace nexigen::<module>::detail`; it is then accepted only when a declared
name appears in another public header's declaration lines or it has a row.
Headers with only public-namespace declarations are API by construction and
need no row. `check_header_closure.py` checks declared rows against measured
project-header closures; rows naming deleted headers fail as stale.

## Goals / Non-Goals

**Goals:**

- Shrink `public-surface.tsv` **28 → 13** rows and installed public headers
  **567 → 556** (the existing `quality/public-surface` reviewed target of at
  most 556 headers, at least 10 demotions), with no public API behavior/wire
  change and no new exception file.
- Shrink `definitions-support.tsv` **12 → 10** rows (3 `both`, 7 `com_only`)
  and app/detail support headers **8 → 6** by consolidating two declaration-only
  support headers into `application_impl_state.hpp`.
- Lower `public_headers` 567 → 556 and `header_ratio` 1.422 → 1.394 in
  `quality/build-budget.tsv`; lower affected closure rows; drop the two deleted
  support samples from the header-cost sample (49 → 47).
- Update CMake ownership, configure fixtures, tests, specs (MODIFIED only),
  ADR 0077, active docs and generated facts; keep all existing gates and
  floors green without adding requirements/scenarios.

**Non-Goals:**

- Do not demote hot-path/template headers whose row reason is rule 5/6
  (`chrono/time_base_seqlock`, `logging/fixed_text`, `logging/spam_protection`,
  `metrics/thread_slot`, `synchro/sync_faults`, `tracing/id_generator`,
  `app/embedded_time_base` stays as a detail header only, etc.).
- Do not move `core/json_field.hpp`, `com/event_sequence_tracker.hpp`,
  `com/event_time_source.hpp`, `com/error_mapping.hpp`,
  `exec/process/sys_helpers.hpp` or other cross-module helper headers into
  `detail/` (they are included by public headers or shared source layers).
- Do not add new definitions-support rows, public-surface rows, baselines,
  coverage exclusions or ratchet/budget relaxations; no module rank or target
  edge changes; no new `.cpp` files.
- Do not add new spec requirements or scenarios (MODIFIED requirements only),
  so requirement/scenario counts and the scenario-binding share stay unchanged
  after line-number regeneration.

## Decisions

### D1. Public-surface shrink: 28 → 13 rows, 567 → 556 public headers

Remove the following rows by changing the header or its owner, not by
weakening the gate:

| Row | Action | Result |
|---|---|---|
| `app/bootstrap_diagnostics.hpp` | Move to `src/app/bootstrap_diagnostics.hpp`; update `src/app/telemetry_core.cpp` include and active docs (`docs/observability-embedding.md`, `docs/telemetry-core-implementation-fragments.md`); remove from app public `FILE_SET HEADERS`. | Leaves `include/nexigen/`, no row. |
| `app/embedded_time_base.hpp` | Move to `include/nexigen/app/detail/embedded_time_base.hpp`; update `src/app/settings_bootstrap.cpp` and `examples/app/time_base_fixture.hpp` includes; remove from public `FILE_SET HEADERS`; add as private source of `nexigen_app` (ownership gate). | Public −1, detail +1, no row. |
| `app/sigpipe_guard.hpp` | Move `SigpipeGuard` class into `include/nexigen/app/detail/application_impl_definitions.hpp` (same `nexigen::app::detail` namespace); add `<csignal>`/`<cstring>` includes there; remove the include of `sigpipe_guard.hpp`; delete the header; remove from app public `FILE_SET HEADERS`. | Public −1, total −1, closure of definitions header −1. |
| `logging/json_writer.hpp` | Merge its `nexigen::logging::detail` declarations (`FixedWriter` alias, `json_scratch_capacity = 4096`, `write_log_json`) into `logging/file_sink.hpp` (already the same detail namespace); update `src/logging/json_format.cpp`, `tests/logging/logging_test_support.hpp` and any other include; delete header and remove from `src/logging/CMakeLists.txt`. | Public −1, total −1. |
| `logging/rotation.hpp` | Merge `RotationScratch` and the rotation helper declarations into `logging/file_sink.hpp` (same detail namespace); update `src/logging/rotation.cpp` and `tests/logging/logging_test_support.hpp`; delete header and remove from `src/logging/CMakeLists.txt`. | Public −1, total −1. |
| `logging/log_service_shape.hpp` | Merge `LogServiceShape`, `to_string`, `query_log_service_shape` and diagnostic helpers into `logging/iceoryx2_logger.hpp` inside `nexigen::logging::detail`; update `tools/nexigen-logd/main.cpp` include to `iceoryx2_logger.hpp`; delete header and remove from `src/logging/com/CMakeLists.txt`. | Public −1, total −1. |
| `metrics/json_writer.hpp` | Merge into `metrics/json_file_metric_sink.hpp` without introducing a `namespace detail` declaration in that public-namespace header: include `<nexigen/core/fixed_writer.hpp>`, use `core::FixedWriter` directly, and keep the 64 KiB scratch constant as a private `static constexpr` member of `JsonFileMetricSink`; update `tests/metrics/metrics_test_support.hpp` and `tests/metrics/serialization_test.cpp` (use `core::FixedWriter` directly); delete header and remove from `src/metrics/CMakeLists.txt`. | Public −1, total −1. |
| `metrics/change_detection.hpp` | Merge `inline std::atomic<bool> change_detection_active{false};` into `metrics/thread_slot.hpp` (`nexigen::metrics::detail`; `<atomic>` already included); replace includes in the eight metric headers, `src/metrics/provider.cpp` and `tests/metrics/latency_test.cpp`; add `thread_slot.hpp` include to `state_gauge.hpp` and `seq_lock_bank.hpp`; delete header and remove from `src/metrics/CMakeLists.txt`. | Public −1, total −1. |
| `tracing/fnv1a_64.hpp` | Merge the FNV-1a constants/functions into `tracing/span_record.hpp` (`nexigen::tracing::detail`; cstdint/string_view already included, closure budget 9 unchanged); update `tracing/iceoryx2_trace_sink.hpp` (already includes `span_record.hpp`), `tests/tracing/span_frame_test.cpp` and `tests/tracing/iceoryx2_trace_sink_test.cpp`; delete header and remove from `src/tracing/CMakeLists.txt`. | Public −1, total −1. |
| `tracing/json_writer.hpp` | Keep only `inline constexpr std::size_t json_scratch_capacity = 8192;` in `tracing/span_record.hpp` (`nexigen::tracing::detail`; no new include, closure stays 9); include `<nexigen/core/fixed_writer.hpp>` directly and use `core::FixedWriter` in `tracing/json_file_trace_sink.hpp`, `tracing/detail/attribute_format.hpp`, `src/tracing/{chrome_trace_sink,sink_format}.cpp` and tests; `chrome_trace_sink.hpp` keeps using the constant via `span_record.hpp`; delete header and remove from `src/tracing/CMakeLists.txt`. | Public −1, total −1. |
| `synchro/sync_clock.hpp` | Merge `raw_now_ns`/`signed_delta_ns` (and `<cerrno>`/`<ctime>`/`sync_error.hpp` include) into `synchro/sync_faults.hpp` (`nexigen::synchro::detail`); update the three synchro support headers to include `sync_faults.hpp`; delete header and remove from `src/synchro/CMakeLists.txt`. | Public −1, total −1. |
| `core/integrity/crc32c.hpp` | Move `make_crc32c_table`/`k_crc32c_table` into private `static constexpr` members of `Crc32c`; remove the nested `namespace detail` block (no API/table change). | Header stays public; row removed. |
| `core/integrity/crc64.hpp` | Same for `Crc64`/CRC-64 table. | Header stays public; row removed. |
| `core/integrity/digest_compare.hpp` | Replace `detail::fold_hex` with a local lambda inside `digests_equal`; remove nested `namespace detail`. | Header stays public; row removed. |
| `com/e2e/e2e_codec.hpp` | Move CRC-32/AUTOSAR and CRC-16 tables into private `static constexpr` members of `Crc32P4`/`Crc16`; compute `offsetof(E2eHeader, crc)` inline at the two uses; remove nested `namespace detail`. | Header stays public; row removed. |

Retained rows (13): `chrono/time_base_seqlock`, `com/error_mapping`,
`com/event_sequence_tracker`, `com/event_time_source`, `core/int128`,
`core/json_field`, `exec/process/sys_helpers`, `logging/fixed_text`,
`logging/spam_protection`, `metrics/thread_slot`, `recorder/video_drain`,
`synchro/sync_faults`, `tracing/id_generator` (hot-path, cross-module, or
owner-detail helpers with documented reasons; 28 − 15 = 13).

`check_public_surface.py` scans raw header text (including comments) for
`namespace detail`; remove each nested block together with its closing
`// namespace detail` comment so the header is classified by its public
namespace.

The public headers count after D1: 567 − 11 = **556** (9 deleted/merged public
headers + `bootstrap_diagnostics` moved to `src/` + `embedded_time_base` moved
to `detail/`; `sigpipe_guard` merged). Headers total: 620 − 9 deleted public
headers − `bootstrap` moved out of `include/` − 2 deleted definitions-support
headers = **608** (the `embedded_time_base` move is public→detail within
`include/nexigen/`; `video_drain` is untouched). Detail headers: 53 + 1
(`embedded_time_base`) − 2 (`application_impl.hpp`, `application_supervision.hpp`)
= **52**; 556 + 52 = 608.

### D2. Definitions-support shrink: 12 → 10 rows, app/detail 8 → 6

- Merge `include/nexigen/app/detail/application_impl.hpp` into
  `include/nexigen/app/detail/application_impl_state.hpp`: keep the
  `ApplicationImplState` forward declaration and move the `ApplicationImpl<Policy>`
  declaration there (same `nexigen::app::detail` namespace, same opaque
  `std::unique_ptr<ApplicationImplState<Policy>>` member, same signatures).
- Merge `include/nexigen/app/detail/application_supervision.hpp` into the same
  `application_impl_state.hpp`: move `ApplicationSupervision` declaration and
  `to_string` helper before `ApplicationImplState`; add its direct includes
  (`application_create_error`, `com/pubsub/error`, `com/pubsub/node`,
  `contracts/group_state_payload`, `contracts/trigger_response`, `core/result`,
  `phm/health_state`) to `application_impl_state.hpp`; remove the two old
  includes.
- Update `application_impl_definitions.hpp` (already includes
  `application_impl_state.hpp`; remove its `sigpipe_guard.hpp` include after
  D1 merge and include `<csignal>`/`<cstring>`), `application_instruments_definitions.hpp`
  (remove direct `application_impl.hpp` include; state provides it), and
  `src/app/settings_bootstrap.cpp` (remove `application_supervision.hpp`
  include; `application_impl_definitions.hpp` includes state).
- Remove both rows from `cmake/definitions-support.tsv`; remaining 10 rows:
  `application_impl_definitions.hpp` (com_only), `application_impl_state.hpp`
  (com_only), `application_instruments_definitions.hpp` (com_only),
  `telemetry_core_impl.hpp` (both), `policies_impl.hpp` (both),
  `iceoryx2_policy_impl.hpp` (com_only), `metrics/detail/meter_impl.hpp`
  (both), `synchro/detail/sync_{generator,consumer,runner}_impl.hpp`
  (com_only): **3 `both`, 7 `com_only`**.
- Remove both deleted headers from `src/app/CMakeLists.txt` private COM
  sources and from `cmake/header-closure-budget.tsv`,
  `cmake/header-cost-sample.txt` and `quality/header-cost.tsv`; lower
  `application_impl_state.hpp` 55 → 53,
  `application_impl_definitions.hpp` 102 → 99 and
  `application_instruments_definitions.hpp` 92 → 77 in the closure budget
  (measured by `check_header_closure.py --report`; update if measurement
  differs by ±0 and record the measured value in the row note).
- Update `tests/quality/definitions_support_test.py` `EXPECTED`/counts to 10
  headers (3 `both`, 7 `com_only`), CLI assertion to
  `definitions-support: ok (10 headers: 3 both, 7 com_only)`, and the
  `tests/packaging/public_headers/CMakeLists.txt` comment to ten; no consumer
  include path changes (custom policies still include
  `application_impl_definitions.hpp`).

### D3. Budgets, CMake ownership, specs and docs

- `quality/build-budget.tsv`: `public_headers` 567 → **556**,
  `header_ratio` 1.422 → **1.394** (556/399 = 1.3935; ceiling rounded up to
  3 decimals, tolerance 1e-3). `json_reach_share` remains 1.8 %
  (10/556 rounds to 1.8), `json_direct_carriers` 8,
  `header_closure_over_50` 4; `incremental_p95_ms` is report-only and stays
  unchanged. No ADR is needed for lowering a ceiling; raising is forbidden.
- CMake `FILE_SET HEADERS` edits: `src/app/CMakeLists.txt` removes
  `bootstrap_diagnostics.hpp`, `embedded_time_base.hpp`, `sigpipe_guard.hpp`
  and adds `detail/embedded_time_base.hpp` as a private source (COM-free block);
  `src/logging/CMakeLists.txt` removes `json_writer.hpp`, `rotation.hpp`;
  `src/logging/com/CMakeLists.txt` removes `log_service_shape.hpp`;
  `src/metrics/CMakeLists.txt` removes `change_detection.hpp`, `json_writer.hpp`;
  `src/tracing/CMakeLists.txt` removes `fnv1a_64.hpp`, `json_writer.hpp`;
  `src/synchro/CMakeLists.txt` removes `sync_clock.hpp`; `src/app/CMakeLists.txt`
  private COM support list removes `application_impl.hpp`,
  `application_supervision.hpp`. Regenerate
  `tests/quality/fixtures/configure-baseline-com.tsv` and
  `configure-baseline-nocom.tsv` with the canonical configure-baseline
  mechanism (`cmake -DNEXIGEN_CONFIGURE_BASELINE=<file>`), sequentially, and
  verify `nexigen_configure_equivalence` in both modes.
- Update include paths in affected sources/tests/tools/examples; no behavior
  changes. Test edits can shift `quality/scenario-map.tsv` line numbers; run
  `python3 cmake/gen_scenario_map.py --check` and commit regenerated line
  numbers only (1 046 / 4 360 = 23.99 %, floor 23.92 unchanged; no scenario
  heading changes).
- Spec deltas (MODIFIED only, no new requirement/scenario headings):
  - `specs/app/compile-surface/spec.md` modifies:
    "A user-defined policy is supported through a documented definitions unit"
    (eight → six app/detail support headers; `application_impl.hpp` and
    `application_supervision.hpp` merged into `application_impl_state.hpp`;
    COM modes 2 `both`, 4 `com_only` in app), "The application runtime body
    separates supervision from lifecycle" (supervision declared in
    `application_impl_state.hpp`; scenario "Supervision lives in the detail
    helper" inspects that header), and "The application runtime body separates
    declaration and optional definitions" (`application_impl_state.hpp`
    declares `ApplicationImpl<Policy>`/`ApplicationImplState<Policy>` and
    `ApplicationSupervision` with closure ≤ 55, measured 53; definitions ≤ 180
    measured 99; instruments ≤ 110 measured 77; public header count 556).
  - `specs/packaging/spec.md` modifies "Installable header and library tree":
    currently ten documented rows: three `both`, seven `com_only` (including
    three synchro support headers); scenario "Detail headers are not installed"
    says three `both` in COM-free and all ten in a COM build.
  - `specs/metrics/metric-provider/spec.md` modifies "Meter and provider
    headers are declaration surfaces with installed definitions support":
    scenario "Support header is packaged in both COM modes" says ten documented
    support headers instead of nine.
- Add `docs/adr/0077-public-surface-and-definitions-shrink.md` (Accepted,
  2026-12-21) recording the 15 removed public-surface rows / 11 public headers
  (9 deleted/merged, 1 moved to `src/`, 1 moved to `detail/`), the 2 merged
  definitions-support headers, retained rows and reasons, budget/closure
  changes, rejected alternatives (lowering gates, new baselines, moving
  hot-path headers, adding detail registry rows for `embedded_time_base`),
  and verification.
- Update active docs: `docs/agents/architecture-rules.md` rule 3.6
  (10 rows: 3 `both`, 7 `com_only`), rule 7.2 (remove `application_impl.hpp`
  / `application_supervision.hpp`, update state/definitions/instruments
  closures), Refinement log; `docs/agents/quality-gates.md` detail-privacy
  count, header-closure rows, header-cost sample 47, public-surface note;
  `docs/architecture.md` app/detail support prose and module header counts
  (app 33, logging 40, metrics 53, tracing 35, synchro 25; recorder 22,
  total 608); `docs/project-brief.md` app definitions-support count and module
  header counts; `docs/project-overview*.md` module header counts;
  `GLOSSARY.md`/`GLOSSARY_RUS.md` (six app/detail support headers, ten total
  rows, package surface counts); `docs/observability-embedding.md`,
  `docs/telemetry-core-implementation-fragments.md` (`src/app/bootstrap_diagnostics.hpp`);
  `docs/metrics-*-implementation-fragments.md` (`thread_slot.hpp` instead of
  `change_detection.hpp`); `CHANGELOG.md` Unreleased section. Run
  `check_architecture_docs.py --root . --write` twice after archive; generated
  facts regions update automatically.

### D4. Verification and archive

- Before archive: run all static gates sequentially (`openspec validate
  public-surface-and-definitions-shrink --strict`; `check_public_surface`;
  `check_definitions_support` and `--self-test`; `check_header_closure`;
  `check_build_budget`; `check_link_graph`; `check_detail_privacy`;
  `check_layering`; `check_com_headers`/`check_json_free`/`check_com_dependencies`;
  `check_architecture_docs --root .`; `check_docs_links`; `check_vocabulary`;
  `check_complexity --threshold 15`; `check_traceability`; `check_ratchet`;
  `tests/quality/definitions_support_test.py`;
  `tests/quality/validate_script_test.py`; `gen_scenario_map.py --check`;
  `scripts/run-quality-gates.sh`); run affected unit suites, configure
  equivalence in COM and COM-free, packaging smoke/install surface, canonical
  coverage tiers and the full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64` with `-j 64`; all pass with existing
  named skips only. Do not run heavy jobs concurrently.
- After archive: `graphify update .`, archive the change (merging the three
  MODIFIED spec deltas into `openspec/specs/`), run
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean), verify facts: modules 19, `headers_total` 608, `headers_public` 556,
  `headers_detail` 52, `source_cpp` 249, `cli_tools` 20, capabilities 198,
  requirements 1 527, scenarios 4 360, ADRs 76, archived changes 360 (with
  post-layering baseline; if layering has not archived, rebase
  `expected-facts.tsv` before/after per task 0.1). Run `--check-change-facts`
  on the new archive and all predecessor archives with `expected-facts.tsv`;
  append `requirements: 1527`, `scenarios: 4360`, `adrs: 76`,
  `archived_changes: 360` corrections to their `amendment.md` files (exact
  references where missing) in the same commit; verify
  `scripts/run-quality-gates.sh` green, `openspec list` empty and
  `git status` clean after commit.
