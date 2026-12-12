# Design

## Context

See `proposal.md` for the baseline. Facts that shape this wave:

- All 60 direct carriers in these six modules have a non-template pair; there are no keepers.
  The wave is therefore the cleanest so far: every converted header can leave the direct set.
- `contracts` is an INTERFACE library with public file sets and COM-gated headers
  (`application_state`, `group_state_payload`, `recovery_notification`, `trigger_request`,
  `trigger_response`). It has no compiled units and no coverage row.
- `contracts/app_state.hpp`, `member metadata`, `hw/can/can_message.hpp` are the carriers that
  blocked wave 2's `app` and `metrics` headers from the JSON-free list.
- The recipe is calibrated: wave 2's measured 41.8 % is within 1.3 pp of the projection, and the
  wave-3 projection (22.3 %) is derived the same way.

## Goals / Non-Goals

**Goals:**

- Convert 60 headers; measured share ≈22.3 %, direct carriers 30; cross the 40 % ambition.
- `contracts` compiled with a real coverage row.
- Unlock the wave-2 headers that were converted but not listable.
- COM and non-COM configurations both build and pass.

**Non-Goals:**

- Wave 4 (`core`, `sm`, `runtime`, `diagnostics`).
- The parser program behind the 12.6 % floor.
- Any change to payload layouts, wire identity or JSON output.
- Making `contracts` COM-only or changing its rank.

## Decisions

### D1. `contracts` becomes one `STATIC` library with a COM-gated unit

```cmake
add_library(nexigen_contracts STATIC
    src/contracts/vocabulary_json.cpp)          # non-COM payload pairs
if(NEXIGEN_ENABLE_COM)
    target_sources(nexigen_contracts PRIVATE src/contracts/com_json.cpp)
    target_link_libraries(nexigen_contracts PUBLIC nexigen_com)
endif()
```

The non-COM unit covers `app_state`, `state_result`, `state_ack`, `state_command`,
`root_state_query`, `transition_result`, `recovery_*`. The COM unit covers the five COM-facing
payloads. The export name, file sets and rank are unchanged; the packaging archive scenario
already says "every compiled module".

*Alternative:* keep `contracts` INTERFACE and put the definitions in `exec` or `app`. Rejected:
  it would invert the rank and make the payload library depend on its consumers.

### D2. Order: `contracts` first, then `hw`, then the rest

- `contracts` first unlocks the wave-2 `app` settings family (it reached `contracts/app_state.hpp`).
- `hw` second unlocks the wave-2 `metrics` sink/frame configs (they reached
  `hw/can/can_message.hpp`).
- `recorder`, `logging`, `hub`, `phm` follow; none of them unblocks another wave.

Each module is one commit with its unit, its JSON-free additions and a ceiling drop.

### D3. A coverage row for `contracts`

`quality/ratchet.tsv` gains `coverage.module contracts` at the measured value (target 95 or the
measured baseline, whichever the coverage ladder accepts), and `scripts/validate.sh --tier
coverage-com` scores the COM unit. The golden payload test already covers the types; the task
checks the units' lines are covered and adds a round-trip test only where a line is uncovered.

### D4. The unlock is verified, not assumed

After `contracts` and `hw` land, the task re-runs the JSON-free audit and adds every wave-2 header
whose closure is now clean. If a header still reaches a keeper (`core/settings_io`,
`core/enum_traits`, an `app` policy), it stays out and the reason is recorded, as in waves 1–2.

### D5. Ceilings from the measurement

Expected 22.3 % and 30 direct. The change sets the ceilings to the measured values and records a
deviation if the result differs from the projection.

## Risks / Trade-offs

- **[`contracts` was header-only and is included everywhere]** → the archive is small, the rank
  and include interface are unchanged, and every consumer already links it.
- **[COM-gated definitions in a non-COM build]** → the unit is added only under the gate and the
  headers are not installed in a COM-free package; the non-COM tree never references them.
- **[The unlock touches headers outside the wave's modules]** → they are only list-entry changes
  (no code), and the `json-free` gate proves each one.
- **[A payload's JSON output changes]** → the payload golden test and the wire-identity test are
  the guard; the definitions move verbatim.
- **[Coverage row addition fails the ratchet]** → the row is added at the measured value with no
  target below it, following the existing rows' shape.

## Migration Plan

1. Record the baseline, the 60-header list per module and the wave-2 non-listable set.
2. `contracts` commit: STATIC target, two units, coverage row, golden tests; then add the app
   settings family to the JSON-free list.
3. `hw` commit: units, CAN tests; then add the metrics configs to the list.
4. `recorder`, `logging`, `hub`, `phm` commits.
5. Measure, set ceilings, re-run the sample, build both COM and non-COM packages.
6. Write the ADR, update `TODO.md` (wave 4), changelog, validate.
7. Rollback: each module commit is independent; `contracts` reverts to INTERFACE with its inline
   pairs and the coverage row is removed in the same revert.

## Open Questions

- Whether the wave-3 `contracts` unit should be one file per payload family (recovery, state) or
  one file. Leaning two files: the file-per-entity rule is about types, and the definitions are
  one-liners; two files keep the COM split obvious.
- Whether wave 4 should also convert `core/settings_io` and `json_field` (the parser program).
  The measured floor of the pair program is 12.6 %; the answer depends on wave 4's measurement.
