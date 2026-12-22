# ADR 0089: Header-size cost budget — shrink-only registry and closure rows

- **Status:** Accepted
- **Date:** 2026-12-22
- **Change:** `header-size-cost-budget`
- **Decision:** Enforce rule 7.2's ~1 000-line header threshold mechanically with
  a deterministic, build-free gate. Add `cmake/header-size-budget.tsv` with
  header paths relative to `include/nexigen/`, an exact shrink-only line
  ceiling, a review deadline and a reason, plus `# ceiling 2`; record the two
  existing oversized headers (`tracing/tracer_provider.hpp` 1157,
  `metrics/exponential_histogram.hpp` 1146, both deadline `2027-03-31`) and no
  others. Add matching closure budget rows (`34` and `23`) to
  `cmake/header-closure-budget.tsv`. Implement `cmake/check_header_size.py`
  (no compiler, build tree or PyYAML), wire it into
  `cmake/quality_gate_runner.py`, register its CTest gate and fixture self-test
  in both Python branches of `tests/CMakeLists.txt`, and bind the six spec
  scenarios in `tests/quality/header_size_gate_test.py`. No production code,
  header, API, CMake target, threshold, release-bar gate or floor lowering.
- **Gates:** `openspec validate header-size-cost-budget --strict`,
  `openspec validate --specs --strict` (198/0),
  `python3 cmake/check_header_size.py --root . --report` (0 violations, 2 rows),
  `python3 tests/quality/header_size_gate_test.py`,
  `python3 cmake/check_header_closure.py --root .` (44 headers, closure > 50
  stays 2), `check_build_budget.py`, `check_public_surface.py`,
  `check_json_free.py` (241), `check_layering.py`, `check_link_graph.py`,
  `check_detail_privacy.py`, `check_module_namespace.py`,
  `check_ratchet.py`, `check_traceability.py`,
  `gen_scenario_map.py --root . --check` (1 472 / 4 381 = 33.60 % pre-archive;
  1 478 / 4 387 = 33.69 % after archive), `check_architecture_docs.py`,
  `scripts/run-quality-gates.sh`, both coverage tiers with `-j 64`, the
  sequential eight-cell `scripts/run-test-matrix.sh -j 64`, and archive-fact
  checks.

## Context

### Baseline

Baseline on clean `HEAD 2e8da5e1` (after `split-logging-producer-header`,
ADR 0088): 19 modules, 603 headers (549 public + 54 detail), 249 `src/` `.cpp`,
20 CLI tools, 198 capabilities, 1 533 requirements, 4 381 scenarios, 87 ADRs
and 371 archived changes. `public_headers` was 549, `header_ratio` 1.376,
JSON-free headers 241, closure > 50 was 2, closure budget rows were 42, the
scenario map held 1 472 / 4 381 = 33.60 % and the ratchet held 67 gates.

All 603 headers under `include/nexigen/` were measured by line count; their
project-include closures were measured for the oversized headers with
`cmake/header_graph.py`. Exactly two headers exceed the 1 000-line threshold:

| Header | Lines | Closure | Budget | Deadline |
|---|---:|---:|---:|---|
| `tracing/tracer_provider.hpp` | 1157 | 34 | 1157 | 2027-03-31 |
| `metrics/exponential_histogram.hpp` | 1146 | 23 | 1146 | 2027-03-31 |

The next-largest headers are `logging/producer.hpp` 935,
`runtime/shard_pool.hpp` 868, `logging/async_worker.hpp` 832,
`app/detail/telemetry_core_impl.hpp` 780,
`synchro/detail/sync_consumer_impl.hpp` 754,
`app/detail/application_impl_state.hpp` 739,
`metrics/explicit_histogram.hpp` 726, `core/settings_io.hpp` 700,
`runtime/thread_management.hpp` 699,
`synchro/detail/sync_generator_impl.hpp` 673,
`tracing/span_record.hpp` 659, `logging/logger_core.hpp` 578 and
`logging/file_sink.hpp` 574; 22 headers exceed 500 lines and the median is 98,
so the two rows are a true outlier baseline and all other headers have
headroom below 1 000.

Rule 7.2 set the ~1 000-line review threshold, but it stayed a review
convention. `public-surface-wave2` grew `logging/producer.hpp` from 935 to
1 198 lines without any gate reacting; ADR 0088 fixed that one header, yet the
two headers above remain over the threshold with no recorded budget or
deadline. A future merge or feature could silently repeat the same gap.

## Decision

### D1. Registry and shrink-only semantics

`cmake/header-size-budget.tsv` has four tab-separated fields plus a row-count
cap:

```tsv
# header	budget	deadline	reason
# ceiling	2
tracing/tracer_provider.hpp	1157	2027-03-31	...
metrics/exponential_histogram.hpp	1146	2027-03-31	...
```

Paths are relative to `include/nexigen/`, matching
`cmake/header-closure-budget.tsv`. The threshold is the constant `1 000` lines
(`> 1 000` triggers; exactly 1 000 passes). The budget is an exact shrink-only
ceiling, not a slack allowance:

- a header above 1 000 lines without a row fails naming the header and count;
- a listed header whose measured count exceeds its budget fails naming the
  header, measured count and budget;
- a listed header whose count is below its budget but still above 1 000 fails
  until the budget is lowered to the measured count in the same change
  (mirroring the build-budget shrink-only rule);
- a listed header whose count is 1 000 or below is stale and fails until the
  row is removed and `# ceiling` is lowered;
