# Design

## Context

See `proposal.md` for the baseline. Facts that shape this wave:

- The recipe is settled by wave 1: declare with `json_fwd`, define in the module unit, switch
  from `enum_traits` to `enum_engine` when only names are needed, add to the JSON-free list when
  the closure allows it.
- The wave-1 experience matters twice: the measured share (50.9 %) beat the projection (64.0 %)
  because converted headers stopped including `enum_traits`; and ten converted headers could not
  be listed because their closure still reached a later-wave carrier. Both effects repeat here.
- Eight direct carriers in the four modules are non-convertible (template pairs or parser
  aggregates) and stay; they are the reason wave 2 does not reach the floor.
- `tracing` and `metrics` are the modules most included by other modules' public headers, so
  their conversion also removes indirect paths — the measurement, not the projection, decides
  the ceiling.

## Goals / Non-Goals

**Goals:**

- Convert 65 headers; measured share **41.8 %** (238 / 570), direct carriers 90.
- A repeatable per-module commit: convert, list, lower ceilings, tests.
- Honest record of the headers that cannot be listed yet.

**Non-Goals:**

- Converting the eight keepers (template pairs, parser aggregates).
- Waves 3–4.
- Changing `enum_traits` itself (it stays the glue for the keepers and for the units).
- Any output, API or namespace change.

## Decisions

### D1. `enum_traits` → `enum_engine` is part of every conversion

A converted header that needs `to_string`/`from_string` for its enum includes
`core/enum_engine.hpp`; only the unit that defines the pair includes `enum_traits`. The measured
difference between 46.7 % and 41.8 % is exactly this step, so the task list makes it explicit
per module rather than a general note.

### D2. Per-module commits with their own ceilings

Order: `tracing` (20), `metrics` (16), `synchro` (15), `app` (14). Each commit converts the
module, adds its unit(s), runs its suite, lowers both ceilings and records the value. A
module-sized commit keeps the failure surface small and the review mechanical.

### D3. The 22 measured non-listable headers are recorded, not hidden

They reach a keeper or a later-wave carrier: `tracing/span_record.hpp`, `core/app_id.hpp`,
`core/settings_diagnostic.hpp`, `logging/settings.hpp`, `app/supervision_settings.hpp`,
`metrics/metric_record.hpp`, `metrics/instrument_helpers.hpp`. The change adds them to the ADR's
"converted but not yet listable" table with the carrier, exactly as wave 1 did for ten.
`json_direct_carriers` counts them as converted; `json_reach_share` does not drop for them until
their carrier moves. The executed audit found 22, not the 15 projected here; the final list is
in ADR 0033.

### D4. Ceilings follow measurement, not the projection

After the four commits, the change measures both metrics and sets the ceilings to the measured
values. The 40.5 % projection and the measured 41.8 % (238 carriers) are both recorded in the
proposal and ADR 0033; the deviation is explained in the ADR rather than absorbed silently.

### D5. Sample and tests

- `header-cost` sample: replace the wave-1 additions with the two heaviest converted headers of
  this wave (likely `tracing/tracer_provider_config.hpp` and `metrics/metric_snapshot.hpp` or
  their actual heaviest) and record the medians.
- Tests: each module's suite must pass unchanged; the JSON round trips are covered by the
  existing tests (the definitions moved, the behaviour did not); coverage must keep the module
  floors (`tracing` 95.3, `metrics` 95.8, `synchro` 95.0, `app` 96.7 line; check the branch
  floors).
- Packaging: one installed consumer per module calls a converted pair and links against the
  prefix.

## Risks / Trade-offs

- **[A converted header still reaches a keeper]** → recorded per D3; the direct-carrier metric
  still counts the conversion, the share does not.
- **[`tracing`/`metrics` conversion changes an inline hot-path function]** → the pairs are cold
  path; the allocation-trap and latency gates are the guard.
- **[The wave is 65 headers]** → four commits, one per module, each green on all trees.
- **[A definition is defined twice]** → the module unit is the only definition site; the header
  declares. The build catches a duplicate at link time.
- **[`app` has policy templates]** → `policies/iceoryx2_policy.hpp` and `telemetry_layout.hpp`
  stay keepers; the other 14 convert.

## Migration Plan

1. Record the baseline and the expected non-listable list.
2. `tracing` commit, then `metrics`, then `synchro`, then `app`; each lowers both ceilings.
3. Measure, set the ceilings from the measurement, re-run the sample and the package test.
4. Write the ADR, update `TODO.md` (waves 3–4), changelog.
5. Rollback: each module commit is independent; reverting restores its inline pairs and raises
   the ceilings with it.

## Open Questions

- Whether the wave-2 `app` conversion should also absorb `app/detail/application_impl*.hpp`, which
  are top closure headers but not JSON carriers. Out of scope: they are compile-surface work, not
  JSON work.
- Whether the parser program should be planned now that the pair program has a measured floor
  near 12–40 %. Decided after wave 4's measurement.
