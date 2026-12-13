# Design

## Context

See `proposal.md` for the baseline. Facts that shape this wave:

- 59 of the 60 direct carriers in these six modules have a non-template pair; the one keeper is
  `logging/log_daemon_config.hpp` (a settings loader, not a pair header). Every other converted
  header can leave the direct set.
- `contracts` is an INTERFACE library with public file sets and COM-gated headers
  (`application_state`, `group_state_payload`, `recovery_notification`, `trigger_request`,
  `trigger_response`). None of those five defines a JSON pair; the module has no compiled units
  and no coverage row.
- `contracts/app_state.hpp` and `hw/can/can_message.hpp` were expected to block wave 2's `app`
  and `metrics` headers. The post-conversion audit showed no wave-2 header becomes clean: the app
  settings family still reaches `app/supervision_settings.hpp`, `core/settings_paths.hpp` and
  `core/app_id.hpp`, and the metrics configs still reach `core/app_id.hpp`,
  `metrics/metric_record.hpp`, `metrics/instrument_helpers.hpp` and
  `core/settings_diagnostic.hpp` (ADR 0034).
- The share projection (22.3 %) was derived like wave 2's; the measured result is 20.9 %.

## Goals / Non-Goals

**Goals:**

- Convert 59 headers; measured share 20.9 %, direct carriers 31; cross the 40 % ambition.
- `contracts` compiled with a real coverage row.
- Verify the wave-2 headers whose closure is now clean; record the ones that still reach a
  keeper and leave them out.
- COM and non-COM configurations both build and pass.

**Non-Goals:**

- Wave 4 (`core`, `sm`, `runtime`, `diagnostics`).
- The parser program behind the 12.6 % floor.
- Any change to payload layouts, wire identity or JSON output.
- Making `contracts` COM-only or changing its rank.

## Decisions

### D1. `contracts` becomes one `STATIC` library, with no COM unit

```cmake
add_library(nexigen_contracts STATIC
    src/contracts/vocabulary_json.cpp)          # all ten payload pairs
target_link_libraries(nexigen_contracts PUBLIC nexigen_core)
if(NEXIGEN_ENABLE_COM)
    target_link_libraries(nexigen_contracts PUBLIC nexigen_com)
endif()
```

All ten convertible `contracts` pairs (`app_state`, `state_result`, `recovery_ack`,
`recovery_action`, `recovery_outcome`, `recovery_reason`, `recovery_request`,
`recovery_response`, `root_state_query`, `transition_result`) compile in
`src/contracts/vocabulary_json.cpp`. The five COM-facing headers
(`application_state`, `group_state_payload`, `recovery_notification`,
`trigger_request`, `trigger_response`) define no `to_json`/`from_json` pair, so
there is no COM-gated unit; they stay COM-gated in the install file set. The
export name, file sets and rank are unchanged; the packaging archive scenario
already says "every compiled module".

*Alternative:* keep `contracts` INTERFACE and put the definitions in `exec` or `app`. Rejected:
  it would invert the rank and make the payload library depend on its consumers.

### D2. Order: `contracts` first, then `hw`, then the rest

- `contracts` first converts the payload headers and makes the module compiled.
- `hw` second converts every `hw/can` header.
- `recorder`, `logging`, `hub`, `phm` follow; none of them unblocks another wave.

Each module's unit, JSON-free additions and ceiling edit are independent; the
measured per-module result is recorded in ADR 0034. The implementation landed as
one working-tree change; ADR 0034 records the single-wave-commit deviation from
the original per-module-commit plan.

### D3. A coverage row for `contracts`

`quality/ratchet.tsv` gains `coverage.module contracts` at the measured value
(100.0 % non-COM) and `coverage.module.com contracts` at the measured COM value
(99.2 %), and `scripts/validate.sh --tier coverage-com` scores `contracts` in the
COM tree. The golden payload test already covers the types; the task checks the
unit's lines are covered and adds a round-trip test only where a line is
uncovered. The two COM-only uncovered lines are the `ApplicationStateReporter`
formatter, which needs a live com node.

### D4. The unlock is verified, not assumed

After `contracts` and `hw` land, the task re-runs the JSON-free audit and adds every wave-2 header
whose closure is now clean. If a header still reaches a keeper (`core/settings_io`,
`core/enum_traits`, an `app` policy), it stays out and the reason is recorded, as in waves 1–2.

### D5. Ceilings from the measurement

The projection was 22.3 % and 30 direct; the measurement is **20.9 % and 31**. The change sets
the ceilings from the measurement and records the deviation (ADR 0034).

## Risks / Trade-offs

- **[`contracts` was header-only and is included everywhere]** → the archive is small, the rank
  and include interface are unchanged, and every consumer already links it.
- **[COM-facing payloads have no JSON pair]** → they are not converted and need no unit; the
  COM build still links `nexigen_com` through `contracts` as before, and the install gate is
  unchanged.
- **[The unlock audit touches headers outside the wave's modules]** → they are only list-entry
  changes (no code), and the `json-free` gate proves each one.
- **[A payload's JSON output changes]** → the payload golden test and the wire-identity test are
  the guard; the definitions move verbatim.
- **[Coverage row addition fails the ratchet]** → the row is added at the measured value with no
  target below it, following the existing rows' shape.

## Migration Plan

1. Record the baseline, the 59-header list per module and the wave-2 non-listable set.
2. `contracts` commit: STATIC target, one unit, coverage row, golden tests; then re-run the audit
   (the app settings family is still blocked and stays out).
3. `hw` commit: units, CAN tests; then re-run the audit (the metrics configs are still blocked and
   stay out).
4. `recorder`, `logging`, `hub`, `phm` commits.
5. Measure, set ceilings, re-run the sample, build both COM and non-COM packages.
6. Write the ADR, update `TODO.md` (wave 4), changelog, validate.
7. Rollback: each module commit is independent; `contracts` reverts to INTERFACE with its inline
   pairs and the coverage row is removed in the same revert.

## Open Questions

- **Resolved:** the wave-3 `contracts` unit is one non-COM file
  (`src/contracts/vocabulary_json.cpp`) covering all ten pairs; the five COM-facing
  payloads define no pair, so no COM split exists.
- Whether wave 4 should also convert `core/settings_io` and `json_field` (the parser program).
  The measured floor of the pair program is 12.6 %; the answer depends on wave 4's measurement.
