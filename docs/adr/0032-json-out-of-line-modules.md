# ADR 0032 — Out-of-line JSON for the module vocabulary

- **Status:** Accepted
- **Date:** 2026-12-12
- **Scope:** `include/nexigen/{exec,chrono,canopen}/**`, `src/exec/**/*_json.cpp`,
  `src/chrono/*_json.cpp`, `src/canopen/**/*_json.cpp`,
  `cmake/json-free-headers.txt`, `cmake/audit_json_carriers.py`,
  `cmake/check_build_budget.py`, `quality/build-budget.tsv`,
  `cmake/header-cost-sample.txt`, `quality/header-cost.tsv`, `TODO.md`,
  `docs/agents/architecture-rules.md`, `docs/agents/quality-gates.md`
- **Change:** `openspec/changes/json-out-of-line-modules`
- **Spec:** `quality/json-out-of-line`
- **Gates:** `cmake/check_json_free.py`, `cmake/check_build_budget.py`,
  `cmake/audit_json_carriers.py`, `cmake/measure_header_cost.py`,
  `cmake/coverage_report.py`, `tests/packaging/smoke_test.sh` (installed
  consumer)

## Context

ADR 0031 proved the declared-in-header / compiled-in-library pattern on the two
widest core vocabulary headers and took `json_reach_share` from 70.5 % to
67.2 % (383 of 570 public headers). The rest of the tree is the same shape: most
remaining direct JSON carriers define or declare a non-template
`to_json`/`from_json` pair only so the type can be serialised, while a consumer
that does not serialise pays for the parser anyway.

`com` already works this way (22 `json_fwd` headers, zero full parser includes,
definitions in `src/com/**`). `core` is the precedent for a header-only module
becoming compiled. This ADR opens the program module by module and fixes the
rule.

## Baseline

Measured 2026-12-12 on the change tree, reproduced with
`python3 cmake/audit_json_carriers.py --root .` (the committed analysis
method; it uses the shared `cmake/header_graph.py`). `json_reach_share` and
`public_headers` are what `cmake/check_build_budget.py` prints.

| Fact | Measured |
|---|---|
| Public headers (`public_headers`) | 570 |
| Public headers reaching `nlohmann/json.hpp` | 383 of 570 = **67.2 %** |
| Public headers including the parser directly | **222** |
| Direct carriers including `detail/` headers | 225 (three `detail/` headers) |
| Convertible non-template pair headers | **205** |
| Direct carriers that must keep the parser | **17** |

A header is *convertible* when every `nlohmann::json` mention is inside its own
`to_json`/`from_json` declaration or definition, and no pair is a template. The
declaration-only headers need only `json_fwd`; the inline definitions move to
the module library. Anything else keeps the parser: a parser helper, a
settings loader, `Result<json>`, or an inline function that walks a document.

Per module:

| Module | Public | Direct | Convertible | Keep |
|---|---:|---:|---:|---:|
| exec | 48 | 25 | 24 | 1 |
| tracing | 31 | 24 | 20 | 4 |
| chrono | 51 | 23 | 23 | 0 |
| canopen | 53 | 21 | 21 | 0 |
| metrics | 43 | 18 | 16 | 2 |
| app | 29 | 16 | 14 | 2 |
| synchro | 23 | 15 | 15 | 0 |
| core | 38 | 12 | 8 | 4 |
| hw | 31 | 11 | 11 | 0 |
| contracts | 19 | 10 | 10 | 0 |
| hub | 14 | 10 | 10 | 0 |
| logging | 42 | 10 | 9 | 1 |
| recorder | 23 | 10 | 10 | 0 |
| phm | 25 | 9 | 9 | 0 |
| sm | 14 | 4 | 4 | 0 |
| runtime | 10 | 3 | 0 | 3 |
| diagnostics | 5 | 1 | 1 | 0 |
| com | 71 | 0 | 0 | 0 |
| **total** | **570** | **222** | **205** | **17** |

### Non-convertible direct carriers

