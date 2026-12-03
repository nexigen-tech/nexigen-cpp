# Tasks

## 1. Deduplicate string clipping into `SpanAttribute::make_inline()`

- [x] 1.1 Add `void make_inline() noexcept` to `SpanAttribute` in `include/nexigen/tracing/span_record.hpp` (exact body from the existing `force_inline_string`/`clamp_attribute`), with Doxygen (`@brief`, `@note` referencing the `tracing/span-context` string-storage requirement). Verify: the project compiles and the existing `tests/tracing/attributes_test.cpp` / `span_record_test.cpp` pass, confirming the 48-byte `static_assert` layout is unchanged.
- [x] 1.2 Replace `force_inline_string` in `src/tracing/span_frame_format.cpp` with calls to `attribute.make_inline()` and delete the local helper. Verify: `tests/tracing/span_frame_test.cpp` passes — a long zero-copy string attribute still round-trips clipped to the 23-byte inline bound.
- [x] 1.3 Replace `clamp_attribute` in `include/nexigen/tracing/iceoryx2_trace_sink.hpp` with `attribute.make_inline()` and delete the private helper. Verify: `tests/tracing/iceoryx2_trace_sink_test.cpp` passes, and `SpanFrame` bytes for a long string attribute are byte-identical to before (covered by the existing frame-mapping assertions).

## 2. Scope and document the daemon UTC helper

- [x] 2.1 In `include/nexigen/tracing/detail/trace_daemon_session.hpp`, remove the namespace-scope `resolve_snapshot_utc` free function and add it as a private `static` member of `TraceDaemonSession` with a single, accurate `@brief` (no "fallback"/"offset captured at startup" language); update `write_snapshot` to call the member and fix its `@brief`/`@note` to say UTC comes from the attached time base. Verify: `tests/tracing/trace_daemon_test.cpp` passes — snapshot UTC resolution and the `NotInitialized` dump-failure path on a missing base both still hold.

## 3. Fix `ConsoleTraceSink` move-assignment

- [x] 3.1 In `include/nexigen/tracing/console_trace_sink.hpp`, remove the `::close(fd_)` branch from `operator=(ConsoleTraceSink&&)`, keeping the `this != &other` guard and matching the move-constructor (copy `fd_`, set `other.fd_ = -1`); update the member's Doxygen to state the borrowed descriptor is never closed. Verify: add a regression check in `tests/tracing/sinks_test.cpp` that move-assigning a sink wrapping a pipe fd leaves that fd open (a subsequent `::write`/`fcntl` succeeds); `sinks_test.cpp` passes.

## 4. Full build and verification matrix

- [x] 4.1 Build Debug and run the tracing suite: `scripts/build.sh build-debug-com && ctest -R tracing`. Verify: 0 failures.
- [x] 4.2 Build Release with latency gates (`-O3 -march=native -flto`) and run the tracing suite including `latency_test.cpp`. Verify: 0 failures and all latency gates pass.
- [x] 4.3 Build with ThreadSanitizer (`-DNEXIGEN_ENABLE_TSAN=ON`) and run the tracing suite. Verify: 0 failures, no TSan reports.
- [x] 4.4 Build with AddressSanitizer (`-DNEXIGEN_ENABLE_ASAN=ON`) and run the tracing suite. Verify: 0 failures, no ASan reports.

## Workflow follow-up

- Archive the change after review and the full verification matrix (task group 4) is green.
