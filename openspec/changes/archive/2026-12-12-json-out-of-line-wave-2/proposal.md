# Proposal

## Why

Wave 1 (`ef2901c`, ADR 0032) converted `exec`, `chrono` and `canopen` and took
`json_reach_share` from 67.2 % to **50.9 %**, `json_direct_carriers` from 222 to **155**. The
capability `quality/json-out-of-line` and the recipe are already in `openspec/specs/`; this
change is the next execution step, not a new contract.

Wave 2 covers the next four modules by convertible count, and it is the wave that crosses the
40 % ambition: `tracing`, `metrics`, `synchro` and `app` hold **73 direct carriers**, **65** of
them with a non-template pair.

## Measured baseline (2026-12-12, after wave 1)

| Module | Direct carriers | Convertible | Non-convertible (keepers) |
|---|---:|---:|---|
| `tracing` | 24 | 20 | `composite_trace_sink`, `scoped_span`, `tracer` (template pairs), `span_record` (document reader) |
| `metrics` | 18 | 16 | `instrument_helpers`, `metric_record` |
| `synchro` | 15 | 15 | — |
| `app` | 16 | 14 | `policies/iceoryx2_policy`, `supervision_settings` |
| **total** | **73** | **65** | 8 |

Simulated effect of the 65 conversions:

| Model | Share after wave 2 | Carriers |
|---|---:|---:|
| Conservative (only the parser include leaves the header) | 46.7 % | 266 |
| With `enum_traits` dropped from the converted headers | **40.5 %** (projected) | 231 |
| Measured after execution (`audit_json_carriers.py --ladder`) | **41.8 %** | **238** |

The second row is the projection the change was planned against; converting a header must also
switch it from `core/enum_traits.hpp` (the JSON glue) to `core/enum_engine.hpp` (names only).
Wave 1 proved that this is the larger lever, and the executed wave measured 41.8 %, not 40.5 %;
ADR 0033 records the seven-header difference (the keepers (`tracing/span_record.hpp`) and the
later-wave carriers `core/app_id.hpp`, `core/settings_diagnostic.hpp` and `logging/settings.hpp`).

## What Changes

- Convert the **65 non-template pairs** of `tracing`, `metrics`, `synchro` and `app`: headers
  declare with `<nlohmann/json_fwd.hpp>`, switch to `enum_engine` where they only need names,
  and the definitions move into the module's units (`src/tracing/*_json.cpp`,
  `src/metrics/*_json.cpp`, `src/synchro/*_json.cpp`, and the corresponding `src/app/` units).
- Add every converted header to `cmake/json-free-headers.txt` **except** the ones whose closure
  still reaches a keeper owned by a later wave. The audit found **22**, not the 15 projected:
  they reach `tracing/span_record.hpp`, `core/app_id.hpp`, `core/settings_diagnostic.hpp`,
  `logging/settings.hpp`, `app/supervision_settings.hpp`, `metrics/metric_record.hpp` or
  `metrics/instrument_helpers.hpp`. The final list is recorded with its carrier in ADR 0033, as
  wave 1 did with its ten.
- Lower `json_direct_carriers` to the measured **90** and `json_reach_share` to the measured
  **41.8 %** (the ceiling is set from the measurement, not from the projection).
- Leave the eight keepers as they are: template pairs cannot be compiled, and the two `metrics`
  and two `app` keepers are parser/aggregate headers that belong to the later program.
- Re-point the `header-cost` sample at the two heaviest converted headers of the wave and record
  the medians.

Not in this change: waves 3–4 (`hw`, `recorder`, `logging`, `hub`, `phm`, `contracts`, `core`,
`sm`, `runtime`, `diagnostics`), the parser program, and any change to output or APIs.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None. `quality/json-out-of-line` already states the pattern, the direct-carrier metric and the
floor; this change executes it, so the change opts out of spec deltas (`skip_specs: true`).

## Impact

- **Performance / latency / memory:** none at run time. Cold-path JSON definitions move between
  translation units; no hot path, allocation or atomic.
- **Compile time:** the 65 headers drop to the 0.1–0.6 s band; `tracing` and `metrics` are the
  modules whose public headers are included by the widest set of TUs, so the aggregate effect is
  larger than wave 1's.
- **Observability:** none.
- **APIs:** no signature change; consumers link the module as before.
- **Code:** 65 headers in four modules, their `*_json.cpp` units, the four module `CMakeLists`,
  `cmake/json-free-headers.txt`, `quality/build-budget.tsv`, `cmake/header-cost-sample.txt`.
- **Docs:** ADR (next free number), `TODO.md` (wave 3–4 status), `CHANGELOG.md`,
  `docs/agents/quality-gates.md` if the ladder table changes.

## Measured effect (executed 2026-12-12)

- `json_reach_share` 50.9 % → **41.8 % (238 / 570)**; `json_direct_carriers` 155 → **90**.
- The 40 % milestone is **not** satisfied one wave earlier: 41.8 % stays above 40 %, so the
  milestone remains the wave-3 outcome ADR 0032 projected. ADR 0033 records the correction
  rather than carrying the optimistic projection forward.
