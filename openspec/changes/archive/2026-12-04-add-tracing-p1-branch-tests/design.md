# Design

See `proposal.md` for motivation. This change is test-only and must not alter production headers or `src/`.

## Context

The existing tracing tests already own the fixtures needed for most P1 branches:

- `tests/tracing/sinks_test.cpp` has a pipe capture fixture, `open_fd_count()`, and `/tmp/opencode/nexigen-tracing-tests` fixtures.
- `tests/tracing/iceoryx2_trace_sink_test.cpp` owns a node, subscriber helper, recorder, and queue-overflow scenario.
- `tests/tracing/trace_daemon_test.cpp` owns `E2eContext`, time-base installation, dumps, and session lifecycle helpers.
- `tests/tracing/record_format_test.cpp` and `span_record_test.cpp` already cover the P1 interning/view branches.

The remaining gaps are error/edge branches that are reachable through public APIs, not through private seams.

## Goals / Non-Goals

**Goals:**
- Exercise console escaping beyond `\n`: quote, backslash, tab, CR, C0 control, DEL, and line truncation.
- Exercise `ChromeTraceSink::start()` header-write failure and descriptor cleanup using a real write-error device.
- Exercise reachable `Iceoryx2TraceSink::start()` failures (invalid service syntax / companion path) and verify frame/header sequence plus disjoint publish/drop accounting.
- Exercise `TraceDaemonSession` startup failures reachable through `TraceDaemonConfig` (bad dump directory, invalid span/recovery/event service names) and `wait_and_process()` before start; assert ring rollback.
- Keep all cases in the existing tracing executables and CTest selection.

**Non-Goals:**
- No production code changes, no new test-only hooks in `include/` or `src/`.
- No fake `com::Node`/publisher/notifier injection; publisher/notifier creation failures remain out of scope unless reproducible through public configuration.
- No new fuzz harness, no transport protocol changes, no coverage-gate changes.

## Decisions

### D1 — Use existing public fault surfaces, not production seams

- Console: pipe-backed `ConsoleTraceSink` and a small `capture_console(record)` helper in the test file.
- Chrome: `config.path = "/dev/full"` makes the header `write` fail with `ENOSPC`; assert `start()` is `SystemError`, capture `open_fd_count()` before/after, and rely on the existing `/dev/full` availability on Linux.
- Iceoryx2: an invalid/internally-prefixed service name reaches `ServiceName::create` failure; the companion `"Event"` path is exercised with a 251-byte service name (the service fits the transport's 255-byte limit, `<service>Event` does not). The existing 507-byte config rejection case stays.
- Daemon: `/proc/<pid>-...`/read-only paths make `create_directories` fail; invalid `service_name`, `recovery_service_name`, or `recovery_event_name` reaches the port/waitset failure path. These require the installed test time base and COM-enabled build.
- `wait_and_process()` before `start()` is a direct `NotInitialized` assertion.

**Rationale:** these branches are already observable through public configuration and existing test fixtures; adding production seams would expand the API and violate the tests-only scope.

**Alternatives considered:** fake `com` interfaces or dependency injection for publisher/notifier — rejected as production API churn for tests that are not currently reachable deterministically.

### D2 — Test helper refactors stay under `tests/tracing/`

- Add a `capture_console()` helper that owns a pipe, writes one record, closes the write end, reads to EOF, and returns the bytes. Reuse it for the existing console test and the new escaping/truncation cases.
- Add a `receive_frame_with_header()` helper (or a variant of `receive_frames`) in the Iceoryx2 test that copies both `payload()` and `user_header()` into caller-provided values.
- Reuse `open_fd_count()` in `sinks_test.cpp`; no new library utilities.

### D3 — Keep cases deterministic and Linux-scoped

- `/dev/full` and `/proc/self/fd` are Linux-specific, matching the project target.
- Daemon invalid-name cases use names rejected by the transport, not timing.
- Where an error code is transport-dependent, assert only `!status.has_value()` plus an acceptable code set; do not pin a vendor-specific error string.
- New tests run in the existing `nexigen_tracing_tests`, `nexigen_tracing_com_tests`, and `nexigen_trace_daemon_tests` executables; no new targets.

## Risks / Trade-offs

- **[`/dev/full` may be absent in a sandbox]** → Skip that case with a clear `NX_CHECK`-free guard when `::access("/dev/full", W_OK) != 0`; keep the rest of the suite meaningful.
- **[Transport rejects names differently across iceoryx2 versions]** → Assert failure, not a specific error code, for syntax-rejection cases; keep the existing config-length assertions exact.
- **[Daemon tests require COM and a time base]** → Keep them in the existing COM-gated daemon executable and reuse `install_test_time_base`.
- **[Console capture can block if the write end stays open]** → The helper closes the write end before reading to EOF.

## Migration Plan

None. Tests-only; rollback is a revert.

## Open Questions

None.
