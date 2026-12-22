# Proposal

## Why

Rule 7.2 of `docs/agents/architecture-rules.md` sets a ~1 000-line review
threshold for headers, but the threshold is still a review convention with no
mechanical enforcement. `public-surface-wave2` grew
`include/nexigen/logging/producer.hpp` from 935 to 1 198 lines unnoticed by
any gate; `split-logging-producer-header` (ADR 0088) fixed that instance, but
two public headers remain over the threshold with no recorded budget or
deadline:

- `include/nexigen/tracing/tracer_provider.hpp` — **1 157 lines**;
- `include/nexigen/metrics/exponential_histogram.hpp` — **1 146 lines**.

Without a budget gate, a future merge or feature can silently recreate the
same problem. The repository already has shrink-only mechanisms for public
surface, closure, JSON reachability and architecture facts; header size should
use the same pattern. The fix is a deterministic, build-free gate with an
explicit two-row baseline and closure budgets for those oversized headers, with
no production behavior, API, threshold or gate-lowering change.

Baseline on clean `HEAD 2e8da5e1` (after `split-logging-producer-header`,
ADR 0088): 19 modules, 603 headers (549 public + 54 detail), 249 `src/` `.cpp`,
20 CLI tools, 198 capabilities, 1 533 requirements, 4 381 scenarios, 87 ADRs,
371 archived changes; `public_headers` 549, `header_ratio` 1.376, JSON-free
241, closure > 50 = 2, closure budget 42 headers; 67 ratchet gates;
`quality/scenario-map.tsv` 1 472 / 4 381 = 33.60 %.

## What Changes

- **Add a shrink-only header-size budget registry.** Add
  `cmake/header-size-budget.tsv` with header paths relative to
  `include/nexigen/`, a line ceiling, a deadline and a reason, plus a
  `# ceiling 2` row-count cap. Initial rows record the two existing oversized
  headers (`tracing/tracer_provider.hpp` 1 157 and
  `metrics/exponential_histogram.hpp` 1 146), both with a `2027-03-31` review
  deadline.
- **Add the deterministic gate `cmake/check_header_size.py`.** It scans every
  header under `include/nexigen/` (public and detail) and fails closed when:
  a header exceeds 1 000 lines without a budget row; a listed header exceeds
  its line ceiling; a listed header shrinks below its ceiling without lowering
  it; a header falls to 1 000 lines or below while its row remains (stale); a
  row is expired or duplicated; the row count differs from `# ceiling`; or a
  size-budgeted header has no closure budget row in
  `cmake/header-closure-budget.tsv`. Diagnostics name the header, measured
  line count, ceiling and deadline as applicable.
- **Budget the cost side of the same headers.** Add closure budget rows for
  `tracing/tracer_provider.hpp` (measured closure 34) and
  `metrics/exponential_histogram.hpp` (measured closure 23) to
  `cmake/header-closure-budget.tsv`, so the two size-budgeted headers also
  carry deterministic include-cost ceilings. Sampled timing stays corroborating
  evidence under ADR 0060 and is not a pre-commit gate.
- **Wire the gate into the quality suite.** Add `check_header_size` to
  `cmake/quality_gate_runner.py`, register CTest entries
  `nexigen_header_size_gate` and `nexigen_header_size_gate_selftest` in both
  the Python-present and Python-absent branches of `tests/CMakeLists.txt`, and
  add `tests/quality/header_size_gate_test.py` with fixture-based failure and
  pass cases (no repository mutation). No new compiled target.
- **Spec delta and record.** Add one ADDED requirement
  `Header source size is budgeted and shrink-only` with 6 scenarios to
  `quality/header-cost`; annotate the six assertions in the new test file.
  After archive: requirements 1 533 → **1 534**, scenarios 4 381 → **4 387**,
  map 1 472 → **1 478 / 4 387 = 33.69 %** (floor 33.59 → **33.69**, residual
  2 909), 67 gates unchanged, ADRs 87 → **88**, archived changes 371 → **372**.
  Add ADR **0089**, update `docs/agents/quality-gates.md`,
  `docs/agents/architecture-rules.md`, `CHANGELOG.md`, generated facts and
  append-only archive amendments.
- **No production behavior, API, header, target, threshold or floor
  lowering:** no `include/`, `src/`, `tools/`, examples or benchmarks edit; no
  new public header; no public-surface or closure ceiling lowered; no test
  removed; no timing gate added.

## Capabilities

### Modified Capabilities

- `quality/header-cost`: ADDED requirement
  `Header source size is budgeted and shrink-only` covering threshold
  registration, growth, shrink-only lowering, stale/expired rows, row-count
  ceiling and the linked closure budget row (6 scenarios). Existing
  requirements and scenarios stay unchanged.

## Impact

- **Performance, latency, memory:** tooling-only change. Zero runtime effect
  (0 ns, 0 bytes); the gate is a cold Python line-count and TSV check that
  needs no build tree or compiler.
- **Tooling/tests:** `cmake/header-size-budget.tsv`,
  `cmake/check_header_size.py`, `cmake/header-closure-budget.tsv` (two rows),
  `cmake/quality_gate_runner.py`, `tests/CMakeLists.txt` (two Python CTests),
  `tests/quality/header_size_gate_test.py`; no new compiled target.
- **Specs/docs/records:** `quality/header-cost` delta;
  `docs/adr/0089-header-size-cost-budget.md` + `docs/adr/README.md`;
  `docs/agents/quality-gates.md`; `docs/agents/architecture-rules.md`
  refinement log; `CHANGELOG.md`; generated facts regions and Russian overview
  `.doc`; append-only `amendment.md` entries for changed facts.
- **Gates:** `openspec validate header-size-cost-budget --strict`;
  `openspec validate --specs --strict` (198/0);
  `python3 cmake/check_header_size.py --root .` (0 violations, 2 baseline
  rows) and its CTest selftest;
  `python3 cmake/check_header_closure.py --root .` (44 budgeted headers,
  closure > 50 stays 2); `check_build_budget.py`, `check_public_surface.py`,
  `check_json_free.py`, `check_layering.py`, `check_link_graph.py`,
  `check_detail_privacy.py`, `check_ratchet.py`, `check_traceability.py`,
  `gen_scenario_map.py --check`; `scripts/run-quality-gates.sh`; targeted
  quality tests; canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64` and both coverage tiers with `-j 64`
  because `tests/CMakeLists.txt` and the spec/test flow change.
- **Expected facts after archive:** modules 19; headers 603 (549 public + 54
  detail); `source_cpp` 249; CLI tools 20; capabilities 198; requirements
  **1 533 → 1 534**; scenarios **4 381 → 4 387**; ADRs **87 → 88**; archived
  changes **371 → 372**.
