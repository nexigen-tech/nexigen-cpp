# Design

## Context

`recorder::SchemaDeclare` carries a `nexigen.pod`/`jsonschema` field-layout descriptor (`{"type":"object","fields":[{name,type,offset,element_size,count,stride}]}`), and the exporter's `DatasetField` decodes from that same layout. Today the layout is hand-written in `builtin_schemas.cpp`. This change generates it from the struct.

## Goals / Non-Goals

**Goals:**

- A producer obtains its type's descriptor deterministically, in lockstep with the struct.
- No change to the on-disk descriptor format or the exporter.

**Non-Goals:**

- No runtime reflection (C++23, no RTTI); descriptors are build/compile-time.
- No change to `com::SchemaDescriptor` transport.

## Decisions

### D1 — Compile-time generator over a clang tool

Two viable mechanisms; this change implements the compile-time path first:

- **D1a (recommended): compile-time `constexpr` descriptor.** A macro/helper
  (using `offsetof`, `sizeof`, `std::array` extents) builds a
  `static constexpr` field-layout descriptor at compile time, so the layout is
  guaranteed to match the compiled struct. No extra toolchain dependency.
  `offsetof`/`sizeof`/`decltype` need only the type's **headers**, not linking,
  so the recorder generates LogFrame/SpanFrame descriptors without linking
  logging/tracing.
- **D1b: `tools/nexigen-schema-gen` clang tool.** Parses a header with
  libclang/libtooling and emits descriptors. Fully automatic but adds a
  clang-tooling build dependency.

`MetricFrame` is out of scope for D1a: its descriptor is a computed union
flattening (renamed members such as `ignored_samples` → `statistics_ignored`,
and computed percentiles p50/p90/p99/p999) that `offsetof` cannot express; it
stays hand-written and pinned by tests.

### D2 — Field-layout vocabulary

The generator emits the existing `nexigen.pod` field-layout JSON, so the
recorder and exporter need no change: `type` spells a scalar/array type,
`offset`/`element_size`/`count`/`stride` describe the memory layout.

## Risks / Trade-offs

- **Compile-time macro still names each field** → the field list is still
  spelled once, but offsets/sizes are derived, not hand-written, so a reorder
  or resize cannot silently drift. D1b (clang tool) is the follow-up for full
  automation.
