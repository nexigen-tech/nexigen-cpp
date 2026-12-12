# Proposal

## Why

Wave 1 (`ef2901c`, ADR 0032) converted `exec`, `chrono` and `canopen` and took
`json_reach_share` from 67.2 % to **50.9 %**, `json_direct_carriers` from 225 to **155**. The
capability `quality/json-out-of-line` and the recipe are already in `openspec/specs/`; this
change is the next execution step, not a new contract.

Wave 2 covers the next four modules by convertible count, and it is the wave that crosses the
40 % ambition: `tracing`, `metrics`, `synchro` and `app` hold **73 direct carriers**, **65** of
them with a non-template pair.

## Measured baseline (2026-12-12, after wave 1)

| Module | Direct carriers | Convertible | Non-convertible (keepers) |
|---|---:|---:|---|
| `tracing` | 24 | 20 | `composite_trace_sink`, `scoped_span`, `tracer`, `tracer_provider` (template pairs) |
| `metrics` | 18 | 16 | `instrument_helpers`, `metric_provider` |
| `synchro` | 15 | 15 | — |
| `app` | 16 | 14 | `policies/iceoryx2_policy`, `telemetry_layout` |
| **total** | **73** | **65** | 8 |

Simulated effect of the 65 conversions:

| Model | Share after wave 2 | Carriers |
|---|---:|---:|
| Conservative (only the parser include leaves the header) | 46.7 % | 266 |
| With `enum_traits` dropped from the converted headers | **40.5 %** | 231 |

The second row is the one the change must achieve: converting a header must also switch it
from `core/enum_traits.hpp` (the JSON glue) to `core/enum_engine.hpp` (names only). Wave 1
proved that this is the larger lever — it is why the measured 50.9 % beat the 64.0 % projection.

## What Changes

- Convert the **65 non-template pairs** of `tracing`, `metrics`, `synchro` and `app`: headers
  declare with `<nlohmann/json_fwd.hpp>`, switch to `enum_engine` where they only need names,
  and the definitions move into the module's units (`src/tracing/*_json.cpp`,
  `src/metrics/*_json.cpp`, `src/synchro/*_json.cpp`, and the corresponding `src/app/` units).
- Add every converted header to `cmake/json-free-headers.txt` **except** the ones whose closure
  still reaches a keeper owned by a later wave. Fifteen are expected: the `app` settings family
  and policy headers (they reach `contracts/app_state.hpp`), and the `metrics` sink/frame configs
  (they reach `hw/can/can_message.hpp`). They are recorded with their carrier, as wave 1 did
  with its ten.
- Lower `json_direct_carriers` to the measured **90** and `json_reach_share` to the measured
  value (expected **40.5 %**, ceiling to be set from the measurement, not from the projection).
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

## Measured effect (expected, to be replaced by the measurement)

- `json_reach_share` 50.9 % → **≈40.5 %**; `json_direct_carriers` 155 → **90**.
- The 40 % milestone from ADR 0030 becomes satisfied one wave earlier than projected (wave 3),
  which is recorded rather than celebrated: the projection was conservative for the reason above.
