# Proposal

## Why

Wave 2 (`01a3c75`, ADR 0033) took `json_reach_share` from 50.9 % to **41.8 %** and
`json_direct_carriers` to **90**. Wave 3 is the wave that crosses the 40 % ambition and removes
the payload headers that wave 2 could not list.

The six modules hold **60 direct carriers, all convertible, with no keepers**:

| Module | Direct | Convertible | Keepers |
|---|---:|---:|---|
| `hw` | 11 | 11 | — |
| `recorder` | 10 | 10 | — |
| `logging` | 10 | 10 | — |
| `hub` | 10 | 10 | — |
| `phm` | 9 | 9 | — |
| `contracts` | 10 | 10 | — |
| **total** | **60** | **60** | 0 |

Simulated effect (2026-12-12, after wave 2):

| Model | Share | Carriers |
|---|---:|---:|
| Conservative (only the parser include leaves the header) | 38.2 % | 218 |
| With `enum_traits` dropped from the converted headers | **22.3 %** | 127 |

The second row matches ADR 0032's wave-3 projection exactly (22.3 %), which is the first time
the projection and the measurement agree — the recipe is now calibrated.

## What Changes

- Convert the 60 pairs in `hw`, `recorder`, `logging`, `hub`, `phm` and `contracts`; definitions
  move into each module's units, headers declare with `json_fwd` and switch to `enum_engine`
  where they only need names.
- **`contracts` becomes a compiled library** (`STATIC`), like `core` did: its non-COM payload
  pairs compile in `src/contracts/vocabulary_json.cpp`, and the COM-facing payloads
  (`application_state`, `group_state_payload`, `recovery_notification`, `trigger_request`,
  `trigger_response`) compile in a unit added only under `NEXIGEN_ENABLE_COM`. The module rank,
  file sets and export name are unchanged.
- **Unlock the wave-2 headers that could not be listed.** The `app` settings family reaches
  `contracts/app_state.hpp` and the `metrics` sink/frame configs reach
  `hw/can/can_message.hpp`; once those carriers convert, the headers join
  `cmake/json-free-headers.txt`.
- Lower `json_direct_carriers` 90 → **30** and `json_reach_share` to the measured value
  (expected **22.3 %**); the 40 % ambition is crossed here, one wave after ADR 0032 predicted.
- Add a **coverage floor for `contracts`**: it was header-only and unscored; now its units are
  measured, so the ratchet gains a row rather than leaving a compiled module outside the ladder.
- Re-point the `header-cost` sample at the heaviest converted headers (`contracts/app_state.hpp`
  was 928 ms) and record the medians.

Not in this change: wave 4 (`core`, `sm`, `runtime`, `diagnostics`), the parser program, and any
output or API change.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None. `quality/json-out-of-line` already states the pattern, the header-only-module step and the
metric; this change executes it, so it opts out of spec deltas (`skip_specs: true`).

## Impact

- **Performance / latency / memory:** none at run time. Cold-path payload JSON moves into
  compiled units; no hot path, allocation or atomic.
- **Compile time:** the 60 headers drop to the 0.1–0.5 s band; `contracts` payload headers are
  included by exec, sm, phm and the app facade, so the aggregate effect is broad.
- **Observability:** none.
- **APIs:** no signature change. `contracts` gains an archive; consumers already link it. COM and
  non-COM configurations both keep working: the COM-facing definitions exist only in COM builds.
- **Code:** 60 headers in six modules, `src/contracts/CMakeLists.txt` (INTERFACE → STATIC), the
  COM-gated unit, `src/{hw,recorder,logging,hub,phm}/*_json.cpp`, `cmake/json-free-headers.txt`,
  `quality/build-budget.tsv`, `quality/ratchet.tsv` (contracts floor), `cmake/header-cost-sample.txt`.
- **Docs:** ADR (next free number), `TODO.md` (wave 4), `CHANGELOG.md`, `GLOSSARY` if the
  contracts description changes.

## Measured effect (expected, to be replaced by the measurement)

- `json_reach_share` 41.8 % → **≈22.3 %**; `json_direct_carriers` 90 → **30**; the 40 % ambition
  is satisfied.
- The wave-2 non-listable headers join the JSON-free list, raising it from 137 toward ~150.
