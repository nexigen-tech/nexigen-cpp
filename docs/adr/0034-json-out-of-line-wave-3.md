# ADR 0034 — Out-of-line JSON wave 3: hw, recorder, logging, hub, phm, contracts

- **Status:** Accepted
- **Date:** 2026-12-13
- **Scope:** `include/nexigen/{hw,recorder,logging,hub,phm,contracts}/**`,
  `src/{hw,recorder,logging,hub,phm}/*_json.cpp`, `src/contracts/*_json.cpp`,
  `src/contracts/CMakeLists.txt`, `cmake/json-free-headers.txt`,
  `cmake/Coverage.cmake`, `quality/build-budget.tsv`, `quality/ratchet.tsv`,
  `cmake/header-cost-sample.txt`, `quality/header-cost.tsv`,
  `tests/packaging/consumer`, `tests/packaging/smoke_test.sh`, `TODO.md`,
  `CHANGELOG.md`, `docs/agents/quality-gates.md`
- **Change:** `openspec/changes/json-out-of-line-wave-3`
- **Spec:** `quality/json-out-of-line`
- **Gates:** `cmake/check_json_free.py`, `cmake/check_build_budget.py`,
  `cmake/audit_json_carriers.py`, `cmake/measure_header_cost.py`,
  `cmake/coverage_report.py`, `tests/packaging/smoke_test.sh` (installed
  consumer)

## Context

Wave 2 (ADR 0033) left `json_direct_carriers` at **90** and
`json_reach_share` at **41.8 %** (238 of 570). Wave 3 is the wave that crosses
the 40 % ambition: it converts the six modules with convertible carriers left
outside the `core`/`sm`/`runtime`/`diagnostics` group, and it is also the wave
that converts `contracts` from an INTERFACE header-only module into a compiled
library with a coverage row.

## Baseline

Measured 2026-12-12 on the change tree, reproduced with
`python3 cmake/audit_json_carriers.py --root .` (table, keep and ladder modes)
and `python3 cmake/check_build_budget.py`:

| Fact | Measured |
|---|---|
| Public headers (`public_headers`) | 570 |
| Public headers reaching `nlohmann/json.hpp` | 238 of 570 = **41.8 %** |
| Public headers including the parser directly | **90** |
| Direct carriers in the six wave modules | **60** |
| Convertible non-template pair headers in the wave | **59** |
| Keepers in the wave | **1** (`logging/log_daemon_config.hpp`) |

Per module, exactly as `audit_json_carriers.py --table` reports:

| Module | Public | Direct | Convertible | Keepers |
|---|---:|---:|---:|---:|
| `hw` | 31 | 11 | 11 | 0 |
| `contracts` | 19 | 10 | 10 | 0 |
| `hub` | 14 | 10 | 10 | 0 |
| `logging` | 42 | 10 | 9 | 1 |
| `recorder` | 23 | 10 | 10 | 0 |
| `phm` | 25 | 9 | 9 | 0 |
| **total** | **154** | **60** | **59** | **1** |

The proposal's table listed `logging` as 10 convertible with no keeper and the
wave total as 60. The committed analysis disagrees: `logging/log_daemon_config.hpp`
keeps the parser for `parse_log_daemon_config(const nlohmann::json&, ...)` and is
not a pair header. The measured keeper set above is the one this wave preserves;
the proposal's total is superseded here.

### Measured corrections to the plan

- **`contracts` has no COM-gated JSON unit.** The design's D1 snippet adds
  `src/contracts/com_json.cpp` "for the five COM-facing payloads"
  (`application_state`, `group_state_payload`, `recovery_notification`,
  `trigger_request`, `trigger_response`). None of those headers defines a
  `to_json`/`from_json` pair: they are trivially-copyable `Message` payloads
  with `to_string()` only and are not JSON carriers. All ten convertible
  `contracts` pairs belong to the non-COM payloads and compile in
  `src/contracts/vocabulary_json.cpp`. The COM unit is therefore absent; the
  COM tree still builds, the non-COM tree never references it, and the payload
  golden/wire-identity results are unchanged (237 COM checks, 220 non-COM).
  Adding pairs would change JSON output and is a non-goal.
