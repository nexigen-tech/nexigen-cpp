# Design

## Context

See `proposal.md` — Why. On clean `HEAD 7fa4b59a` the header-size budget has
two rows (`tracer_provider.hpp` 1 157, `exponential_histogram.hpp` 1 146) and
`# ceiling 2`; both also have closure budget rows (34 and 23). The tree
constrains the split:

- `public_headers` is at its shrink-only ceiling **549**; no new public header
  may be added.
- A public header may not include its own `detail/` (`check_detail_privacy.py`,
  `detail-api-baseline.tsv` ceiling 0). Definitions-support headers follow the
  existing explicit-consumer pattern (`metrics/detail/meter_impl.hpp`,
  `synchro/detail/*_impl.hpp`, `app/detail/application_impl_definitions.hpp`):
  the public header declares, the support header defines, and consumers that
  need the definitions include the support header explicitly.
- `check_header_size.py` scans every `*.hpp` under `include/nexigen/`,
  including `detail/`; any new support header must stay below 1 000 lines.
- `check_definitions_support.py` validates every installed `detail/` exception
  against `cmake/definitions-support.tsv`; packaging smoke and
  `install_surface_test.py` read that registry.
- `instrument_helpers.hpp` is already a public `detail`-namespace helper header
  included by the instrument headers and listed in `cmake/json-free-headers.txt`.

## Goals / Non-Goals

**Goals:**

- Bring `cmake/header-size-budget.tsv` to `# ceiling 0` with no data rows by
  splitting both oversized headers along existing seams.
- Keep every public header, public API, namespace, ABI, hot-path latency,
  allocation behavior, test expectation and gate threshold unchanged.
- Retire the two temporary closure budget rows and keep the deterministic
  header-size gate in place (zero rows is the final state, not a bypass).
- Keep the new tracing support header below 1 000 lines and the existing
  public/detail counts explicit in facts and registries.

**Non-Goals:**

- No behavior, diagnostics, wire-format, target or CMake library-type change;
  no new compiled target; no new public header; no public-surface/closure/JSON
  ceiling change; no test removal or relaxation.
- No further splitting of `logging/producer.hpp` (already 935), `runtime/shard_pool.hpp`
  (868), `logging/async_worker.hpp` (832) or other headers below the threshold.
- No timing or compiler gate; deterministic graph/line metrics remain the
  authority.

## Decisions

### D1. TracerProvider split: declaration surface + installed definitions support

Move the out-of-line cold member definitions currently in
`include/nexigen/tracing/tracer_provider.hpp` lines 806–1134 (constructor,
`initialize`, `emit_started`, `report_transition`, `update_delivery_status`,
`delivery_status`, `bind_diagnostics`, destructor, `get_tracer`,
`deliver_batch`, `answer_flush`, `shutdown_drain`, `consume_loop`,
`publish_sync`, `flush`, `quiesce`, `to_string`) verbatim into a new header
`include/nexigen/tracing/detail/tracer_provider_impl.hpp` in the same
`nexigen::tracing` namespace. Keep the `TracerProvider` class declaration,
all inline hot-path methods (`set_enabled`, `is_enabled`, `set_sampling`,
`sampling`, `dropped`, `ring_size`, `ring_empty`, worker accessors, hot
`finish_span`/`this_thread_slot`/`state` helpers), the private declarations and
the `std::formatter<TracerProvider>` specialization in the public header.

Add `extern template class TracerProvider<1024, 32>;` beside the class
declaration in `tracer_provider.hpp`; `src/tracing/provider.cpp` includes the
new support header and keeps its existing explicit instantiation
`template class TracerProvider<1024, 32>;`. Default-parameter consumers keep
including only `tracer_provider.hpp` and link against that instantiation.
Translation units that instantiate non-default parameters (tracing tests,
compile-surface probes) include the support header explicitly, matching the
`meter_impl.hpp`/`sync_generator_impl.hpp` pattern.

Registration and consumers:

- Add `nexigen/tracing/detail/tracer_provider_impl.hpp\tboth\ttracing\t0090\t...`
  to `cmake/definitions-support.tsv` (11 rows: 4 `both`, 7 `com_only`).
- Add the support header to `src/tracing/CMakeLists.txt` `PRIVATE` sources;
  regenerate both configure-baseline fixtures through
  `NEXIGEN_CONFIGURE_BASELINE` (never hand-edit).
- Update `tests/tracing/tracing_test_support.hpp` and any test that
  instantiates non-default `TracerProvider` parameters to include the support
  header; update `tests/tracing/tracer_provider_test.cpp` source-text checks
  for the moved `worker_.start(...)`/`update_delivery_status(...)` lines to
  read `tracer_provider_impl.hpp` while keeping the null-meter checks reading
  the public header.
- Update `tests/quality/definitions_support_test.py` expected manifest (11
  headers, 4 `both`/7 `com_only`) and the packaging header-list comment.
- Public header target `tracer_provider.hpp` stays in `FILE_SET HEADERS`;
  support header is installed by `cmake/DefinitionsSupport.cmake` and excluded
  from the public self-containment list (`/detail/` filter).

### D2. ExponentialHistogram split: move detail helpers to existing public helper header

