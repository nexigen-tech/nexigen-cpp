# ADR 0090: Header-size budget zero — split the two oversized headers

- **Status:** Accepted
- **Date:** 2026-12-22
- **Change:** `zero-header-size-budget`
- **Decision:** Retire the two temporary oversized-header rows recorded by
  ADR 0089 by splitting both headers along existing declaration/definitions
  seams. Move the out-of-line cold members of `TracerProvider` from
  `include/nexigen/tracing/tracer_provider.hpp` (1 157 lines) into a new
  installed COM-free definitions-support header
  `include/nexigen/tracing/detail/tracer_provider_impl.hpp` (361 lines), keep
  the class declaration, inline hot methods and `std::formatter` in the
  public header (823 lines), and register the support header in
  `src/tracing/CMakeLists.txt` (`PRIVATE`) and `cmake/definitions-support.tsv`
  (10 → 11 rows: 4 `both`, 7 `com_only`). Add
  `extern template class TracerProvider<1024, 32>;` beside the class; the
  existing explicit instantiation in `src/tracing/provider.cpp` remains.
  Move the `nexigen::metrics::detail` exponential bucket helpers from
  `include/nexigen/metrics/exponential_histogram.hpp` (1 146 lines) into the
  existing parser-free `include/nexigen/metrics/instrument_helpers.hpp`
  (128 → 632 lines; `exponential_histogram.hpp` 643 lines) and prune the
  includes that become unused. Set `cmake/header-size-budget.tsv` to
  `# ceiling 0` with no data rows (2 → 0), remove the two temporary
  `cmake/header-closure-budget.tsv` rows (44 → 42 budgeted headers), and
  update the existing `metrics/instrument_helpers.hpp` closure row from 18
  to its measured 20 after the helper move. Update in-repo tracing test
  consumers and source-text checks, the definitions-support test manifest
  (11 headers: 4 `both`, 7 `com_only`), the packaging header-list comment,
  both configure-baseline fixtures via `NEXIGEN_CONFIGURE_BASELINE`, and the
  generated facts/archive records. No production behavior, public API, ABI,
  runtime latency, memory, new public header, new compiled target, threshold,
  release-bar gate or floor lowering; no spec delta.
