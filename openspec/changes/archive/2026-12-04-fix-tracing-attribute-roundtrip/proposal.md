# Proposal

## Why

Two deserialization bugs corrupt span attributes on the JSON round-trip. First,
`SpanRecord`'s attribute-array helper (`src/tracing/record_format.cpp`,
`from_json_attributes`) detects a "cleanly parsed" element with the heuristic
`key_view().empty() && type == Int64`, which is indistinguishable from a valid
attribute with an empty key — so a legitimate `store("", ...)` attribute is
silently dropped. Second, `SpanFrame`'s attribute-array reader
(`src/tracing/span_frame_format.cpp`, `read_attributes`) writes directly into
the destination with no staging or skip, so a malformed element is counted as a
valid attribute and a reused frame leaks the previous frame's attribute values.
The two readers are also divergent copies of the same logic. This fixes both
readers to a single, explicit parse-success signal so valid attributes always
round-trip and malformed elements are skipped.

## What Changes

- **`SpanRecord` attribute array** (`src/tracing/record_format.cpp`): replace
  the empty-key heuristic in `from_json_attributes` with an explicit
  parse-success check so a valid empty-key attribute round-trips, and a
  malformed element is skipped without mutating the destination.

- **`SpanFrame` attribute array** (`src/tracing/span_frame_format.cpp`): make
  `read_attributes` stage each element into a fresh `SpanAttribute`, commit only
  on a clean parse, and skip malformed elements — matching the `SpanRecord`
  reader and removing the stale-data and bogus-count behavior.

- **Single source of truth**: add one internal `[[nodiscard]] bool
  parse_attribute(const nlohmann::json&, SpanAttribute&) noexcept` helper (the
  existing `SpanAttribute::from_json` staging-commit core) used by both readers,
  eliminating the two divergent copies.

- **Specs**: strengthen the deserialization requirements in
  `tracing/record-format` and `tracing/iceoryx2-trace-sink` to require that
  valid empty-key attributes round-trip and malformed attribute elements are
  skipped without mutating the destination.

No breaking changes: no public signatures, layouts, or wire/serialization
formats change. The only observable change is that malformed attribute elements
are now ignored (and never counted as attributes) and valid empty-key attributes
are preserved.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `tracing/record-format`: the "SpanRecord deserialization delegates to
  substructure helpers" requirement gains explicit scenarios for empty-key
  round-trip and malformed-element skipping in the attribute-array helper.
- `tracing/iceoryx2-trace-sink`: the "SpanFrame is a fixed pointer-free wire
  record" requirement gains an explicit scenario that the attribute array
  round-trips cleanly (malformed elements skipped, other fields unchanged).

## Impact

- **Code**: `src/tracing/record_format.cpp`,
  `src/tracing/span_frame_format.cpp`, and a declaration in
  `include/nexigen/tracing/span_record.hpp`.
- **Tests**: `tests/tracing/record_format_test.cpp`,
  `tests/tracing/span_frame_test.cpp` — add empty-key round-trip and
  malformed-element skip cases.
- **Performance / latency / allocation**: zero impact. These are cold,
  initialization/diagnostic-time JSON parsers that never run on a span,
  consumer-drain, or sink hot path. The new helper is the existing staging logic
  factored out; the readers do the same number of `nlohmann` field reads and
  allocate nothing on the accepted path.
- **APIs / dependencies**: none changed beyond one internal cold-path helper.
