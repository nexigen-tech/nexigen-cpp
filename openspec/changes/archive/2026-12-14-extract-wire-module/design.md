# Design

## Context

See `proposal.md` for the measured blast radius. Facts that shape the approach:

- The ten headers are plain values: nine are enums/structs with `to_string`, JSON and
  `std::formatter`, one (`can_event_code.hpp`) is a set of `inline constexpr` event-code
  constants. Their include closure is `core` plus `hw/can` only; the four `core` headers are
  `result.hpp`, `error_code.hpp`, `enum_engine.hpp`, `serialization_mandate.hpp`.
- `hw` also holds driver contract, channel config/tracker, ring/filter, CLI options and the
  `hw/can/com/` transport glue. Only the vocabulary moves; the rest is genuinely hardware
  or `com`-facing.
- `canopen` includes exactly one `hw` header (`hw/can/can_message.hpp`, 11 files) and
  otherwise `core`, `logging` and `metrics` (the latter two through the
  `canopen_observability` secondary target). Its primary target declares
  `nexigen_core nexigen_hw_can`, and `nexigen_hw_can` itself links only `core`.
- `canopen`'s public API takes `CanMessage` by const reference in `decode_heartbeat`,
  `Monitor::feed`, `SdoAssembler::feed` and others; changing the namespace changes their
  mangled names. There is no release tag, so the ABI job skips (`run-abi-check.sh`).
- Two payloads carry `IOX2_TYPE_NAME`: `CanMessageBatch` and `CanChannelStatus`. Their
  strings are pinned by `tests/com/com_test.cpp` and `tests/hw/can/can_client_test.cpp`, and
  the schema headers in `hw/can/com/` build descriptors from those constants.
- `quality/shim-budget.tsv` is empty and shims are only tolerated for a recorded,
  shrink-only budget with the compatibility test as the sole allowed user.
- The active `latency-budget` change reserves ADR 0039; the next free number is 0040.

## Goals / Non-Goals

**Goals:**

- Put the CAN wire vocabulary in a lowest-rank module `wire` (rank 1), namespace
  `nexigen::wire::can`, target `nexigen_wire`, depending on `core` only.
- Remove `canopen`'s include and link dependence on `hw`; lower its rank honestly.
- Preserve binary layout, wire-identity names and the formatting/JSON contract, proven by
  a golden test written before the move.
- Keep the move atomic, without aliases or forwarding shims.

**Non-Goals:**

- Creating `wire::schema` for `recorder/schema_layout.hpp`; that is a follow-up change.
- Moving `can_client`, `can_tool_options` or `eds_binding` into `tools`; follow-up.
- Changing `can_service_names`, channel naming/config, or any behavior.
- Adding a new gate: the existing layering, link-graph, namespace, architecture-docs and
  coverage gates already cover the new module.

## Decisions

### D1. Module shape: `wire`, rank 1

Directory `include/nexigen/wire/can/`, sources `src/wire/can/`, target `nexigen_wire`
(STATIC, exported as `nexigen::wire`), `PUBLIC nexigen_core`. Rank 1 because the only
`nexigen` dependency is `core` (rank 0); at rank 1 it sits beside `runtime` and below
`chrono`/`com` (rank 2) and every consumer. `src/wire/can/CMakeLists.txt` follows the
module-surface pattern (`add_library` + alias + `FILE_SET HEADERS` + `nexigen_precompile`);
the root `CMakeLists.txt` adds `add_subdirectory(src/wire)` and exports the target.

### D2. Membership: plain wire vocabulary only

A header belongs in `wire::can` when it describes a value that travels on the CAN wire (or
is derived from it) and its include closure is only `core` plus `wire` headers. It does not
include `com`, `chrono`, `app`, `recorder` or `hw`; the rank-1 row makes that failure
loud in `check_layering.py` (any module at rank ≥ 1 is forbidden except `core`; `runtime`
is same-rank and also forbidden).

In: `can_message`, `can_message_batch`, `can_message_kind`, `can_message_origin`,
`can_error_flags`, `can_frame_flags`, `can_timestamp_source`, `can_channel_state`,
`can_channel_status`, `can_event_code`.
Out: driver contract (`can_driver`, `can_driver_capabilities`, `i_can_message_sink`),
channel config/tracker (`can_channel_config`, `can_channel_set`, `can_channel_name`,
`can_channel_tracker`), buffers/filters (`can_message_ring`, `can_monitor_filter`),
transport naming (`can_service_names`), CLI (`can_tool_options`, `eds_binding`), and
`hw/can/com/*`.

*Alternative:* keep `can_channel_state`/`can_channel_status` in `hw` because they describe
the channel rather than a frame. Rejected: they are payloads with `IOX2_TYPE_NAME` and
share the same enum/flag vocabulary; splitting one wire payload type from the others
leaves the module boundary arbitrary and costs a second pass over the same files.

### D3. Wire identity and binary layout are contracts

