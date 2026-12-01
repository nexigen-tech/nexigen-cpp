# Proposal

## Why

The logging suite has per-run fixture roots keyed only by PID. Several tests
never remove those roots before use, so a reused PID can seed a new run with a
previous run's files.

This already produced a false failure:

```text
FAIL tests/logging/file_logger_test.cpp:628
file_line_count(path) == accepted + 2U
```

The immediate rerun passed, and the soak fixture uses
`/tmp/opencode/nexigen-fl-<pid>/soak` without clearing it before
`initialize()`. The same PID-path pattern appears in other logging suites.

## What Changes

- Add test-only fixture helpers:
  - `fresh_path(prefix)` — a PID-unique path with any stale entry removed;
  - `reset_path(path)` — best-effort removal of an existing file/directory.
- Use the helpers for the logging per-run roots and for the soak/throughput
  fixtures, so every suite starts from a clean path.
- Add a regression test that pre-creates a stale path and verifies the helper
  removes it.
- Keep cleanup best-effort and ignore errors; test isolation must not turn a
  cleanup failure into a test failure.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None — `.openspec.yaml` sets `skip_specs: true`. This change only alters test
fixtures and test utilities; no runtime requirement changes.

## Impact

- **Code:** `tests/logging/logging_test_support.hpp`, the logging test roots
  (`file_logger_test`, `composite_logger_test`, `logger_core_test`,
  `quiescence_test`, `rotation_test`, `stress_test`, `suppression_test`,
  `worker_test`, `log_daemon_test`), and `throughput_test.cpp`.
- **Performance:** test-only; no library hot path or worker change.
- **Memory/allocation:** helpers use `std::string`/`std::filesystem` on the test
  setup path only.
- **APIs:** none.
- **Dependencies:** none.
- **Verification:** a stale-path regression test plus repeated logging-suite
  runs; no spec delta.

## Non-Goals

- Changing production logging code or the `/tmp/opencode` scratch-root policy.
- Fixing unrelated test suites outside `tests/logging`.
- Changing test assertions, timeouts or numbering.
