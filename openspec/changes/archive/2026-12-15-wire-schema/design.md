# Design

## Context

See `proposal.md` — Why. Current facts that shape the implementation:

- `include/nexigen/recorder/schema_layout.hpp` is a header-only vocabulary (no `.cpp`, no
  project includes, only `<array>`, `<cstddef>`, `<cstdint>`, `<span>`, `<string>`,
  `<type_traits>`) defining `FieldDescriptor`, `layout_traits`, `element_size`,
  `element_count`, `fields_to_json`, and the macros `NEXIGEN_SCHEMA_FIELD` /
  `NEXIGEN_SCHEMA_BLOB` in `nexigen::recorder::schema`.
- Only five translation units/headers reference it: `src/recorder/builtin_schemas.cpp`
  (includes the header directly; uses unqualified `schema::` inside `nexigen::recorder`),
  `include/nexigen/hw/can/com/can_channel_status_schema.hpp`,
  `include/nexigen/hw/can/com/can_message_batch_schema.hpp` (both owned by
  `nexigen_hw_can_com`), and `include/nexigen/synchro/sync_payload_schema.hpp` (owned by
  `nexigen_synchro`). `include/nexigen/com/schema/schema_descriptor.hpp` mentions the file in
  a doc comment only.
- The current include graph has 70 direct module edges, including `hw -> recorder` and
  `synchro -> recorder`; `hw -> wire` already exists. The moved header creates no new
  include: `synchro -> wire` is added while the two recorder edges disappear (70 -> 69).
- Module header counts in `docs/architecture.md` and `docs/project-overview.md`: `wire` is
  10, `recorder` is 23; after the move they are 11 and 22 (total stays 613).
- Targets: `nexigen_wire` is defined in `src/wire/can/CMakeLists.txt` and links only
  `nexigen_core`; `src/wire/CMakeLists.txt` currently adds only `can`. `nexigen_hw_can`
  links `PUBLIC nexigen_core nexigen_wire`; `nexigen_hw_can_com` links
  `PUBLIC nexigen_hw_can nexigen_com nexigen_app nexigen_chrono nexigen_recorder PRIVATE
  Threads::Threads`; `nexigen_synchro` links `PUBLIC nexigen_com nexigen_chrono
  nexigen_logging nexigen_metrics nexigen_core nexigen_runtime nexigen_recorder PRIVATE
  Threads::Threads`; `nexigen_recorder` links `PUBLIC nexigen_core nexigen_runtime
  nexigen_chrono PRIVATE nexigen_logging nexigen_tracing`.
- `check_module_namespace.py` accepts `nexigen::wire::schema` as a sub-namespace of module
  `wire`. `check_link_graph.py` resolves a public header include against the owning target;
  source includes are satisfied by module target links. `check_json_free.py` is driven by
  `cmake/json-free-headers.txt`. No release tag exists, so no compatibility shim is kept
  (ADR 0021/0040); the existing `wire` rank-1 row is sufficient.
- No concurrent or atomic component is involved: there is no `alignas(64)` layout, shard
  sizing, or `std::memory_order` decision in this change; the moved code is plain synchronous
  header-only templates/inline functions and a cold string builder.

## Goals / Non-Goals

**Goals:**

- Put the schema-layout vocabulary in the existing rank-1 `wire` module as
  `nexigen::wire::schema` without adding a module, rank or target.
- Remove `hw -> recorder` and `synchro -> recorder` edges and their target links while keeping
  `wire`'s dependency closure `core`-only and all ranks/check gates green.
- Preserve `FieldDescriptor`, macro expansions, `fields_to_json` text, payload layouts and
  producer-announced descriptor strings byte-for-byte.
- Keep the moved header installed, standalone, JSON-free and traceable through the existing
  architecture-facts, link-graph, layering, public-surface and packaging checks.

**Non-Goals:**

- Moving `can_client`, `can_tool_options` or `eds_binding` to `tools` (the separate
  `can-client-to-tools` follow-up) and lowering `hw`/`synchro` ranks.
- Changing the `nexigen.pod.v1` descriptor format, adding new fields/macros, adding
  `to_string`/formatter/JSON APIs to `FieldDescriptor`, or changing `recorder/schema-codegen`
  behavior.
- Splitting `contracts`/`com`, or any header-cost/compile-time refactor.
- Keeping a forwarding shim at the old path (no release exists; ADR 0021/0040).

## Decisions

### D1. Sub-namespace of existing `wire`, not a new module

The header moves to `include/nexigen/wire/schema/schema_layout.hpp` under existing target
`nexigen_wire` (rank 1) and namespace `nexigen::wire::schema`. `src/wire/CMakeLists.txt` adds
`add_subdirectory(schema)` after `can`; `src/wire/schema/CMakeLists.txt` appends the header to
`nexigen_wire`'s existing `PUBLIC FILE_SET HEADERS` via
`target_sources(nexigen_wire PUBLIC FILE_SET HEADERS ...)`. The old path is removed from
`src/recorder/CMakeLists.txt`.

*Alternatives rejected:* a separate `wire-schema` module adds a rank row, target and CMake
surface for a single header with the same `core`-only closure; keeping the header in
`recorder` with a shim leaves the two misdirected edges and violates the no-shim policy.

### D2. Verbatim contract, namespace-only source break

