# Proposal

## Why

The CAN frame vocabulary (`CanMessage`, its enums and flags, `CanMessageBatch`,
`CanChannelStatus`, `CanChannelState`, the event codes) lives in `hw`, rank 6,
next to drivers and channel configuration. That placement contradicts rule 2.1 ("a type
lives in the lowest module that every user can depend on") and makes the rank table lie:

- `canopen` includes `hw` through **one header only** — `hw/can/can_message.hpp`, in
  11 files — and nothing else from `hw`. Because `hw` is rank 6, `canopen` is recorded at
  rank 7 (the top of the table) although it depends on `core`, `wire` vocabulary, `logging`
  and `metrics` only; its primary target already links `nexigen_core nexigen_hw_can`, where
  `nexigen_hw_can` itself links only `core`. The link graph is cleaner than the rank table.
- `tools/nexigen-canview` includes `hw/can/can_message.hpp` in 20 files and the batch,
  status and event-code headers besides. It needs wire formats, not drivers.
- The closure of `can_message.hpp` is 10 headers: 4 from `core` and 6 from `hw/can`. No
  `com`, no `chrono`, no `app`, no `recorder`. It is plain data that only sits at rank 6
  because of its address.

This is the same defect `runtime` had in ADR 0024 and `contracts` had in ADR 0015; the
fix follows the same pattern: give the wire vocabulary its own lowest-rank module.

Measured blast radius (2026-12-14, `git grep` over `include/`, `src/`, `tools/`,
`tests/`, `examples/`; namespace-qualified symbol uses):

| Symbol | Uses | Files |
|---|---:|---:|
| `CanMessage` | 290 | 94 |
| `CanMessageBatch` | 157 | 28 |
| `CanMessageKind` | 166 | 34 |
| `CanMessageOrigin` | 40 | 12 |
| `CanErrorFlags` | 45 | 9 |
| `CanFrameFlags` | 63 | 28 |
| `CanTimestampSource` | 35 | 17 |
| `CanChannelState` | 54 | 11 |
| `CanChannelStatus` | 97 | 24 |
| `event_rx`/`event_tx`/`event_error`/`event_overload`/`event_bus_idle`/`event_status` | 34 | — |

The ten headers are included by 75 files; the five compiled units (plus
`vocabulary_json.cpp`) are under `src/hw/can/`. No release tag exists (`git tag` empty,
`0.1.0`), so a move costs no external consumer, and the ABI job skips when there is no
previous tag.

## What Changes

- **New module `wire` at rank 1** (`include/nexigen/wire/can/`, `src/wire/can/`, target
  `nexigen_wire`, namespace `nexigen::wire::can`), depending on `core` only. It owns the
  ten CAN wire-vocabulary headers and the six compiled units that define their
  `to_string`, JSON and flag operations.
- **Moved out of `hw`:** `can_message`, `can_message_batch`, `can_message_kind`,
  `can_message_origin`, `can_error_flags`, `can_frame_flags`, `can_timestamp_source`,
  `can_channel_state`, `can_channel_status`, `can_event_code`.
  **Stays in `hw`:** `can_driver`, `can_driver_capabilities`, `i_can_message_sink`,
  `can_channel_config`/`_set`/`_name`/`_tracker`, `can_message_ring`, `can_monitor_filter`,
  `can_service_names`, `can_tool_options`, `eds_binding`, and everything under
  `hw/can/com/` (transport glue that needs `com`, `chrono`, `recorder` and `app`).
- **Namespace and include paths change** (`nexigen::hw::can::CanMessage` →
  `nexigen::wire::can::CanMessage`, `<nexigen/hw/can/can_message.hpp>` →
  `<nexigen/wire/can/can_message.hpp>`). No alias, no shim (`quality/shim-budget.tsv`
  stays at zero).
- **Wire identity and layout are preserved:** `IOX2_TYPE_NAME` stays
  `"nexigen.hw.can.CanMessageBatch"` / `"nexigen.hw.can.CanChannelStatus"`, the schema
  descriptors keep those names, `CanMessage` keeps its `alignas(8)` layout. A golden test
  pins both before the move and stays after it.
- **Ranks:** add `wire` 1; lower `canopen` from 7 to 4 (its highest remaining dependency
  is `metrics`/`logging` at 3; it no longer includes or links `nexigen_hw_can`). `hw`
  remains at 6 (it still depends on `app`, `recorder` and `com` through its adapters).
- **Registries and docs:** `cmake/layering.tsv`, `cmake/link-targets.tsv`,
  `src/wire/can/CMakeLists.txt`, root `CMakeLists.txt` (module add + export),
  `cmake/Coverage.cmake` module scopes, `quality/ratchet.tsv` coverage rows,
  `cmake/json-free-headers.txt`, `cmake/header-cost-sample.txt`,
  `quality/header-cost.tsv`, the three architecture documents with the mermaid diagram,
  `docs/agents/architecture-rules.md`, `docs/agents/quality-gates.md`, `CHANGELOG.md`,
  `GLOSSARY.md` / `GLOSSARY_RUS.md`, and ADR 0040.

Non-goals: moving `recorder/schema_layout.hpp` into a future `wire::schema` (tracked
separately), moving `can_client` / `can_tool_options` / `eds_binding` into `tools`, changing
`can_service_names` or channel naming, changing any behavior or payload field, adding a new
gate, or moving any payload into `contracts`.

## Capabilities

### New Capabilities

- `wire/can-vocabulary`: the `wire` module owns the plain CAN wire-format vocabulary at
  rank 1, above `core` and below every consumer (`hw`, `canopen`, tools), and the move
  preserves binary layout, wire-identity names and the formatting/JSON contracts.

### Modified Capabilities

None. `quality/module-layering` is the gate contract and does not change; adding the
`wire` row is data. `core/runtime-boundary` is untouched.

## Impact

- **Performance / latency / memory:** none. The change is compile-time only — namespace
  spelling and include paths. No function body, field, layout, allocation or atomic
  changes; `CanMessage` keeps `alignas(8)` and the same offsets (pinned by a golden
  test). No hot path is touched; no latency scenario changes.
- **Observability:** none. The wire types are data-plane values and stay telemetry-free
  (ADR 0005 boundary); no metric, log event, span or instrument is added or moved.
- **Compile time:** the include closure of each moved header is unchanged (same `core`
  headers), so standalone cost is expected within measurement noise; the header-cost
  sample re-measures `wire/can/can_message.hpp` against the recorded 458 ms anchor.
- **API:** source-breaking only in spelling and include path. No release exists, so no
  shipped consumer depends on the old spelling; no alias or shim is kept. Wire identity
  strings do not change, so existing `.nxrec` sessions remain readable.
- **Code:** 10 headers and 6 compiled units move; ~75 files update includes/qualified
  names across `hw`, `canopen`, `tools/nexigen-can*`, tests and the packaging consumer;
  one new `src/wire/can/CMakeLists.txt`; `src/canopen` drops its `nexigen_hw_can` link.
- **Risk:** a missed `nexigen::hw::can` spelling breaks compilation (caught by the full
  build); a changed `IOX2_TYPE_NAME` would silently break recording compatibility (caught
  by the golden test and the schema-name test in `tests/com`).
