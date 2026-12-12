# Design

## Context

See `proposal.md` for the measured history. Constraints:

- `quality/build-budget.tsv` has four columns (`metric`, `value`, `target`, `target_date`);
  `check_build_budget.py` already accepts `-` for a missing target (NaN) and only enforces the
  dated target when the date has passed. Removing a target is therefore a data change plus one
  code path, not a new format.
- `cmake/check_json_free.py` already builds the project include graph and follows
  `nlohmann` includes; the closure computation for the two new metrics is the same walk and
  should be shared, not duplicated.
- The heavy headers are known from the series: `app/detail/application_impl_definitions.hpp`
  (194), `app/detail/application_impl.hpp` (193), `app/policies/iceoryx2_policy.hpp` (141),
  `app/telemetry_core.hpp` (125), `metrics/meter.hpp` (66), `exec/instance/detail/instance_stop.hpp`
  (111).
- Compile-time measurement is machine- and load-dependent; a per-commit gate would be flaky.

## Goals / Non-Goals

**Goals:**

- Enforced targets that a consumer's build cost actually tracks.
- The ratio keeps its value as a reference without punishing reuse.
- A recorded, reproducible cost measurement for the sample.

**Non-Goals:**

- Lowering any of the new metrics in this change (that is `json-out-of-line-core` or a later
  work item).
- Touching the coverage ratchet or the layering/link gates.
- A per-commit compile-time gate.
- Changing the 1.4 target for any other metric.

## Decisions

### D1. Why the ratio stops being a target

The evidence is in the proposal: the series improved structure while the ratio rose from 1.732
to 1.601, and the number can be lowered by adding empty translation units. A metric that
rewards the wrong action is worse than no metric. It stays as a reference ceiling because a
sudden jump (for example 200 new public headers) is still a signal worth failing on.

### D2. `json_reach_share`

Computed as:

```
public  = headers under include/nexigen not under detail/ and not a shim
carrier = header whose closure (project includes only) contains a direct
          #include <nlohmann/json.hpp>
share   = 100 * |carrier| / |public|
```

Measured today: 402 / 570 = **70.5 %**. Ceiling 70.5, target 40 by 2027-06-30, shrink-only.
The walk reuses `check_json_free.load_graph`; the budget check imports it the same way the
link check imports the layering scanner.

*Alternative:* count direct includers only (227 today). Rejected: the consumer pays for the
transitive path, and the direct count hides a carrier behind an umbrella header.

### D3. `header_closure_over_50`

Same graph walk, counting public headers whose closure exceeds 50. Measured today: **23**.
Ceiling 23, target 12 by 2027-06-30. The threshold 50 is a recorded constant with a comment
(median closure is 6, the wide tail starts around 50).

### D4. Sampled include cost

`cmake/header-cost-sample.txt` lists 24 headers: one representative per module (18) plus the
six heaviest. `cmake/measure_header_cost.py` takes a build directory, reads that TU's flags
from `compile_commands.json`, compiles each sample header standalone with `-fsyntax-only`
three times, keeps the best, and writes `quality/header-cost.tsv`:

```
# header	median_ms	p95_ms	max_ms	compiler	flags	date
```

`release_bar.py` gains a `header-cost` row that runs the measurement into a temporary file and
passes when every sample is under the hard bound (5 000 ms) and the file was produced; it does
not compare against the recorded medians (machine variance).

*Alternative:* a ratchet on the medians. Rejected for now: CI runners vary by more than the
improvements we would chase; the TSV history is the comparison.

### D5. Budget rows after the change

```
public_headers          570   -   -
header_ratio            1.601 -   -
json_reach_share        70.5  40.0  2027-06-30
header_closure_over_50  23    12    2027-06-30
incremental_p95_ms      ...   -   -
```

`public_headers` and `header_ratio` keep the shrink-only ceiling semantics (a lower value must
lower the ceiling in the same change); the two new rows add the dated target enforcement the
budget parser already supports.

### D6. Shared graph walk

The closure helper moves into a small module used by `check_json_free.py`,
`check_build_budget.py` and (optionally) `check_header_closure.py`, so the three gates cannot
disagree about what "closure" means. The refactor is mechanical and covered by their existing
self-tests.

### D7. Documentation

`docs/agents/quality-gates.md` gets the three metrics in the budget section with their
definitions; `docs/agents/architecture-rules.md` rule 7.3 is reworded from "fan-in and ratio"
to "fan-in, JSON reachability and closure concentration"; the ADR records why the ratio lost
its target and what replaced it.

## Risks / Trade-offs

- **[The JSON share is a proxy, not a time]** → it is deterministic and moves with the same
  work; the sampled cost shows the seconds, the share shows the population.
- **[The sample can drift from the real heavy set]** → the six heavy headers are re-chosen
  when a new one appears in the closure report; the TSV records the list.
- **[A dated target fails CI the day it passes]** → same mechanism as the coverage floors and
  the previous ratio target; the date is deliberately in the future and the target is reachable
  by the planned `json-out-of-line-core` work.
- **[Removing the ratio target looks like giving up]** → the ADR records the measured history
  and the gaming argument; the ceiling stays, so a sudden surface jump still fails.
- **[Sharing the graph walk touches three gates]** → one commit, their self-tests are the
  guard, and the metric values are compared before and after the refactor.

## Migration Plan

1. Move the closure helper into the shared module and re-run the three gates; values must be
   identical.
2. Add the two metrics to the budget check with their self-test cases; set the ceilings to the
   measured values; strip the ratio's target in the same commit.
3. Add the sample list, the measurement script and the initial `quality/header-cost.tsv`.
4. Add the release-bar row; run it once and record the numbers in the ADR.
5. Docs, changelog, full validation.
6. Rollback: the budget rows and the code are one commit each; reverting restores the 1.4
   target row and the previous parser.

## Open Questions

- Whether the JSON share target 40 % is reachable without `json-out-of-line-core`; the first
  measurement after that change will say. If not, the target date moves with a reason rather
  than the value being relaxed.
- Whether the sampled cost should also cover a non-PCH consumer (an installed-package build).
  Leaning yes later; for now the sample compiles with the library flags from a build directory,
  which mirrors the in-tree consumer.