- a missing file, duplicate row, malformed header/budget/deadline/reason,
  expired deadline, or a row count differing from `# ceiling` fails (a new row
  requires raising the ceiling, a reviewed edit with an ADR reason);
- every listed header must have a row in `cmake/header-closure-budget.tsv`
  (the deterministic cost ceiling).

`cmake/check_header_size.py` parses the registry itself and validates that
paths stay under `include/nexigen/` and end in `.hpp`. It supports `--root`,
`--budget`, `--closure-budget`, `--report` and `--today` (for deterministic
tests), exits 0 on pass, 1 on violations and 2 on read/usage errors, and scans
every `*.hpp` under `include/nexigen/`, including `detail/` headers, with no
scanner-root exemption.

### D2. Cost side and existing gates

Add closure budget rows for the two oversized headers with their measured
closure counts (`tracing/tracer_provider.hpp` 34,
`metrics/exponential_histogram.hpp` 23), so the two size-budgeted headers also
carry deterministic include-cost ceilings. `check_header_closure.py` already
enforces those rows; no timing or compiler gate is added. `check_build_budget.py`
and the release bar's `header-cost` row remain unchanged: deterministic graph
metrics decide, sampled timing corroborates (ADR 0060). The release bar's
twelve gates are unchanged.

### D3. Wiring, tests and spec delta

- `check_header_size` sits beside `check_header_closure` in the
  `cmake/quality_gate_runner.py` manifest, so `scripts/run-quality-gates.sh`
  and hooks run it.
- `tests/CMakeLists.txt` registers `nexigen_header_size_gate` (runs
  `cmake/check_header_size.py --root .`) and
  `nexigen_header_size_gate_selftest` (runs
  `tests/quality/header_size_gate_test.py`) in both the Python-present and
  Python-absent branches (skip return code 77); no compiled target is added.
- `tests/quality/header_size_gate_test.py` creates temporary fixture trees,
  invokes the gate script and never writes the repository. It covers positive
  fixtures (header at exactly 1 000 lines, listed header at its exact ceiling,
  valid closure row, exact `# ceiling`) and the six spec scenarios with exact
  `# @scenario quality/header-cost#<heading>` annotations beside the assertions:
  missing row, growth above budget, shrink below budget requiring lowering,
  stale/expired row, row count above ceiling and missing closure-budget row.
- Add one ADDED requirement `Header source size is budgeted and shrink-only`
  with 6 scenarios to `quality/header-cost`. Existing requirements and
  scenarios stay byte-identical. After archive: requirements 1 533 → 1 534,
  scenarios 4 381 → 4 387, map 1 472 → 1 478 / 4 387 = 33.69 %, the global
  `traceability.scenario` ratchet floor 33.59 → 33.69 (residual 2 909), 67
  gates unchanged and module floors unchanged.

### Rejected alternatives

- **Review-only rule with no mechanical gate** — the `producer.hpp` growth
  showed the convention does not fire before merge; a deterministic line count
  is cheap and carries no compiler dependency.
- **Splitting `tracer_provider.hpp` and `exponential_histogram.hpp` in this
  change** — both are cohesive hot-path/analysis headers whose split needs its
  own API/measurement design; the baseline records dated, shrink-only debt
  (`2027-03-31`) instead of mixing behavior-affecting edits into tooling.
- **A timing or compile-time gate** — sampled timing stays corroborating
  evidence under ADR 0060; the deterministic source line count and existing
  include-closure count decide without a build tree or noisy wall clock.
- **Raising public-surface or closure ceilings** — the change adds no header
  and no closure ceiling: public headers stay 549 and closure > 50 stays 2;
  the two headers gain exact closure rows rather than allowances.

## Measurements and verification

After implementation (pre-archive):

- `check_header_size.py --root . --report`: **2** budget rows, 0 violations
  (`tracing/tracer_provider.hpp` 1157/1157, `metrics/exponential_histogram.hpp`
  1146/1146); self-test covers all six failure scenarios plus the 1 000-line
  boundary and report mode.
- `check_header_closure.py --root . --report`: **44** budgeted headers
  (42 → 44), closure > 50 stays **2**, measured closure 34 and 23 match the
  new rows; `check_build_budget.py`: public headers 549, header ratio 1.376,
  JSON-free 241, direct carriers 8, closure > 50 2.
- Pre-archive static gates and `scripts/run-quality-gates.sh` green;
  `gen_scenario_map.py --root . --check` remains 1 472 / 4 381 = 33.60 %
  with the six new annotations provisional; `openspec validate
  header-size-cost-budget --strict` and `openspec validate --specs --strict`
  (198/0) pass.
- Archive closeout merges the delta to 198 capabilities, 1 534 requirements,
  4 387 scenarios, 88 ADRs and 372 archived changes; map regenerates to
  **1 478 / 4 387 = 33.69 %** (global `traceability.scenario` floor 33.69,
  residual 2 909, 67 gates).
  Both coverage tiers and the sequential eight-cell test matrix with `-j 64`
  pass; archive facts and `amendment.md` entries are verified.

## Consequences

Tooling, tests, spec and documentation only. Zero runtime behavior, latency,
memory, public API/ABI, header, CMake target, threshold, release-bar gate or
floor lowering; no test removed and no timing gate added. A listed header may
not grow, may not silently shrink without lowering its ceiling, and must shed
its row at 1 000 lines or before the deadline. Generated facts regions, the
Russian overview `.doc`, ADR index and same-commit archive amendments are
refreshed in closeout.
