# Proposal

## Why

The tracing audit left several P2 correctness and robustness findings: dump paths could traverse upward, snapshot pruning used lexical order for numeric collision suffixes, failed JSONL writes consumed rate budget, `SpanFrame` JSON could erase a declared attribute count and leak reserved bytes, `flush()` could wait the full timeout after the consumer disappeared, failed daemon startup left `mlockall` active, and service-name limits were looser than the iceoryx2 transport.

These are cold-path/control-plane defects. Fixing them now prevents misleading diagnostics, incorrect retention, and configuration that passes validation only to fail after ports are partially created.

## What Changes

- **Trace daemon:** reject `..` path components in `create_directories`; sort snapshot files by timestamp and numeric collision suffix; roll back `mlockall` on startup failure; enforce 255-byte service/recovery/event names.
- **Trace sinks:** count a rate-limit token only for a successfully written JSONL record.
- **Iceoryx2 trace sink:** enforce the real 255-byte transport limit and reserve five bytes for the companion `Event` name (service ≤ 250); keep `attribute_count` when the attributes array is absent; zero the frame's reserved tail before publication; keep published/dropped counters disjoint and derive the transport header sequence from the frame sequence.
- **Tracer provider:** stop a flush early when the consumer is no longer running instead of waiting the full escape-hatch timeout.

No wire layout, public serialization format, or hot-path behavior changes.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `tracing/trace-daemon`: snapshot path/retention behavior, startup rollback, and configuration name bounds.
- `tracing/trace-sinks`: rate-limit budget consumption on failed writes.
- `tracing/iceoryx2-trace-sink`: service-name bound, attribute-count preservation, reserved-frame hygiene, and publish/drop accounting.
- `tracing/tracer-provider`: flush liveness behavior when the consumer has stopped.

## Impact

- **Code:** `trace_dump.hpp`, `trace_daemon_session.hpp`, `trace_daemon_config.hpp`, `json_file_trace_sink.hpp`, `iceoryx2_trace_sink.hpp`, `iceoryx2_trace_sink_config.hpp`, `tracer_provider.hpp`, `span_frame_format.cpp`, `sink_format.cpp`.
- **Tests:** tracing daemon, sinks, Iceoryx2, span-frame, and provider suites gain boundary/error cases.
- **Performance / latency / allocation:** zero hot-path impact. Changes are cold-path validation, retention, flush liveness, or wire-scratch hygiene. `SpanFrame` mapping adds one 30-byte `memset`.
- **APIs / wire formats:** no layout or signature changes; validation becomes stricter for oversized service names.
