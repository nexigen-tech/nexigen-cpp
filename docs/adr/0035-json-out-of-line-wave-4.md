# ADR 0035 — Out-of-line JSON wave 4: core, sm, runtime, diagnostics

- **Status:** Accepted
- **Date:** 2026-12-13
- **Scope:** `include/nexigen/{core,sm,runtime,diagnostics}/**`,
  `src/{core,sm,runtime,diagnostics}/*_json.cpp`, `cmake/json-free-headers.txt`,
  `quality/build-budget.tsv`, `quality/ratchet.tsv`, `cmake/header-cost-sample.txt`,
  `quality/header-cost.tsv`, `tests/packaging/consumer`, `tests/packaging/smoke_test.sh`,
  `TODO.md`, `CHANGELOG.md`, `docs/agents/quality-gates.md`
- **Change:** `openspec/changes/json-out-of-line-wave-4`
- **Spec:** `quality/json-out-of-line`
- **Gates:** `cmake/check_json_free.py`, `cmake/check_build_budget.py`,
  `cmake/audit_json_carriers.py`, `cmake/measure_header_cost.py`,
  `cmake/coverage_report.py`, `tests/packaging/smoke_test.sh` (installed
  consumer)

## Context

Wave 3 (ADR 0034) closed at `json_direct_carriers` **31** and
`json_reach_share` **20.9 %** (119 of 570). Wave 4 is the last mechanical step
of the pair programme: it converts the remaining convertible carriers in
`core`, `sm`, `runtime` and `diagnostics`, and closes the ladder at the
measured floor.

## Baseline

Measured 2026-12-13 on the change tree, reproduced with
`python3 cmake/audit_json_carriers.py --root .` (table, keep and ladder modes)
and `python3 cmake/check_build_budget.py`:

| Fact | Measured |
|---|---|
| Public headers (`public_headers`) | 570 |
| Public headers reaching `nlohmann/json.hpp` | 119 of 570 = **20.9 %** |
| Public headers including the parser directly | **31** |
| Direct carriers in the four wave modules | **20** |
| Convertible non-template pair headers in the wave | **14** |
| Keepers in the four wave modules | **6** |

Per module, as `audit_json_carriers.py --table` reports:

| Module | Public | Direct | Convertible | Keepers |
|---|---:|---:|---:|---:|
| `core` | 38 | 12 | 8 | 4 |
| `sm` | 14 | 4 | 4 | 0 |
| `runtime` | 10 | 3 | 1 | 2 |
| `diagnostics` | 5 | 1 | 1 | 0 |
| **total** | **67** | **20** | **14** | **6** |

### Measured correction: the runtime classifier

The mechanical audit counts **13** convertible because
`runtime/thread_management_json.hpp` also declares two parser helpers
(`parse_cpu_set_json`, `parse_thread_spec_json`) beside its ADL pairs, so the
script's pure-pair rule classifies it as a keeper. Its bodies are already
compiled in `src/runtime/thread_management_json.cpp`; the wave only swaps its
parser include for `json_fwd`, which is the same mechanical change as the other
thirteen. The plan and the projections below count it, hence 14.

### Simulated outcome

Two simulations over the include graph, reproduced with a
parser-include-only variant of the wave analysis:

| Model | Result | Proposal | Reproduces |
|---|---|---|---|
| Conservative: only the parser include leaves the converted header | 18.9 % (108 reaching), direct 17 | 18.9 % | yes |
| Design recipe: also `enum_traits` → `enum_engine` | **10.9 % (62 reaching), direct 17** | 10.9 % / 17 | yes |

The refined projection reproduces only with `thread_management_json` counted as
converted; without it the same simulation gives 11.1 % (63 reaching) and 18
direct. That is the measured-correction difference recorded above.

### The six keepers and why

| Header | Reason it keeps the parser |
|---|---|
| `core/enum_traits.hpp` | The JSON glue itself (`enum_to_json`, `enum_from_json`, `read_enum`, `read_optional_enum`); converted headers switch to `enum_engine`. |
| `core/json_field.hpp` | Cold-path document probe helpers (`read_string`, `read_bool`, `to_signed`, ...). |
| `core/settings_io.hpp` | Settings parser helpers (`unsigned_value`, `read_uint`, `read_sink_string`, ...). |
| `core/pch.hpp` | Precompiled-header umbrella; seeds the parser for every TU and is not a consumer include. |
| `runtime/thread_spec_settings_json.hpp` | Document readers (`read_core_mask_into`, `read_worker_spec`) beyond an ADL pair. |
| `runtime/worker_thread_json.hpp` | A template pair; a template cannot be compiled out of line. |

### The 11 stragglers (other modules) and their blocking carrier

