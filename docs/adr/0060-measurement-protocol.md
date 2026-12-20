# ADR 0060: Measurement protocol — deterministic graph metrics decide, hardened timing corroborates

- **Status:** Accepted
- **Date:** 2026-12-20
- **Change:** `measurement-hardening`
- **Scope:** `cmake/{measure_header_cost.py,measure_build_budget.py,
  release_bar.py}`, `tests/CMakeLists.txt` (self-test registrations only),
  `quality/{header-cost.tsv,build-budget.tsv,traceability.tsv}`,
  `docs/adr/0060-measurement-protocol.md`,
  `docs/agents/{quality-gates,architecture-rules}.md`,
  `docs/{architecture,project-brief,project-overview,project-overview-rus}.md`,
  `CHANGELOG.md`, generated fact regions and the OpenSpec `quality/header-cost`
  spec delta.
- **Gates:** `measure_header_cost.py --self-test`,
  `measure_build_budget.py --self-test`, `release_bar.py --self-test`,
  `check_build_budget.py --self-test`, `check_build_budget.py --root .`,
  `scripts/run-quality-gates.sh`, `check_traceability.py`,
  `check_architecture_docs.py --root .`, targeted quality CTest entries,
  canonical coverage tiers and the full sequential eight-cell test matrix.

## Context

ADR 0059's sampled header-cost run exposed a measurement problem: unchanged
headers drifted by +5.8 % to +38.3 % under shared-host load, while converted
headers moved by −28 % to −43 %; the largest sampled header
(`app/detail/application_impl_definitions.hpp`) showed a 2 052.3 ms median
(+19.7 %) despite becoming parser-free. `cmake/measure_header_cost.py` ran each
header's three runs consecutively with no warmup, and `cmake/measure_build_budget.py`
compiled each of its five sample translation units five times consecutively with
no warmup or per-unit spread. The release bar enforced only the 5 000 ms hard
bound and ignored the recorded medians, while the deterministic include-graph
metrics stayed stable. Timing therefore could neither reliably confirm nor
refute a compile-surface change.

### Baseline

Baseline at clean tracked `HEAD` `3a304cf` (2026-12-20), matching `proposal.md`
and the committed artifacts before this change:

- Facts: 19 modules, 620 headers (567 public + 53 detail), 249 `src/` `.cpp`,
  20 CLI tools, 198 capabilities, 1 523 requirements, 4 342 scenarios, 58 ADRs,
  337 archived changes.
- Build budget: `public_headers` 567, `header_ratio` 1.422 (measured 1.421),
  `json_reach_share` 1.8 % (10 / 567), `json_direct_carriers` 8,
  `header_closure_over_50` 3, report-only `incremental_p95_ms` 1 523.9.
- Header-cost sample: 41 headers; recorded max median 2 052.3 ms and max p95
  2 095.9 ms; hard bound 5 000 ms. The artifact had seven columns
  (`header`, `median_ms`, `p95_ms`, `max_ms`, `compiler`, `flags`, `date`),
  no protocol comment, no warmup, consecutive per-header runs and no spread.
- `release_bar.py --self-test` covered only seven-column header rows;
  `measure_header_cost.py` and `measure_build_budget.py` had no self-tests.
- ADR 0059 drift range on unchanged headers: +5.8 % to +38.3 %.

### Prototype

A scratch copy of the hardened protocol (never committed) was run on a
six-header subset (`core/result.hpp`, `runtime/thread_management.hpp`,
`logging/log_frame.hpp`, `metrics/metric_snapshot.hpp`,
`tracing/span_record.hpp`, `app/detail/application_impl_definitions.hpp`)
against `build-release-com` on 2026-12-20:

- `--warmup 1 --runs 3`, two consecutive quiet-host runs: elapsed 14.3 s and
  14.25 s (6 warmup + 18 measured compiles each). Observed per-header
  `spread_pct` range 0.8 %–13.8 %; worst spread 13.8 %
  (`application_impl_definitions.hpp`) and 13.3 % (`core/result.hpp`).
- `--warmup 1 --runs 5`: elapsed 21.35 s (6 warmup + 30 measured compiles).
  Observed spread range 4.2 %–19.9 %; worst 19.9 %
  (`runtime/thread_management.hpp`).
