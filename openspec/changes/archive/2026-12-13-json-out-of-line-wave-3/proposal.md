# Proposal

## Why

Wave 2 (`01a3c75`, ADR 0033) took `json_reach_share` from 50.9 % to **41.8 %** and
`json_direct_carriers` to **90**. Wave 3 is the wave that crosses the 40 % ambition and converts
the remaining payload carriers. The wave-2 headers that could not be listed do not unlock here;
their carriers are still in wave 4 (ADR 0034).

The six modules hold **60 direct carriers: 59 convertible and one keeper**
(`logging/log_daemon_config.hpp`, a settings loader rather than a pair header):

| Module | Direct | Convertible | Keepers |
|---|---:|---:|---|
| `hw` | 11 | 11 | — |
| `recorder` | 10 | 10 | — |
| `logging` | 10 | 9 | 1 |
| `hub` | 10 | 10 | — |
| `phm` | 9 | 9 | — |
| `contracts` | 10 | 10 | — |
| **total** | **60** | **59** | **1** |

Simulated effect (2026-12-12, after wave 2):

| Model | Share | Carriers |
|---|---:|---:|
| Conservative (only the parser include leaves the header) | 38.2 % | 218 |
| With `enum_traits` dropped from the converted headers | **22.3 %** | 127 |

The refined simulation matches ADR 0032's wave-3 share projection (22.3 %). The measured wave
converted 59 pairs and finished at **20.9 % / 31 direct carriers**: the converted closures shed
more parser carriers than the simulation assumed, and the direct count is 31 rather than 30
because of the `logging` keeper (ADR 0034).

## What Changes

- Convert the 59 convertible pairs in `hw`, `recorder`, `logging`, `hub`, `phm` and
  `contracts`; definitions move into each module's units, headers declare with `json_fwd` and
  switch to `enum_engine` where they only need names. `logging/log_daemon_config.hpp` keeps the
  parser (it is a settings loader, not a pair header).
- **`contracts` becomes a compiled library** (`STATIC`), like `core` did: all ten payload pairs
  compile in `src/contracts/vocabulary_json.cpp`. None of the five COM-facing payloads
  (`application_state`, `group_state_payload`, `recovery_notification`, `trigger_request`,
  `trigger_response`) defines a JSON pair, so there is no COM-gated unit. The module rank,
  file sets and export name are unchanged.
- **Verify the wave-2 headers that could not be listed.** Re-run the audit after `contracts` and
  `hw`; no wave-2 header becomes clean (the `app` settings family still reaches
  `app/supervision_settings.hpp`, `core/settings_paths.hpp` and `core/app_id.hpp`; the `metrics`
  configs still reach `core/app_id.hpp`, `metrics/metric_record.hpp`,
  `metrics/instrument_helpers.hpp` and `core/settings_diagnostic.hpp`). They stay out and are
  recorded in ADR 0034; they join when wave 4 converts those carriers.
- Lower `json_direct_carriers` 90 → **31** and `json_reach_share` to the measured **20.9 %**;
  the 40 % ambition is crossed here, one wave after ADR 0032 predicted.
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
- **Compile time:** the 59 headers drop to the 0.1–0.5 s band; `contracts` payload headers are
  included by exec, sm, phm and the app facade, so the aggregate effect is broad.
- **Observability:** none.
- **APIs:** no signature change. `contracts` gains an archive; consumers already link it. COM and
  non-COM configurations both keep working because the COM-facing headers define no pairs.
- **Code:** 59 headers in six modules, `src/contracts/CMakeLists.txt` (INTERFACE → STATIC),
  `src/contracts/vocabulary_json.cpp`, `src/{hw,recorder,logging,hub,phm}/*_json.cpp`,
  `cmake/json-free-headers.txt`, `quality/build-budget.tsv`, `quality/ratchet.tsv`
  (contracts floor), `cmake/header-cost-sample.txt`.
- **Docs:** ADR (next free number), `TODO.md` (wave 4), `CHANGELOG.md`, `GLOSSARY` if the
  contracts description changes.

## Measured effect

- `json_reach_share` 41.8 % → **20.9 %** (119 / 570); `json_direct_carriers` 90 → **31**; the
  40 % ambition is satisfied with 19.1 points of margin.
- 55 of the 59 converted headers join `cmake/json-free-headers.txt`, raising it from 137 to
  **192**; the four `logging` headers that still reach `core/settings_diagnostic.hpp` or
  `core/app_id.hpp`, and the wave-2 headers blocked by wave-4 carriers, stay out (ADR 0034).
