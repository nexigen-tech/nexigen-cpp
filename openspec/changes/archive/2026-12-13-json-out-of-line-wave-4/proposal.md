# Proposal

## Why

Wave 3 (`72eb05e`, ADR 0034) took `json_reach_share` to **20.9 %** and `json_direct_carriers`
to **31**. Wave 4 is the last mechanical step of the pair program: it converts the remaining
convertible carriers in `core`, `sm`, `runtime` and `diagnostics`, reaches the direct-carrier
target, and closes the program with a measured floor.

## Measured baseline (2026-12-13, after wave 3)

| Module | Direct | Convertible | Keepers |
|---|---:|---:|---|
| `core` | 12 | 8 (`app_id`, `concurrency_policy`, `diagnostic_event`, `diagnostic_kind`, `diagnostic_source`, `settings_diagnostic`, `settings_paths`, `settings_source`) | 4 (`enum_traits`, `json_field`, `pch`, `settings_io`) |
| `sm` | 4 | 4 (`lightweight_state_machine`, `root_state`, `sm_manifest`, `ucm`) | — |
| `runtime` | 3 | 1 (`thread_management_json`) | 2 (`thread_spec_settings_json`, `worker_thread_json`) |
| `diagnostics` | 1 | 1 (`stopwatch_state`) | — |
| **total** | **20** | **14** | 6 |

Simulated effect:

| Model | Share | Carriers |
|---|---:|---:|
| Conservative (only the parser include leaves the header) | 18.9 % | 108 |
| With `enum_traits` dropped from the converted headers | **10.9 %** | 62 |

Both budget targets are met by the measurement: `json_reach_share` target **12.6 %** (10.9
measured) and `json_direct_carriers` target **18** (17 measured, 31 → 17).

## What Changes

- Convert the 14 non-template pairs:
  - `core`: the two enums (`app_id`, `concurrency_policy`) and the diagnostics/settings
    vocabulary (`diagnostic_event`, `diagnostic_kind`, `diagnostic_source`,
    `settings_diagnostic`, `settings_paths`, `settings_source`) into new units
    (`src/core/vocabulary_json.cpp`, or one unit per area);
  - `sm`: `lightweight_state_machine`, `root_state`, `sm_manifest`, `ucm` into
    `src/sm/vocabulary_json.cpp`;
  - `runtime`: `thread_management_json` pair into the existing
    `src/runtime/thread_management_json.cpp`;
  - `diagnostics`: `stopwatch_state` into `src/diagnostics/vocabulary_json.cpp`.
- Keep the six keepers and record why: `core/enum_traits` is the JSON glue, `core/json_field`
  and `core/settings_io` are parsers, `core/pch` is a prelude, and the two runtime `*_json`
  headers exist to be JSON.
- Record the program's **closing state**: 17 direct carriers remain (the 6 keepers plus 11
  stragglers in other modules), the floor of the pair program is **10.9 %**, and the 12.6 %
  target is met. The earlier 40 % ambition is recorded as met in wave 3; going below 10.9 %
  would require the parser program (`json_field`, `settings_io`, the module settings loaders),
  which is now optional rather than planned.
- Lower both ceilings to the measured values and update the targets to the achieved floor, so
  the ladder ends at a number that is real.
- Update `TODO.md`: the wave programme is complete; the only remaining item is the optional
  parser program.

Not in this change: the parser program, the 17 keepers, and any output or API change.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None. `quality/json-out-of-line` already covers the pattern, the header-only-module step and the
metrics; wave 4 completes the programme, so the change opts out of spec deltas
(`skip_specs: true`).

## Impact

- **Performance / latency / memory:** none at run time. Cold-path vocabulary JSON moves into
  compiled units; no hot path, allocation or atomic.
- **Compile time:** the 14 headers drop to the 0.1–0.3 s band; `core/settings_diagnostic` and
  `core/diagnostic_event` are included by several modules, so the aggregate effect is broader
  than the count suggests.
- **Observability:** none.
- **APIs:** no signature change; all four modules are already compiled libraries.
- **Code:** 14 headers, `src/core/`, `src/sm/`, `src/runtime/`, `src/diagnostics/` units,
  `cmake/json-free-headers.txt`, `quality/build-budget.tsv`, `cmake/header-cost-sample.txt`.
- **Docs:** ADR (next free number), `TODO.md` (program complete, parser program optional),
  `CHANGELOG.md`, `docs/agents/quality-gates.md` if the ladder table is quoted.

## Measured effect (expected, to be replaced by the measurement)

- `json_reach_share` 20.9 % → **≈10.9 %**; `json_direct_carriers` 31 → **17**; both budget
  targets met with margin.
- The programme closes with 17 documented keepers and a recorded floor, instead of an open
  ladder.
