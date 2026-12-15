# Proposal

## Why

`include/nexigen/recorder/schema_layout.hpp` contains a plain compile-time POD schema-layout
vocabulary (`FieldDescriptor`, `layout_traits`, `element_size`/`element_count`,
`fields_to_json`, `NEXIGEN_SCHEMA_FIELD` and `NEXIGEN_SCHEMA_BLOB`) and only standard-library
includes. Three independent modules use it: `recorder` (built-in schemas), `hw` (CAN producer
schema descriptors) and `synchro` (`SyncPayload` schema). Because the header lives in `recorder`
(rank 4), the include graph carries `hw -> recorder` and `synchro -> recorder` edges even
though neither module needs recording behavior.

ADR 0040 (`extract-wire-module`) recorded this as the `wire-schema` follow-up, and ADR 0015 rule
2.1 requires a shared type to live in the lowest module every user can depend on. The `wire`
module (rank 1, target `nexigen_wire`, dependency closure `core` only) is already the home of
wire-format vocabulary. Moving the schema-layout header to `wire::schema` removes both
misplaced edges, keeps the descriptor contract byte-for-byte unchanged, and lets `hw`/`synchro`
stop linking `nexigen_recorder`. The architecture-facts gate makes the required graph/document
sync mechanical.

## What Changes

- **Move the header and namespace.** Move
  `include/nexigen/recorder/schema_layout.hpp` to
  `include/nexigen/wire/schema/schema_layout.hpp` and rename the namespace from
  `nexigen::recorder::schema` to `nexigen::wire::schema`. Keep `FieldDescriptor`'s
  fields/types/order, `layout_traits`, `element_size`, `element_count`, `fields_to_json` and
  both macros' computed values and JSON spelling unchanged. Remove the old header without a
  shim (no release tag exists, per ADR 0021/0040).
- **Move target ownership and update consumers.** Add
  `src/wire/schema/CMakeLists.txt` to append the header to the existing `nexigen_wire`
  `FILE_SET HEADERS`; remove the old header from `src/recorder/CMakeLists.txt`. Update
  `src/recorder/builtin_schemas.cpp`, `include/nexigen/hw/can/com/can_channel_status_schema.hpp`,
  `include/nexigen/hw/can/com/can_message_batch_schema.hpp`,
  `include/nexigen/synchro/sync_payload_schema.hpp` and the related header comments.
- **Fix the link edges.** `nexigen_recorder` gains a private link to `nexigen_wire`;
  `nexigen_hw_can_com` drops its unused `nexigen_recorder` link; `nexigen_synchro` replaces
  `nexigen_recorder` with a public `nexigen_wire` link. The include graph loses
  `hw -> recorder` and `synchro -> recorder` and gains `synchro -> wire`, reducing the direct
  module edges from 70 to 69.
- **Tests and registers.** Add `tests/wire/schema/schema_layout_test.cpp` to
  `nexigen_wire_tests`; keep the existing CAN/synchro/recorder schema golden assertions
  unchanged. Add the header to `cmake/json-free-headers.txt`, add the new
  `wire/schema-layout` capability row to `quality/traceability.tsv`, update ADR (`0043`),
  architecture module tables/diagram/facts blocks, `TODO.md`, the follow-up issue and
  `CHANGELOG.md`, and verify the packaging smoke test installs the new header only under
  `wire/schema/`.

**Performance, latency, time and memory-allocation impact:** none. The change moves a
header-only vocabulary between modules and updates namespaces/includes; no runtime path,
binary layout, descriptor output, hot-path latency (0 ns delta) or allocation behavior changes.
Compile time is neutral or slightly improved because `hw`/`synchro` no longer pull the
`recorder` include and target link.

## Capabilities

### New Capabilities

- `wire/schema-layout`: location, namespace and ownership of the POD schema-layout vocabulary
  in the rank-1 `wire` module, its preserved descriptor contract, consumer dependency direction
  and documentation/registry parity.

### Modified Capabilities

- None. `recorder/schema-codegen` behavior and `wire/can-vocabulary` requirements are
  unchanged; the moved vocabulary is specified under the new capability.

## Impact

Files: `include/nexigen/wire/schema/schema_layout.hpp`,
`include/nexigen/recorder/schema_layout.hpp` (removed),
`src/wire/CMakeLists.txt`, `src/wire/schema/CMakeLists.txt`,
`src/recorder/CMakeLists.txt`, `src/recorder/builtin_schemas.cpp`,
`src/hw/can/com/CMakeLists.txt`, `src/synchro/CMakeLists.txt`,
`include/nexigen/hw/can/com/can_channel_status_schema.hpp`,
`include/nexigen/hw/can/com/can_message_batch_schema.hpp`,
`include/nexigen/synchro/sync_payload_schema.hpp`,
`include/nexigen/com/schema/schema_descriptor.hpp`,
`tests/wire/schema/schema_layout_test.cpp`, `tests/CMakeLists.txt`,
`cmake/json-free-headers.txt`, `cmake/layering.tsv`, `docs/architecture.md`,
`docs/project-overview.md`, `docs/project-brief.md`, `docs/agents/architecture-rules.md`,
`docs/adr/0043-wire-schema-layout.md`, `openspec/specs/wire/schema-layout/spec.md`,
`quality/traceability.tsv`, `TODO.md`, `.scratch/wire-module-followups/issues/01-*.md`,
`CHANGELOG.md`. No new module, rank, archive target, ABI change or runtime dependency is
introduced.
