# Proposal

## Why

`nexigen-chronod` has five remaining robustness defects: its cadence loop
chases a backlog after a slow publish (unlike `ChronoWorker`, which skips), its
stop flag is a non-`volatile` `sig_atomic_t` and a signal re-sleeps the full
interval, a failed segment `create` leaks the shared-memory name, the device id
drifts when a declared domain fails to bind, and heap allocations happen after
`mlockall(MCL_FUTURE)`. Each fix hardens startup or shutdown without changing
observable behavior.

## What Changes

- `run_loop` resets the absolute deadline from now after an overrun (skip, not
  chase), extracted into an `add_interval` helper.
- `g_stop` becomes `volatile std::sig_atomic_t`; the `EINTR` retry of
  `clock_nanosleep` re-checks `g_stop` so a stop signal wakes the daemon promptly.
- `TimeBaseSegment::create` unlinks the segment on `ftruncate`/`mmap` failure.
- `bind_declared_devices` advances the device id per declared domain, so ids
  match `device_domain_id(index)` even when a middle domain fails.
- `apply_runtime` (RT + `mlockall`) runs after segment, publisher and device
  construction, so all heap allocation happens before `MCL_FUTURE`.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None. These are robustness fixes with no spec-level behavior change
(`skip_specs: true`).

## Impact

- `tools/nexigen-chronod/main.cpp` — cadence loop, signal handling, device-id
  assignment, startup ordering.
- `src/chrono/time_base_segment.cpp` — segment cleanup on failure.

Performance and allocation: no hot path is touched; the loop and startup remain
cold and allocation-free after the initial (pre-`mlockall`) setup.