| Header | Why the parser stays |
|---|---|
| `core/enum_traits.hpp` | The JSON glue itself (`enum_to_json`, `enum_from_json`, `read_enum`). |
| `core/json_field.hpp` | Generic document readers; walks objects and arrays. |
| `core/settings_io.hpp` | Settings readers over a parsed document. |
| `core/pch.hpp` | Precompiled-header umbrella for parser users. |
| `exec/instance/instance_file_io.hpp` | `Result<nlohmann::json>` file API. |
| `metrics/instrument_helpers.hpp` | `nlohmann::json` return value. |
| `metrics/metric_record.hpp` | Sink-record reader over a document. |
| `app/policies/iceoryx2_policy.hpp` | Template pair. |
| `app/supervision_settings.hpp` | Supervision settings readers. |
| `logging/log_daemon_config.hpp` | Daemon-config document parser. |
| `runtime/thread_management_json.hpp` | Thread-spec document parser. |
| `runtime/thread_spec_settings_json.hpp` | Thread-spec settings readers. |
| `runtime/worker_thread_json.hpp` | Template pair. |
| `tracing/composite_trace_sink.hpp` | Template pair. |
| `tracing/scoped_span.hpp` | Template pair. |
| `tracing/span_record.hpp` | Span-record document reader. |
| `tracing/tracer.hpp` | Template pair. |

Template pairs stay inline because a definition cannot be compiled for an open
parameter list; the 5 template headers are part of the 17 (a sixth,
`chrono/composite_sink.hpp`, becomes an explicit carrier during wave 1).

### Corrected ladder

The change proposal recorded 225 direct carriers and a floor of 55.4 %. Both
numbers came from measuring a slightly different tree and a slightly different
recipe:

- The per-module rows of the proposal sum to **222**, which is the public
  (non-`detail/`) count this ADR uses; 225 counts three `detail/` headers that
  `public_headers` excludes.
- The proposal's ladder (66/18/64.0 %, 131/42/59.8 %, 191/57/57.2 %,
  205/67/55.4 %) simulated a conversion that keeps
  `core/enum_traits.hpp` in the converted header. That header includes the
  parser, so the `json-free` gate rejects the result: a converted header must
  reach neither the parser directly nor through `enum_traits`. The recipe is
  therefore to replace `enum_traits.hpp` with the JSON-free
  `enum_engine.hpp` when only the vocabulary names are needed, which is every
  converted header in this program.

With the real recipe the share steps much more than the proposal predicted,
because 53 of the 68 wave-1 headers reached the parser through
`enum_traits.hpp`, which conversion removes:

| Step | Modules (convertible) | Converted | Direct carriers | Share |
|---|---|---:|---:|---:|
| baseline | — | 0 | 222 | 67.2 % |
| wave 1 (measured) | exec, chrono, canopen (68) | 68 | 155 | 50.9 % |
| wave 2 (projected) | tracing, metrics, synchro, app (65) | 133 | 90 | 41.8 % |
| wave 3 (projected) | hw, recorder, logging, hub, phm, contracts (59) | 192 | 31 | 22.3 % |
| wave 4 (projected) | core, sm, runtime, diagnostics (13) | 205 | 18 | **12.6 % floor** |

Wave 1 was executed and measured 50.9 % (290 of 570), direct carriers
222 → 155. Two headers that reached the parser through `snapshot.hpp`
(`chrono/console_sink.hpp`, `chrono/null_sink.hpp`) were converted with the
wave, and `chrono/composite_sink.hpp` (a template pair that cannot be compiled)
had its parser include made explicit, so it joins the keep set: the post-wave
projection is 41.8 / 22.3 / **12.6 % (72 of 570)** with 18 keepers.

The 60 % milestone is crossed by wave 1 and the 40 % ambition by wave 3, so the
long-term direction recorded in `TODO.md` after ADR 0031 is met by the pair
program. Reaching 40 % does not need a compiled parser program; the 18
remaining carriers are what a parser program would have to remove.

## Decision

### D1. Declare with `json_fwd`, compile in the module

A public header that provides a non-template pair includes
`<nlohmann/json_fwd.hpp>` and either `core/enum_engine.hpp` (when it needs the
vocabulary names for `to_string`/`from_string`) or nothing. The definitions
compile in the module's library: `src/<module>/<name>_json.cpp`, or an existing
grouping unit. A header that only declared the pair before needs no new unit;
its defining `.cpp` gains its own `#include <nlohmann/json.hpp>`, because it no
longer gets the parser through the header.

The header never includes `core/enum_traits.hpp`: that header is the JSON glue
and pulls the parser. The unit that compiles a definition includes it (or
`nlohmann/json.hpp` directly for struct definitions).

### D2. One metric that moves per converted header

`json_direct_carriers` counts public headers that include
`nlohmann/json.hpp` directly. It drops one per converted header, so a wave's
progress is visible immediately instead of waiting for the closure share to
step. It is shrink-only, with a ceiling and a dated target.

