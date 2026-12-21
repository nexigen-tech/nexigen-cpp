# Proposal

## Why

Two shrink-only registries still carry accepted debt:

- `cmake/public-surface.tsv` has **28** rows: public-path headers that the
  public-surface gate cannot treat as signature-backed or public-namespace API;
- `cmake/definitions-support.tsv` has **12** rows (3 `both`, 9 `com_only`):
  installed `detail/` headers and allowed cross-module `detail/` includes.

Most public-surface rows are small helpers or headers that only looked like
`detail` headers because a nested `namespace detail` block lived in the same
file, or tiny writer/clock/helper headers with a single public consumer. Most
app definitions-support headers can be consolidated: `application_impl.hpp`
declares `ApplicationImpl<Policy>` only over an opaque state pointer and
`application_supervision.hpp` is already a declaration surface over compiled
pimpl; both can live inside `application_impl_state.hpp` without changing
public API or behavior. This change shrinks both registries, lowers the
installed public-header and header-ratio ceilings, and leaves the remaining
rows explicit.

Baseline: the current tree while `layering-review-rules-gate` is active has 19
modules, 620 headers (567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools,
198 capabilities, 1 526 requirements, 4 356 scenarios, 75 ADRs (ADR 0076 is
already created by that change), 358 archived changes.
`layering-review-rules-gate` is expected to archive first (facts then become
75 ADRs, 359 archived changes, 1 527 requirements, 4 360 scenarios); task 0.1
rebases `expected-facts.tsv` before values to that post-archive baseline and
reserves ADR **0077** for this change. Current gates report
`public-surface: ok (567 public header(s), 28 listed)` and
`definitions-support: ok (12 headers: 3 both, 9 com_only)`;
`check_layering`/`check_link_graph`/`check_detail_privacy` have zero baseline
rows.

## What Changes

- **Shrink `cmake/public-surface.tsv` 28 → 13 rows (−15)** by removing 11
  public headers (556 public headers total, hitting the existing
  `quality/public-surface` reviewed target of at most 556) and making four
  public headers genuinely public-namespace-classified:
  - **Demote/move (3):** `app/bootstrap_diagnostics.hpp` moves to
    `src/app/bootstrap_diagnostics.hpp` (only `src/app/telemetry_core.cpp`
    uses it); `app/embedded_time_base.hpp` moves to
    `include/nexigen/app/detail/embedded_time_base.hpp` (only
    `settings_bootstrap.cpp` and the in-tree example fixture use it);
    `app/sigpipe_guard.hpp` merges into
    `include/nexigen/app/detail/application_impl_definitions.hpp`.
  - **Merge small detail helpers into existing owners (5):**
    `logging/json_writer.hpp` and `logging/rotation.hpp` merge into
    `logging/file_sink.hpp`; `logging/log_service_shape.hpp` merges into
    `logging/iceoryx2_logger.hpp`; `metrics/json_writer.hpp` merges into
    `metrics/json_file_metric_sink.hpp` (using `core::FixedWriter` directly
    and a class-local scratch constant); `metrics/change_detection.hpp` merges
    into `metrics/thread_slot.hpp`.
  - **Merge into existing detail headers (3):** `tracing/fnv1a_64.hpp` and the
    `json_scratch_capacity` constant of `tracing/json_writer.hpp` merge into
    `tracing/span_record.hpp` (consumers include `core/fixed_writer.hpp`
    directly); `synchro/sync_clock.hpp` merges into `synchro/sync_faults.hpp`.
  - **Remove nested `namespace detail` misclassification (4):**
    `core/integrity/crc32c.hpp`, `core/integrity/crc64.hpp` (CRC tables move
    into private `static constexpr` class members),
    `core/integrity/digest_compare.hpp` (`fold_hex` becomes a local lambda)
    and `com/e2e/e2e_codec.hpp` (CRC tables move into `Crc32P4`/`Crc16`
    private members; header offset computed inline) become public-namespace
    headers accepted without a row. No public names, signatures or wire
    behavior change.
- **Shrink `cmake/definitions-support.tsv` 12 → 10 rows (3 `both`, 7
  `com_only`)** by merging `app/detail/application_impl.hpp` and
  `app/detail/application_supervision.hpp` into
  `app/detail/application_impl_state.hpp`; the six remaining `app/detail/`
  support headers are `application_impl_definitions.hpp`,
  `application_impl_state.hpp`, `application_instruments_definitions.hpp`,
  `telemetry_core_impl.hpp`, `policies_impl.hpp` and
  `iceoryx2_policy_impl.hpp`. `ApplicationImpl<Policy>`,
  `ApplicationImplState<Policy>` and `ApplicationSupervision` remain in
  `nexigen::app::detail`; custom-policy include paths and runtime behavior
  stay unchanged.
- **Lower budgets and update closure rows:**
  `quality/build-budget.tsv` `public_headers` 567 → **556** and
  `header_ratio` 1.422 → **1.394** (shrink-only); `json_reach_share` stays
  1.8 % (10/556 = 1.8 %), `json_direct_carriers` stays 8,
  `header_closure_over_50` stays 4. `cmake/header-closure-budget.tsv` removes
  the two deleted support rows and lowers the affected measured rows
  (`application_impl_state.hpp` 55 → 53,
  `application_impl_definitions.hpp` 102 → 99,
  `application_instruments_definitions.hpp` 92 → 77).
  `cmake/header-cost-sample.txt` and `quality/header-cost.tsv` drop the two
  deleted support samples (49 → 47 headers). No threshold, coverage exclusion
  or ratchet floor is lowered; no baseline/exception file is added.
- **Update CMake ownership and tests:** remove deleted/moved headers from the
  per-module `FILE_SET HEADERS` (app, logging, logging_com, metrics, tracing,
  synchro), register the moved `app/detail/embedded_time_base.hpp` as a
  private source of `nexigen_app`, regenerate both configure-baseline fixtures,
  update `tests/quality/definitions_support_test.py` (10 headers, 3 `both`,
  7 `com_only`), `tests/packaging/public_headers/CMakeLists.txt` comment,
  include paths in sources/tests/tools/examples, and regenerate
  `quality/scenario-map.tsv` line numbers (scenario count/share unchanged).
- **Update specs, ADR and active docs:** add `MODIFIED Requirements` deltas for
  `app/compile-surface` (six app/detail support headers; `application_impl_state.hpp`
  carries the declaration/supervision/state; closure budgets),
  `packaging` (ten definitions-support rows: 3 `both`, 7 `com_only`) and
  `metrics/metric-provider` (ten documented support headers). Add
  `docs/adr/0077-public-surface-and-definitions-shrink.md`; update
  `docs/agents/architecture-rules.md` (rule 3.6 count, rule 7.2 names,
  refinement log), `docs/agents/quality-gates.md` (counts, closure rows,
  header-cost sample 47), `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview*.md` module header counts and generated facts,
  `GLOSSARY.md`/`GLOSSARY_RUS.md`, active implementation-fragment docs and
  `CHANGELOG.md`. No new requirements or scenarios are added (MODIFIED only),
  so requirement/scenario counts and scenario-binding floors stay unchanged.

## Capabilities

### Modified Capabilities

- **`app/compile-surface`** — modifies three existing requirements to name the
  consolidated `application_impl_state.hpp` support header, six app/detail
  definitions-support headers, and lowered closure/public-header budgets.
- **`packaging`** — modifies the installable-tree requirement and one scenario
  from twelve to ten definitions-support rows (3 `both`, 7 `com_only`).
- **`metrics/metric-provider`** — modifies the support-header scenario to say
  ten documented support headers instead of the stale nine.

## Impact

- **Production headers/sources:** 11 public headers leave the public set (9
  deleted/merged into existing owners, `bootstrap_diagnostics.hpp` moved to
  `src/app/`, `embedded_time_base.hpp` moved to `app/detail/`), 2
  `app/detail/` support headers deleted and merged into
  `application_impl_state.hpp`, and the 4 `detail`-namespace blocks removed
  from `crc32c.hpp`, `crc64.hpp`, `digest_compare.hpp`, `e2e_codec.hpp`.
  Public API behavior, wire formats, module ranks and link targets are
  unchanged; no helper changes its namespace.
- **Tooling/CMake/tests:** per-module `CMakeLists.txt` file sets, private
  sources, both configure-baseline fixtures, `tests/quality/definitions_support_test.py`,
  test/tool/example include paths, `tests/packaging/public_headers/CMakeLists.txt`
  comment, `quality/scenario-map.tsv` line numbers, `cmake/definitions-support.tsv`,
  `cmake/public-surface.tsv`, `cmake/header-closure-budget.tsv`,
  `cmake/header-cost-sample.txt`, `quality/header-cost.tsv`,
  `quality/build-budget.tsv`.
- **Specs/docs:** `openspec/specs/app/compile-surface/spec.md`,
  `openspec/specs/packaging/spec.md`,
  `openspec/specs/metrics/metric-provider/spec.md` (via change delta),
  `docs/adr/0077-public-surface-and-definitions-shrink.md`,
  `docs/agents/architecture-rules.md`, `docs/agents/quality-gates.md`,
  `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md`,
  `GLOSSARY.md`, `GLOSSARY_RUS.md`, `docs/observability-embedding.md`,
  `docs/telemetry-core-implementation-fragments.md`,
  `docs/metrics-implementation-fragments.md`,
  `docs/metrics-deep-dive-implementation-fragments.md`, `CHANGELOG.md`, and
  generated facts regions (`--write` twice).
- **Gates:** `openspec validate public-surface-and-definitions-shrink --strict`;
  `python3 cmake/check_public_surface.py --root .` (expect
  `ok (556 public header(s), 13 listed)`);
  `python3 cmake/check_definitions_support.py --root .` (expect
  `ok (10 headers: 3 both, 7 com_only)`);
  `python3 cmake/check_header_closure.py --root .`;
  `python3 cmake/check_build_budget.py --root .`;
  `python3 cmake/check_link_graph.py --root .`;
  `python3 cmake/check_detail_privacy.py --root .`;
  `python3 cmake/check_layering.py --root .`;
  `python3 cmake/check_architecture_docs.py --root . --write` twice;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/check_ratchet.py --root .`;
  `python3 tests/quality/definitions_support_test.py`;
  `python3 tests/quality/install_surface_test.py` (COM install);
  `tests/packaging/smoke_test.sh`; `scripts/run-quality-gates.sh`;
  canonical coverage tiers and full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`.
- **Expected facts after archive (after `layering-review-rules-gate` archives
  first: 75 ADRs / 359 archived changes, 1 527 requirements, 4 360 scenarios):**
  modules 19; `headers_total` 620 → **608**; `headers_public` 567 → **556**;
  `headers_detail` 53 → **52**; `source_cpp` 249; `cli_tools` 20;
  `capabilities` 198; requirements 1 527; scenarios 4 360; ADRs 75 → **76**;
  archived changes 359 → **360**.
