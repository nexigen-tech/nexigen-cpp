# Proposal

## Why

`json-out-of-line-core` (ADR 0031) proved the pattern on the two widest vocabulary headers and
took `json_reach_share` from 70.5 % to 67.2 %. The rest of the tree is the same shape: **222
public headers include `nlohmann/json.hpp` directly**, and **205 of them can declare a
non-template `to_json`/`from_json` pair with `json_fwd`** and compile its definition into the
module's library. `com` already works this way (22 `json_fwd` headers, zero full includes, definitions in
`src/com/**`).

This change opens the module-wide program: it fixes the pattern in the rules, adds the metric
that tracks a wave immediately, re-scopes the target to what the program can actually reach, and
executes **wave 1**.

## Measured distribution (2026-12-12)

Direct JSON carriers and convertible pairs per module:

| Module | Direct | Convertible (non-template pair) |
|---|---:|---:|
| exec | 25 | 24 |
| tracing | 24 | 20 |
| chrono | 23 | 23 |
| canopen | 21 | 21 |
| metrics | 18 | 16 |
| app | 16 | 14 |
| synchro | 15 | 15 |
| core | 12 | 8 |
| hw | 11 | 11 |
| contracts | 10 | 10 |
| hub | 10 | 10 |
| logging | 10 | 9 |
| recorder | 10 | 10 |
| phm | 9 | 9 |
| sm | 4 | 4 |
| runtime | 3 | 0 |
| diagnostics | 1 | 1 |
| **total** | **222** | **205** |

Two facts decide the plan:

1. **The share moves in steps, not per header.** Converting a module removes its direct includes
   and the `enum_traits.hpp` path, so wave 1 drops the share by 16.3 points: 53 of the 68 converted
   headers reached the parser through `enum_traits.hpp`. Measured and projected waves (the
   `Carriers` column is the numerator of the share):
   | Wave | Modules (convertible) | Converted | Carriers | Share |
   |---|---|---:|---:|---:|
   | 1 | exec, chrono, canopen (68) | 68 | 290 | 50.9 % (measured) |
   | 2 | tracing, metrics, synchro, app (65) | 133 | 238 | 41.8 % |
   | 3 | hw, recorder, logging, hub, phm, contracts (59) | 192 | 127 | 22.3 % |
   | 4 | core, sm, runtime, diagnostics (13) | 205 | 72 | **12.6 % floor** |
2. **The floor of this program is 12.6 %, reached by converting all 205 pairs.** The 18 remaining
   direct carriers (`core/json_field.hpp`, `core/settings_io.hpp`, `core/pch.hpp`, the module
   settings loaders, the template pairs and the `Result<json>` file API) are included widely enough
   to keep 72 public headers reaching the parser. Going below that means moving *parsing* out of
   headers as well — a different program (compiled settings loaders and field readers), not a pair
   move.

So the 40 % target from ADR 0030 is re-scoped honestly: the pair program's target is **12.6 %**
(dated), and it already meets the 60 % milestone in wave 1 and the 40 % direction in wave 3. The
parser program is recorded as the only way below the floor, not as a prerequisite for 40 %.

## What Changes

- **Pattern as a rule**: a public header of any module declares its JSON surface with
  `<nlohmann/json_fwd.hpp>` and defines it in the module's library; a module that is header-only
  becomes compiled (as `core` did) when it needs the definitions.
- **A second metric**: `json_direct_carriers` — the number of public headers that include the
  parser directly (222 today). It moves **immediately** when a header is converted, so a wave's
  progress is visible instead of waiting for the closure share to step.
- **Wave 1**: convert the 68 non-template pairs of `exec`, `chrono` and `canopen` into their
  modules' compiled units; headers declare with `json_fwd`. Measured effect: 67.2 % → **50.9 %**,
  direct carriers 222 → 155.
- **Target re-scope**: `json_reach_share` target 40 → **12.6 %** dated 2028-06-30;
  `json_direct_carriers` ceiling 222, target 18 (the non-convertible floor) dated 2028-06-30; the
  60 % milestone is crossed by wave 1 and the 40 % direction by wave 3, both recorded in the ADR.
- Waves 2–4 are listed with their measured deltas in `TODO.md` and the ADR, each to be opened as
  its own change.

Not in this change: waves 2–4, the parser program (settings loaders, `json_field`), template JSON
(5 headers, cannot be compiled), and any output or API change.

## Capabilities

### New Capabilities

- `quality/json-out-of-line`: the module pattern (declare in the header, compile in the module),
  the direct-carrier metric, the wave ladder and the floor, and the rule that a definition is
  never moved into a companion header (which would satisfy the share without helping a consumer).

### Modified Capabilities

None. `core/json-declarations` stays the precedent; this capability generalises it to every
module.

## Impact

- **Performance / latency / memory:** none at run time. Cold-path JSON definitions move between
  translation units; no hot path, allocation or atomic.
- **Compile time:** the converted vocabulary headers drop sharply (the sampled
  `exec/suite/suite_manifest.hpp` halves from 980.4 ms to 494.1 ms; the two new heavy samples
  measure 0.50–0.61 s, and a small converted enum about 0.45 s). The relative drop and the closure
  share are the evidence; the absolute band depends on the rest of the closure.
- **Observability:** none.
- **APIs:** no signature change; consumers link the module (they already do). A module that was
  header-only (`contracts`, wave 3) gains an archive, the same step `core` took.
- **Code (wave 1):** 68 direct + 3 project-header-only headers in `exec`, `chrono`, `canopen`;
  their `src/<module>` units;
  `cmake/json-free-headers.txt`, `quality/build-budget.tsv`, `cmake/header-cost-sample.txt`
  (add the converted heavy ones).
- **Docs:** ADR (next free number), `docs/agents/architecture-rules.md`,
  `docs/agents/quality-gates.md`, `TODO.md` (waves 2–4), `CHANGELOG.md`, GLOSSARY.

## Measured effect (wave 1)

- `json_reach_share` 67.2 % → **50.9 %**; `json_direct_carriers` 222 → **155**.
- 68 direct carriers plus 3 headers that reached the parser only through a project header stop
  pulling it; `exec/suite/suite_manifest.hpp` standalone halves from 980.4 ms to 494.1 ms.
- The program's floor (12.6 %) and the parser program that would go below it are recorded instead
  of being discovered later.
