# Proposal

## Why

Criterion **Build and header-surface efficiency** is currently `9.999` in the
architecture-quality review because the tracked point-in-time header-cost
evidence is stale: `quality/header-cost.tsv` was last measured on
`2026-12-31 15:50` and `quality/release-bar.tsv` on `15:52`, while
`include/nexigen/tracing/span_record.hpp` — one of the 48 sampled headers —
was changed on `2027-01-01 01:38` by `close-standard-scenario-traceability`
(and `build-release-com` has not been re-measured on the current `HEAD`).
Enforced build-budget/header-closure gates are green, but the sampled-cost
evidence no longer describes the current tree. Refresh both tracked evidence
artifacts and the active documentation that quotes them, without changing
sample, protocol, thresholds, gates, budgets or product behavior.

## What Changes

- Reconfigure and build the existing cached `build-release-com` tree
  (Release, COM enabled, iceoryx2 backend, Ninja, CMake ≥ 3.28) on current
  `HEAD 61ca4444` with `-j 64` sequentially, so `compile_commands.json`
  reflects current headers/CMake setup.
- Re-measure `quality/header-cost.tsv` with
  `python3 cmake/measure_header_cost.py --root . --build-dir build-release-com --runs 5 --warmup 1 --output quality/header-cost.tsv`
  (protocol `measure-header-cost-v1`, 48 sampled headers × 6 = 288 sequential
  compiles) on a quiet host; keep the 48-header sample list, runs/warmup,
  nine-column schema and 5 000 ms hard bound unchanged.
- Sequentially refresh `quality/release-bar.tsv` with
  `python3 cmake/release_bar.py --root . --skip-heavy` (192 sequential
  compiles + static gates); preserve the canonical twelve gates in
  `release_bar.py::gates(root, True)` order, 8 PASS / 0 FAIL / 4 SKIP shape,
  and one PASS `header-cost` row for 48 headers matching the fresh
  measurement.
- Synchronize current-state prose in `docs/agents/quality-gates.md`
  ("Sampled header cost"), `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview.md` and `docs/project-overview-rus.md` to the new
  date, max median/p95/spread numbers, worst-spread header and live
  release-bar `header-cost PASS` row; add a `CHANGELOG.md` Unreleased entry
  and a dated refinement-log entry, leaving previous dated records, old
  `CHANGELOG.md` entries, ADRs and archived changes untouched.
- Create the change's `expected-facts.tsv` with current computed `before`
  values; on archive only `archived_changes` changes (`436 -> 437`). Update
  generated facts regions, ledger closeout records and the active facts line
  in `AGENTS.md`/docs after archive per repository policy.
- **No code, script, gate, schema, configuration, budget, spec or ADR
  content changes.** The single test edit updates the hardcoded header-cost
  date expectation (`2026-12-31` -> `2027-01-01`) in
  `tests/quality/wide_header_closure_test.py`; no new measurement metric,
  budget, latency change or detail-budget is introduced.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None — this change has `.openspec.yaml` `skip_specs: true`. It refreshes
point-in-time evidence artifacts and synchronizes documentation with them; no
requirement or product/test/gate behavior changes, so no specification delta
is appropriate.

## Impact

- **Performance, latency, memory:** zero runtime impact — no production code,
  test behavior, binary, layout, API or hot path changes (`0 ns`, `0 bytes`). The
  local measurement performs `288 + 192` sequential `-fsyntax-only` compiles
  on a quiet host; resulting timings remain corroborating point-in-time
  evidence per ADR 0060, never thresholds or gates.
- **Code/contracts:** no production code or contract changes; public headers,
  APIs, CMake, quality scripts, gates, budgets, ratchet rows, JSON schemas and
  specs are unchanged; the only test edit updates the single hardcoded
  header-cost date expectation in `tests/quality/wide_header_closure_test.py`.
- **Evidence/docs:** updates `quality/header-cost.tsv`,
  `quality/release-bar.tsv`, five active docs quoting current header-cost /
  release-bar evidence, `CHANGELOG.md` and
  `docs/agents/architecture-rules.md`; docs-link, quality-gates documentation
  and architecture-docs gates must stay green. The generated numeric quality
  summary is byte-identical.
- **Records:** current facts are
  `18/534/480/54/276/22/251/1928/5931/141/436`; archiving increments
  `archived_changes` to `437` only (requirements, scenarios, ADRs, headers,
  sources, modules and CLI stay unchanged), with ledger closeout corrections
  recorded as required by the repository workflow.
