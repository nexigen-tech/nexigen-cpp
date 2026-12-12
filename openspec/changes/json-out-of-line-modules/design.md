# Design

## Context

See `proposal.md` for the distribution and the ladder. Constraints:

- The `com` module already proves the pattern end to end: 22 headers include `json_fwd`, none
  include the parser, and the definitions live in `src/com/**` units. `core` proves the
  header-only → compiled step.
- Templates cannot be compiled: `to_json(WorkerThread<Body>)` and four similar pairs must stay
  inline; they are 5 of the 225 direct carriers.
- The reachable floor is structural, not a matter of effort: 20 direct carriers are parsing
  headers (`json_field`, `settings_io`, module settings loaders, metrics/exec/tracing internals)
  included widely enough that converting every pair still leaves 316 of 570 public headers
  reaching the parser.
- `enum_traits.hpp` remains the glue for headers that keep an inline pair; converting a header
  means declaring with `json_fwd` and moving the body, not changing the mandate.

## Goals / Non-Goals

**Goals:**

- A repeatable per-module recipe with measured deltas.
- Wave 1 in this change: `exec`, `chrono`, `canopen` (66 pairs, share 67.2 → 64.0 %).
- A metric that makes each wave visible, and a target that the program can actually reach.

**Non-Goals:**

- Waves 2–4 (listed, not executed).
- The parser program that would be needed for the 40 % ambition.
- Converting template pairs.
- Companion `*_json.hpp` headers (explicitly forbidden by the spec).
- Any change to output, types or namespaces.

## Decisions

### D1. The wave order is measured, not chosen

Waves are ordered by convertible count and measured carrier delta:

| Wave | Modules | Converted | Delta | Share | Opened as |
|---|---|---:|---:|---:|---|
| 1 | exec, chrono, canopen | 66 | 18 | 64.0 % | this change |
| 2 | tracing, metrics, synchro, app | 65 | 24 | 59.8 % | follow-up |
| 3 | hw, recorder, logging, hub, phm, contracts | 60 | 15 | 57.2 % | follow-up (contracts becomes compiled) |
| 4 | core, sm, runtime, diagnostics | 14 | 10 | 55.4 % floor | follow-up |

The deltas are measured by simulation over the include graph, not estimated.

### D2. Mechanical recipe per header

For each converted header:

1. replace `#include <nlohmann/json.hpp>` with `<nlohmann/json_fwd.hpp>`;
2. keep `#include <nexigen/core/enum_traits.hpp>` only if the header still *uses* the machinery
   in an inline function; otherwise include `enum_engine.hpp` for names;
3. change the pair's definition to a declaration;
4. add the definition to the module's `src/<module>/<name>_json.cpp` (or an existing grouping
   unit), including `enum_traits` for the machinery;
5. add the header to `cmake/json-free-headers.txt`;
6. lower `json_direct_carriers` and, after the wave, `json_reach_share` to the measured values.

A scripted audit (`git grep 'nlohmann/json.hpp' include/nexigen/<module>`) checks the module is
clean after its wave.

### D3. Where the definitions live

One unit per module is enough for the enum pairs; a module with many struct pairs may group by
area (`exec/state/state_json.cpp`). The rule is the module's library, not a new target, and not a
new public header.

### D4. Metrics and targets

- `json_direct_carriers`: 225 now, 159 after wave 1, floor 20. Ceiling 225, target 20 dated
  2028-06-30.
- `json_reach_share`: target 55.4 % dated 2028-06-30 (the program's floor); 60 % is the wave-2
  milestone recorded in the ADR; the earlier 40 % is recorded as requiring the parser program.
- Both shrink-only with the usual monotonicity; a wave lowers both ceilings in its own commit.

### D5. Header-only modules

`contracts` (wave 3) is the only header-only module in the ladder; it becomes `STATIC` with one
or two `*_json.cpp` units, exactly as `core` did. Its rank (3) and include interface do not
change; the packaging archive scenario already says "every compiled module".

### D6. Verification per wave

- `json-free` gate: converted headers on the list, parser include forbidden.
- `json_direct_carriers` and `json_reach_share` drop to the measured values.
- `header-cost` sample: add the two heaviest converted headers per wave; their medians should
  fall to the 0.1–0.4 s band.
- Coverage: the new units are scored in their module; the existing round-trip tests cover them;
  floors are re-measured, never lowered.
- Installed-package consumer: one translation unit per module that calls a converted pair must
  link against the installed prefix.

## Risks / Trade-offs

- **[A converted header still reaches JSON through another carrier]** → expected; that is why the
  share steps and why the direct-carrier metric exists.
- **[The wave is large (66 headers)]** → the recipe is mechanical and each module is a separate
  commit; the gate catches a missed declaration, the build catches a missing definition.
- **[Moving a struct's field parsing out of line changes nothing for a consumer that serialises]** →
  true and accepted: the consumer who serialises pays either way; the consumer who only includes
  the header wins.
- **[`contracts` becoming compiled in wave 3]** → same step as `core`, measured; the packaging
  scenario is already generalised.
- **[The 40 % ambition looks abandoned]** → the ADR records the floor and the parser program; the
  target is set to a number the program can meet.

## Migration Plan

1. Record the audit baseline: 225 direct carriers, 383 shared carriers, per-module lists.
2. Convert `exec` (23), then `chrono` (22), then `canopen` (21); each is one commit with the
   module's units, the JSON-free list and the direct-carrier ceiling.
3. Lower `json_reach_share` to the measured 64.0 and re-scope the target; re-run the sample cost.
4. Add waves 2–4 to `TODO.md` with their measured numbers; write the ADR.
5. Rollback: each module commit is independent; reverting restores the inline pair and raises the
   ceilings with it.

## Open Questions

- Whether wave 3's `contracts` should be compiled as one library with `core` (they share the JSON
  machinery) or keep its own archive. Leaning own archive: rank and ownership stay clean.
- Whether the parser program (40 %) should compile `json_field`/`settings_io` or move the settings
  loaders to opaque readers. Deferred to its own proposal.
