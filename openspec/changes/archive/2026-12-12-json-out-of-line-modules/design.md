# Design

## Context

See `proposal.md` for the distribution and the ladder. Constraints:

- The `com` module already proves the pattern end to end: 22 headers include `json_fwd`, none
  include the parser, and the definitions live in `src/com/**` units. `core` proves the
  header-only → compiled step.
- Templates cannot be compiled: `to_json(WorkerThread<Body>)` and four similar pairs must stay
  inline; they are 5 of the 222 public direct carriers.
- The reachable floor is structural, not a matter of effort: 17 direct carriers at baseline (18
  after `chrono/composite_sink.hpp` becomes explicit) are parsers, template pairs or
  `Result<json>` APIs, and they are included widely enough that converting every pair still
  leaves 72 of 570 public headers reaching the parser.
- `enum_traits.hpp` remains the glue for headers that keep an inline pair; converting a header
  means declaring with `json_fwd` and moving the body, not changing the mandate.

## Goals / Non-Goals

**Goals:**

- A repeatable per-module recipe with measured deltas.
- Wave 1 in this change: `exec`, `chrono`, `canopen` (68 direct carriers plus 3 headers that
  reached the parser only through a project header; share 67.2 → **50.9 %**).
- A metric that makes each wave visible, and a target that the program can actually reach.

**Non-Goals:**

- Waves 2–4 (listed, not executed).
- The parser program that would be needed to go below the pair program's floor (post-wave
  projection 12.6 %).
- Converting template pairs.
- Companion `*_json.hpp` headers (explicitly forbidden by the spec).
- Any change to output, types or namespaces.

## Decisions

### D1. The wave order is measured, not chosen

Waves are ordered by convertible count and measured carrier delta:

| Wave | Modules | Converted | Delta | Share | Opened as |
|---|---|---:|---:|---:|---|
| 1 | exec, chrono, canopen | 68 | 67 | 50.9 % (measured) | this change |
| 2 | tracing, metrics, synchro, app | 65 | 65 | 41.8 % | follow-up |
| 3 | hw, recorder, logging, hub, phm, contracts | 59 | 59 | 22.3 % | follow-up (contracts becomes compiled) |
| 4 | core, sm, runtime, diagnostics | 13 | 13 | 12.6 % floor | follow-up |

The deltas are measured by simulation over the include graph, not estimated. Wave 1 removes 68
direct includes but the delta is 67 because `chrono/composite_sink.hpp` (a template pair) must
name the parser explicitly once it no longer arrives through `snapshot.hpp`. The original ladder
(66/18/64.0 %, floor 55.4 %) simulated keeping `enum_traits.hpp` in the converted header, which
the `json-free` gate forbids; ADR 0032 records the measured correction.

### D2. Mechanical recipe per header

For each converted header:

1. replace `#include <nlohmann/json.hpp>` with `<nlohmann/json_fwd.hpp>`;
2. keep `#include <nexigen/core/enum_traits.hpp>` only if the header still *uses* the machinery
   in an inline function; otherwise include `enum_engine.hpp` for names;
3. change the pair's definition to a declaration;
4. add the definition to the module's `src/<module>/<name>_json.cpp` (or an existing grouping
   unit), including `enum_traits` for the machinery;
5. add the header to `cmake/json-free-headers.txt` when its project closure is parser-free (a
   later wave may still own the last carrier);
6. lower `json_direct_carriers` and, after the wave, `json_reach_share` to the measured values.

A scripted audit (`git grep 'nlohmann/json.hpp' include/nexigen/<module>`) checks the module is
clean after its wave.

### D3. Where the definitions live

One unit per module is enough for the enum pairs; a module with many struct pairs may group by
area (`exec/state/state_json.cpp`). The rule is the module's library, not a new target, and not a
new public header.

### D4. Metrics and targets

- `json_direct_carriers`: 222 now, 155 after wave 1, floor 18. Ceiling 222, target 18 dated
  2028-06-30.
- `json_reach_share`: target 12.6 % dated 2028-06-30 (the post-wave projection of the program's
  floor); 60 % is crossed by wave 1 and 40 % by wave 3, both recorded in the ADR; the parser
  program would be needed only to go below the floor.
- Both shrink-only with the usual monotonicity; a wave lowers both ceilings in its own commit.

### D5. Header-only modules

`contracts` (wave 3) is the only header-only module in the ladder; it becomes `STATIC` with one
or two `*_json.cpp` units, exactly as `core` did. Its rank (3) and include interface do not
change; the packaging archive scenario already says "every compiled module".

### D6. Verification per wave

- `json-free` gate: a converted header joins the list as soon as its project closure is
  parser-free; a direct parser include is forbidden immediately.
- `json_direct_carriers` and `json_reach_share` drop to the measured values.
- `header-cost` sample: add the two heaviest converted headers per wave; their medians should
  drop sharply (the wave-1 samples measure 0.50–0.61 s against 0.98 s for `suite_manifest`, and a
  small converted vocabulary header measures about 0.45 s). The criterion is the relative drop,
  because the absolute time still carries the rest of the closure.
- Coverage: the new units are scored in their module; the existing round-trip tests cover them;
  floors are re-measured, never lowered.
- Installed-package consumer: one translation unit per module that calls a converted pair must
  link against the installed prefix.

## Risks / Trade-offs

- **[A converted header still reaches JSON through another carrier]** → expected; a header joins
  the JSON-free list only when its closure is parser-free, which may be a later wave. That is why
  the direct-carrier metric exists and why the share steps.
- **[The wave is large (71 headers, 68 of them direct carriers)]** → the recipe is mechanical and
  each module is a separate commit; the gate catches a missed declaration, the build catches a
  missing definition.
- **[Moving a struct's field parsing out of line changes nothing for a consumer that serialises]** →
  true and accepted: the consumer who serialises pays either way; the consumer who only includes
  the header wins.
- **[`contracts` becoming compiled in wave 3]** → same step as `core`, measured; the packaging
  scenario is already generalised.
- **[The original 40 % ambition looks abandoned]** → the measured pair program meets it in wave 3;
  the ADR records the 12.6 % floor below it and the parser program needed to go further.

## Migration Plan

1. Record the audit baseline: 222 public direct carriers, 205 convertible, 17 keepers, 383 shared
   carriers, per-module lists.
2. Convert `exec` (24), then `chrono` (23), then `canopen` (21); each is one commit with the
   module's units, the JSON-free list and the direct-carrier ceiling.
3. Lower `json_reach_share` to the measured 50.9 and re-scope the target; re-run the sample cost.
4. Add waves 2–4 to `TODO.md` with their measured numbers; write the ADR.
5. Rollback: each module commit is independent; reverting restores the inline pair and raises the
   ceilings with it.

## Open Questions

- Whether wave 3's `contracts` should be compiled as one library with `core` (they share the JSON
  machinery) or keep its own archive. Leaning own archive: rank and ownership stay clean.
- Whether the parser program (below the 12.6 % floor) should compile `json_field`/`settings_io` or move the settings
  loaders to opaque readers. Deferred to its own proposal.