`json_direct_carriers` after the wave is 17 = 6 keepers above + these 11, each
of which is its own blocking carrier:

| Header | Module | Blocking use |
|---|---|---|
| `tracing/composite_trace_sink.hpp` | `tracing` | template pair |
| `tracing/scoped_span.hpp` | `tracing` | template pair |
| `tracing/span_record.hpp` | `tracing` | `parse_attribute` reader |
| `tracing/tracer.hpp` | `tracing` | template pair |
| `app/policies/iceoryx2_policy.hpp` | `app` | template pair |
| `app/supervision_settings.hpp` | `app` | `read_supervision_string` / `read_claim_interval` readers |
| `metrics/instrument_helpers.hpp` | `metrics` | `classification_json` builder |
| `metrics/metric_record.hpp` | `metrics` | `from_json_sink_record` reader |
| `chrono/composite_sink.hpp` | `chrono` | template pair |
| `exec/instance/instance_file_io.hpp` | `exec` | `read_json_file` / document readers |
| `logging/log_daemon_config.hpp` | `logging` | `parse_log_daemon_config` reader |

Going below 10.9 % therefore requires the parser programme (the four `core` /
`runtime` reader headers plus the module settings loaders), not another
mechanical wave.

## Decision

### D1. Units by area, not by header

- `src/core/vocabulary_json.cpp` — `app_id`, `concurrency_policy`,
  `diagnostic_event`, `diagnostic_kind`, `diagnostic_source`,
  `settings_diagnostic`, `settings_paths`, `settings_source`.
- `src/sm/vocabulary_json.cpp` — `LsmActionType`, `RootFG`, `UpdateAction`,
  `UpdateResult` (the struct pairs already compiled in the existing units).
- `src/runtime/thread_management_json.cpp` — the existing unit gains the parser
  and enum-glue includes the header no longer supplies.
- `src/diagnostics/vocabulary_json.cpp` — `StopwatchState`.

One unit per module keeps the link surface small and mirrors waves 1–3.

### D2. Declare with `json_fwd`, compile in the module

Every converted public header includes `<nlohmann/json_fwd.hpp>` and never
`core/enum_traits.hpp`; enum-only headers use the JSON-free
`core/enum_engine.hpp`. The unit that compiles a definition includes
`<nlohmann/json.hpp>` and `core/enum_traits.hpp` itself. `serialization_mandate`
stays in the headers that already included it, so the generic `std::formatter`
surface is unchanged.

### D3. The ladder ends at the floor

`json_reach_share` and `json_direct_carriers` ceilings are set to the measured
values, and their targets are updated to the achieved floor (10.9 % and 17) so
no dated target remains that the programme cannot meet. Any future reduction is
a new programme (the parser work), and this ADR says so explicitly.

*Alternative:* keep 12.6 % as the target with its date. Rejected: the number
was met and would then sit as a stale aspiration; the budget's semantics are
"the ceiling is the truth".

### D4. The measured tree, not the projection, decides the list

Every converted header joined `cmake/json-free-headers.txt` only after
`chain_to_json` proved its closure reaches neither the parser nor
`enum_traits`. The automated audit's 13-convertible count is recorded as a
classifier limitation, not treated as a reason to leave
`thread_management_json` out.

### D5. Packaging proves the link surface

One installed consumer per converted module (`core`, `sm`, `runtime`,
`diagnostics`) calls a converted pair through ADL and links the archive that
defines it; `sm` is COM-gated like the module itself.

### D6. One working-tree change, not four commits

The design's migration plan describes a commit per module. The wave was
delivered as one working-tree change covering all four modules, their units,
the JSON-free additions, the budget edits, the packaging consumers and the
docs; the module order in "Measurements after wave 4" is the implementation
order, not a commit sequence. The per-module units, list additions and ceiling
edits are independent, so the change can still be split before merge if the
history is required. This mirrors the wave-3 correction in ADR 0034.

## Measurements after wave 4

`python3 cmake/check_build_budget.py` and
`python3 cmake/audit_json_carriers.py --root .`, 2026-12-13:

| Fact | Before | After |
|---|---:|---:|
| `json_direct_carriers` | 31 | **17** |
| `json_reach_share` | 119 / 570 = 20.9 % | **62 / 570 = 10.9 %** |
| `public_headers` | 570 | 570 |
| `header_ratio` | 1.520 | **1.508** |
| `header_closure_over_50` | 23 | **22** |
| JSON-free list | 192 headers | **206 headers** |

### Final ladder (ADR 0032 table, completed)

