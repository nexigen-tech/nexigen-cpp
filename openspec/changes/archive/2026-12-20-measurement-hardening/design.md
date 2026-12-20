# Design

## Context

See `proposal.md` for the baseline and the evidence from ADR 0059. The
existing tools measure the right thing but not in a repeatable order:

- `cmake/measure_header_cost.py` currently takes one compilation database
  entry (`choose_entry`), extracts semantic flags (`compile_flags`), then
  compiles each sampled header `--runs` times consecutively. It records only
  median/p95/max. A long host-load wave during the sample biases early and
  late headers differently, and there is no within-sample spread signal.
- `cmake/measure_build_budget.py` compiles five fixed translation units
  `--samples` times per unit, also consecutively, with no warmup and no
  per-unit noise report. It writes the report-only `incremental_p95_ms` row.
- `cmake/release_bar.py` enforces the `header-cost` hard bound and reports
  sample median/p95, but reads only the first seven columns. It intentionally
  does not compare against recorded medians because runners differ.
- The deterministic graph gates (`check_build_budget.py`, `json-free`,
  header closure) are unaffected by load and remain the right primary signals;
  the measurement change must make timing fit for corroborating decisions,
  not turn noisy timing into a new gate.

## Goals / Non-Goals

**Goals:**

- Make standalone header-cost sampling resistant to temporal host drift:
  discard warmup, interleave headers across rounds, record run count and
  spread, report worst spread.
- Make the report-only incremental compile measurement use the same discipline
  (warmup, interleaved sample TUs, per-TU spread) and refresh its stale row.
- Define, in an ADR and spec, that graph metrics are authoritative and timing
  is corroborating; timing with control drift above 15 % is inconclusive and
  cannot justify a budget/floor/ADR decision.
- Add compiler-free self-tests for both measurement scripts and update the
  release-bar self-test; keep all CTest registrations as tests without new
  compiled targets.
- Remeasure committed `quality/header-cost.tsv` and
  `quality/build-budget.tsv::incremental_p95_ms` honestly; do not lower or
  raise any enforced budget row.

**Non-Goals:**

- Do not change what is measured semantically: no optimizer/LTO/codegen flags,
  no `-fsyntax-only` change, no sample composition change (41 headers), no
  hard-bound change (5 000 ms).
- Do not add timing gates, recorded-baseline comparisons or new thresholds to
  pre-commit/release gates; do not make builds slower in hooks.
- Do not change `check_can_client_header_cost.py`'s baseline semantics or
  other latency gates.
- Do not edit `include/`, `src/`, `tools/`, packaging, public headers,
  coverage floors, build budgets or compile-surface budgets.
- Do not use the new measurements to retroactively revise ADR 0058/0059; record
  the protocol and newly measured facts in ADR 0060.

## Decisions

### D1. Authority split: graph metrics decided, timing corroborates

- `quality/build-budget.tsv` enforced rows (`public_headers`, `header_ratio`,
  `json_reach_share`, `json_direct_carriers`, `header_closure_over_50`) and
  JSON-free/closure gates remain the authoritative acceptance criteria for
  compile-surface changes. They are deterministic and need no compiler timing.
- Sampled `quality/header-cost.tsv` and report-only `incremental_p95_ms` are
  corroborating evidence. A timing delta may be quoted in an ADR, but SHALL NOT
  by itself justify raising/lowering a budget, floor, closure or target.
- Decision rule for a timing claim: before/after must be measured with the
  protocol in the same session/quiet host; unchanged control headers in the
  sample must have median drift **≤ 15 %**. If any unchanged control exceeds
  15 % (or the sample spread indicates an unstable host), the timing run is
  marked inconclusive and re-run; no budget decision may cite it as proof.
  This 15 % bound is a decision-process bound, not a release-bar failure
  threshold.
- No code path in this change silently turns timing into a hard gate.

### D2. Header-cost protocol v1

Modify `cmake/measure_header_cost.py` while preserving its CLI and semantic
flags:

- Constants: `WARMUP = 1`, `RUNS = 3` default (existing `--runs` remains the
  measured-round count); add `--warmup N` (default 1; `0` recreates legacy
  timing for experiments/self-tests).
- For every sampled header, compile one warmup (`-fsyntax-only` with the same
  flags/source text) and discard the duration. Compilation failure still exits
  2 with the same diagnostic.