`FieldDescriptor` keeps the same member order/types/alignment and aggregate initialization;
`layout_traits`, `element_size`, `element_count`, `fields_to_json` and both macros keep their
implementations, with only `nexigen::recorder::schema` renamed to `nexigen::wire::schema`.
The JSON builder remains hand-written and parser-free. Consumers update their include to
`<nexigen/wire/schema/schema_layout.hpp>` and their qualified names; no alias/shim is left in
`recorder`. The existing comment in `include/nexigen/com/schema/schema_descriptor.hpp`
is updated to name the new path. *Rejected:* dual namespace aliases — unnecessary for an
unreleased tree and would keep the misleading `recorder::schema` path in banners.

### D3. Link edges follow the include graph

- `nexigen_recorder` gains `PRIVATE nexigen_wire`: only `src/recorder/builtin_schemas.cpp`
  includes the wire schema header; no public recorder header exposes it.
- `nexigen_hw_can_com` drops `nexigen_recorder`: the only recorder includes were the two
  `can_*_schema.hpp` headers; `nexigen_hw_can_com` already reaches `nexigen_wire` through
  `PUBLIC nexigen_hw_can` and its direct wire includes are covered by that public link.
- `nexigen_synchro` replaces `nexigen_recorder` with `PUBLIC nexigen_wire`:
  `sync_payload_schema.hpp` is a public header, so the owning target must expose the wire
  dependency.
- Ranks stay `wire=1`, `recorder=4`, `synchro=5`, `hw=6`; `cmake/layering.tsv` updates the
  `wire` note to mention POD schema layout, and `cmake/link-targets.tsv` needs no change
  (targets unchanged). `check_link_graph.py` remains at zero baseline rows.

### D4. Tests, registries and generated docs

- Add `tests/wire/schema/schema_layout_test.cpp` to the existing `nexigen_wire_tests`
  executable (links `nexigen_wire` only): standalone include, `FieldDescriptor`
  field/offset/size/count/stride for scalar, built-in array, `std::array` and blob through
  the macros, and exact `fields_to_json` output. Existing descriptor gating tests
  (`nexigen_hw_can_client_tests`, `nexigen_synchro_tests`, `nexigen_recorder_tests`) stay
  unchanged and must pass.
- Add `wire/schema/schema_layout.hpp` to `cmake/json-free-headers.txt`; run
  `check_json_free.py` and `tests/packaging/smoke_test.sh` on a COM build to prove the new
  header installs from `nexigen::wire` and no `recorder/schema_layout.hpp` is installed.
- Sync the new `wire/schema-layout` delta into `openspec/specs/wire/schema-layout/spec.md`
  and add its `quality/traceability.tsv` row bound to existing tests
  (`nexigen_wire_tests,nexigen_hw_can_tests,nexigen_hw_can_client_tests,nexigen_synchro_tests,nexigen_recorder_tests`)
  so `check_traceability.py` stays green during apply; archive later sees the spec in sync.
- `check_architecture_docs.py` requires structural updates: `docs/architecture.md` and
  `docs/project-overview.md` header counts (`wire` 11, `recorder` 22), diagram edges
  (`HW --> REC` and `SYN --> REC` removed, `SYN --> WIRE` added; 69 edges), module prose for
  `wire`/`recorder`, facts blocks regenerated with `--write` after adding the spec/ADR.
  `docs/project-brief.md` describes `wire`/`recorder` in prose and gets the same description
  update; no per-module header count column exists there.
- Record the decision in `docs/adr/0043-wire-schema-layout.md`, extend rule 2.12 in
  `docs/agents/architecture-rules.md` to name `wire::schema` and add a Refinement-log entry,
  mark `wire-schema` done in `TODO.md` and the issue in
  `.scratch/wire-module-followups/issues/01-recorder-schema-layout-wire-schema.md`, and add a
  `CHANGELOG.md` entry (source-breaking include/namespace move, edges removed, no shim).

## Risks / Trade-offs

- **Source-breaking include/namespace change** → no release exists and ADR 0021/0040 rejects
  shims; all four consumers, tests, docs and CHANGELOG are updated in one change and the old
  path is checked absent by tests/packaging.
- **New `synchro -> wire` edge could hide a layout coupling** → wire is the lowest vocabulary
  module and is `core`-only; layering/link-graph gates enforce the direction and the diagram
  states the real graph.
- **Forgetting generated docs/facts after the move** → `check_architecture_docs.py` computes
  module header counts and exact diagram edges from the tree and fails until docs/facts are
  updated; `--write` refreshes facts blocks (counts change again after adding this spec/ADR).
- **Target link removal breaking COM/non-COM builds** → verify both the default (COM=OFF)
  build and the COM-enabled Release/ASan/TSan matrices; `check_link_graph.py` proves owning
  targets satisfy every include.
- **Descriptor output regression** → keep the existing JSON golden checks and add a direct
  wire test pinning offsets/stride/JSON text; `fields_to_json` is moved verbatim.

## Migration Plan

1. Move the header/namespace and update CMake target ownership plus the four consumers and
   header comments.
2. Adjust the three target link lists and verify `check_layering.py` / `check_link_graph.py`.
3. Add the wire schema test, update the JSON-free list, run the focused wire/hw/synchro/
   recorder tests and packaging smoke test.
4. Sync the spec, add the traceability row, update the architecture docs/diagram/facts,
   ADR 0043, rules, TODO/issue and CHANGELOG; run the gate ladder and full Debug/Release/
   TSan/ASan matrices. Rollback is a single revert (no binary format or runtime state
   migration).