- Protocol compile cost on the full 41-header sample: the default release-bar
  invocation (`--warmup 1 --runs 3`) is 41 warmup + 123 measured = 164 compiles
  (41 more than the legacy 123); the final `--runs 5` evidence run is
  41 warmup + 205 measured = 246 compiles. The scratch subset's per-compile
  average scales this to tens of seconds for the full sample; the release-bar
  default stays at three measured rounds. The prototype left the deterministic
  graph gates (`check_build_budget.py`, `check_json_free.py`,
  `check_header_closure.py`) untouched, and the spread report was usable for
  detecting noisy runs.

The default remains `WARMUP = 1` and `--runs 3`; the committed evidence run uses
`--runs 5`.

## Decision

### D1. Authority split: graph metrics decide, timing corroborates

- `quality/build-budget.tsv` enforced rows (`public_headers`, `header_ratio`,
  `json_reach_share`, `json_direct_carriers`, `header_closure_over_50`) and the
  JSON-free/closure gates remain the authoritative acceptance criteria for
  compile-surface changes. They are deterministic include-graph measurements and
  are unaffected by host load.
- Sampled `quality/header-cost.tsv` and the report-only `incremental_p95_ms` row
  are corroborating evidence. A timing delta may be quoted in an ADR, but it
  SHALL NOT by itself justify raising, lowering or removing a budget ceiling,
  target, floor, closure or header inclusion.
- Decision rule for any timing claim: before and after measurements must use the
  protocol in D2/D4 in the same session on a quiet host; unchanged control
  headers in the sample must have median drift **≤ 15 %**. If any unchanged
  control exceeds 15 % or the run's `spread_pct` shows an unstable host, the run
  is marked inconclusive and re-run; no budget decision may cite it as proof.
  The 15 % value is a decision-process bound, not a release-bar failure
  threshold and not a code gate.
- No code path in this change turns timing or spread into a hard gate, and the
  release bar continues to compare only against the 5 000 ms hard bound.

### D2. Header-cost protocol v1

`cmake/measure_header_cost.py` keeps its CLI semantics and helpers
(`choose_entry`, `compile_flags`, `percentile`, `COMPILE_TIMEOUT_S`, `--runs`,
`DEFAULT_SAMPLE`, compiler/flag filtering and `HARD_BOUND_MS` in the release
bar) and adds:

- `WARMUP = 1` and `--warmup N` (default 1; `0` recreates the legacy measured
  timing for experiments/self-tests). Every sampled header is validated before
  timing; each header receives `N` discarded warmup compiles with the same
  compiler, semantic flags and stdin source text. A failed warmup raises the
  same exit-2 `MeasureError` diagnostic as a failed measured compile.
- Measured rounds `r = 0 .. runs-1` iterate headers in rotated order
  `headers[r % len(headers):] + headers[:r % len(headers)]`, appending one
  duration per header instead of compiling all runs of one header
  consecutively.
- Per-header `median`, `p95` and `max` use the existing percentile helper;
  `spread_pct = 100 * (max - min) / median` when `median > 0`, else `0.0`,
  formatted to one decimal.
- Output begins with `# protocol	measure-header-cost-v1	warmup=<n>	rounds=<runs>`
  and `# header	median_ms	p95_ms	max_ms	compiler	flags	date	runs	spread_pct`,
  followed by one nine-column row per header. The first seven columns keep
  their names, order and format; `runs` and `spread_pct` are appended. The
  protocol comment is skipped by parsers like any other `#` line.
- The summary reports the sample median/p95/max and the worst-spread header and
  value. `--self-test` is compiler-free and covers rotated order, warmup
  discard/count, median/p95/max/spread formulas, zero-median handling, protocol
  and row schema, empty/malformed sample rejection and compiler-failure
  mapping.

### D3. Release-bar header-cost parsing

`cmake/release_bar.py::header_cost_verdict` parses the nine-column shape:

- Empty rows and malformed/short/non-numeric rows fail with a diagnostic naming
  the row; a run count below one is malformed.
- The only timing failure condition remains a maximum above
  `HARD_BOUND_MS = 5000.0`; the PASS detail reports the sample median, sample
  p95 and the worst `spread_pct` with its header.
