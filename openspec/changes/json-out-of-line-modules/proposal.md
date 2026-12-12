# Proposal

## Why

`json-out-of-line-core` (ADR 0031) proved the pattern on the two widest vocabulary headers and
took `json_reach_share` from 70.5 % to 67.2 %. The rest of the tree is the same shape: **225
public headers include `nlohmann/json.hpp` directly**, and **205 of them define a non-template
`to_json`/`from_json` pair** that can be declared with `json_fwd` and compiled into the module's
library. `com` already works this way (22 `json_fwd` headers, zero full includes, definitions in
`src/com/**`).

This change opens the module-wide program: it fixes the pattern in the rules, adds the metric
that tracks a wave immediately, re-scopes the target to what the program can actually reach, and
executes **wave 1**.

## Measured distribution (2026-12-12)

Direct JSON carriers and convertible pairs per module:

| Module | Direct | Convertible (non-template pair) |
|---|---:|---:|
| exec | 25 | 23 |
| tracing | 24 | 20 |
| chrono | 23 | 22 |
| canopen | 21 | 21 |
| metrics | 18 | 16 |
| app | 16 | 14 |
| synchro | 15 | 15 |
| core | 12 | 8 |
| hw | 11 | 11 |
| contracts | 10 | 10 |
| hub | 10 | 10 |
| logging | 10 | 10 |
| recorder | 10 | 10 |
| phm | 9 | 9 |
| sm | 4 | 4 |
| runtime | 3 | 1 |
| diagnostics | 1 | 1 |
| **total** | **225** | **205** |

Two facts decide the plan:

1. **The share moves in steps, not per header.** Converting one module's pairs removes far fewer
   carriers than the number converted, because the converted headers still reach JSON through the
   other carriers they include (`exec` 23 converted → −5 carriers; `chrono` 22 → −9). Waves:
   | Wave | Modules (convertible) | Converted | Carriers | Share |
   |---|---|---:|---:|---:|
   | 1 | exec, chrono, canopen (66) | 66 | 365 | 64.0 % |
   | 2 | tracing, metrics, synchro, app (65) | 131 | 341 | 59.8 % |
   | 3 | hw, recorder, logging, hub, phm, contracts (60) | 191 | 326 | 57.2 % |
   | 4 | core, sm, runtime, diagnostics (14) | 205 | 316 | **55.4 % floor** |
2. **The floor of this program is 55.4 %, not 40 %.** Even converting all 205 pairs leaves 20
   direct carriers (`core/json_field.hpp`, `core/settings_io.hpp`, the module settings loaders,
   `metrics`, `exec`, `tracing`, `app`, `runtime`), and those are included widely enough to keep
   316 public headers reaching the parser. Reaching 40 % means moving *parsing* out of headers as
   well — a different program (compiled settings loaders and field readers), not a pair move.

So the 40 % target from ADR 0030 is re-scoped honestly: the pair program's target is **55.4 %**
(dated), with 60 % as the wave-2 milestone, and 40 % recorded as requiring the parser program.

## What Changes

- **Pattern as a rule**: a public header of any module declares its JSON surface with
  `<nlohmann/json_fwd.hpp>` and defines it in the module's library; a module that is header-only
  becomes compiled (as `core` did) when it needs the definitions.
- **A second metric**: `json_direct_carriers` — the number of public headers that include the
  parser directly (225 today). It moves **immediately** when a header is converted, so a wave's
  progress is visible instead of waiting for the closure share to step.
- **Wave 1**: convert the 66 non-template pairs of `exec`, `chrono` and `canopen` into their
  modules' compiled units; headers declare with `json_fwd`. Measured effect: 67.2 % → **64.0 %**,
  direct carriers 225 → 159.
- **Target re-scope**: `json_reach_share` target 40 → **55.4 %** dated 2028-06-30;
  `json_direct_carriers` ceiling 225, target 20 (the non-convertible floor) dated 2028-06-30; the
  60 % milestone is recorded in the ADR as wave 2's outcome.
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
- **Compile time:** each converted vocabulary header drops from ~0.4–0.9 s to ~0.1–0.4 s; the
  sampled cost and the closure share are the evidence.
- **Observability:** none.
- **APIs:** no signature change; consumers link the module (they already do). A module that was
  header-only (`contracts`, wave 3) gains an archive, the same step `core` took.
- **Code (wave 1):** 66 headers in `exec`, `chrono`, `canopen`; their `src/<module>` units;
  `cmake/json-free-headers.txt`, `quality/build-budget.tsv`, `cmake/header-cost-sample.txt`
  (add the converted heavy ones).
- **Docs:** ADR (next free number), `docs/agents/architecture-rules.md`,
  `docs/agents/quality-gates.md`, `TODO.md` (waves 2–4), `CHANGELOG.md`, GLOSSARY.

## Measured effect (wave 1)

- `json_reach_share` 67.2 % → **64.0 %**; `json_direct_carriers` 225 → **159**.
- 66 headers stop pulling the parser, each saving the measured 0.4–0.6 s of standalone cost.
- The program's floor (55.4 %) and the reason 40 % is out of reach are recorded instead of being
  discovered later.
