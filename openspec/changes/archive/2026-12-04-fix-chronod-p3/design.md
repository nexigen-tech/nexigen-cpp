# Design

## Context

`nexigen-chronod` runs a fixed-cadence publish loop on its main thread and owns
the shared-memory segment and the device backends. See proposal.md for
motivation. The loop is cold (10 Hz) and must remain allocation-free; startup
heap allocation must precede `mlockall(MCL_FUTURE)`.

## Goals / Non-Goals

**Goals:**

- The cadence loop never chases a backlog; a stop signal exits promptly.
- The segment and device-id assignment stay consistent under partial failure.
- Startup heap allocation precedes `mlockall`.

**Non-Goals:**

- No spec-level requirement changes (`skip_specs: true`).
- No extraction of `run_loop`/`main` into testable units (deferred).

## Decisions

**D1 — Skip, don't chase.** After a publish, if the advanced deadline is already
in the past, reset it to `now + interval` — matching `ChronoWorker`'s
"do not chase a backlog". A slow publish now skips missed deadlines instead of
rapid-firing to catch up. `add_interval` centralizes the timespec arithmetic.

**D2 — Signal-safe stop flag and prompt wake.** `g_stop` is `volatile
std::sig_atomic_t` (the standard's signal-safe type), and the `clock_nanosleep`
retry loop re-checks `g_stop` on `EINTR` so a stop signal no longer re-sleeps
the full interval.

**D3 — Unlink on failed create.** Once `flock` is held, the caller owns the
segment; if `ftruncate` or `mmap` then fails, `shm_unlink` is called before
closing the descriptor so a partial segment does not linger. The `flock` failure
path is unchanged (it never owns the segment).

**D4 — Stable device ids.** The device id advances per declared domain, not per
successful bind, so domain `i` always maps to `device_domain_id(i)`. A failed
middle domain no longer shifts the ids of later domains.

**D5 — `mlockall` after allocation.** `apply_runtime` moves after segment,
publisher and device construction, so the config copy, device vectors and
writers are allocated before `MCL_FUTURE`; on failure the stack objects' own
destructors unlink the segment and close the devices.

## Risks / Trade-offs

- [Backlog skip changes cadence after a stall] -> intended; matches ChronoWorker.
- [Device-id change affects the partial-failure mapping] -> makes ids match
  `device_domain_id(index)`, which is the documented contract.
- [Segment unlink on failure is untested (needs fault injection)] -> trivial and
  only affects an error path; covered by the segment lifecycle tests otherwise.