| Step | Modules (converted) | Converted | Direct carriers | Share |
|---|---|---:|---:|---:|
| baseline | — | 0 | 222 | 67.2 % |
| wave 1 (measured) | exec, chrono, canopen (68) | 68 | 155 | 50.9 % |
| wave 2 (measured) | tracing, metrics, synchro, app (65) | 133 | 90 | 41.8 % |
| wave 3 (measured) | hw, recorder, logging, hub, phm, contracts (59) | 192 | 31 | 20.9 % |
| wave 4 (measured) | core, sm, runtime, diagnostics (14) | **206** | **17** | **10.9 %** |

The 12.6 % floor ADR 0032 projected is beaten by 1.7 points: removing
`enum_traits` from the converted headers shed more carriers than the simulation
assumed. The 60 % milestone (wave 1) and the 40 % ambition (wave 3) are both
recorded as met; the pair programme now ends at 10.9 %.

Per-module steps, each with its unit and its ceiling drop:

| Step | Module | Converted | Unit | Direct | Share |
|---|---|---:|---|---:|---:|
| baseline | — | 0 | — | 31 | 20.9 % |
| 1 | `core` | 8 | `core/vocabulary_json.cpp` | 23 | 13.2 % |
| 2 | `sm` | 4 | `sm/vocabulary_json.cpp` | 19 | 11.6 % |
| 3 | `runtime` | 1 | `runtime/thread_management_json.cpp` (existing) | 18 | 11.4 % |
| 4 | `diagnostics` | 1 | `diagnostics/vocabulary_json.cpp` | **17** | **10.9 %** |

### Header cost

`cmake/measure_header_cost.py --build-dir build-release-com --runs 5`, sample
re-pointed at the two heaviest converted headers and the two module
representatives that were already sampled:

| Header | Before | After |
|---|---:|---:|
| `sm/sm_manifest.hpp` | 969.2 ms | **482.0 ms** |
| `diagnostics/stopwatch_state.hpp` | 816.3 ms | **448.0 ms** |
| `app/application.hpp` (reaches the converted core vocabulary) | 1062.2 ms | **601.8 ms** |
| `sm/lightweight_state_machine.hpp` (new sample) | not sampled | **468.1 ms** |
| `core/app_id.hpp` (new sample) | not sampled | **452.5 ms** |
| Sample median | 496.7 ms | **466.8 ms** |

Every sampled header's project-include closure stayed the same or shrank; the
run-to-run differences on untouched headers are the usual machine variance
(historical medians for `logging/log_frame.hpp` range 400–946 ms across waves).
The sample's median improves and no closure grows.

The proposal expected the 14 headers to drop to the 0.1–0.3 s band; the
measurement is more modest. The heaviest converted headers land at
~0.45–0.48 s (`sm/sm_manifest` 482.0 ms, `sm/lightweight_state_machine`
468.1 ms, `core/app_id` 452.5 ms): the parser left, but their standard-library
and configuration closures remain. The relative gain is still the wave's
point — `sm/sm_manifest` and `diagnostics/stopwatch_state` shed 487 ms and
368 ms respectively — and the measured medians, not the proposal estimate, are
the record.

### Coverage

The new units are scored in their modules and the existing round-trip tests
cover them; the floors from `quality/ratchet.tsv` hold: `core` 97.4 %, `sm`
97.1 %, `runtime` 97.4 %, `diagnostics` 93.4 %.

### Packaging

`tests/packaging/smoke_test.sh` passes for `build-release-com` and
`build-verify`. Four installed consumers call a converted pair: `core`
(`app_id`), `runtime` (`ThreadApplyMode`), `diagnostics` (`StopwatchState`) and,
in the COM build, `sm` (`RootFG`).

## Consequences

- Wave 4 converts the last 14 mechanical carriers, taking the direct count
  31 → 17 and the share 20.9 % → 10.9 %. The pair programme is complete.
- The budget carries the measured floor as both ceiling and target, so the gate
  now enforces "no regression" instead of an unplanned aspiration.
- A consumer that does not serialise the core/sm/runtime/diagnostics vocabulary
  no longer compiles the parser; a consumer that does resolves the definitions
  from the module archives. The packaging consumers prove the link surface.
- `app/application.hpp` gained the `<functional>` include it had been receiving
  transitively through `core/app_id.hpp` → `nlohmann/json.hpp`; the removed
  parser include exposed the missing direct dependency, and the standalone
  public-header build now checks it.
- No wire identity, JSON output, namespace, rank or runtime behaviour changed.

## Non-Goals

- The parser programme (`core/json_field.hpp`, `core/settings_io.hpp`, the
  module settings loaders); below 10.9 % is its scope, and it is optional.
- Converting the 17 keepers (template pairs, parsers, prelude).
- Changing the JSON mandate or the carrier metric definitions.
