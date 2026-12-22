# Proposal

## Why

`header-size-cost-budget` (ADR 0089) made rule 7.2 mechanical and recorded a
shrink-only baseline of two headers over the 1 000-line threshold:

- `include/nexigen/tracing/tracer_provider.hpp` — **1 157 lines**;
- `include/nexigen/metrics/exponential_histogram.hpp` — **1 146 lines**.

The baseline is dated `2027-03-31`; keeping two exceptions indefinitely defeats
the purpose of the budget. Both headers have cohesive seams that can be split
without changing behavior, public API, ABI, latency or public header count:

- `tracer_provider.hpp` already has a compiled cold-path unit
  (`src/tracing/provider.cpp`) and an explicit default instantiation; its
  out-of-line cold member definitions can move to an installed
  definitions-support header following the existing `meter_impl.hpp` /
  `sync_generator_impl.hpp` / `application_impl_definitions.hpp` pattern;
- `exponential_histogram.hpp` carries a large `detail` block of bucket-index
  and bank helpers that belongs beside the existing shared instrument helpers
  in `metrics/instrument_helpers.hpp`.

Retiring both rows lowers `cmake/header-size-budget.tsv` from `# ceiling 2` to
`# ceiling 0` and removes the two temporary closure budget rows, with no gate
weakening and no new public header.

Baseline on clean `HEAD 7fa4b59a` (after `header-size-cost-budget`, ADR 0089):
19 modules, 603 headers (549 public + 54 detail), 249 `src/` `.cpp`, 20 CLI
tools, 198 capabilities, 1 534 requirements, 4 387 scenarios, 88 ADRs,
372 archived changes; `public_headers` 549, `header_ratio` 1.376, JSON-free
241, closure > 50 = 2, closure budget 44 headers, definitions-support 10 rows,
`header-size-budget.tsv` 2 rows; scenario map 1 478 / 4 387 = 33.69 %, 67
ratchet gates.

## What Changes

- **Split `tracing/tracer_provider.hpp`.** Move the out-of-line cold member
  definitions (constructor, `initialize`, diagnostics helpers, destructor,
  `get_tracer`, `deliver_batch`, `answer_flush`, `shutdown_drain`,
  `consume_loop`, `publish_sync`, `flush`, `quiesce`, `to_string`) into a new
  installed definitions-support header
  `include/nexigen/tracing/detail/tracer_provider_impl.hpp` (`both` COM mode,
  ADR 0090). Keep the `TracerProvider` class declaration, hot inline methods
  and `std::formatter` in the public header; add
  `extern template class TracerProvider<1024, 32>;` beside the existing
  explicit instantiation in `src/tracing/provider.cpp`. Update in-repo
  consumers/tests that instantiate non-default parameters or inspect moved
  source text to include/read the support header. Add the support header to
  `src/tracing/CMakeLists.txt` PRIVATE sources, the definitions-support
  registry (10 → 11 rows), the packaging/self-containment expectations and the
  configure baseline fixtures (via `NEXIGEN_CONFIGURE_BASELINE`, never
  hand-edited).
- **Split `metrics/exponential_histogram.hpp`.** Move its `detail` helper
  block (constants, `floor_div_pow2`, boundary master, `bucket_lower_edge`,
  `exponential_index`, `ExponentialBank`, `ExponentialMerge`, slot helpers)
  into the existing public `include/nexigen/metrics/instrument_helpers.hpp`
  in namespace `nexigen::metrics::detail`, and prune includes that become
  unused in `exponential_histogram.hpp`. No new header; the public
  `ExponentialHistogram` class, read/snapshot/reset/record behavior,
  `to_string` and formatter stay unchanged; `instrument_helpers.hpp` remains
  parser-free.
- **Retire the temporary budget rows.** Set `cmake/header-size-budget.tsv` to
  `# ceiling 0` with no data rows, and remove the two temporary rows from
  `cmake/header-closure-budget.tsv` (44 → 42 budgeted headers). The
  `check_header_size.py` gate and its threshold stay unchanged; zero rows is
  the final state, not an exemption.
- **Docs and record.** Add ADR **0090** (`Accepted`, 2026-12-22), update
  `docs/adr/README.md`, `docs/agents/quality-gates.md`,
  `docs/agents/architecture-rules.md` refinement log, `CHANGELOG.md`,
  generated facts and append-only archive amendments. No spec delta
  (`skip_specs: true`): requirements 1 534 and scenarios 4 387 stay unchanged.
- **No production behavior, API, ABI, runtime, threshold or gate-lowering
  change:** no `src/` runtime logic, `tools/`, examples or benchmarks edit; no
  new public header (`public_headers` stays 549); no new compiled target; no
  test removed; no ratchet/coverage/scenario-map change.

## Capabilities

No capability specification changes; this is an internal header-organization
refactor with unchanged observable behavior. The `quality/header-cost`
requirement added by ADR 0089 remains satisfied at `# ceiling 0`.

## Impact

- **Performance, latency, memory:** zero runtime effect (0 ns, 0 bytes); the
  same inline hot-path code remains in the same public headers; cold-path
  definitions remain in the same explicit-instantiation unit.
- **Headers/tests:** new installed detail header
  `tracing/detail/tracer_provider_impl.hpp` (`headers_total` 603 → **604**,
  detail 54 → **55**, public 549 unchanged); `metrics/instrument_helpers.hpp`
  grows but stays below 1 000 lines; `tracer_provider.hpp` ~830 lines,
  `exponential_histogram.hpp` ~650 lines, `instrument_helpers.hpp` ~620 lines;
  `src/tracing/CMakeLists.txt`, `cmake/definitions-support.tsv`,
  `tests/tracing/*`, `tests/quality/definitions_support_test.py`,
  `tests/packaging/public_headers/CMakeLists.txt` comment and configure
  baseline fixtures update.
- **Specs/docs/records:** no spec delta; ADR 0090 + `docs/adr/README.md`;
  `docs/agents/quality-gates.md`; `docs/agents/architecture-rules.md`
  refinement log; `CHANGELOG.md`; generated facts regions and Russian overview
  `.doc`; append-only `amendment.md` entries for changed facts.
- **Gates:** `openspec validate zero-header-size-budget --strict`;
  `openspec validate --specs --strict` (198/0);
  `python3 cmake/check_header_size.py --root . --report` (0 rows, 0
  violations); `check_header_closure.py` (42 headers);
  `check_definitions_support.py` (11 headers: 4 both, 7 com_only);
  `check_public_surface.py` (549 public, 6 listed);
  `check_json_free.py` (241); `check_layering.py`; `check_link_graph.py`;
  `check_detail_privacy.py`; `check_module_namespace.py`;
  `check_build_budget.py`; `check_ratchet.py`; `check_traceability.py`;
  `gen_scenario_map.py --root . --check` (1 478 / 4 387 = 33.69 %, 67 gates);
  `scripts/run-quality-gates.sh`; targeted tracing/metrics tests in COM and
  COM-free builds; packaging smoke/install surface in both COM modes; canonical
  sequential eight-cell `scripts/run-test-matrix.sh -j 64` and both coverage
  tiers with `-j 64` (never parallel).
- **Expected facts after archive:** modules 19; headers **603 → 604** (549
  public + **54 → 55** detail); `source_cpp` 249; CLI tools 20; capabilities
  198; requirements 1 534 unchanged; scenarios 4 387 unchanged; ADRs **88 →
  89**; archived changes **372 → 373**.