- For each measured round `r = 0 .. runs-1`, iterate headers in a rotated order
  (`headers[r % len(headers):] + headers[:r % len(headers)]`) and append one
  duration per header. Interleave rounds across the full sample rather than
  doing all runs of one header consecutively.
- Compute median, p95 and max over each header's measured durations using the
  existing percentile helper. `spread_pct = 100 * (max - min) / median` when
  `median > 0`, else `0.0`, one decimal.
- Output format is backward-compatible in its leading columns:

  ```
  # protocol	measure-header-cost-v1	warmup=1	rounds=3
  # header	median_ms	p95_ms	max_ms	compiler	flags	date	runs	spread_pct
  <header>	...	...	...	<compiler>	<flags>	<date>	<runs>	<spread>
  ```

  The old seven columns keep their names/order; `runs` and `spread_pct` are
  appended. Protocol comment is optional for parsers (all `#` lines skipped).
- Print a summary including the worst spread; return 0 only after all rows are
  written.
- `--self-test` must run without a compiler/build tree using an injected
  timing callback or equivalent fixture: verify warmup discard, rotated
  interleaving order, median/p95/max/spread formulas, TSV header/row shape,
  malformed sample/flags failures and zero-median handling. Keep the compile
  timeout/failure semantics unchanged.

### D3. Release-bar header-cost parsing

- `cmake/release_bar.py::header_cost_verdict(rows)` continues to fail only on
  empty/malformed rows or a maximum above `HARD_BOUND_MS = 5000.0`, and reports
  sample median/p95 plus worst spread and its header in the PASS detail.
- Rows are parsed as the new 9-column shape; malformed/short rows fail with a
  clear diagnostic (the generated artifact always comes from the new tool).
  No recorded-median comparison is added.
- Extend `--self-test` fixtures to the 9-column shape and add malformed-row /
  spread-detail cases.

### D4. Incremental build-budget measurement protocol

- `cmake/measure_build_budget.py` adds `--warmup N` default 1 and
  interleaves the fixed sample TUs across `--samples` rounds, rotating the
  starting TU per round. Warmup compilations are discarded; each measured
  duration is an `ExecuteCompiler` trace event in ms.
- Keep the fixed sample TUs and `-ftime-trace` command construction;
  `incremental_p95_ms` remains the report-only aggregate p95 across all
  measured durations, written in the existing five-column row while preserving
  all other rows/comments. Print per-TU median and spread so a noisy run is
  visible. No hard bound or gate is added.
- Add a compiler-free `--self-test` using fixture trace JSON and a fake
  command: verify warmup/interleave counts, trace extraction, percentile,
  row replacement/preservation and missing-sample error behavior.
- Re-measure `incremental_p95_ms` on a Clang compile database (for example the
  configured tidy/measurement tree, never a committed build directory) and
  update only that report-only row. Record old and new values plus per-TU
  spreads in ADR 0060; if spread shows host noise, record re-run evidence.

### D5. Artifacts, tests and governance

- Regenerate `quality/header-cost.tsv` with the new protocol on a quiet host
  with `--runs 5` (or the documented final count), keeping all 41 headers and
  no sample additions/removals. Record maximum median/p95/max, worst spread and
  any per-header spread outliers in ADR 0060. Do not edit any enforced
  `quality/build-budget.tsv` row; only `incremental_p95_ms` changes.
- Add `docs/adr/0060-measurement-protocol.md` (Accepted, 2026-12-20) with
  baseline/measurements, D1–D4 decisions, 15 % control-drift rule, old/new
  protocol, measured values and residual caveats.
- Add the `quality/header-cost` spec delta (one concise added requirement,
  three scenarios) and update `docs/agents/quality-gates.md` (protocol, new
  columns/spread reporting, incremental measurement, decision rule),
  `docs/agents/architecture-rules.md` refinement log, `docs/architecture.md`
  header-cost/measurement row, project docs only where they state quality
  facts, `quality/traceability.tsv` `quality/header-cost` row/test list,
  `CHANGELOG.md`, and Russian paired `.doc` if the Russian article is edited.
- Register self-tests in `tests/CMakeLists.txt` as CTest entries (no new
  compiled targets): `nexigen_measure_header_cost_selftest` and
  `nexigen_measure_build_budget_selftest`; keep `nexigen_release_bar_selftest`.
  Update traceability with the new test names if appropriate.

## Verification