- **`contracts` alone unlocks no wave-2 header.** The audit after the
  conversion (`check_json_free.py` and `chain_to_json`) finds the app settings
  family still blocked: `app/app_settings.hpp` reaches
  `app/supervision_settings.hpp`, `app_settings_paths.hpp` reaches
  `core/settings_paths.hpp`, the three policies reach `logging/settings.hpp`,
  `telemetry_identity.hpp` reaches `core/app_id.hpp`, and `telemetry_layout.hpp`
  inherits `app_settings.hpp`. The design expected `contracts/app_state.hpp` to
  be the blocker; no app header includes it. The policies become listable when
  `logging/settings.hpp` converts (this wave, section 4.2); the rest wait for
  wave 4. The ten converted `contracts` headers themselves are clean and were
  added to `cmake/json-free-headers.txt`.
- **`hw` alone unlocks no `metrics` header either.** After `hw/can/can_message.hpp`
  became JSON-free, the wave-2 `metrics` configs are still blocked:
  `iceoryx2_metric_sink_config.hpp` reaches `core/app_id.hpp`,
  `metric_batch_snapshot.hpp` and `metric_frame.hpp` reach
  `metrics/metric_record.hpp`, `metric_provider.hpp` reaches
  `metrics/instrument_helpers.hpp`, and `metrics_settings.hpp` reaches
  `core/settings_diagnostic.hpp`. None of them includes `can_message.hpp`
  directly enough for it to be the carrier. Every `hw/can` public header is now
  JSON-free; the eleven converted ones joined the list with a wave-3 section.
- **One wave commit, not one commit per module.** The design's D2 and migration
  plan prescribe a commit per module. The implementation was delivered as one
  working-tree change covering all six modules, the packaging and coverage edits
  and the docs; the module order in this ADR is the implementation order, not a
  commit sequence. The per-module units, JSON-free additions and ceiling edits
  are independent, so the change can still be split before merge if the history
  is required.

### Simulated outcome

Two simulations over the include graph, reproduced with the wave analysis and a
parser-include-only variant of it:

| Model | Result | Proposal | Reproduces |
|---|---|---|---|
| Conservative: only the parser include leaves the converted header | 38.2 % (218 reaching) | 38.2 % | yes |
| Design recipe: also `enum_traits` → `enum_engine` | **22.3 % (127 reaching), direct 31** | 22.3 % / 30 | share yes, direct no |

The share projection reproduces exactly. The direct-carrier projection of 30
assumed 60 conversions; with the measured 59 conversions it is **31**, and the
ceiling is set from that measurement (D5).

### Expected non-listable headers

A converted header can join `cmake/json-free-headers.txt` only when its
post-conversion closure reaches no parser carrier. Wave 2 recorded 22 converted
headers that could not be listed; the wave-3 carriers among them are:

| Converted header | Carrier that still keeps it off the list |
|---|---|
| `tracing/chrome_trace_sink.hpp` | `tracing/span_record.hpp` |
| `tracing/concepts/tracer_concept.hpp` | `tracing/span_record.hpp` |
| `tracing/console_trace_sink.hpp` | `tracing/span_record.hpp` |
| `tracing/iceoryx2_trace_sink.hpp` | `tracing/span_record.hpp` |
| `tracing/json_file_trace_sink.hpp` | `tracing/span_record.hpp` |
| `tracing/null_trace_sink.hpp` | `tracing/span_record.hpp` |
| `tracing/span_frame.hpp` | `tracing/span_record.hpp` |
| `tracing/tracer_provider.hpp` | `tracing/scoped_span.hpp` |
| `tracing/iceoryx2_trace_sink_config.hpp` | `core/app_id.hpp` |
| `tracing/tracing_settings.hpp` | `core/settings_diagnostic.hpp` |
| `metrics/iceoryx2_metric_sink_config.hpp` | `core/app_id.hpp` |
| `metrics/metric_batch_snapshot.hpp` | `metrics/metric_record.hpp` |
| `metrics/metric_frame.hpp` | `metrics/metric_record.hpp` |
| `metrics/metric_provider.hpp` | `metrics/instrument_helpers.hpp` |
| `metrics/metrics_settings.hpp` | `core/settings_diagnostic.hpp` |
| `app/app_settings.hpp` | `app/supervision_settings.hpp` |
| `app/app_settings_paths.hpp` | `core/settings_paths.hpp` |
| `app/policies/console_policy.hpp` | `logging/settings.hpp` |
| `app/policies/file_policy.hpp` | `logging/settings.hpp` |
| `app/policies/null_policy.hpp` | `logging/settings.hpp` |
| `app/telemetry_identity.hpp` | `core/app_id.hpp` |
| `app/telemetry_layout.hpp` | `app/app_settings.hpp` → `supervision_settings` |

