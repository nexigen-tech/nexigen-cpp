# Proposal

## Why

`TraceDaemonConfig::from_json` and `Iceoryx2TraceSinkConfig::from_json` violate
the partial-field-safety contract their own headers document ("missing or
wrongly typed fields keep their prior value"): both parse into a fresh default
and then replace the destination, so any field absent from a valid JSON object
is silently reset to its default instead of preserving the caller's prior
value. The other tracing configs (`TracerProviderConfig`,
`JsonFileTraceSinkConfig`) already update field-by-field. This makes the two
configs inconsistent with their documented contract and with the rest of the
module, and the current tests only exercise the non-object case, never a valid
object with a missing field.

## What Changes

- **`TraceDaemonConfig::from_json`** (`src/tracing/trace_daemon_config.cpp`):
  switch from "parse into a fresh default and replace" to field-by-field
  updates on `out`, so a missing or wrongly typed field keeps its prior value.

- **`Iceoryx2TraceSinkConfig::from_json`**
  (`src/tracing/iceoryx2_trace_sink_config.cpp`): same field-by-field update;
  the `app_id` field is assigned only when present and a valid `AppId`, so an
  absent or malformed `app_id` keeps the prior value instead of resetting.

- **Specs**: strengthen the "configuration diagnostics" requirements in
  `tracing/trace-daemon` and `tracing/iceoryx2-trace-sink` to require, not just
  imply, that a config parsed from JSON preserves prior values for missing or
  wrongly typed fields (matching the project's existing "partial-field safe"
  wording for `SpanContext`, `DroppedStats`, and `TracerProviderConfig`).

No breaking changes: no public signatures, layouts, or wire/serialization
formats change. The only observable change is that partial JSON now preserves
prior values, which is the documented behavior.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `tracing/trace-daemon`: the "Trace daemon configuration diagnostics"
  requirement gains an explicit partial-field-safety clause for
  `TraceDaemonConfig` JSON parsing.
- `tracing/iceoryx2-trace-sink`: the "Sink configuration and diagnostics"
  requirement gains an explicit partial-field-safety clause for
  `Iceoryx2TraceSinkConfig` JSON parsing.

## Impact

- **Code**: `src/tracing/trace_daemon_config.cpp`,
  `src/tracing/iceoryx2_trace_sink_config.cpp`.
- **Tests**: `tests/tracing/trace_daemon_test.cpp`,
  `tests/tracing/iceoryx2_trace_sink_test.cpp` — add a "valid object with a
  missing field keeps the prior value" case for each config.
- **Performance / latency / allocation**: zero impact. These are cold,
  initialization-time JSON parsers that never run on a span or consumer hot
  path. The field-by-field form performs the same `core::detail::read_*` calls
  and drops a redundant whole-struct move, so allocation behavior is unchanged
  or marginally reduced.
- **APIs / dependencies**: none changed.
