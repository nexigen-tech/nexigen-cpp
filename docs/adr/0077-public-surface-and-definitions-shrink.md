# ADR 0077: Shrink public-surface and definitions-support registries

- **Status:** Accepted
- **Date:** 2026-12-21
- **Change:** `public-surface-and-definitions-shrink`
- **Decision:** Remove 15 rows from `cmake/public-surface.tsv` (28 → 13),
  remove 11 installed public headers (567 → 556 public headers), and merge two
  `app/detail/` definitions-support headers into `application_impl_state.hpp`
  (12 → 10 support rows: 3 `both`, 7 `com_only`). Lower the public-header and
  header-ratio ceilings and the three affected application closure budgets.
- **Spec:** Three MODIFIED requirements in `app/compile-surface`, `packaging`
  and `metrics/metric-provider`; no new requirements or scenarios.
- **Gates:** `openspec validate public-surface-and-definitions-shrink --strict`;
  `python3 cmake/check_public_surface.py --root .` (556 public headers, 13
  listed);
  `python3 cmake/check_definitions_support.py --root .` (10 headers: 3 `both`,
  7 `com_only`) and `--self-test`;
  `python3 tests/quality/definitions_support_test.py`;
  `python3 tests/quality/install_surface_test.py`;
  `python3 cmake/check_header_closure.py --root .`;
  `python3 cmake/check_build_budget.py --root .`;
  `python3 cmake/check_layering.py --root .`;
  `python3 cmake/check_link_graph.py --root .`;
  `python3 cmake/check_detail_privacy.py --root .`;
  `python3 cmake/check_com_headers.py --root .`;
  `python3 cmake/check_json_free.py --root .`;
  `python3 cmake/check_com_dependencies.py --root .`;
  `python3 cmake/check_header_prints.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/check_ratchet.py --root .`;
  `python3 cmake/gen_scenario_map.py --check`;
  `scripts/run-quality-gates.sh`;
  `scripts/validate.sh --tier ci --j 64`;
  canonical coverage tiers and the full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`.

## Context

Two shrink-only registries still carried accepted debt:

- `cmake/public-surface.tsv` had **28** rows for public-path headers that the
  public-surface gate could not treat as signature-backed or public-namespace
  API.
- `cmake/definitions-support.tsv` had **12** rows (3 `both`, 9 `com_only`):
  installed `detail/` headers and allowed cross-module `detail/` includes.

Baseline facts after `layering-review-rules-gate` (ADR 0076): 19 modules,
620 headers (567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools,
198 capabilities, 1 527 requirements, 4 360 scenarios, 75 ADRs and
359 archived changes. The gates reported
`public-surface: ok (567 public header(s), 28 listed)` and
`definitions-support: ok (12 headers: 3 both, 9 com_only)`;
`check_layering`, `check_link_graph` and `check_detail_privacy` had zero
baseline rows.

Most public-surface rows were small helpers whose `namespace detail` block only
made a public-namespace header look private, or headers with one public
consumer. Most app definitions-support headers were declaration surfaces that
could live together in `application_impl_state.hpp` without changing public
API or behavior.

## Decision

### D1. Shrink `cmake/public-surface.tsv` 28 → 13 rows (11 public headers removed)

| Row | Action | Result |
|---|---|---|
| `app/bootstrap_diagnostics.hpp` | Moved to `src/app/bootstrap_diagnostics.hpp`; `src/app/telemetry_core.cpp` includes the source-local header. | Leaves `include/nexigen/`; row removed. |
| `app/embedded_time_base.hpp` | Moved to `include/nexigen/app/detail/embedded_time_base.hpp`; `src/app/settings_bootstrap.cpp` and `examples/app/time_base_fixture.hpp` updated; registered as a private source of `nexigen_app`. | Public −1, detail +1; row removed. |
| `app/sigpipe_guard.hpp` | `SigpipeGuard` merged into `include/nexigen/app/detail/application_impl_definitions.hpp` in `nexigen::app::detail` with `<csignal>`/`<cstring>`. | Public −1, total −1; row removed. |
| `logging/json_writer.hpp` | `FixedWriter` alias, `json_scratch_capacity = 4096` and `write_log_json` merged into `logging/file_sink.hpp`. | Public −1, total −1; row removed. |
| `logging/rotation.hpp` | `RotationScratch` and rotation helpers merged into `logging/file_sink.hpp`. | Public −1, total −1; row removed. |
| `logging/log_service_shape.hpp` | `LogServiceShape`, `to_string`, `query_log_service_shape` and diagnostic helpers merged into `logging/iceoryx2_logger.hpp`. | Public −1, total −1; row removed. |
| `metrics/json_writer.hpp` | Merged into `metrics/json_file_metric_sink.hpp` using `core::FixedWriter` directly and a private `JsonFileMetricSink::json_scratch_capacity` constant, with no `namespace detail` block in that public header. | Public −1, total −1; row removed. |
| `metrics/change_detection.hpp` | `change_detection_active` merged into `metrics/thread_slot.hpp`; the eight metric headers, provider unit and latency test include `thread_slot.hpp`. | Public −1, total −1; row removed. |
| `tracing/fnv1a_64.hpp` | FNV-1a constants/functions merged into `tracing/span_record.hpp` (`nexigen::tracing::detail`). | Public −1, total −1; row removed. |
| `tracing/json_writer.hpp` | `json_scratch_capacity = 8192` kept in `tracing/span_record.hpp`; consumers include `<nexigen/core/fixed_writer.hpp>` and use `core::FixedWriter` directly. | Public −1, total −1; row removed. |
| `synchro/sync_clock.hpp` | `raw_now_ns`/`signed_delta_ns` merged into `synchro/sync_faults.hpp`; the three support headers include `sync_faults.hpp`. | Public −1, total −1; row removed. |
| `core/integrity/crc32c.hpp` | Nested `namespace detail` removed; CRC table becomes a private `static constexpr` member of `Crc32c`. | Header stays public; row removed. |
| `core/integrity/crc64.hpp` | Same for `Crc64` and the CRC-64/XZ table. | Header stays public; row removed. |
| `core/integrity/digest_compare.hpp` | `fold_hex` becomes a local lambda inside `digests_equal`; nested `namespace detail` removed. | Header stays public; row removed. |
| `com/e2e/e2e_codec.hpp` | CRC-32/AUTOSAR and CRC-16 tables move into private `static constexpr` members of `Crc32P4`/`Crc16`; `offsetof(E2eHeader, crc)` is computed inline; nested `namespace detail` removed. | Header stays public; row removed. |

The 13 retained rows are `chrono/time_base_seqlock`, `com/error_mapping`,
`com/event_sequence_tracker`, `com/event_time_source`, `core/int128`,
`core/json_field`, `exec/process/sys_helpers`, `logging/fixed_text`,
`logging/spam_protection`, `metrics/thread_slot`, `recorder/video_drain`,
`synchro/sync_faults` and `tracing/id_generator`. They remain because they are
hot-path, template or cross-module helpers whose declarations cannot be moved
into a `detail/` header without changing a public signature or adding a new
exception.

Public headers drop 567 → **556**; total headers drop 620 → **608** and detail
headers drop 53 → **52** (one move into `detail/`, two deleted support headers,
and the three files moved out of `include/`).

### D2. Shrink `cmake/definitions-support.tsv` 12 → 10 rows

`include/nexigen/app/detail/application_impl.hpp` and
`include/nexigen/app/detail/application_supervision.hpp` are merged into
`include/nexigen/app/detail/application_impl_state.hpp`:

- `ApplicationImpl<Policy>` and `ApplicationImplState<Policy>` remain in
  `nexigen::app::detail` with the same opaque state pointer and signatures.
- `ApplicationSupervision` and its `to_string` helper move before
  `ApplicationImplState`; its direct includes join the state header.
- `application_impl_definitions.hpp` drops the old `sigpipe_guard.hpp` include
  and includes `<csignal>`/`<cstring>`;
  `application_instruments_definitions.hpp` drops its direct
  `application_impl.hpp` include; `src/app/settings_bootstrap.cpp` drops the
  old supervision include.

The ten remaining rows are six `app/detail/` support headers
(`application_impl_definitions.hpp`, `application_impl_state.hpp`,
`application_instruments_definitions.hpp`, `telemetry_core_impl.hpp`,
`policies_impl.hpp`, `iceoryx2_policy_impl.hpp`), plus
`metrics/detail/meter_impl.hpp` and the three COM-only
`synchro/detail/sync_{generator,consumer,runner}_impl.hpp` headers: **3 `both`,
7 `com_only`**. Custom-policy include paths and runtime behavior are unchanged.

### D3. Budgets, CMake ownership and fixtures

- `quality/build-budget.tsv`: `public_headers` 567 → **556** and
  `header_ratio` 1.422 → **1.394** (556/399 = 1.3935, ceiling rounded up at
  3 decimals). `json_reach_share` stays 1.8 % (10/556), `json_direct_carriers`
  stays 8, `header_closure_over_50` stays 4 and report-only
  `incremental_p95_ms` stays unchanged.
- `cmake/header-closure-budget.tsv`: removes the two deleted support rows and
  lowers `application_impl_state.hpp` 55 → 53,
  `application_impl_definitions.hpp` 102 → 99 and
  `application_instruments_definitions.hpp` 92 → 76 (measured by
  `check_header_closure.py --report`). No budget is raised.
- `cmake/header-cost-sample.txt` and `quality/header-cost.tsv` drop the two
  deleted support samples (49 → 47 headers).
- Per-module `CMakeLists.txt` file sets drop the deleted/moved headers and
  register `detail/embedded_time_base.hpp` as a private source of `nexigen_app`;
  `tests/quality/fixtures/configure-baseline-{com,nocom}.tsv` are regenerated
  with the canonical configure-baseline mechanism and
  `nexigen_configure_equivalence` passes in both modes.

### D4. Specs and docs

Three MODIFIED requirements (no new requirement or scenario headings):
`app/compile-surface` (six app/detail support headers,
`application_impl_state.hpp` carrying declaration/supervision/state, lowered
closure budgets), `packaging` (ten support rows: 3 `both`, 7 `com_only`; three
in COM-free, ten in COM) and `metrics/metric-provider` (ten documented support
headers). Active docs, GLOSSARY, CHANGELOG and the generated facts regions are
updated; `quality/scenario-map.tsv` keeps 1 046 / 4 360 = 23.99 % (floor 23.92
unchanged).

## Rejected alternatives

- **Lowering or weakening the gates.** Rejected: removing a row without moving
  or reclassifying the header would silence the check rather than shrink the
  surface.
- **Adding a new baseline or exception file.** Rejected: the registries are
  shrink-only and this change adds no baseline, threshold relaxation, coverage
  exclusion or ratchet floor.
- **Moving hot-path headers into `detail/`.** Rejected: `time_base_seqlock`,
  `fixed_text`, `spam_protection`, `thread_slot`, `sync_faults`,
  `id_generator` and the other retained rows are included by public signatures
  or shared hot paths, so moving them would change the public include contract.
- **Adding a definitions-support row for `embedded_time_base.hpp`.** Rejected:
  only `settings_bootstrap.cpp` and the example fixture use it, so moving it to
  `detail/` and compiling it as a private source is simpler and keeps the
  registry shrinking.
- **Adding new requirements or scenarios.** Rejected: the change only modifies
  three existing requirements and preserves all existing scenario headings, so
  requirement/scenario counts and binding floors stay unchanged.

## Consequences

- Public API behavior, wire formats, module ranks and link targets are
  unchanged; no helper changes namespace.
- Factories and consumers include fewer internal headers, lowering the
  installed surface and the three application closure ceilings.
- After archive the tree has 19 modules, 608 headers (556 public + 52 detail),
  249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 527 requirements,
  4 360 scenarios, 76 ADRs and 360 archived changes.
