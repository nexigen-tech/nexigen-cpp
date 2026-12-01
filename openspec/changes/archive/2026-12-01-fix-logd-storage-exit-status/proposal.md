# Proposal

## Why

`nexigen-logd` counts and prints storage failures, but its graceful shutdown
always returns exit code 0:

```text
nexigen-logd: stopped (storage_errors=17, skipped_lines=0)
```

A supervisor cannot distinguish a healthy daemon from one whose open, write,
rename, fsync or close operations have been failing. The daemon can keep running
while writing no logs, and a clean SIGTERM still looks successful.

## What Changes

- After the final flush and close, `run_session()` SHALL return a non-zero exit
  status when `Sink::storage_errors > 0`, and 0 when the counter is zero.
- The final `stopped (storage_errors=..., skipped_lines=...)` summary remains
  unchanged and is printed before the status is returned.
- Add a lifecycle test that forces a storage failure, stops the daemon with
  SIGTERM, and verifies a non-zero exit plus the storage diagnostic.
- Update the log-daemon specification and the logging article with the exit
  status contract.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `logging/log-daemon`: storage failures now affect the graceful shutdown exit
  status, not only the diagnostic stream and counter.

## Impact

- **Code:** `tools/nexigen-logd/main.cpp` and a new shell lifecycle test under
  `tools/nexigen-logd/`; `tools/CMakeLists.txt` registers it.
- **Performance/latency/memory:** no library, producer, worker, sink or control
  loop change. The only new work is one counter comparison after shutdown.
- **APIs:** no C++ API change. Process contract: storage degradation at stop now
  returns a non-zero exit code.
- **Supervisors:** a non-zero exit may trigger a restart; the stderr summary and
  the existing storage diagnostic explain why.
- **Dependencies:** none.
- **Docs:** the daemon section of `docs/articles/logging.md`.

## Non-Goals

- Changing the existing exit code 1 for startup/config failures.
- Treating `skipped_lines` (oversized frames) as storage failures; they remain
  reported but do not change the exit status.
- Aborting on the first storage error, retrying failed writes, or changing the
  log-daemon restart policy.
- Shard-pool registry overflow or other logging-library observability items.