- No recorded-median comparison and no spread failure threshold are added.
- `release_bar.py --self-test` uses nine-column fixtures and covers within,
  over, exactly-at-bound, empty, malformed/short, non-numeric, invalid-run and
  worst-spread detail cases without a compiler.

### D4. Incremental build-budget measurement protocol

`cmake/measure_build_budget.py` keeps the fixed five sample translation units,
`--samples 5` default, five-column `quality/build-budget.tsv` shape, command
construction and report-only semantics, and adds:

- `WARMUP = 1` and `--warmup N` (default 1). Each available sample TU receives
  `N` discarded warmup compiles; then `--samples` interleaved rounds iterate the
  available TUs in rotated order and append each `ExecuteCompiler` trace event
  duration in milliseconds. Missing sample TUs still warn and are skipped; no
  samples at all exits 2.
- Per-TU sample count, median and `spread_pct` are printed; the aggregate p95
  over all measured durations replaces only the `incremental_p95_ms` row while
  every other row, comment and row order stays byte-identical. The row stays
  five columns and report-only, with no new gate or ceiling.
- Compiler-free `--self-test` covers `command_for` output/dependency/coverage
  dropping and `-ftime-trace -c -o` injection, warmup discard, rotated
  interleaving counts, trace extraction and malformed/missing trace errors,
  percentile/spread formulas, row replacement/preservation, missing-output
  creation and missing-sample behavior. `--help` documents the options.

### D5. Committed measurements and self-test registration

- `quality/header-cost.tsv` was regenerated on 2026-12-20 with
  `measure_header_cost.py --build-dir build-release-com --runs 5 --warmup 1`
  (GCC 15.2, Release COM, 41 headers, 246 compiles, 130.0 s elapsed). The file
  has the protocol comment, 41 rows, 9 columns, every row `runs=5`, and all
  maxima below 5 000 ms:
  - max median 1 594.0 ms (`app/detail/application_impl_definitions.hpp`),
  - max p95 1 602.7 ms and max max 1 602.7 ms (same header),
  - sample median 478.2 ms, sample p95 842.0 ms,
  - spread range 1.6 %–13.2 %; worst spread 13.2 % on
    `metrics/instrument_helpers.hpp`; next highest 9.8 %
    (`synchro/sync_consumer.hpp`), 8.5 % (`metrics/metric_snapshot.hpp`,
    `metrics/meter.hpp`), 8.0 % (`app/telemetry_core.hpp`),
    7.9 % (`app/application.hpp`).
  - Old committed facts were max median 2 052.3 ms and max p95 2 095.9 ms;
    `quality/header-cost.tsv` still has the same 41 headers in the same order
    (measurement-only change).
- `quality/build-budget.tsv`'s report-only `incremental_p95_ms` was remeasured
  on `build-tidy` (Clang 21.1.8, Debug COM, PCH enabled, `-ftime-trace`,
  `--samples 5 --warmup 1`) and changed only from 1 523.9 to **728.4 ms**
  (old → new; 15 measured durations over 3 available fixed sample TUs, 9.37 s
  elapsed). Per-TU first run: `src/chrono/adjtimex_status.cpp` 5 samples,
  median 669.8 ms, spread 16.2 %; `src/metrics/prometheus_render.cpp` 5
  samples, median 99.7 ms, spread 20.8 %; `src/hub/discovery.cpp` 5 samples,
  median 680.1 ms, spread 15.1 %. Because the spreads exceeded the 15 %
  corroboration bound, a quiet re-run was recorded: p95 731.5 ms, medians
  722.8 / 105.0 / 726.2 ms, spreads 2.4 % / 5.9 % / 2.2 %, 9.75 s elapsed. The
  p95 is stable across both runs (728.4 vs 731.5 ms); the row remains
  report-only. Two fixed sample paths are absent from the current tree/build
  database (`src/exec/execution_dependency.cpp`,
  `src/logging/log_level.cpp`); the script keeps the fixed five-entry sample
  list and reports them as missing on stderr. All enforced budget rows,
  ceilings, targets, dates and ADR cells are byte-identical to baseline.
- CTest registers `nexigen_measure_header_cost_selftest` and
  `nexigen_measure_build_budget_selftest` next to
  `nexigen_release_bar_selftest` in `tests/CMakeLists.txt`, both invoking
  `--self-test` with `NEXIGEN_COMPLEXITY_PYTHON` and a python3-missing SKIP
  block; no compiled target or configure source list is added.

