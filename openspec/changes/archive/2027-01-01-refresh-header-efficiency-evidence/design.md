# Design

## Context

See `proposal.md` – Why. Current clean baseline at `HEAD 61ca4444`
(`2027-01-01`): facts `18/534/480/54/276/22/251/1928/5931/141/436`,
ledger `2 387` data rows; `quality/header-cost.tsv` is dated `2026-12-31`
(max median `2 989.2 ms` on `synchro/detail/sync_runner_impl.hpp`, max
p95/max `3 255.8 ms` on `synchro/detail/sync_generator_impl.hpp`, spread
range up to `17.1 %` on `exec/suite/detail/suite_runtime_state.hpp`);
`quality/release-bar.tsv` has 8 PASS / 0 FAIL / 4 SKIP with
`header-cost PASS 48 header(s): median 475 ms, p95 2953 ms, worst spread
17.8% on app/supervision_settings.hpp (134.3s)` (dated `2026-12-31 15:52`).
`include/nexigen/tracing/span_record.hpp` (in the 48-header sample) changed
on `2027-01-01 01:38` in `close-standard-scenario-traceability`; the cached
`build-release-com` tree must be reconfigured/built before measuring current
`HEAD`.

Constraints: ADR 0060 makes sampled header cost corroborating point-in-time
evidence decided by deterministic graph metrics; ADR 0137 calibrates the
tracked release-bar report (exact header, canonical twelve gates in
`release_bar.py::gates(root, True)` order, three columns, PASS/SKIP-only
verdicts, one PASS `header-cost` row with sample count matching the 48-row
`cmake/header-cost-sample.txt`) and deliberately keeps
`measurement_calibration_test.py` free of timing assertions; ADR 0068/0138
keep test-cycle budgets report-only; AGENTS requires `-j 64` local builds,
sequential heavy runs and quiet-host measurement; every active change
requires an `expected-facts.tsv` with computed `before` values.

## Goals / Non-Goals

**Goals:**

- Refresh both tracked point-in-time evidence artifacts from the current
  `HEAD` with the existing protocol, sample list and tools.
- Make active documentation quote the fresh artifact values exactly while
  preserving all historical dated records and unchanged gate/budget semantics.
- Keep the change docs/evidence-only with zero production/API/CMake/script/
  gate/schema/spec/ADR/budget changes, updating only the single hardcoded
  header-cost date expectation in `tests/quality/wide_header_closure_test.py`,
  and full static-gate compliance.

**Non-Goals:**

- Do not alter the 48-header sample, the `measure-header-cost-v1` protocol,
  `runs=5`/`warmup=1`, the 5 000 ms hard bound, release-bar gate order or
  verdict rules.
- Do not add or weaken gates, tests, thresholds, latency budgets, detail
  budgets, metrics, dependencies or spec deltas; do not normalize timings.
- Do not rewrite historical ADRs, archived changes, old CHANGELOG entries or
  generated numeric-summary values.

## Decisions

### D1 — Re-measure current HEAD rather than sync prose to stale artifacts

Reconfigure/build `build-release-com` from current `HEAD` and run the two
documented tools sequentially. This is cheap (two short sequential measurement
runs) and makes the evidence actually describe the current headers. Copying
old artifact values into docs would be rejected: it leaves the exact
staleness that lowered criterion 11. Running a full coverage/matrix before
measurement is unnecessary for an evidence-only change; verification after
refresh is sufficient.

### D2 — Fixed sequential measurement order and unchanged protocol

On a quiet host with no concurrent heavy builds/tests:

1. `cmake -S . -B build-release-com -G Ninja` (preserving cached options:
   Release, `NEXIGEN_ENABLE_COM=ON`, `NEXIGEN_COM_BACKEND=iceoryx2`, CMake
   3.28+) and `cmake --build build-release-com -j 64` sequentially. Confirm
   `compile_commands.json` is newer than current header/CMake changes and the
   tree is healthy.
2. `python3 cmake/measure_header_cost.py --root . --build-dir build-release-com --runs 5 --warmup 1 --output quality/header-cost.tsv`
   — 48 headers × (1 warmup + 5 rounds) = 288 sequential `-fsyntax-only`
   compiles under protocol `measure-header-cost-v1 warmup=1 rounds=5`.
