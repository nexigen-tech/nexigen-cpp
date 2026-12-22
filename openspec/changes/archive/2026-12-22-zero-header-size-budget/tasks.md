# Tasks

Header-organization, definitions-support, documentation and record changes
only: no production runtime logic, public API/ABI, new public header, CMake
target/library-type, test removal/relaxation, threshold/floor lowering,
coverage or scenario-map change. Heavy builds/tests/coverage/matrix must run
sequentially with `-j 64`; never run heavy jobs concurrently (AGENTS.md).

## 0. Baseline

- [x] 0.1 Confirm clean baseline at `HEAD 7fa4b59a` (after
  `header-size-cost-budget`, ADR 0089): 19 modules, 603 headers (549 public +
  54 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 534
  requirements, 4 387 scenarios, 88 ADRs, 372 archived changes; no other active
  changes; `tracer_provider.hpp` 1 157 lines, `exponential_histogram.hpp`
  1 146 lines; `header-size-budget.tsv` 2 rows/`# ceiling 2`, closure budget
  44 rows, definitions-support 10 rows, public headers 549, `header_ratio`
  1.376, JSON-free 241, closure > 50 = 2, scenario map 1 478 / 4 387 = 33.69 %
  and 67 ratchet gates; `scripts/run-quality-gates.sh` green.
- [x] 0.2 Confirm `python3 cmake/check_architecture_docs.py --root .
  --show-facts` matches `expected-facts.tsv` `before` values and
  `--check-change-facts openspec/changes/zero-header-size-budget` passes.
  Record exact line counts and closures for the split plan in ADR 0090.

## 1. Split `tracing/tracer_provider.hpp`

- [x] 1.1 Create `include/nexigen/tracing/detail/tracer_provider_impl.hpp`
  (`nexigen::tracing` namespace) and move the out-of-line cold member
  definitions from `include/nexigen/tracing/tracer_provider.hpp` lines 806–1134
  verbatim: constructor, `initialize`, `emit_started`, `report_transition`,
  `update_delivery_status`, `delivery_status`, `bind_diagnostics`, destructor,
  `get_tracer`, `deliver_batch`, `answer_flush`, `shutdown_drain`,
  `consume_loop`, `publish_sync`, `flush`, `quiesce`, `to_string`. Keep class
  declaration, hot inline methods and `std::formatter` in the public header.
- [x] 1.2 Add `extern template class TracerProvider<1024, 32>;` to the public
  header, include `tracer_provider_impl.hpp` in `src/tracing/provider.cpp`
  (which keeps the explicit instantiation), and add the support header to
  `src/tracing/CMakeLists.txt` PRIVATE sources. Add the row
  `nexigen/tracing/detail/tracer_provider_impl.hpp\tboth\ttracing\t0090\t...`
  to `cmake/definitions-support.tsv` (11 rows: 4 both, 7 com_only).
- [x] 1.3 Update in-repo consumers/tests per design D1: include
  `tracing/detail/tracer_provider_impl.hpp` where non-default
  `TracerProvider<SC, MT>` is instantiated (`tests/tracing/tracing_test_support.hpp`
  and affected tracing tests), update `tests/tracing/tracer_provider_test.cpp`
  source-text checks for the moved `worker_.start(...)` and
  `update_delivery_status(...)` lines to read the support header while keeping
  null-meter checks on the public header, and update
  `tests/quality/definitions_support_test.py` expected manifest (11 headers,
  4 `both`/7 `com_only`) and packaging header-list comment. Prune unused
  includes from `tracer_provider.hpp`; verify line count < 1 000 (~830).

## 2. Split `metrics/exponential_histogram.hpp`

- [x] 2.1 Move the `nexigen::metrics::detail` helper block from
  `include/nexigen/metrics/exponential_histogram.hpp` (constants,
  `floor_div_pow2`, `boundary_master`, `bucket_lower_edge`,
  `exponential_index`, `ExponentialBank`, `ExponentialMerge`, `ExponentialSlot`)
  into `include/nexigen/metrics/instrument_helpers.hpp` in the same namespace;
  add required standard/metrics includes there and prune includes that become
  unused in `exponential_histogram.hpp` per design D2.
- [x] 2.2 Verify `exponential_histogram.hpp` < 1 000 lines (~650),
  `instrument_helpers.hpp` < 1 000 lines (~620), no behavior/API changes,
  `instrument_helpers.hpp` remains in `cmake/json-free-headers.txt` and stays
  parser-free; `check_json_free.py` remains 241 and `header_closure_over_50`
  stays 2.

## 3. Retire budget rows and update records

- [x] 3.1 Set `cmake/header-size-budget.tsv` to header plus `# ceiling 0` with
  no data rows; remove the two `tracing/tracer_provider.hpp` and
  `metrics/exponential_histogram.hpp` rows from
  `cmake/header-closure-budget.tsv` (44 → 42 budgeted headers). Do not change
  `cmake/check_header_size.py` threshold or gate semantics; verify
  `check_header_size.py --root . --report` passes with 0 rows and
  `check_header_closure.py --root .` passes with 42 headers.
- [x] 3.2 Regenerate both configure baseline fixtures via
  `NEXIGEN_CONFIGURE_BASELINE` after adding the support header to
  `src/tracing/CMakeLists.txt` (never hand-edit); verify
  `nexigen_configure_equivalence` in both COM modes.
- [x] 3.3 Add `docs/adr/0090-header-size-budget-zero.md` (Accepted,
  2026-12-22) with baseline/after line counts, split seams, support-header
  contract, rejected alternatives and verification; update
  `docs/adr/README.md`, `docs/agents/quality-gates.md` (11 definitions-support
  rows, 42 closure rows, header-size budget `# ceiling 0`, 604 headers / 55
  detail), `docs/agents/architecture-rules.md` refinement log and rule 3.6/7.2
  references, `CHANGELOG.md`, and active current-fact docs. If ADR 0090 is
  added before archive, rebase `expected-facts.tsv` `before` `adrs` 88 → 89
  (after stays 89).

## 4. Verification, full matrix and archive

- [x] 4.1 Run pre-archive static checks sequentially:
  `openspec validate zero-header-size-budget --strict`;
  `openspec validate --specs --strict` (198/0);
  `openspec validate --archived --strict`;
  `python3 cmake/check_header_size.py --root . --report` (0 rows);
  `python3 cmake/check_header_closure.py --root .` (42 headers);
  `python3 cmake/check_definitions_support.py --root .` (11 headers) and
  `python3 tests/quality/definitions_support_test.py`;
  `python3 cmake/check_public_surface.py --root .` (549/6);
  `python3 cmake/check_json_free.py --root .` (241);
  `python3 cmake/check_layering.py --root .`;
  `python3 cmake/check_link_graph.py --root .`;
  `python3 cmake/check_detail_privacy.py --root .`;
  `python3 cmake/check_module_namespace.py --root .`;
  `python3 cmake/check_build_budget.py --root .`;
  `python3 cmake/check_ratchet.py --root .`;
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/gen_scenario_map.py --root . --check` (1 478 / 4 387 = 33.69 %,
  67 gates);
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `scripts/run-quality-gates.sh`.
- [x] 4.2 Run targeted tracing and metrics tests in COM and COM-free builds
  (including non-default `TracerProvider` tests and compile-surface probes),
  packaging smoke/install surface in both COM modes, `nexigen_configure_equivalence`,
  then both canonical coverage tiers sequentially with `-j 64` and the
  sequential eight-cell `scripts/run-test-matrix.sh -j 64`; all cells PASS,
  zero failures, existing named skips only; do not commit generated logs.
- [x] 4.3 Archive closeout: run `graphify update .`; archive the change;
  refresh generated facts regions with
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean); verify facts: 19 modules, 604 headers (549 public + 55 detail),
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 534,
  scenarios 4 387, ADRs 88 → 89, archived changes 372 → 373; regenerate
  `docs/project-overview-rus.doc`; verify `docs/adr/README.md` lists all 89
  ADRs and `openspec list` is empty.
- [x] 4.4 Run `--check-change-facts` on the new archive and every predecessor
  archive carrying `expected-facts.tsv`; append same-commit `amendment.md`
  entries for changed actual facts (`headers_total: 604`, `headers_detail: 55`,
  `adrs: 89`, `archived_changes: 373`, plus any earlier corrections still
  required) with exact `amendment.md` references where missing; re-verify.
  Run final `openspec validate --specs --strict` (198/0),
  `openspec validate --archived --strict`, `scripts/run-quality-gates.sh`, and
  confirm clean `git status` after commit (or report uncommitted if no commit
  was requested).
