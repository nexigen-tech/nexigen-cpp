# Proposal

## Why

`header_ratio` (public headers ÷ `src`/`tools` translation units) is a **reference
number, not a causal one**, and the project has been treating it as a target (1.4 by
2027-03-31) since before the architecture series. Three measured facts make it the wrong
target:

1. **It moves opposite to the work that improved the tree.** Every reuse extraction added
   public headers: `contracts` (+19), `runtime` (+11), `canopen/decode` (+10), `eds_binding`
   (+1). The series improved the architecture and the metric went **1.732 → 1.601**, still
   "failing" a 1.4 target.
2. **It is trivially gamed.** Nothing stops a change from adding an empty `.cpp` per module
   (+17 files → ratio ≈ 1.53) or per header (+200 → ≈ 1.0). The gate would go green and the
   code would not change.
3. **It does not measure what hurts.** The costs the series actually removed were:
   - **JSON reachability**: **402 of 570 public headers (70.5 %)** still reach the full
     `nlohmann/json.hpp`, at **0.44–0.97 s per standalone inclusion**;
   - **closure concentration**: **23 public headers** carry a transitive project closure
     above 50 (`application_impl_definitions` 194, `application_impl` 193,
     `policies/iceoryx2_policy` 141, `telemetry_core` 125);
   - **include cost**: `contracts/state_ack.hpp` 0.90 s, `core/log_level.hpp` 0.86 s,
     `metrics/counter.hpp` 0.97 s, versus `core/error_code.hpp` 0.07 s after the JSON split.

The ratio should stay visible as a reference, but the enforced targets should be the three
numbers above — they are causal, they cannot be gamed by adding files, and each maps to work
that actually makes a consumer's build faster.

## What Changes

- **`header_ratio` becomes a reference metric**: a shrink-only ceiling with no dated target.
  The row stays in `quality/build-budget.tsv` (`target` and `target_date` become `-`), and the
  gate keeps failing when the value exceeds the ceiling or drops below it without lowering the
  ceiling.
- **Two new static, causal metrics in `check_build_budget.py`**, both shrink-only with dated
  targets:
  - `json_reach_share` — the percentage of public headers whose transitive project-include
    closure reaches `nlohmann/json.hpp` (measured today: **70.5 %**; target 40 % by
    2027-06-30);
  - `header_closure_over_50` — the number of public headers whose closure exceeds 50 headers
    (measured today: **23**; target 12 by 2027-06-30).
  Both are computed from the include graph without a compiler, so they run in the pre-commit
  gate like the rest of the budget.
- **A sampled include-cost measurement** (`cmake/measure_header_cost.py`,
  `cmake/header-cost-sample.txt`, `quality/header-cost.tsv`): 24 fixed headers (one per module
  plus the known heavy ones) compiled standalone with the project's semantic (front-end) flags
  — optimizer, LTO and codegen flags are dropped because the sample measures parse cost;
  median, p95 and max are recorded with compiler, flags and date. A `header-cost` row in the
  release bar reports it; it is **not** a pre-commit gate (machine variance), but a hard bound
  (5 s per header) fails the release bar.
- Update the budget parser's docstring and self-test, `docs/agents/quality-gates.md`, the
  architecture rules (7.1/7.3 wording), and record the decision in an ADR.

Not changing: `public_headers` (still shrink-only), the coverage ratchet, any include or API,
and the targets of the two causal metrics beyond what is stated here.

## Capabilities

### New Capabilities

- `quality/header-cost`: which metrics measure include cost (JSON reach share, closure
  concentration, sampled include time), how they are computed and enforced, which one is only
  a reference, and where each gate runs.

### Modified Capabilities

None. `quality/code-structure` keeps the complexity and serialization-built-once requirements;
`quality/module-layering` and the other gates are untouched.

## Impact

- **Performance / latency / memory:** none at run time. This changes what the project measures.
- **Compile time:** no direct change; the new metrics make the compile-cost work visible and
  targetable.
- **Observability:** none.
- **APIs:** none.
- **Code:** `cmake/check_build_budget.py` (two metrics, docstring, self-test),
  `quality/build-budget.tsv` (three rows updated, two added),
  `cmake/measure_header_cost.py`, `cmake/header-cost-sample.txt`,
  `quality/header-cost.tsv`, `cmake/release_bar.py` (one row), `scripts/` if the measurement
  needs a wrapper.
- **Docs:** ADR (next free number), `docs/agents/quality-gates.md`,
  `docs/agents/architecture-rules.md`, `CHANGELOG.md`, `GLOSSARY.md` / `GLOSSARY_RUS.md`.

## Measured effect

- The enforced budget now names the three costs a consumer pays, not a file-count ratio.
- The series' own history becomes visible: ratio moved 1.732 → 1.601 while JSON reach and
  closure concentration are now recorded and targetable (70.5 % / 23 today).
- A future reuse extraction is no longer punished: it can raise the reference ratio, but the
  causal metrics only move when headers get cheaper.