3. `python3 cmake/release_bar.py --root . --skip-heavy` — sequential static
   gates plus its own 48 × (1 warmup + 3 rounds) = 192-compile header-cost
   pass, writing the tracked canonical twelve-gate report (~136 s
   previously).

If any sample exceeds the 5 000 ms hard bound or the host is visibly loaded,
rerun the affected measurement on a quiet host rather than changing the
sample, runs, bound or verdicts. The calibration test validates schema/sample
count/order, not timing magnitudes.

### D3 — Synchronize only active current-state prose from artifact values

Update only live current-state statements:

- `docs/agents/quality-gates.md` "Sampled header cost" paragraph: fresh date,
  max median + its header, max p95/max + its header, spread range + worst
  header (and whether it exceeds 15 %), and the live release-bar `header-cost
  PASS` row text; keep protocol/sample/288-compile description, 5 000 ms hard
  bound, point-in-time-not-threshold wording and ADR references (0060, 0137,
  0138, 0140, 0141, 0142).
- `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md`: replace only the
  current sampled header-cost/release-bar values, dates, worst-spread header
  and report date; leave historical dated records (ADR 0137 and older
  refinement-log entries, historical CHANGELOG sections) untouched. If the
  Russian Markdown changes and the export helper is available, regenerate the
  paired `docs/*-rus.doc` artifact per repository workflow; otherwise record
  the limitation in the task.
- Add a new dated `Refinement log` entry in
  `docs/agents/architecture-rules.md` and a `CHANGELOG.md` Unreleased section
  for `refresh-header-efficiency-evidence`.

Derive every quoted number directly from the freshly written artifacts (small
read-only comparison script) and do not edit the generated
`<!-- quality-gates-summary:begin/end -->` region.

### D4 — Records and closeout

Create `expected-facts.tsv` with computed `before` facts
(`18/534/480/54/276/22/251/1928/5931/141/436`) and expected `after` differing
only in `archived_changes: 436 -> 437`. After review/archive, run the
architecture-docs writer and archive-fact closeout corrections as required,
then update `AGENTS.md`/active facts prose and the ledger-row descriptions to
the post-archive facts/row count without rewriting historical records.
Existing ADR 0060/0137/0138/0142 are the authorities; no new ADR is needed.

### D5 — Layout/concurrency invariants

No concurrent/atomic component, `alignas(64)` layout, shard sizing or
`std::memory_order` choice is touched: this is an evidence/docs-only change
with zero runtime behavior impact.

## Risks / Trade-offs

- [Loaded host produces noisy/unstable timing samples] → run sequentially on a
  quiet host; rerun if a sample exceeds the 5 000 ms bound or spread is
  unstable; never change thresholds/sample/runs to mask noise.
- [Stale `build-release-com` compile database measures old headers] →
  reconfigure and build the cached tree first and verify `compile_commands.json`
  is newer than current header/CMake changes.
- [Documentation quotes numbers not matching artifacts] → derive values from
  `quality/header-cost.tsv` and `quality/release-bar.tsv` with a read-only
  comparison; run docs-links, quality-gates-docs and architecture-docs gates.
- [Archive changes facts/ledger and leaves `AGENTS.md` stale] → record
  `expected-facts.tsv` only `archived_changes 436 -> 437`, run archive
  closeout tooling, update active facts/ledger prose through the documented
  workflow, and verify `check_architecture_docs.py`.
- [Unrelated historical docs accidentally rewritten] → touch only live
  current-state evidence lines and new CHANGELOG/refinement entries; leave
  historical ADR/CHANGELOG/archive text unchanged.

## Migration Plan

1. Record baseline values and create `expected-facts.tsv`; confirm quiet host
   and clean scope.
2. Reconfigure/build `build-release-com`, then sequentially refresh
   `quality/header-cost.tsv` and `quality/release-bar.tsv`.
3. Synchronize active docs and add CHANGELOG/refinement log; verify every
   quoted value against artifacts.
4. Run calibration, docs/static gates and required regression verification;
   archive and close out facts/ledger/AGENTS entries.
5. Rollback: revert evidence/doc/record files only; no production runtime,
   schema or state rollback is involved.

## Open Questions

None.
