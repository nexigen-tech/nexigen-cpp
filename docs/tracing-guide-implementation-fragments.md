# nexigen::tracing — implementation fragments (guide edition)

Raw material for `docs/tracing-guide.md`. Audience: a library user who wants a
maximally detailed description with runnable usage examples. Every fact is
anchored to a header/example.

## Inventory

| Area | Files |
|---|---|
| Factory | `tracer.hpp` (370), `tracer_provider.hpp` (1047), `tracer_provider_config.hpp` (94) |
| Guard | `scoped_span.hpp` (401) |
| Data model | `span_record.hpp` (596), `span_context.hpp` (254), `span_enums.hpp`, `span_kind.hpp`, `span_status.hpp`, `sampling_decision.hpp` |
| Concepts | `tracing/concepts/tracer_concept.hpp` (269: `SpanGuard`, `Tracer`, `TraceSink`, `NullTracer`) |
| Sinks | `null_`, `console_` (329), `json_file_` (414) + config (88), `composite_` (205), `chrome_` (333) + config (76), `iceoryx2_` (392) + config (117) |
| Cross-process | `span_frame.hpp` (201), `trace_header.hpp` (99), `trace_context.hpp` (114) |
| Config/daemon | `trace_daemon_config.hpp` (164), `tracing_settings.hpp` (96), `rotation_policy.hpp`, `dropped_stats.hpp` |
| Examples | `examples/tracing/ex_nested_and_cross_thread_spans.cpp` (197), `ex_perfetto_chrome_trace.cpp` (162) |

## The object model (what a user sees)

- `TracerProvider<ShardCapacity=1024, MaxThreads=32>` — the whole footprint
  inline (~10 MiB default). NOT copyable/movable. **Static storage or heap,
  never the stack** (documented rule).
- `Tracer<SC,MT>` — named handle from `get_tracer(scope)`. Non-copyable, pooled.
  `start_span(name, kind, parent=nullptr, location=...)` returns a `ScopedSpan`.
- `ScopedSpan<SC,MT>` — RAII guard, 320-byte inline record. `set_attribute`
  (6 overloads, `bool`), `set_status`, `end()`, `context()`, `active()`,
  `error()`. Non-copyable/movable; single-owner-thread.
- `SpanContext{trace_id, span_id, sampled}` — ≤24 B, cross-thread handoff.
- `TraceId`/`SpanId` — 8 B uint64 wrappers, `0` = unset; render 16-char hex.
- `SpanRecord` — 320 B, `alignas(64)`, pinned offsets.
- `SpanAttribute` — 48 B tagged union: key ≤15, values Int64/Uint64/Double/Bool/
  String (≤23 inline copy, longer = zero-copy view).
- `NullTracer` — zero-instruction disabled tracer (satisfies `concepts::Tracer`).

## Hot path (D8 pipeline, `start_span` inline)

1. liveness acquire load; 2. ONE relaxed control load (bit0 enabled, bits1-2
sampling; disabled/Drop → inactive guard ~1 ns); 3. TLS shard-slot claim;
4. cached SYS_gettid; 5. slot's single-writer `StampSource::sample()` (one rdtsc
+ fixed-point mul); 6. optional rate budget; 7. ids + parent (stack top /
explicit parent / TraceContext / fresh root; depth 16 → bounded root);
8. inline record fill. `end()` = branch + one stamp sample + one SPSC `try_push`
+ TLS truncation, ~sub-20 ns.

## Record layout pins (span_record.hpp:493-493)
Offsets: trace_id 0, span_id 8, parent_span_id 16, kind 24, status 25, flags 26,
attribute_count 27, thread_id 28, start 32, end 40, file_name 48, function_name
56, line 64, column 68, name 72, attributes 120. `sizeof==320`, `alignof==64`.
`SpanAttribute` 48 B: key 0, type 16, value 24.

## Bounds
- `SpanRecord::name_capacity = 47` (names truncated; scope name >47 rejected).
- `MaxAttributes = 4`; 5th attribute rejected whole.
- `attribute_key_capacity = 15`; `attribute_inline_text_capacity = 23`.
- Depth: `max_span_depth` = 16 (over-deep → bounded root, fresh trace id).
- Provider: `MaxThreads ≤ 127` (slot field is int8); `ShardCapacity` power of two.
- `tracer_pool_capacity = 64`; effective `max_tracers` default 16.

## Drop causes (DroppedStats)
`rate_limited` (span budget), `buffer_full` (full shard ring), `slot_exhausted`
(no free shard slot — threads beyond `MaxThreads`). Sampling `Drop` is NOT a
drop (decision, not failure). Provider counters (via a `Meter`): `started`,
`dropped.buffer_full`, `dropped.slot_exhausted`.

## Runtime control (single relaxed byte)
`control_.state`: bit0 = enabled (default on), bits1-2 = `SamplingDecision`
(default `RecordAndSample`). `set_enabled(bool)`, `is_enabled()`,
`set_sampling(SamplingDecision)`, `sampling()`. One relaxed load per span start.