Wave 3 was expected to unblock the `app` settings family (through
`contracts/app_state.hpp`) and the `metrics` sink/frame configs (through
`hw/can/can_message.hpp`). The measured corrections above supersede that: no
wave-2 header becomes listable from `contracts` or `hw`. The three `app` policies
now reach `app/telemetry_identity.hpp` → `core/app_id.hpp` (the `logging`
carrier cleared when `logging/settings.hpp` converted), and the rest still reach
`app/supervision_settings.hpp`, `core/settings_paths.hpp` or
`core/settings_diagnostic.hpp`. The `core` carriers and the keepers stay off the
list until wave 4 / the parser program.

## Decision

### D1. `contracts` becomes one `STATIC` library

`nexigen_contracts` compiles `src/contracts/vocabulary_json.cpp`, keeps its
`FILE_SET HEADERS` (including the COM-gated five), its export name and its
include interface, and gains `ARCHIVE DESTINATION` through the existing install
rule. The COM unit the design proposed does not exist (see "Measured
corrections"); the COM build still links `nexigen_com` publicly as before.

### D2. Order: `contracts`, `hw`, then the rest

`contracts` first (it makes the payload headers JSON-free), `hw` second (every
`hw/can` header becomes JSON-free), then `recorder`, `logging`, `hub`, `phm`.
Each module swaps declared headers to `<nlohmann/json_fwd.hpp>`, moves inline
pairs into `src/<module>/*_json.cpp`, and switches enum-only headers from
`core/enum_traits.hpp` to `core/enum_engine.hpp`. Headers whose pairs were
already compiled only needed the forward-declaration include.

### D3. One coverage row for `contracts`, enforced in both builds

`contracts` joined the coverage scope list and the ratchet gained
`coverage.module contracts 100.0` (non-COM) plus
`coverage.module.com contracts 99.2` (COM). The two COM-only uncovered lines are
the `ApplicationStateReporter` formatter, which needs a live com node; no
round-trip test can reach it without constructing one.

### D4. The unlock is verified, not assumed

After `contracts` and `hw`, the audit was re-run and every "wave-3 unlock" the
plan predicted was checked with `chain_to_json`. None was clean; the recorded
carriers are the measured answer. No header was added on the strength of the
projection.

### D5. Ceilings follow the measurement

`json_reach_share` **20.9 %** (119/570) and `json_direct_carriers` **31**; the
header ratio dropped to 1.520. The share beats the 22.3 % projection by the
converted closures shedding more carriers than the simulation assumed; the
direct count is 31, not the projected 30, because `logging` has one keeper.

## Measurements after wave 3

`python3 cmake/check_build_budget.py` and
`python3 cmake/audit_json_carriers.py --root . --ladder`, 2026-12-13:

| Fact | Before | After |
|---|---:|---:|
| `json_direct_carriers` | 90 | **31** |
| `json_reach_share` | 238 / 570 = 41.8 % | **119 / 570 = 20.9 %** |
| `public_headers` | 570 | 570 |
| `header_ratio` | 1.545 | 1.520 |
| `header_closure_over_50` | 23 | 23 |
| JSON-free list | 137 headers | **192 headers** |
| `contracts` coverage (non-COM) | not scored (header-only) | **100.0 % (220/220)** |
| `contracts` coverage (COM) | not scored | **99.2 % (246/248)** |

Per-module steps, each with its units, its JSON-free additions and its ceiling
drop (one working-tree change; see "Measured corrections"):

| Step | Module | Converted | New units | Direct | Share |
|---|---|---:|---|---:|---:|
| baseline | — | 0 | — | 90 | 41.8 % |
| 1 | `contracts` | 10 | `contracts/vocabulary_json.cpp` (STATIC target) | 80 | 37.9 % |
| 2 | `hw` | 11 | `hw/can/vocabulary_json.cpp` | 69 | 31.1 % |
| 3 | `recorder` | 10 | `recorder/recorder_types_json.cpp`, `recorder/recorder_daemon_config_json.cpp` | 59 | 27.9 % |
| 4 | `logging` | 9 (+1 keeper) | `logging/vocabulary_json.cpp` | 50 | 26.1 % |
| 5 | `hub` | 10 | — (definitions already in `hub_format.cpp`) | 40 | 26.0 % |
| 6 | `phm` | 9 | `phm/vocabulary_json.cpp` | **31** | **20.9 %** |

The wave converts 59 direct carriers; the one keeper is
`logging/log_daemon_config.hpp` (`parse_log_daemon_config`). The projection's 60
and its direct-31 result are both explained by that keeper.

### Header cost

`cmake/measure_header_cost.py --build-dir build-release-com` (three runs per
header), sample re-pointed at the two heaviest wave-3 JSON-free headers:

| Header | Before | After |
|---|---:|---:|
| `contracts/app_state.hpp` | 928 ms | **220.3 ms** |
| `phm/phm_manifest.hpp` (new sample) | not sampled | **491.5 ms** |
| `recorder/recorder_daemon_config.hpp` (new sample) | not sampled | **481.0 ms** |
| `hw/can/can_message.hpp` | not sampled | **458.2 ms** |
| `logging/log_frame.hpp` | not sampled | **400.9 ms** |
| `recorder/wire_types.hpp` | not sampled | **388.6 ms** |
| `hub/hub_tree.hpp` | not sampled | **232.2 ms** |

All converted headers land in the design's 0.1–0.5 s band except the manifest
pair at 491.5 ms; that header keeps its wide config closure and only the parser
left it.

### Packaging

`tests/packaging/smoke_test.sh` passes for `build-release-com` and
`build-verify`. Six installed consumers call a converted pair:
`contracts` (`app_state`), `hw` (`can_channel_state`), `recorder`
(`recorder_types`), `logging` (`rotation_schedule`), `hub` (`stream_kind`) and,
in the COM build, `phm` (`fault_kind`). The script now builds and runs them and
checks the two definitions-support headers only in a COM package.

## Consequences

- Wave 3 converts 59 of the 60 direct carriers, taking the direct count
  90 → 31 and the share 41.8 % → 20.9 %; the 40 % ambition is crossed with
  19.1 points of margin. Only wave 4 (`core`, `sm`, `runtime`, `diagnostics`,
  13 convertible) and the 18 keepers remain.
- `contracts` is a compiled module with a real, enforced coverage row. A
  consumer that does not serialise a contracts payload no longer compiles the
  parser; a consumer that does resolves the definition from the archive.
- The JSON-free list grows 137 → 192. The wave-2 headers blocked by
  `core/settings_diagnostic.hpp`, `core/app_id.hpp`, `core/settings_paths.hpp`
  and the keepers stay out and move with wave 4 / the parser program.
- No wire identity, payload layout, JSON output, namespace or rank changed.
  The COM/non-COM split is still a header-install gate, not a separate archive.
- The `can_fault_seed_smoke` nondeterminism is unrelated to this wave
  (`.scratch/can-fault-seed-determinism`); the COM coverage gate reported green
  on the completed counters.

## Non-Goals

- Converting the 18 keepers (template pairs, document readers).
- Wave 4.
- Changing `core/enum_traits.hpp` itself.
- Any output, type, namespace or runtime behaviour change.
