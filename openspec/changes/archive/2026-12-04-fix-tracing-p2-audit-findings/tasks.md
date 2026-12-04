# Tasks

## 1. Daemon cold-path safety

- [x] 1.1 Reject `..`/NUL in `create_directories` before any mkdir; verify the traversal test in `trace_daemon_test.cpp` passes.
- [x] 1.2 Sort snapshot files by timestamp and numeric collision suffix; verify the `-2` vs `-10` retention test passes.
- [x] 1.3 Bound `TraceDaemonConfig` service/recovery/event names and the time-base segment name to 255 bytes; verify the 255/256-byte validation cases pass.
- [x] 1.4 Release `mlockall` during daemon startup rollback and document session ownership of process memory locking; verify the VmLck-before/after rollback test and start-failure suites pass.

## 2. JSONL rate budget

- [x] 2.1 Consume a rate token only after `write_record_line` succeeds; verify the overflow-then-write regression in `sinks_test.cpp` passes.
- [x] 2.2 Move the bounded zero-padded-decimal helper into a detail header and verify its capacity-truncation test passes.

## 3. SpanFrame and Iceoryx2

- [x] 3.1 Preserve a declared `attribute_count` when `attributes` is missing/non-array and clear stale slots; verify the reused-frame test passes.
- [x] 3.2 Zero `SpanFrame::reserved` during mapping; verify the publish round-trip reserved-bytes assertion passes.
- [x] 3.3 Enforce 250-byte service names (255 minus `Event`) and 255-byte daemon names; verify 250/251 boundary tests pass.
- [x] 3.4 Keep published/dropped counters disjoint, derive the transport header sequence from the frame sequence, and verify an idle sink emits no notifications; verify the accounting, header-sequence, and idle-event tests pass.

## 4. Flush liveness

- [x] 4.1 Add the `consuming_` flag, a `NEXIGEN_TRACING_TESTING` seam, fail `flush()` promptly when the consumer is no longer running, and make repeated `initialize()` report a dead consumer; verify the new provider test plus Debug/TSan suites pass.

## 5. Verification

- [x] 5.1 Run `ctest --test-dir <build> -R 'tracing|trace_' --output-on-failure` in Debug, Release, TSan, and ASan; verify 0 failures and no sanitizer reports.
- [x] 5.2 Run the tracing coverage target and confirm the module remains above the `tracing=94` gate.

## Workflow follow-up

- Archive the change after review and a green verification matrix.