- `CanMessageBatch::IOX2_TYPE_NAME` stays `"nexigen.hw.can.CanMessageBatch"` and
  `CanChannelStatus::IOX2_TYPE_NAME` stays `"nexigen.hw.can.CanChannelStatus"`. The string
  is a historical wire identifier, not a reflection of the C++ namespace; renaming it
  would orphan existing `.nxrec` sessions. A comment beside each constant says so.
- The schema helpers in `hw/can/com/can_*_schema.hpp` keep building descriptors from those
  constants; the names in `tests/com` remain unchanged.
- `CanMessage` keeps `alignas(8)`, field order and offsets; `CanMessageBatch` and
  `CanChannelStatus` keep their layout. A golden test asserts `sizeof`, `alignof` and
  `offsetof` of the fields plus the two strings before the move and after it.

### D4. No alias, no shim — one atomic move

`shim-budget.tsv` is zero and only shrinks. A forwarding header or `using` alias would keep
the old spelling and namespace alive and is recorded practice as debt. The move is one
compiling unit: declarations and call sites change together. The rollback unit is the move
itself.

### D5. Links and ranks

- `nexigen_hw_can` links `PUBLIC nexigen_core nexigen_wire` (its headers include moved
  headers); `nexigen_hw_can_com` already reaches `wire` through `hw_can`, and gains a
  direct link only if `check_link_graph.py` asks for one.
- `nexigen_canopen` primary links `PUBLIC nexigen_core nexigen_wire` and drops
  `nexigen_hw_can`; the `canopen` headers include no `hw` path afterwards. The
  `canopen_observability` target keeps its `logging`/`metrics` links.
- `cmake/layering.tsv`: add `wire 1 "CAN and future bus wire formats"`, change `canopen`
  from 7 to 4 (highest remaining dependency is rank 3: `logging`, `metrics`; rank 4 is
  strictly above them). `hw` stays at 6 (still depends on `app` through `can_client`,
  `recorder` through schemas, `com` through adapters).
- No concurrent/atomic component is added or changed: no `std::memory_order` choice, no
  shard sizing, no `alignas(64)`; the only constrained layout is `CanMessage`'s existing
  `alignas(8)`, pinned by D3.

### D6. Registries and baselines touched

`cmake/layering.tsv`; `cmake/link-targets.tsv`; root `CMakeLists.txt` (add_subdirectory,
`NEXIGEN_EXPORT_TARGETS`, `EXPORT_NAME wire`); `src/hw/can/CMakeLists.txt` (header set and
link); `src/canopen/CMakeLists.txt` (link); `tests/CMakeLists.txt` (new wire test target);
`cmake/Coverage.cmake` (`wire` in `_nexigen_coverage_scopes`); `quality/ratchet.tsv`
(`coverage.module wire` at the measured floor, and `hw` re-measured); `cmake/json-free-headers.txt`
(paths of the nine moved headers listed there); `cmake/header-cost-sample.txt` and
`quality/header-cost.tsv` (re-measure the moved `can_message.hpp`); the three architecture
documents and mermaid diagram; `docs/agents/architecture-rules.md` (rule 2.x names `wire`
and its membership criterion); `docs/agents/quality-gates.md` if it lists module scopes;
`GLOSSARY.md` / `GLOSSARY_RUS.md` (`wire` term and the boundary with `com` and `hw`);
`CHANGELOG.md`; `docs/adr/0040-wire-can-vocabulary.md`.

### D7. Migration order

Golden test first against the current headers (it must pass before anything moves), then
the module and declarations, then consumers in dependency order: `hw`, `canopen`, tools
(`nexigen-canview`, `canmon`, `canrx`, `cantx`, `canvbus`), tests and packaging consumer.
The compiling state is the whole move; verification runs on it.

## Risks / Trade-offs

- **Missed spelling or include path** → compile error in a tree; covered by building all
  trees (Debug, Release COM, ASan COM, TSan COM, Clang, COM OFF).
- **Wire identity regression** → caught by the golden test and the unchanged schema-name
  assertions; the constant itself is not edited.
- **Coverage drops or moves** → the five compiled units move from the `hw` bucket to
  `wire`; covered by measuring both trees and recording the `wire` floor at the measured
  value, and raising `hw` if its measured value changes upward.
- **Header-cost row orphaned** → re-measured with `cmake/measure_header_cost.py`; the old
  path row is replaced, not duplicated.
- **Tooling baselines** → `tidy-baseline.tsv` has no rows for the moved headers (checked);
  `json-free-headers.txt` paths are updated for the nine listed headers.

## Observability

The change adds no observable behavior: no metric instrument, no log event, no span, no
runtime boundary change. The `wire` module is data-plane vocabulary and must stay
telemetry-free (ADR 0005); a scenario in `wire/can-vocabulary` says so, and the rank-1 row
makes including `logging`/`metrics`/`com` a layering violation.
