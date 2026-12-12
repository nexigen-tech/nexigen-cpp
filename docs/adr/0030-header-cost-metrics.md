# ADR 0030 — Header cost metrics: the ratio becomes a reference; JSON reach and closure carry the targets

- **Status:** Accepted
- **Date:** 2026-12-12
- **Scope:** `cmake/header_graph.py`, `cmake/check_json_free.py`,
  `cmake/check_build_budget.py`, `cmake/check_header_closure.py`,
  `cmake/measure_header_cost.py`, `cmake/header-cost-sample.txt`,
  `cmake/release_bar.py`, `quality/build-budget.tsv`, `quality/header-cost.tsv`,
  `docs/agents/quality-gates.md`, `docs/agents/architecture-rules.md`,
  `CHANGELOG.md`, `GLOSSARY.md`, `GLOSSARY_RUS.md`
- **Change:** `openspec/changes/header-cost-metrics`
- **Spec:** `openspec/specs/quality/header-cost/spec.md`
- **Gates:** `cmake/check_build_budget.py`, `cmake/check_json_free.py`,
  `cmake/check_header_closure.py`, `cmake/measure_header_cost.py`,
  `cmake/release_bar.py` (`header-cost` row)

## Context

`header_ratio` (public headers ÷ `src`/`tools` translation units) has been the
build budget's target (1.4 by 2027-03-31) since before the architecture series.
Three measured facts make it the wrong target:

1. **It moves opposite to the work that improved the tree.** Every reuse
   extraction added public headers (`contracts` +19, `runtime` +11,
   `canopen/decode` +10, `eds_binding` +1). The series improved the architecture
   and the ratio went **1.732 → 1.601**, still "failing" 1.4.
2. **It is trivially gamed.** Adding empty `.cpp` files lowers it (+17 files →
   ≈ 1.53) while the code does not change.
3. **It does not measure what hurts.** The costs the series actually removed
   were JSON reachability, closure concentration and include time.

## Baseline

Measured on 2026-12-12 on the change tree with the project's release build
(`build-release-com`, GCC 15.2.0).

| Fact | Measured |
|---|---|
| Installed public headers | 570 (`check_build_budget.py`) |
| Header-to-`.cpp` ratio | 1.60113 (570 headers / 356 cpp) |
| Ratio history over the series | 1.732 → 1.601 |
| Public headers reaching `nlohmann/json.hpp` | 402 of 570 = **70.5 %** |
| Public headers reaching only `nlohmann/json_fwd.hpp` | 57 (cheap; excluded from the share) |
| Public headers with a closure over 50 | **23** |
| Widest closures (all headers) | `app/detail/application_impl_definitions.hpp` 194, `app/detail/application_impl.hpp` 193, `app/policies/iceoryx2_policy.hpp` 141, `app/policies/policies.hpp` 130, `app/telemetry_core.hpp` 125, `app/policies/file_policy.hpp` 119 |
| Sampled standalone include cost | 0.15–4.29 s; sample median 923 ms, p95 4 259 ms over 24 headers |

## Decision

### D1. The ratio keeps a ceiling but loses its dated target

The row stays in `quality/build-budget.tsv` as
`header_ratio 1.60113 - -`: a value above the ceiling fails, a value below it
fails until the ceiling is lowered in the same change, and no date is attached.
The ceiling catches a sudden surface jump (for example 200 new public headers),
while the rejection of the 1.4 target stops punishing reuse.

### D2. `json_reach_share` carries the JSON target

```
public  = headers under include/nexigen, not under detail/, not a shim
carrier = header whose transitive project-include closure contains a direct
          #include <nlohmann/json.hpp>
share   = 100 * |carrier| / |public|
```

`nlohmann/json_fwd.hpp` does **not** count: a forward declaration is cheap, and
counting it would hide the split that already worked. Measured today:
402 / 570 = **70.5 %**; ceiling 70.5, target 40 by 2027-06-30, shrink-only with
dated enforcement. Counting direct includers only (247 today) was rejected: the
consumer pays for the transitive path, and the direct count hides a carrier
behind an umbrella header.

### D3. `header_closure_over_50` carries the concentration target

The same graph walk counts public headers whose transitive project-include
closure contains more than 50 headers. The threshold is a recorded constant: the
median public header reaches about 6, and the wide tail that costs compile time
starts around 50. Measured today: **23**; ceiling 23, target 12 by 2027-06-30,
same rules as the share.

### D4. Sampled include cost is measured, not gated per commit

`cmake/header-cost-sample.txt` lists 24 headers: the most-included public header
of each module (18) plus the six recorded heavy headers.
`cmake/measure_header_cost.py --build-dir <dir>` takes the project translation
unit with the widest include path set from the compilation database, compiles
each sample standalone (`-fsyntax-only`, three runs) and writes
`quality/header-cost.tsv` with the median, p95 and maximum of the runs plus the
compiler, the flags and the date. Optimizer, LTO and machine-code flags are
dropped, because the sample measures the front-end parse cost and `-O3` moves
`-fsyntax-only` time without changing what a consumer parses.

The measurement is **not** a pre-commit gate: runners vary by more than the
improvements we chase, and a per-commit timing gate would be flaky. The release
bar gains a `header-cost` row that runs the measurement into a temporary file
and fails when the tool fails or a sample's maximum exceeds the **5 000 ms hard
bound**. It reports the sample median and p95 and does not compare against the
recorded medians; `quality/header-cost.tsv` is the history, and the numbers stay
the same across runs on one machine (0.15–4.29 s today).

### D5. One closure walk for every gate

`cmake/header_graph.py` holds `load_graph`, `closure` and `chain_to_json`.
`check_json_free.py`, `check_build_budget.py` and `check_header_closure.py`
import it, so the three gates cannot disagree about what a project-include
closure is. The move was verified against the previous implementation: identical
graph, identical chains, the json-free gate still reports its 31 headers.

### D6. Migration if the target is not reachable

The 40 % target is reachable by moving the JSON parser out of the core carriers
(the planned `json-out-of-line-core` change): the 57 headers that already reach
only `nlohmann/json_fwd.hpp` show the precedent. If the first measurement after
that change is still above 40 %, the target date moves with a recorded reason;
the target value is not relaxed. Lowering either new metric in this change is
out of scope.

## Non-Goals

- Lowering `json_reach_share` or `header_closure_over_50` in this change.
- Touching the coverage ratchet, the layering or link gates, or any include/API.
- A per-commit compile-time gate.
- Comparing the sampled timings against a recorded median (machine variance).

## Consequences

- The enforced budget names the three costs a consumer pays (JSON reach,
  closure concentration, sampled include time), not a file-count ratio.
- A reuse extraction can raise the reference ratio without failing the gate, and
  the causal metrics only move when headers get cheaper.
- The series' own history is visible: the ratio moved 1.732 → 1.601 while the two
  new metrics are now recorded and targetable.
- `quality/header-cost.tsv` accumulates the sample history; a new heavy header is
  added to `cmake/header-cost-sample.txt` when the closure report names it.
- The pre-commit gate stays fast and machine-independent; the release bar pays
  the measurement once per release.