Move the `nexigen::metrics::detail` helper block from
`include/nexigen/metrics/exponential_histogram.hpp` (constants
`max_exponential_buckets`/`max_exponential_scale`/`unanchored_index`/
`fallback_window_base`/`boundary_master_bits`/`boundary_master_size`,
`floor_div_pow2`, `boundary_master`, `bucket_lower_edge`,
`exponential_index`, `ExponentialBank`, `ExponentialMerge`, `ExponentialSlot`)
into the existing public `include/nexigen/metrics/instrument_helpers.hpp`
(same `nexigen::metrics::detail` namespace). Add the required standard and
metrics includes there (`<algorithm>`, `<array>`, `<atomic>`, `<bit>`,
`<cmath>`, `<limits>`, `sharded_scalar.hpp`, `seq_lock_bank.hpp`) and remove
includes that become unused in `exponential_histogram.hpp`.

No new header is created. The public `ExponentialHistogram` class,
`record`/`read`/`snapshot`/`generation`/`to_string`/JSON and formatter stay in
`exponential_histogram.hpp`; behavior and inline hot-path contracts are
unchanged. Verify `instrument_helpers.hpp` stays below 1 000 lines and remains
in `cmake/json-free-headers.txt` with no parser reach; `exponential_histogram.hpp`
remains parser-free and closure stays below 50.

### D3. Retire the budget rows

- `cmake/header-size-budget.tsv`: remove both data rows, set `# ceiling 0`.
  `check_header_size.py` accepts zero rows and scans all headers; any future
  header > 1 000 lines fails as unlisted, and no exception exists.
- `cmake/header-closure-budget.tsv`: remove the two rows added by ADR 0089 for
  the oversized headers (44 → 42 budgeted headers). `check_header_closure.py`
  stays unchanged; `header_closure_over_50` stays 2.
- `public_headers` stays 549, `header_ratio` 1.376, JSON-free 241,
  `header_closure_over_50` 2; `headers_total` 603 → 604 and `headers_detail`
  54 → 55 because of the new tracing support header; definitions-support rows
  10 → 11.

### D4. Verification and records

Static gates sequentially: `openspec validate zero-header-size-budget --strict`;
`openspec validate --specs --strict` (198/0); `openspec validate --archived
--strict`; `check_header_size.py --root . --report` (0 rows, 0 violations);
`check_header_closure.py` (42 headers); `check_definitions_support.py`
(11 headers: 4 both, 7 com_only) and `tests/quality/definitions_support_test.py`;
`check_public_surface.py` (549/6); `check_json_free.py` (241);
`check_layering.py`; `check_link_graph.py`; `check_detail_privacy.py`;
`check_module_namespace.py`; `check_build_budget.py`; `check_ratchet.py`;
`check_traceability.py`; `gen_scenario_map.py --root . --check` (1 478 / 4 387
= 33.69 %, 67 gates); `check_architecture_docs.py`; `scripts/run-quality-gates.sh`.
Targeted tracing/metrics tests in COM and COM-free builds, packaging smoke and
install-surface in both COM modes, both coverage tiers sequentially with
`-j 64`, and the sequential eight-cell `scripts/run-test-matrix.sh -j 64`
(never parallel).

Add `docs/adr/0090-header-size-budget-zero.md` (Accepted, 2026-12-22) with the
baseline/after line counts, split seams, support-header contract, rejected
alternatives (new public header, public header including `detail/`, timing
gate, waiving the rows), measurements and verification; update
`docs/adr/README.md`, `docs/agents/quality-gates.md`,
`docs/agents/architecture-rules.md` refinement log, `CHANGELOG.md`, generated
facts and append-only archive amendments. No spec delta (`skip_specs: true`);
expected facts move `headers_total` 603 → 604, `headers_detail` 54 → 55,
`adrs` 88 → 89, `archived_changes` 372 → 373 while requirements 1 534 and
scenarios 4 387 stay unchanged. If ADR 0090 is added before archive, rebase
`expected-facts.tsv` `before` `adrs` 88 → 89 (after stays 89).

## Risks / Trade-offs

- **Definitions-support compile contract** — non-default `TracerProvider`
  instantiations must include `tracer_provider_impl.hpp`. Update every
  in-repo test/probe; verify default-parameter consumers link via the explicit
  instantiation and add/keep a compile-surface check for both include paths.
- **New detail header is scanned by the header-size gate** — keep
  `tracer_provider_impl.hpp` well below 1 000 lines (~330 expected); a future
  growth is caught by the same gate.
- **Definitions-support registry and packaging** — adding an 11th row affects
  `definitions_support_test.py`, packaging smoke, install-surface and
  configure baselines; update all in the same change and run both COM modes.
- **Helper-header compile cost** — moving exponential helpers to
  `instrument_helpers.hpp` slightly widens that header's closure; verify
  `header_closure_over_50` stays 2, JSON-free stays 241 and closure stays below
  50. No timing gate is added.
- **Archive facts/amendments** — new detail header and ADR/archive counts move
  generated facts; refresh twice in closeout and append amendments for
  `headers_total: 604`, `headers_detail: 55`, `adrs: 89`,
  `archived_changes: 373` across predecessor archives.

## Migration / Rollout

No consumer migration for default `TracerProvider<1024, 32>` or
`ExponentialHistogram`; only non-default provider instantiations need the
installed support header, as with other definitions-support modules. Rollback
is a revert of the header split and documentation commit; no runtime binary,
target or test expectation changes.
