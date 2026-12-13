# Design

## Context

See `proposal.md` for the baseline. Facts that shape this last wave:

- All four modules are already compiled libraries, so no structural change is needed: the wave
  only adds units and moves definitions.
- `core` is the sensitive one: `enum_traits` (the glue), `json_field` and `settings_io` (parsers)
  and `pch` (a prelude) must stay carriers; the other eight headers are vocabulary with
  non-template pairs.
- `runtime`'s two `*_json` headers exist to be JSON and stay; only `thread_management_json` has a
  convertible pair beyond that.
- The measured projection (10.9 %) is below both budget targets (12.6 % and 18), so the wave can
  end the ladder at the floor instead of another projection.

## Goals / Non-Goals

**Goals:**

- Convert 14 headers; measured share ≈10.9 %, direct carriers 17.
- Close the programme with a documented floor and the keeper list.
- Keep every existing gate and floor green.

**Non-Goals:**

- The parser program (the only path below 10.9 %).
- Converting the 17 keepers (template pairs, parsers, prelude, JSON helpers).
- Any output, API, namespace or rank change.
- Changing the JSON mandate.

## Decisions

### D1. Units by area, not by header

- `src/core/vocabulary_json.cpp` — `app_id`, `concurrency_policy`, `diagnostic_event`,
  `diagnostic_kind`, `diagnostic_source`, `settings_diagnostic`, `settings_paths`,
  `settings_source`.
- `src/sm/vocabulary_json.cpp` — the four enum pairs (`LsmActionType`, `RootFG`,
  `UpdateAction`, `UpdateResult`); the struct pairs were already compiled in the existing units.
- `src/runtime/thread_management_json.cpp` — extend the existing unit.
- `src/diagnostics/vocabulary_json.cpp` — `stopwatch_state`.

One unit per module keeps the link surface small and mirrors waves 1–3. If a module's core unit
grows past a comfortable size, split by area later; the rule is the module's library.

### D2. The keepers are documented, not silently left

The six keepers in these modules get a line in the ADR with the reason (glue, parser, prelude,
JSON-by-design). The 11 stragglers in other modules (`tracing` 4, `app` 2, `metrics` 2,
`chrono` 1, `exec` 1, `logging` 1) are listed too, so the "17 remaining" number is explained
rather than asserted.

### D3. The ladder ends at the floor

`json_reach_share` and `json_direct_carriers` ceilings are set to the measured values, and their
targets are updated to the achieved floor (10.9 % and 17) so no dated target remains that the
programme cannot meet. Any future reduction is a new programme (the parser work), and the ADR
says so explicitly.

*Alternative:* keep 12.6 % as the target with its date. Rejected: the number would be met and
then sit as a stale aspiration; the budget's semantics are "the ceiling is the truth".

### D4. Verification

- `json-free` list grows by the 14; the gate proves each header reaches neither the parser nor
  `enum_traits`.
- Coverage: the new units are scored in `core` (97.4), `sm` (97.1), `runtime` (97.4) and
  `diagnostics` (93.4); the existing round-trip tests cover the definitions; a floor is
  re-measured, never lowered.
- `header-cost` sample: add the heaviest converted headers and record the medians.
- Both COM and non-COM packages build and the consumer test calls a converted pair per module.

## Risks / Trade-offs

- **[`core` is the most included module]** → the converted headers are vocabulary enums and
  settings types; their JSON is cold path. The closure budget and the sample cost show the
  effect.
- **[A settings type's JSON moves out of line and a consumer relied on the inline definition]** →
  the definition is in `nexigen::core`, which every consumer links; the golden tests and the
  packaging consumer prove it.
- **[The target update looks like moving the goalposts]** → it is the opposite: the target moves
  to the measured floor because the programme is complete; the ADR records the ladder and the
  parser program as the only remaining path.
- **[The leftover 17 look like unfinished work]** → they are listed with reasons; the budget's
  target equals the count, so the gate enforces "no regression" rather than an impossible goal.

## Migration Plan

1. Record the baseline and the keeper list.
2. `core` commit, then `sm`, then `runtime`, then `diagnostics`; each lowers the direct ceiling.
3. Measure, set both ceilings and targets to the measured values, re-run the sample.
4. Build both packages, run the four module suites and the coverage gates.
5. Write the ADR, mark the programme complete in `TODO.md`, changelog, validate.
6. Rollback: each module commit is independent; reverting restores its inline pairs and raises
   the ceilings with it.

## Open Questions

- Whether to open the parser program at all. The current targets are met; the remaining 17
  carriers are cheap relative to a parser rewrite. Leaning "record it as optional and revisit
  only if a consumer's build cost demands it".
- Whether `core/pch.hpp` should count as a carrier at all (it is a precompile prelude, not a
  consumer include). A metric definition question for the next ADR; changing it now would
  re-baseline the ladder.