- `openspec validate measurement-hardening --strict` passes.
- `python3 cmake/measure_header_cost.py --self-test`,
  `python3 cmake/measure_build_budget.py --self-test`,
  `python3 cmake/release_bar.py --self-test`,
  `python3 cmake/check_build_budget.py --self-test` pass.
- Regenerated `quality/header-cost.tsv` has 41 rows, 9 columns, protocol
  metadata, all maxima < 5 000 ms; run release bar with a configured
  `build-release-com` (or self-test verdicts) and verify `header-cost` PASS
  detail includes spread.
- Fresh `incremental_p95_ms` recorded in `quality/build-budget.tsv` with
  report-only semantics preserved; all enforced budget gates unchanged;
  `check_build_budget.py --root .` green.
- `scripts/run-quality-gates.sh`, targeted quality tests, `check_traceability`,
  `check_architecture_docs`, `check_docs_links`, `check_vocabulary`, and the
  canonical coverage tiers sequentially with `-j 64`; then the full sequential
  eight-cell `scripts/run-test-matrix.sh -j 64` with zero failures (measurement
  tooling touches no runtime, but the repository close-out requires the matrix
  evidence). Record actual values, times and skips in ADR 0060/design and
  `CHANGELOG.md`; do not commit generated logs.
- After archive refresh facts with
  `cmake/check_architecture_docs.py --write` and verify: requirements
  1 523 → 1 524, scenarios 4 342 → 4 345, ADRs 58 → 59, archived changes
  337 → 338; modules 19, headers 620 (567 + 53), `source_cpp` 249, CLI tools 20
  unchanged. `--check-change-facts` and `check_architecture_docs.py` pass.

## Verification outcome

All final checks were executed sequentially with `-j 64` on 2026-12-20 and
passed:

- Targeted self-tests: `measure_header_cost.py --self-test`,
  `measure_build_budget.py --self-test`, `release_bar.py --self-test`,
  `check_build_budget.py --self-test`,
  `check_can_client_header_cost.py --build-dir build-release-com` (median
  959.3 ms, PASS).
- `ctest --test-dir build-release-com -L quality -j 64`: 47/47 tests passed
  (24.21 s wall), including the two new registration entries.
- `scripts/run-quality-gates.sh`, `check_traceability.py`,
  `check_architecture_docs.py --root .`, `check_build_budget.py --root .`,
  `check_docs_links.py`, `check_vocabulary.py` all green.
- Coverage tiers sequentially: `--tier coverage` 50/50 tests,
  28 072 / 29 065 = 96.6 % lines, 15 871 / 18 680 = 85.0 % branches
  (ctest 272.05 s, coverage step 293 s); `--tier coverage-com` 156/156 tests,
  54 055 / 56 761 = 95.2 % lines, 27 448 / 33 765 = 81.3 % branches
  (ctest 420.48 s, coverage step 482 s). No floor/exclusion changes.
- Full sequential `scripts/run-test-matrix.sh -j 64` (with
  `NEXIGEN_ICEORYX2_SOURCE_DIR=$PWD/build-release-com/_deps/iceoryx2-src`):
  all eight cells PASS, zero failures. Wall times: `debug-nocom` 111 s
  (130/132, 2 skipped), `debug-com` 303 s (238/239, 1 skipped),
  `release-nocom` 101 s (130/132), `release-com` 279 s (238/239),
  `tsan-nocom` 230 s (130/132), `tsan-com` 434 s (238/239),
  `asan-nocom` 314 s (130/132), `asan-com` 415 s (238/239). Only the named
  pre-existing `can_vcan_smoke` and COM-free `nexigen_install_surface_test`
  skips remain.
- Generated measurement artifacts and coverage/matrix logs are not committed;
  `quality/header-cost.tsv` and the report-only
  `quality/build-budget.tsv::incremental_p95_ms` row carry the measurement
  updates.
- Close-out: `graphify update .` refreshed the graph; the change archived as
  `2026-12-20-measurement-hardening` with the `quality/header-cost` spec delta
  applied. `check_architecture_docs.py --root . --write` updated five fact
  regions and a second run updated zero; facts after archive: requirements
  1 523 → 1 524, scenarios 4 342 → 4 345, ADRs 58 → 59, archived changes
  337 → 338, modules 19, headers 620 (567 + 53), `source_cpp` 249, CLI tools 20
  unchanged. `--check-change-facts` reports archived after matches and
  `check_architecture_docs.py --root .` is green.
