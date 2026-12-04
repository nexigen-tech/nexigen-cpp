# Tasks

## 1. Reusable test fixtures

- [x] 1.1 Add a `capture_console(const SpanRecord&)` helper in `tests/tracing/sinks_test.cpp` that owns a pipe, delivers one record through `ConsoleTraceSink`, closes the write end, reads to EOF, and returns the bytes; verify the existing console suite still passes.
- [x] 1.2 Add a `receive_frame_with_header()` helper in `tests/tracing/iceoryx2_trace_sink_test.cpp` that copies both `payload()` and `user_header()` from one received sample; verify the existing Iceoryx2 publish-roundtrip test still passes.

## 2. Console escaping branches

- [x] 2.1 In `tests/tracing/sinks_test.cpp`, cover quote, backslash, tab, carriage return, a C0 control byte, and DEL in a span name/attribute; assert each is rendered as its `\\` escape and that the output contains exactly one terminating newline.
- [x] 2.2 Add a long-name case that fills the 1024-byte console line and assert output stays bounded, ends with a newline, and does not read past the record; verify `nexigen_tracing_tests` passes.

## 3. Chrome header-write failure

- [x] 3.1 In `tests/tracing/sinks_test.cpp`, add a `ChromeTraceSink` test with `config.path = "/dev/full"`; assert `start()` returns `SystemError`, and `open_fd_count()` is unchanged before/after the failed start.
- [x] 3.2 Guard the `/dev/full` case when the device is unavailable and verify the rest of the Chrome suite still passes; run the Debug tracing executable.

## 4. Iceoryx2 startup and accounting branches

- [x] 4.1 Add startup-failure cases for a syntactically invalid service name and an invalid companion `<service>Event` name; assert `start()` fails without leaving `started()` true.
- [x] 4.2 Extend the publish round-trip/overflow tests to assert the transport header sequence matches the frame sequence and that `published() + dropped()` equals the number of `on_event` attempts.
- [x] 4.3 Run `nexigen_tracing_com_tests` and confirm the new cases pass with the existing queue-overflow scenario.

## 5. TraceDaemon startup error branches

- [x] 5.1 Add a `TraceDaemonSession` case with an unwritable dump directory (for example under `/proc`); assert `start()` fails, `started()` is false, and `ring() == nullptr`.
- [x] 5.2 Add cases with an invalid span service name and an invalid recovery event name; assert startup fails and the ring is released.
- [x] 5.3 Add a `wait_and_process()` before `start()` case asserting `NotInitialized`; verify `nexigen_trace_daemon_tests` passes.

## 6. Verification matrix

- [x] 6.1 Run the full tracing selection in Debug, Release, TSan, and ASan: `ctest --test-dir <build> -R 'tracing|trace_' --output-on-failure`; verify 0 failures and no sanitizer reports.
- [x] 6.2 Run the full coverage target once and record the tracing module percentage; verify it does not regress below the current 95.1% and that the new branches are covered.

## Workflow follow-up

- Archive the change after review and a green verification matrix.