- **Gates:** `openspec validate zero-header-size-budget --strict`,
  `openspec validate --specs --strict` (198/0),
  `openspec validate --archived --strict`,
  `python3 cmake/check_header_size.py --root . --report` (0 rows, 0
  violations, `# ceiling 0`),
  `python3 cmake/check_header_closure.py --root .` (42 budgeted headers,
  closure > 50 stays 2),
  `python3 cmake/check_definitions_support.py --root .` (11 headers: 4 `both`,
  7 `com_only`) and `python3 tests/quality/definitions_support_test.py`,
  `python3 cmake/check_public_surface.py --root .` (549 public, 6 listed),
  `python3 cmake/check_json_free.py --root .` (241),
  `python3 cmake/check_layering.py --root .`,
  `python3 cmake/check_link_graph.py --root .`,
  `python3 cmake/check_detail_privacy.py --root .`,
  `python3 cmake/check_module_namespace.py --root .`,
  `python3 cmake/check_build_budget.py --root .`,
  `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/gen_scenario_map.py --root . --check` (1 478 / 4 387 =
  33.69 %, 67 gates),
  `python3 cmake/check_architecture_docs.py --root .` (plus `--self-test`),
  `scripts/run-quality-gates.sh`, targeted tracing and metrics tests in COM
  and COM-free builds, packaging smoke/install surface in both COM modes,
  `nexigen_configure_equivalence` in both COM modes, both coverage tiers
  sequentially with `-j 64`, the sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`, and archive-fact checks.

## Context

### Baseline

Baseline on clean `HEAD 7fa4b59a` (after `header-size-cost-budget`, ADR 0089):
19 modules, 603 headers (549 public + 54 detail), 249 `src/` `.cpp`, 20 CLI
tools, 198 capabilities, 1 534 requirements, 4 387 scenarios, 88 ADRs and 372
archived changes. `public_headers` was 549, `header_ratio` 1.376, JSON-free
headers 241, closure > 50 was 2, closure budget rows were 44, definitions-support
rows were 10 (3 `both`, 7 `com_only`), the scenario map held 1 478 / 4 387 =
33.69 % and the ratchet held 67 gates.

ADR 0089 recorded the only two headers over the 1 000-line threshold, both
dated `2027-03-31`:

| Header | Baseline lines | After lines | Baseline closure | After closure |
|---|---:|---:|---:|---:|
| `tracing/tracer_provider.hpp` | 1 157 | 823 | 34 | 34 |
| `tracing/detail/tracer_provider_impl.hpp` (new) | — | 361 | — | 35 |
| `metrics/exponential_histogram.hpp` | 1 146 | 643 | 23 | 23 |
| `metrics/instrument_helpers.hpp` (helper target) | 128 | 632 | 18 | 20 |

Both headers have cohesive seams that can be split without changing behavior,
public API, ABI, latency or public header count:

- `tracer_provider.hpp` already has a compiled cold-path unit
  (`src/tracing/provider.cpp`) and an explicit default instantiation; its
  out-of-line cold member definitions can move to an installed
  definitions-support header following the existing `meter_impl.hpp` /
  `sync_generator_impl.hpp` / `application_impl_definitions.hpp` pattern.
- `exponential_histogram.hpp` carries a large `detail` block of bucket-index
  and bank helpers that belongs beside the existing shared instrument helpers
  in `metrics/instrument_helpers.hpp`.

## Decision

### D1. `TracerProvider` split: declaration surface plus installed support

Move the out-of-line cold member definitions from
`include/nexigen/tracing/tracer_provider.hpp` (constructor, `initialize`,
`emit_started`, `report_transition`, `update_delivery_status`,
`delivery_status`, `bind_diagnostics`, destructor, `get_tracer`,
`deliver_batch`, `answer_flush`, `shutdown_drain`, `consume_loop`,
`publish_sync`, `flush`, `quiesce`, `to_string`) verbatim into
`include/nexigen/tracing/detail/tracer_provider_impl.hpp` in namespace
`nexigen::tracing`. The public header keeps the `TracerProvider` class
declaration, all inline hot-path methods (`set_enabled`, `is_enabled`,
`set_sampling`, `sampling`, `dropped`, ring/worker accessors, `finish_span`,
`this_thread_slot`/`state` helpers), private declarations and the
`std::formatter<TracerProvider>` specialization. Add
`extern template class TracerProvider<1024, 32>;` beside the class;
`src/tracing/provider.cpp` includes the support header and keeps
`template class TracerProvider<1024, 32>;`. Default-parameter consumers keep
including only `tracer_provider.hpp` and link against that instantiation;
translation units instantiating non-default parameters include the support
header explicitly.

Registration and consumers:

- Add
  `nexigen/tracing/detail/tracer_provider_impl.hpp\tboth\ttracing\t0090\t...`
  to `cmake/definitions-support.tsv` (10 → 11 rows: 4 `both`, 7 `com_only`).
- Add the support header to `src/tracing/CMakeLists.txt` `PRIVATE` sources;
  regenerate both configure-baseline fixtures through
  `NEXIGEN_CONFIGURE_BASELINE` (never hand-edit).
- Include the support header in `tests/tracing/tracing_test_support.hpp`, the
  tests that include `tracer_provider.hpp` directly, and the installed
  `include/nexigen/app/detail/telemetry_core_impl.hpp` definitions-support
  header that instantiates `TelemetryCore<Policy, 256, 8>` (which owns a
  non-default `TracerProvider<256, 8>`); update
  `tests/tracing/tracer_provider_test.cpp` source-text checks for the moved
  `worker_.start(...)`/`update_delivery_status(...)` lines to read
  `tracer_provider_impl.hpp` while keeping the null-meter checks reading the
  public header.
- Update `tests/quality/definitions_support_test.py` expected manifest and the
  packaging header-list comment; the support header is installed by
  `cmake/DefinitionsSupport.cmake` and excluded from the public
  self-containment list (`/detail/` filter).

### D2. `ExponentialHistogram` split: helper block into existing public helper header

Move the `nexigen::metrics::detail` helper block from
`include/nexigen/metrics/exponential_histogram.hpp` (constants
`max_exponential_buckets`/`max_exponential_scale`/`unanchored_index`/
`fallback_window_base`/`boundary_master_bits`/`boundary_master_size`,
`floor_div_pow2`, `boundary_master`, `bucket_lower_edge`,
`exponential_index`, `ExponentialBank`, `ExponentialMerge`, `ExponentialSlot`,
`merge_view`) into the existing public
`include/nexigen/metrics/instrument_helpers.hpp` in namespace
`nexigen::metrics::detail`. Add the required standard and metrics includes
there (`<algorithm>`, `<array>`, `<atomic>`, `<bit>`, `<cmath>`, `<limits>`,
`sharded_scalar.hpp`, `seq_lock_bank.hpp`) and remove includes that become
unused in `exponential_histogram.hpp`. No new header is created; the public
`ExponentialHistogram` class, `record`/`read`/`snapshot`/`generation`/
`to_string`/JSON and formatter stay in `exponential_histogram.hpp`, behavior
and inline hot-path contracts are unchanged, and `instrument_helpers.hpp`
remains in `cmake/json-free-headers.txt` with no parser reach.

### D3. Retire the temporary budget rows

- `cmake/header-size-budget.tsv`: remove both data rows and set `# ceiling 0`.
  `check_header_size.py` accepts zero rows and scans every header; any future
  header over 1 000 lines fails as unlisted and no exception exists.
