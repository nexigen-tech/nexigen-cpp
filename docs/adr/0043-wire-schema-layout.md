# ADR 0043 — POD schema-layout vocabulary in `wire::schema`

- **Status:** Accepted
- **Date:** 2026-12-15
- **Scope:** `include/nexigen/wire/schema/schema_layout.hpp`,
  `include/nexigen/recorder/schema_layout.hpp` (removed),
  `include/nexigen/hw/can/com/can_channel_status_schema.hpp`,
  `include/nexigen/hw/can/com/can_message_batch_schema.hpp`,
  `include/nexigen/synchro/sync_payload_schema.hpp`,
  `include/nexigen/com/schema/schema_descriptor.hpp`,
  `src/recorder/builtin_schemas.cpp`, `src/wire/`, `src/recorder/CMakeLists.txt`,
  `src/hw/can/com/CMakeLists.txt`, `src/synchro/CMakeLists.txt`,
  `tests/wire/schema/schema_layout_test.cpp`, `cmake/layering.tsv`,
  `cmake/json-free-headers.txt`, architecture docs and traceability
- **Change:** `openspec/changes/wire-schema`
- **Spec:** `wire/schema-layout`
- **Gates:** `cmake/check_layering.py`, `cmake/check_link_graph.py`,
  `cmake/check_module_namespace.py`, `cmake/check_public_surface.py`,
  `cmake/check_json_free.py`, `cmake/check_architecture_docs.py`,
  `cmake/check_traceability.py`
- **Follows:** ADR 0040 (`extract-wire-module`), ADR 0015 rule 2.1

## Context

`include/nexigen/recorder/schema_layout.hpp` defines the compile-time POD schema-layout
vocabulary: `FieldDescriptor`, `layout_traits`, `element_size`, `element_count`,
`fields_to_json`, and the `NEXIGEN_SCHEMA_FIELD` / `NEXIGEN_SCHEMA_BLOB` macros in
`nexigen::recorder::schema`. The header is header-only, includes only standard-library
headers, and has no dependency on recording behavior.

It is used by three modules: `recorder` (`src/recorder/builtin_schemas.cpp`), `hw`
(`include/nexigen/hw/can/com/can_channel_status_schema.hpp` and
`can_message_batch_schema.hpp`) and `synchro` (`include/nexigen/synchro/sync_payload_schema.hpp`).
Because it lived in rank-4 `recorder`, the include graph carried `hw -> recorder` (rank 6 to 4)
and `synchro -> recorder` (rank 5 to 4), and `nexigen_hw_can_com` and `nexigen_synchro` linked
`nexigen_recorder` only for this header. ADR 0040 recorded the follow-up as `wire-schema`;
ADR 0015 rule 2.1 asks for the lowest module every user can depend on.

Baseline before the move: 19 modules, 70 direct module include edges; `docs/architecture.md`
and `docs/project-overview.md` listed `wire` with 10 headers and `recorder` with 23. No release
tag exists (`git tag` is empty), so no compatibility shim is kept (ADR 0021/0040).

## Decision

### D1. `wire::schema` sub-namespace of the existing rank-1 `wire` module

The header moves to `include/nexigen/wire/schema/schema_layout.hpp` and its namespace
becomes `nexigen::wire::schema`. It stays in the existing `nexigen_wire` target:
`src/wire/CMakeLists.txt` adds `schema` after `can`, and `src/wire/schema/CMakeLists.txt`
appends the header to `nexigen_wire`'s `PUBLIC FILE_SET HEADERS`. The old path leaves
`src/recorder/CMakeLists.txt` and is not installed.

`wire` keeps rank 1 and its only nexigen dependency stays `nexigen_core`; the header's
include closure is standard library only, so the rank-1 closure rule is preserved. The
`wire` note in `cmake/layering.tsv` is updated; no module, rank or target is added.
*Rejected:* a separate `wire-schema` module — it would add a rank row, target and CMake surface
for one header with no dependency difference; *rejected:* keeping `recorder/schema_layout.hpp`
with a forwarding shim — shims are not kept for unreleased trees and the misleading edges would
remain.

### D2. Descriptor contract is preserved; only the namespace changes

`FieldDescriptor`'s members, types, aggregate layout, `layout_traits` specializations,
`element_size`/`element_count`, `fields_to_json` and both macros keep their implementations
verbatim; only the namespace/qualified expansion changes. Producer-announced schema JSON,
field offsets/counts/strides, payload struct layouts and identity strings are unchanged. The
existing comment in `include/nexigen/com/schema/schema_descriptor.hpp` points to the new path.
All four consumers update their include and namespace; no dual-namespace alias is added.

### D3. Link edges mirror the new include graph

- `nexigen_recorder` links `nexigen_wire` privately: only
  `src/recorder/builtin_schemas.cpp` includes the moved header; no public recorder header
  exposes it.
- `nexigen_hw_can_com` drops `nexigen_recorder`: its two schema headers are the only
  recorder includes in `hw`, and `nexigen_hw_can` already exposes `PUBLIC nexigen_wire`.
- `nexigen_synchro` replaces `nexigen_recorder` with `PUBLIC nexigen_wire`:
  `sync_payload_schema.hpp` is a public header including the wire schema vocabulary.
- The include graph loses `hw -> recorder` and `synchro -> recorder` and gains
  `synchro -> wire` (`hw -> wire` already exists from CAN vocabulary), reducing direct module
  edges from 70 to 69. Ranks stay `wire=1`, `recorder=4`, `synchro=5`, `hw=6`.

### D4. Tests, parser-free list and registries

- A new `tests/wire/schema/schema_layout_test.cpp` in `nexigen_wire_tests` pins scalar,
  built-in-array, `std::array` and blob descriptors (`offsetof`/`sizeof`/count/stride) and
  the exact `fields_to_json` text. Existing CAN/synchro/recorder descriptor checks stay
  unchanged.
- `wire/schema/schema_layout.hpp` is added to `cmake/json-free-headers.txt`; the packaging
  smoke test verifies the installed path exists and `recorder/schema_layout.hpp` is absent.
- The `wire/schema-layout` capability is synced to `openspec/specs/wire/schema-layout/spec.md`
  and bound in `quality/traceability.tsv` to the wire, hw, hw-client, synchro and recorder
  tests. Architecture tables, mermaid edges, facts blocks, `docs/agents/architecture-rules.md`
  rule 2.12, `TODO.md`, the follow-up issue and `CHANGELOG.md` record the move.

## Consequences

- `hw` and `synchro` no longer include or link `recorder`; `wire` becomes the shared home of
  both CAN wire values and the POD schema-layout vocabulary, with fan-in `{hw, canopen, synchro}`.
- The include path and namespace move is source-breaking for external consumers; there is no
  shim because no release exists. The change is documented in `CHANGELOG.md`.
- The descriptor JSON and payload layouts are byte-for-byte unchanged; only a trivial
  namespace/include update is needed by consumers.
- The remaining `can-client-to-tools` follow-up (`can_client`, `can_tool_options`,
  `eds_binding`) is unaffected and still removes `hw -> app` / lets `hw` lower its rank.
