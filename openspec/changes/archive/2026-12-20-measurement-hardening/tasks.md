# Tasks

Build, measure and run the matrix sequentially with `-j 64`; never run heavy
builds, coverage or measurements concurrently (AGENTS.md). Do not change
enforced budgets/floors, semantic compile flags, the 5 000 ms hard bound, or
add timing gates to fast hooks. Keep protocol changes backward-compatible in
the leading TSV columns.

## 0. Baseline and prototype

- [x] 0.1 Confirm the tree is clean at `3a304cf` with no active changes and
  record the baseline in `docs/adr/0060-measurement-protocol.md`: facts 19
  modules, 620 headers (567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI
  tools, 198 capabilities, 1 523 requirements, 4 342 scenarios, 58 ADRs,
  337 archived changes; build budget `public_headers` 567, `header_ratio`
  1.422, `json_reach_share` 1.8 % (10/567), `json_direct_carriers` 8,
  `header_closure_over_50` 3, report-only `incremental_p95_ms` 1 523.9;
  header-cost sample 41 headers, recorded max median 2 052.3 ms and max p95
  2 095.9 ms, hard bound 5 000 ms. Note the ADR 0059 drift range (+5.8 % to
  +38.3 % on unchanged headers).
- [x] 0.2 Prototype in a scratch copy only (never commit generated trees) the
  warmup + interleaved header measurement and trace how many compiles it adds
  to the release bar (`warmup=1`, `--runs 3` default vs `--runs 5` final
  evidence run). Verify that repeated quiet-host runs with the prototype
  produce a usable per-header `spread_pct` and that the deterministic graph
  gates are untouched. Record the prototype's observed spread range and
  timing cost in ADR 0060 before fixing the default. Do not change
  `DEFAULT_SAMPLE`, compiler flags or `HARD_BOUND_MS`.

## 1. Harden `cmake/measure_header_cost.py`

- [x] 1.1 Keep `choose_entry`, `compile_flags`, `percentile` and
  `--runs` semantics; add `--warmup N` (default `1`) and a `WARMUP = 1`
  module constant. Validate all sampled headers before timing. Perform one
  discarded warmup compile per header using the same compiler, flags and
  stdin source; a failed warmup is the same exit-2 error as a failed measured
  compile.
- [x] 1.2 Replace per-header consecutive loops with interleaved rounds:
  for each round `r = 0 .. runs-1`, iterate the sample headers in rotated order
  (`headers[r % count:] + headers[:r % count]`) and append one measured
  duration per header. Compute per-header median/p95/max over measured rounds
  and `spread_pct = 100 * (max - min) / median` (0.0 when median <= 0),
  formatted to one decimal.
- [x] 1.3 Update output to:
  `# protocol\tmeasure-header-cost-v1\twarmup=<n>\trounds=<runs>` followed by
  `# header\tmedian_ms\tp95_ms\tmax_ms\tcompiler\tflags\tdate\truns\tspread_pct`
  and one 9-column row per header. Preserve the first seven columns exactly in
  name/order/format. Print a summary with the worst-spread header and value.
- [x] 1.4 Add compiler-free `--self-test` (exit 0/1): use pure helpers or an
  injected timing callback to verify rotated round order, warmup count/discard,
  median/p95/max/spread calculations, zero-median spread, protocol/row schema,
  empty/bad sample rejection and compiler-failure mapping. Ensure
  `check_can_client_header_cost.py` still imports and works (API compatibility
  for `choose_entry`, `compile_flags`, `percentile`, `COMPILE_TIMEOUT_S`).

## 2. Update release-bar header-cost verdict and tests

- [x] 2.1 In `cmake/release_bar.py`, update `header_cost_verdict` to parse the
  new 9-column rows, keep `HARD_BOUND_MS = 5000.0` and the existing failure
  semantics (empty rows, malformed/short rows, maximum over bound), and include
  worst spread/header in the PASS detail alongside median and p95. Do not add
  comparison to recorded medians or a spread failure gate.
- [x] 2.2 Update `release_bar.py --self-test` fixtures to 9-column rows; add
  malformed/short-row failure, spread-detail reporting, empty-row and boundary
  cases. Keep release-bar self-test compiler-free.

## 3. Harden `cmake/measure_build_budget.py`

- [x] 3.1 Add `--warmup N` (default 1) and `WARMUP = 1`; keep the fixed five
  sample translation units, `--samples 5` default and command construction.
  Perform one discarded warmup compile per sample TU; then measure `samples`
  interleaved rounds across TUs (rotated order per round), appending each
  `ExecuteCompiler` duration in milliseconds.
- [x] 3.2 Report per-TU sample count, median and `spread_pct` in stdout. Keep
  `incremental_p95_ms` as the report-only aggregate p95 across all measured
  durations and update only that row in `quality/build-budget.tsv` while
  preserving all other rows/comments/order. No new TSV columns or gates in
  `quality/build-budget.tsv`; preserve five-column shape.
- [x] 3.3 Add compiler-free `--self-test` using fixture JSON trace data/fake
  commands: verify `command_for` drops output/dependency/coverage args and adds
  `-ftime-trace -c -o`, warmup discard, rotated interleaving counts, trace
  extraction, percentile/spread, row replacement preserving other rows,
  missing-sample behavior and malformed trace errors. Keep `--help`/CLI
  options documented.

## 4. CTest registration and traceability

- [x] 4.1 Register `nexigen_measure_header_cost_selftest` and
  `nexigen_measure_build_budget_selftest` in `tests/CMakeLists.txt` next to
  `nexigen_release_bar_selftest`, invoking the scripts with `--self-test` and
  `NEXIGEN_COMPLEXITY_PYTHON`; add python3-missing SKIP blocks matching the
  existing pattern. No new compiled target or configure source list.
- [x] 4.2 Update `quality/traceability.tsv` `quality/header-cost` row: add the
  two new CTest names and note the hardened protocol/graph-first decision;
  keep capability binding valid. Verify `check_traceability.py`.

## 5. Collect hardened measurements

- [x] 5.1 Ensure a current Release COM tree exists (`build-release-com` or
  equivalent, no committed build dirs). On a quiet host, run
  `python3 cmake/measure_header_cost.py --build-dir build-release-com --runs 5
  --warmup 1 --output quality/header-cost.tsv` sequentially. Verify the file
  has the protocol comment, 41 rows, 9 columns, all maxima below 5 000 ms,
  record max median/p95/max, worst spread and outlier headers; if spread shows
  host instability, re-run on a quiet host and record both attempts in ADR
  0060. Update the max/41-header facts in overview docs if they cite the old
  numbers.
- [x] 5.2 On a current Clang compile database (for example the configured
  tidy/measurement build; configure only in scratch/untracked tree if absent),
  run `python3 cmake/measure_build_budget.py --build-dir <clang-build>
  --samples 5 --warmup 1` sequentially. Record old 1 523.9 ms, new
  `incremental_p95_ms`, per-TU medians/spreads and the build configuration in
  ADR 0060; update only the report-only row in `quality/build-budget.tsv`.
  Verify every enforced row/ceiling/target/ADR cell is byte-identical to
  before.
- [x] 5.3 Run `python3 cmake/check_build_budget.py --root .` and confirm the
  report-only row changes cleanly while all enforced metrics still pass;
  confirm `quality/header-cost.tsv` changes are measurement-only (no row
  added/removed).

## 6. ADR, spec, docs and close-out

- [x] 6.1 Write `docs/adr/0060-measurement-protocol.md` (Accepted, 2026-12-20)
  with context/baseline, D1–D4 decisions (graph metrics authoritative; timing
  corroborating; 15 % unchanged-control median-drift bound; warmup/interleaved
  protocol; header-cost v1 columns; release-bar behavior; incremental
  measurement), exact measured old/new values and spreads, performance cost of
  the protocol, rejected alternatives and residual risks. Keep the spec delta
  at `openspec/changes/measurement-hardening/specs/quality/header-cost/spec.md`
  consistent with final columns/decision; run
  `openspec validate measurement-hardening --strict`.
- [x] 6.2 Update `docs/agents/quality-gates.md` (build-budget incremental
  protocol and current value; sampled header-cost warmup/interleaved protocol,
  9-column schema, run count, spread reporting, hard bound unchanged, graph
  metrics vs timing decision rule and 15 % control-drift bound),
  `docs/agents/architecture-rules.md` refinement log,
  `docs/architecture.md`/project docs where quality measurement facts appear,
  `quality/traceability.tsv` and `CHANGELOG.md`. If Russian overview articles
  change, run `python3 scripts/regenerate-rus-docs.py` for paired `.doc`.
  Run `check_docs_links.py`, `check_architecture_docs.py --root .`,
  `check_vocabulary.py`, `check_docs_drift`/quality-gates doc checks.
- [x] 6.3 Run final verification sequentially with `-j 64`:
  - targeted self-tests (`measure_header_cost.py --self-test`,
    `measure_build_budget.py --self-test`, `release_bar.py --self-test`,
    `check_build_budget.py --self-test`, `check_can_client_header_cost` if a
    configured build exists) and CTest quality tests;
  - `scripts/run-quality-gates.sh`, `check_traceability.py`,
    `check_architecture_docs.py --root .`, `check_build_budget.py --root .`;
  - canonical coverage tiers sequentially (`scripts/validate.sh --tier
    coverage` and `--tier coverage-com --j 64`) to prove no tooling/CMake
    regression (floors unchanged);
  - full sequential `scripts/run-test-matrix.sh -j 64` (all eight cells PASS,
    zero failures, named skips only) and record results/times in ADR 0060 /
    design and CHANGELOG; never commit generated logs.
- [x] 6.4 Inspect `git diff --name-status` for planned files only (no
  `include/`, `src/`, `tools/`, packaging or budget-ceiling changes); run
  `graphify update .`, `openspec validate measurement-hardening --strict`,
  archive the change, refresh facts with
  `python3 cmake/check_architecture_docs.py --root . --write` and verify a
  second `--write` is clean. Confirm after-archive facts: requirements
  1 523 → 1 524, scenarios 4 342 → 4 345, ADRs 58 → 59, archived changes
  337 → 338; modules 19, headers 620 (567 public + 53 detail), `source_cpp`
  249, CLI tools 20 unchanged. Run `--check-change-facts` on the archived
  change.

## Workflow follow-up

- After this change, the next compile-surface wave can use deterministic graph
  metrics as acceptance evidence and the hardened timing protocol as
  corroboration. Do not start compile-surface wave 4 until task 6.4 facts and
  the protocol self-tests are committed and green.

## Amendment reference

See [amendment.md](amendment.md) for the append-only archived-facts correction recorded after successor archives raised the current tree facts.