### Performance cost of the protocol

- Release-bar header-cost sampling with defaults (`warmup=1`, `runs=3`) grows
  from 123 to 164 compiles for the 41-header sample (+41 warmup compiles,
  +33 % compiles; the 123 measured compiles are unchanged). The final
  `--runs 5` evidence run is 246 compiles; the scratch prototype measured the
  six-header subset at 14.3 s for `--runs 3` and 21.35 s for `--runs 5`, and the
  full committed run took 130.0 s. The hook path is untouched (sampling is
  release-bar only).
- Incremental build-budget sampling grows by one warmup compile per present
  sample TU: 18 compiles instead of 15 (+20 %) for the three present fixed TUs
  in `build-tidy`, ~9.4–9.8 s total; there is still no hard bound or gate.
- No runtime/API/build-surface change: no files under `include/`, `src/`,
  `tools/` or installed support sets; no module, target, edge, header count,
  `source_cpp`, floor, exclusion, semantic flag or budget ceiling changes.

## Rejected alternatives

- **Keep consecutive per-header runs and add a recorded-median comparison.**
  Consecutive runs let a host-load wave bias one header and not another, so a
  recorded-median check would fail spuriously; comparing recorded medians across
  runners was already intentionally disabled in the release bar.
- **Gate on `spread_pct` or tighten the 5 000 ms bound.** That would turn noisy
  shared-host timing into an enforcement signal and violate the authority
  split. Spread is reported, and the 15 % unchanged-control bound is a
  decision-process rule for whether an ADR may cite timing.
- **Require pinning/CPU isolation/real-time priority for every run.** The
  measurement must work on ordinary developers' shared runners; warmup,
  interleaving and spread make noise visible without requiring privileged host
  configuration.
- **Change the build-budget sample composition or TSV schema.** The
  task/design keeps the fixed five sample TUs and the five-column build-budget
  TSV; adding columns or silently swapping sample paths would change what is
  measured rather than how it is measured.
- **Add a third-party timing/test dependency.** Both new self-tests are pure
  Python with injected callbacks/fixture JSON, registered as ordinary CTest
  quality entries.

## Residual risks and caveats