## Rate policy (provider config)
`max_spans_per_window` + `window_ns`; both non-zero ⇒ enabled (else unlimited).
Enforced per shard before any queue interaction; rejected spans count
`rate_limited` and return an inactive guard.

## Lifecycle
- Constructor: NO heap allocation, no thread. Sink type-erased into 5 function
  pointers (start/on_event/flush/stop + self).
- `initialize()`: calibrate every slot's stamp source, then launch CPU-pinned
  worker. Idempotent.
- `flush()`: drain barrier — returns after every accepted span is sink-durable.
- `quiesce()`: drain + stop worker + seal (idempotent).
- `~TracerProvider()`: drain on join (or inline if never initialized), publish,
  stop sink; never lose an accepted record. `alive_` flag → dead handles return
  `NotInitialized`.

## Sinks (all `concepts::TraceSink`, `start/on_event/flush` → `core::Status`,
`stop()` void, `to_string()`)
- `NullTraceSink` — discards, no syscall.
- `ConsoleTraceSink{fd=1}` — one line/span, 1024-byte buffer, `::write`,
  control-byte escaping; shape `[trace …] span=… parent=… (root|child) kind=…
  status=… name="…" dur=…ns tid=… at=file:line attrs={…}`.
- `JsonFileTraceSink{JsonFileTraceSinkConfig{path, app_name, rotation,
  max_spans_per_window, window_ns}}` — JSONL, UTC ISO-8601, rotation
  `None/Hourly/Daily` (`<prefix>.<YYYYMMDDTHH>` / `<prefix>.<YYYYMMDD>`),
  rate limit with exact drop-summary line, `flush()` = fsync, scratch overflow
  discards whole line (`discarded_lines_` visible in `to_string`).
- `ChromeTraceSink{ChromeTraceSinkConfig{path}}` — one `{"traceEvents":[…]}`
  object, `"ph":"X"` events, integer µs relative to first span, `args` carry
  hex ids + attributes; loads at ui.perfetto.dev.
- `CompositeTraceSink<S…>` — tuple fan-out, no short-circuit, first failure;
  `get<Index>()`/`get<Type>()`.
- `Iceoryx2TraceSink{ValidatedIceoryx2TraceSinkConfig, node}` (built through its
  nested `Builder` with `service_name`, `app_id`, `subscriber_max_buffer_depth`)
  — publishes one `SpanFrame` per span;
  `start()` explicit; drops counted, never blocks; source-location FNV-1a memo
  cache (64 slots); `published()/dropped()/hash_hits()/hash_misses()`.

## Cross-process (nexigen_tracing_com)
- `SpanFrame` 384 B pointer-free: hashes replace file/function pointers, plus
  `app_id[16]`, `pid`, `sequence`, `publish_ts_ns`, `version=2`. Zero-copy
  shared memory.
- `TraceHeader` 32 B: trace_id, source_span_id, publish_timestamp_ns,
  sequence_number; `make_trace_header(seq)`.
- `TraceContext` (thread_local, persistent): `current_trace_context()`,
  `NEXIGEN_TRACE_NEW_ROOT(name)`.
- `nexigen-traced` daemon: flight recorder ring + dump on recovery; config
  `ValidatedTraceDaemonConfig` (service, recovery service/event, ring capacity 65536,
  dump dir, retention, trigger_on_recovery).

## Settings (tracing_settings.hpp)
`Settings{options(Settings::Options), sinks(Sinks), loaded, diagnostics}` with
the provider options mapped to `ValidatedTracerProviderConfig` through the nested
`Builder`/`make_validated_tracer_provider_config()`. `load_tracing_settings(path, out)` — best-effort.
JSON keys: `core_mask`/`worker_thread`, `max_tracers`, `max_spans_per_window`,
`window_ns`, `worker_poll_interval_us`, `sink{path, rotation,
max_spans_per_window, window_ns}`. Env: `NEXIGEN_TRACING_CORE_MASK`,
`NEXIGEN_TRACING_MAX_TRACERS`, `NEXIGEN_TRACING_MAX_SPANS_PER_WINDOW`,
`NEXIGEN_TRACING_WINDOW_NS`. `max_tracers` clamp 1..64.

## Traps to surface
1. Provider is ~10 MiB → static storage or heap, never the stack.
2. Provider/sink lifetime: sink must outlive provider; provider must outlive
   every tracer; destroy only after producer threads stop.
3. Guard is single-owner-thread: mutate/destroy on the thread that started it.
4. String attribute >23 B is zero-copy — storage must outlive the drain
   (literals/static tables); temp buffers dangle.
5. 5th attribute / key >15 B rejected whole (returns `false`, nothing mutated).
6. Span name truncated at 47; scope name >47 rejected by `get_tracer`.
7. Over-deep nesting (16) records as a bounded root (fresh trace id).
8. `slot_exhausted` = threads beyond `MaxThreads` (32) are dropped, not blocked.
9. Sampling `Drop` and disabled provider short-circuit at ~1 ns and are not
   counted as drops.
10. A dead handle returns `NotInitialized` through the guard's `error()`, never
    a memory fault.
