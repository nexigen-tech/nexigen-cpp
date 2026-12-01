# Design

## Context

See `proposal.md` - Why. `Sink::storage_errors` already counts every reported
open/write/rename/fsync/close failure. `run_session()` currently does:

```cpp
flush_and_close(sink);
std::printf("nexigen-logd: stopped (storage_errors=%llu, skipped_lines=%llu)\n", ...);
return 0;
```

The clean SIGTERM smoke test relies on that 0. Startup and config failures use
exit code 1.

## Goals / Non-Goals

**Goals:**

- A graceful stop with storage errors returns non-zero.
- A clean stop remains 0.
- The final summary and storage diagnostics stay unchanged.
- Pin the decision with a lifecycle test.

**Non-Goals:**

- A new exit-code space or immediate abort on the first storage error.
- Coupling `skipped_lines` to the exit status.
- Changing the supervisor/restart policy or adding retries.

## Decisions

### D1: Compute the status after the final flush and close

The counter can still advance during `flush_and_close` (a final `fsync` or
`close` failure). The order is:

```cpp
run_dispatch_loop(...);
flush_and_close(sink);
std::printf("nexigen-logd: stopped (storage_errors=%llu, skipped_lines=%llu)\n", ...);
return sink.storage_errors == 0U ? 0 : 1;
```

The summary is printed before returning, so the supervisor's log capture shows
why the process is exiting non-zero.

### D2: Reuse exit code 1

Storage degradation returns 1, the same non-zero code already used for
startup/config failure. The daemon's stderr distinguishes the two: config
failures print `nexigen-logd: <field>: ...` before any session, while a degraded
session prints `storage: ...` diagnostics and the final counter summary.

Alternative considered: a dedicated code 2 for runtime storage degradation.
Rejected because it adds a new process contract without changing supervisor
behavior (any non-zero already means abnormal), and the summary already carries
the useful detail.

### D3: `skipped_lines` does not affect the exit status

A skipped line is an oversized/unrepresentable frame, not a storage operation
failure. It stays in the final summary but leaves the process status at 0 when
`storage_errors == 0`. This avoids restart loops caused by a single malformed
frame that a restart cannot fix.

### D4: Lifecycle test

Add `tools/nexigen-logd/storage_exit_test.sh`:

1. Create a config whose `log_directory` is a **regular file**, so
   `open_initial()` reports `mkdir`/`open` storage failures but the daemon still
   starts and drains.
2. Start the daemon and wait for the unbuffered `nexigen-logd: storage:`
   stderr diagnostic, then send SIGTERM. The `listening on` line goes to
   stdout, which is block-buffered while redirected, so it only reaches the
   capture file at exit; the test asserts it after the process stops.
3. Assert the process exits with status 1, the output contains
   `nexigen-logd: storage:`, and the final summary has a non-zero
   `storage_errors` value.

Register it in `tools/CMakeLists.txt` beside `nexigen_logd_smoke` with
`TIMEOUT 60 LABELS "tools"` (inside the existing `NEXIGEN_ENABLE_COM` block).
The existing smoke test continues to pin the clean exit 0.

The pre-existing daemon test `tests/logging/log_daemon_test.cpp`
(`real_daemon_write_failure`) pinned exit 0 after a `/dev/full` write failure;
it is updated to assert a non-zero exit so the existing suite matches the new
contract instead of contradicting it.

### D5: Unit-test the accounting seam

The skip path cannot be reached through the frame wire path: a 211-byte
payload renders well below the 32 KiB half-buffer flush threshold, and a failed
write drops the pending batch instead of filling it. So the skip-plus-status
scenario is pinned by a focused unit test rather than an end-to-end daemon run.

`tools/nexigen-logd/session_counters.hpp` holds the two lifetime counters as
`SessionCounters` with `on_storage_failure()`, `on_skipped_line()` and
`exit_status()` (1 only when `storage_errors != 0`). `run_session()` returns
`counters.exit_status()`; `tools/nexigen-logd/session_counters_test.cpp` covers
clean, skipped-only, storage-failure and mixed sessions. The counters stay in
the tool, not in `nexigen_logging`: the exit contract belongs to this process.

## Risks / Trade-offs

- **Supervisor restart on a degraded daemon** -> intended: a daemon that cannot
  store logs should not look healthy. The summary and storage diagnostics explain
  the exit.
- **Transient storage errors still make the final status non-zero** -> the
  counter is lifetime-cumulative; a successful stop after one transient failure
  is still reported. That matches the existing counter's meaning.
- **Test fixture needs a path that fails storage without failing startup** -> a
  regular file as `log_directory` makes the initial open fail while
  `run_session` continues; the shell test pins the behavior.
- **Exit code 1 overlaps startup failure** -> the daemon's output distinguishes
  the two; no new supervisor contract is introduced.

## Migration Plan

1. Return the counter-based status after the final summary.
2. Add and register the storage-exit lifecycle test.
3. Update the log-daemon article and run the tools/logging matrix.

Rollback is a revert; no library or on-disk format changes.

## Open Questions

None.
