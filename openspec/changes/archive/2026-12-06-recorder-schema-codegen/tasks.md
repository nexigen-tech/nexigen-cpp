# Tasks

## 1. Compile-time generator

- [x] 1.1 Add a compile-time field-layout descriptor helper (`nexigen/recorder/schema_layout.hpp`: `FieldDescriptor`, `layout_traits` for scalar/builtin-array/`std::array`, the `NEXIGEN_SCHEMA_FIELD` and `NEXIGEN_SCHEMA_BLOB` macros, and `fields_to_json`) that derives offset/element_size/count/stride via `offsetof`/`sizeof`.

## 2. Migrate builtin schemas

- [x] 2.1 Rewrite `builtin_schemas.cpp` to generate eight descriptors through the generator: the recorder-owned and chrono types (GapMarker, TimeSync, VideoFrameRef, VideoStreamConfig, TimeBase, TimeSnapshot) plus LogFrame and SpanFrame (compile-time `offsetof` needs only the headers, not linking). MetricFrame stays hand-written: its descriptor is a computed union flattening (renamed members, computed percentiles) that `offsetof` cannot express.

## 3. Producer surface

- [x] 3.1 The `NEXIGEN_SCHEMA_FIELD`/`NEXIGEN_SCHEMA_BLOB` macros plus `fields_to_json` are the producer surface; the recorder suite round-trips the generated descriptors (built-in schema decoding pins the layouts).

## 4. Verification

- [x] 4.1 Build (`cmake --build build -j 64`) and run `nexigen_recorder_tests`; the generated descriptors produce the same layouts as before (2382 checks, 0 failed).