`json_reach_share` stays the closure metric and is re-scoped to what the pair
program can reach: **12.6 %** by 2028-06-30, the post-wave-1 projection
after all 206 convertible pairs. The 60 % and 40 % milestones are recorded here as wave 1 and
wave 3 outcomes rather than as the reason for a separate program.

### D3. No companion `*_json.hpp`

A definition is never moved into a public header that consumers must include.
The module library hosts it, so the API stays visible to the linker and the
share cannot be lowered by hiding definitions in headers nobody includes.

### D4. Wave order is measured, not chosen

Waves are ordered by convertible count and measured carrier delta (table
above). Each wave is its own change: it converts its modules, adds them to
`cmake/json-free-headers.txt`, and lowers both ceilings in the same commit.
Rollback restores the inline pair and raises the ceilings with it.

### D5. Verification per wave

- `json-free` gate: every converted header is on the list and reaches neither
  the parser nor `enum_traits`. Ten wave-1 headers are converted but not yet
  listable because their closure still reaches a carrier owned by a later wave:
  `exec/process/child_process.hpp` and `exec/resource/resource_metadata.hpp`
  (`app/run_identity.hpp`), `exec/suite/suite_app_status.hpp` and
  `exec/suite/suite_status.hpp` (`contracts/app_state.hpp`),
  `chrono/settings.hpp` (`core/settings_diagnostic.hpp`),
  `chrono/time_base_client.hpp` (`core/diagnostic_event.hpp`), and
  `canopen/emcy_event.hpp`, `canopen/heartbeat_event.hpp`,
  `canopen/nmt_command_event.hpp`, `canopen/sdo_event.hpp`
  (`hw/can/can_message.hpp`). They join the list in the wave that converts
  their carrier; `json_direct_carriers` already counts them as converted.
- `json_direct_carriers` and `json_reach_share` drop to the measured values.
- `header-cost` sample: the two heaviest converted headers per wave; the
  criterion is the relative drop (the wave-1 samples measure 0.50–0.61 s
  against 0.98 s for `suite_manifest`; the absolute time still carries the rest
  of the closure).
- Coverage: the new units are scored in their module; the existing round-trip
  tests cover them; floors are re-measured, never lowered.
- Installed package: one translation unit per module that calls a converted
  pair links against the installed prefix.

## Measurements after wave 1

`cmake/check_build_budget.py` on the change tree, `cmake/measure_header_cost.py
--build-dir build-release-com` (three runs per header), 2026-12-12:

| Fact | Before | After |
|---|---:|---:|
| `json_direct_carriers` | 222 | **155** |
| `json_reach_share` | 383 / 570 = 67.2 % | **290 / 570 = 50.9 %** |
| `public_headers` | 570 | 570 |
| `header_ratio` | 1.59218 | 1.57895 (three new units) |
| `header_closure_over_50` | 23 | 23 |
| `exec/suite/suite_manifest.hpp` standalone | 980.4 ms | **494.1 ms** |
| `chrono/time_base_history_writer.hpp` standalone | not sampled | 606.1 ms |
| `exec/instance/machine_manifest.hpp` standalone | not sampled | 496.6 ms |
| converted enum vocabulary (three samples) | not sampled | 445–448 ms |

The two new samples land at 0.50–0.61 s, not the 0.1–0.4 s the design
predicted: on this machine and compiler a converted vocabulary header still
measures about 0.45 s because the sample includes the standard and project
headers the type needs, not only the parser. The evidence for the change is the
relative drop (`suite_manifest` halved) and the lost parser include; the
absolute band in the design was optimistic and is corrected here rather than
left as an unmet expectation.

## Consequences

- Wave 1 converts 68 direct headers in `exec`, `chrono` and `canopen`, plus 3
  that reached the parser only through a project header, and takes the share
  from 67.2 % to 50.9 % (direct carriers 222 → 155).
- A consumer that includes a converted vocabulary header but does not parse
  JSON stops paying for the parser; a consumer that serialises resolves the
  definition from the module archive and is unchanged.
- The 40 % direction no longer needs the parser program; the parser program
  would target the 18 remaining carriers.
- The 55.4 % figure in the proposal is superseded by the measured 12.6 %
  floor. The correction is recorded here instead of being discovered in a
  later wave.

## Non-Goals

- Waves 2–4 in this change (listed, not executed).
- Converting template pairs.
- Companion `*_json.hpp` headers.
- Any change to output, types, namespaces or runtime behaviour.
