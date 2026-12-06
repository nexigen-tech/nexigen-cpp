# Proposal

## Why

The schema-carrying capture landed in `recorder-suite-scoped-capture`, but schema descriptors are still hand-authored: `builtin_schemas.cpp` writes the field layout `{name, type, offset, element_size, count, stride}` for every POD type by hand. A hand-written layout drifts from the struct definition the moment a field is reordered or renamed, so the recorded data would silently decode to the wrong offsets. Producers need a deterministic way to obtain their payload type's schema descriptor.

## What Changes

Introduce a codegen step that produces a schema descriptor from a POD type definition, so producers embed the exact field layout without hand-writing it. The descriptor is the `nexigen.pod` field-layout JSON that `recorder::SchemaDeclare` and the exporter's `DatasetField` already understand.

- A compile-time (or build-time) generator that turns a `Message`/`EventPayload` type into its field-layout descriptor (`name`, `type`, `offset`, `element_size`, `count`, `stride` per field).
- Producers obtain the descriptor from this generator instead of authoring it.

## Capabilities

### New Capabilities

- `recorder/schema-codegen`: descriptors are generated from type definitions.

### Modified Capabilities

None.

## Impact

- **Code:** a generator (compile-time `constexpr` macro path, or a `tools/nexigen-schema-gen` clang tool) plus the descriptor output consumed by producers; `builtin_schemas.cpp` migrates to the generator.
- **Performance / latency:** none — descriptors are cold-path/build-time.
- **APIs / wire formats:** the descriptor JSON format is unchanged (same field-layout vocabulary).