- Shared-host load can still produce spread above 15 % (the first incremental
  run did, and the prototype's `--runs 5` subset reached 19.9 %). The protocol
  makes such runs visible; it cannot make a loaded host quiet. Inconclusive
  timing is re-run and never cited as budget evidence.
- The release bar's default header-cost run uses `--runs 3`; the committed
  artifact uses `--runs 5` and therefore is stronger evidence than the default
  gate invocation.
- Two of the fixed incremental sample paths are currently absent from the tree
  (`src/exec/execution_dependency.cpp`, `src/logging/log_level.cpp`), so the
  report-only p95 covers three translation units. This change deliberately does
  not alter the sample composition; a future change can update the sample list
  explicitly with its own decision note.
- The 5 000 ms hard bound remains a guard against a severe regression on a
  loaded runner, not a precise performance measurement; a FAIL still means
  re-measure on a quiet machine before relaxing anything.
- `spread_pct` over five rounds is a range-based signal and can be zero for
  tiny timings or miss a mid-run spike; the control-drift bound and re-run rule
  remain the decision safeguards.

## Verification

All checks were run sequentially with `-j 64` (no concurrent heavy builds or
tests) on 2026-12-20; generated logs stay in build directories or temporary
paths and are not committed.

- Targeted self-tests: `measure_header_cost.py --self-test`,
  `measure_build_budget.py --self-test`, `release_bar.py --self-test` and
  `check_build_budget.py --self-test` all exit 0.
  `check_can_client_header_cost.py --build-dir build-release-com` reports median
  959.3 ms (runs 969.6 / 959.3 / 916.1 ms; baseline 1 440 ms, limit 1 800 ms)
  → PASS, confirming the shared helper API still works.
- CTest in `build-release-com`: `ctest -L quality -j 64` passes 47/47 tests
  (24.21 s wall), including `nexigen_release_bar_selftest`,
  `nexigen_measure_header_cost_selftest`,
  `nexigen_measure_build_budget_selftest`, `nexigen_configure_equivalence` and
  `nexigen_install_surface_test`.
- `scripts/run-quality-gates.sh` is green: complexity, naming, result-value,
  safety traceability, ratchet, flake, traceability (198 capabilities bound),
  vocabulary, build budget, definitions-support, layering, architecture docs,
  docs links, detail privacy, link graph, JSON-free, header closure, COM
  dependencies, header prints, public surface, module namespace, viewer
  duplication, RTTI policy, JSON-free cycles, scenario map and JSON field
  vocabulary. Standalone `check_traceability.py --root .`,
  `check_architecture_docs.py --root .`, `check_docs_links.py --root .`,
  `check_vocabulary.py --root .` and `check_build_budget.py --root .` are also
  green (fan-in ≤ 150, 567 public headers, ratio 1.421, JSON reach 1.8 %,
  direct carriers 8, closure >50 3, 394-line root CMakeLists, 1 foundational
  header).
- Canonical coverage tiers run sequentially with `-j 64`:
  - `scripts/validate.sh --tier coverage --j 64`: 50/50 tests passed; total
    **28 072 / 29 065 = 96.6 %** lines, branch **15 871 / 18 680 = 85.0 %**
    (ctest 272.05 s; coverage step 293 s).
  - `NEXIGEN_ICEORYX2_SOURCE_DIR=$PWD/build-release-com/_deps/iceoryx2-src
    scripts/validate.sh --tier coverage-com --j 64`: 156/156 tests passed;
    total **54 055 / 56 761 = 95.2 %** lines, branch **27 448 / 33 765 = 81.3 %**
    (ctest 420.48 s; coverage step 482 s); key modules: `metrics` 96.7 %,
    `tracing` 96.9 %, `app` 95.2 %, `exec` 95.9 %, `com` 97.2 % (branch
    87.4 %), `synchro` 96.0 %, `canopen` 97.0 %, `tools` 94.1 %. No floor or
    exclusion changed.
- Full sequential eight-cell
  `NEXIGEN_ICEORYX2_SOURCE_DIR=$PWD/build-release-com/_deps/iceoryx2-src
  scripts/run-test-matrix.sh -j 64` completed all eight cells PASS with zero
  failures (2026-12-20, revision `3a304cf` plus this change's working tree);
  every cell `configure=PASS`, `build=PASS`, `ctest=PASS`.

| Cell | Tests passed / total | Skipped | CTest s | Wall s |
|---|---:|---:|---:|---:|
| `debug-nocom` | 130 / 132 | 2 (`can_vcan_smoke`, `nexigen_install_surface_test`) | 110.8 | 111 |
| `debug-com` | 238 / 239 | 1 (`can_vcan_smoke`) | 302.3 | 303 |
| `release-nocom` | 130 / 132 | 2 (same) | 100.2 | 101 |
| `release-com` | 238 / 239 | 1 (`can_vcan_smoke`) | 278.4 | 279 |
| `tsan-nocom` | 130 / 132 | 2 (same) | 230.1 | 230 |
| `tsan-com` | 238 / 239 | 1 (`can_vcan_smoke`) | 433.8 | 434 |
| `asan-nocom` | 130 / 132 | 2 (same) | 314.0 | 314 |
| `asan-com` | 238 / 239 | 1 (`can_vcan_smoke`) | 414.3 | 415 |

The only skips are the named pre-existing `can_vcan_smoke` (all cells) and
`nexigen_install_surface_test` (COM-free cells), matching the baseline skip
pattern. The test totals include the two new measurement self-test entries
(130/132 vs 128/130 in COM-free cells; 238/239 vs 236/237 in COM cells).

`graphify update .` refreshed the knowledge graph, `openspec validate
measurement-hardening --strict` passed before archiving, and the change archived
as `openspec/changes/archive/2026-12-20-measurement-hardening` with the
`quality/header-cost` spec delta applied. Facts after archive: requirements
1 523 → 1 524, scenarios 4 342 → 4 345, ADRs 58 → 59, archived changes
337 → 338; modules 19, headers 620 (567 public + 53 detail), `source_cpp` 249
and CLI tools 20 unchanged. `check_architecture_docs.py --root . --write`
updated the five generated fact regions and a second `--write` updated 0
documents; `--check-change-facts` on the archived change reports
`change-facts: ok (archived; after matches)` and `check_architecture_docs.py
--root .` is green.