- `cmake/header-closure-budget.tsv`: remove the two temporary oversized-header
  rows (44 → 42 budgeted headers). `check_header_closure.py` stays unchanged
  and `header_closure_over_50` stays 2. The existing
  `metrics/instrument_helpers.hpp` row records its measured closure 20 after
  the helper move (was 18 at ADR 0059).
- `public_headers` stays 549, `header_ratio` 1.376, JSON-free 241,
  `header_closure_over_50` 2; `headers_total` 603 → 604 and
  `headers_detail` 54 → 55 from the new tracing support header;
  definitions-support rows 10 → 11.

### D4. Rejected alternatives

- **Add a new public header for the split** — `public_headers` is at its
  shrink-only ceiling 549 and the support body is not public API; an
  installed `detail/` definitions-support header adds no public surface.
- **Have the public header include its own `detail/`** — forbidden by detail
  privacy rule 3.6 (ADR 0051); the support header is included by consumers
  that need the definitions, as with `meter_impl.hpp` and the synchro support
  headers.
- **Leave the two rows as permanent exceptions** — defeats the shrink-only
  budget and the `2027-03-31` deadline; both headers have cohesive seams.
- **Add a timing or compiler gate** — sampled timing remains corroborating
  evidence (ADR 0060); deterministic line counts and graph closures decide.
- **Create a new helper header for the exponential detail block** — would add
  a header for no gain; the existing `instrument_helpers.hpp` is already the
  shared detail-namespace helper header and stays below 1 000 lines.

## Measurements and verification

After implementation (pre-archive):

- `check_header_size.py --root . --report`: **0** budget rows, `# ceiling 0`,
  0 violations; `tracing/tracer_provider.hpp` 823, new
  `tracing/detail/tracer_provider_impl.hpp` 361,
  `metrics/exponential_histogram.hpp` 643, `metrics/instrument_helpers.hpp`
  632.
- `check_header_closure.py --root . --report`: **42** budgeted headers
  (44 → 42), closure > 50 stays **2**; measured closures for the divided
  headers are 34/23 as before and the support header is 35, below 50;
  `check_build_budget.py`: public headers 549, header ratio 1.376, JSON-free
  241, direct carriers 8, closure > 50 2.
- `check_definitions_support.py --root .`: **11** headers: 4 `both`, 7
  `com_only`; `tests/quality/definitions_support_test.py` green.
- Targeted tracing and metrics tests, both COM modes, packaging smoke/install
  surface in both COM modes, `nexigen_configure_equivalence` in both COM
  modes, both coverage tiers sequentially with `-j 64`, the sequential
  eight-cell `scripts/run-test-matrix.sh -j 64`, and all pre-archive static
  gates pass.
- Archive closeout records 19 modules, 604 headers (549 public + 55 detail),
  249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 534 requirements,
  4 387 scenarios, 89 ADRs and 373 archived changes; the scenario map remains
  1 478 / 4 387 = 33.69 % with 67 ratchet gates.

## Consequences

Internal header-organization, definitions-support registry, test-fixture and
documentation/record changes only. Zero runtime behavior, latency, memory,
public API/ABI, public header count, compiled target, threshold, release-bar
gate or floor lowering; no test removed; no spec delta. Future headers over
1 000 lines have no budget rows to hide behind. Generated facts regions, the
Russian overview `.doc`, ADR index and same-commit archive amendments are
refreshed in closeout.
