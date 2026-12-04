# Design

See `proposal.md` for motivation. The implementation is a set of cold-path/control-plane hardening changes; no hot path or wire layout changes.

## Context

The P2 audit found defects in `trace_dump`, the JSONL rate limiter, `SpanFrame` JSON/mapping, `TracerProvider::flush`, the daemon startup rollback, and service-name validation. The implementation is already present in the working tree; this design records the chosen behavior and its rationale.

## Goals / Non-Goals

**Goals:**
- Make retention path handling safe and deterministic.
- Make rate limiting count only written records.
- Keep `SpanFrame` mapping/parsing deterministic and pointer-free.
- Bound service names to the real iceoryx2 transport limit.
- Make flush and daemon startup failures terminate promptly and roll back what can be rolled back.

**Non-Goals:**
- No change to `SpanFrame`/`SpanRecord` layout, `format_version`, wire bytes for valid records, or hot-path enqueue.
- No filesystem sandbox beyond rejecting `..`; symlink policy remains the caller's responsibility.
- No new test-only seams or fake transport for publisher/notifier creation failures.

## Decisions

### D1 — Reject `..` instead of canonicalizing

`create_directories` scans slash-separated components and rejects a literal `..` or NUL before any `mkdir`. This is allocation-free and avoids `std::filesystem` exception paths. Alternately canonicalizing would follow symlinks and require error handling; rejection is the minimal safety fix for trusted daemon config.

### D2 — Numeric collision ordering

`prune_dumps` sorts by the fixed UTC timestamp text first, then parses the optional `-<n>` suffix with `std::from_chars` and compares it numerically. Plain lexical order is wrong for `-2` vs `-10`. Malformed suffixes fall back to collision 0 and final name order.

### D3 — Rate budget is charged on successful writes

The JSONL sink increments `tokens_used_` only after `write_record_line` succeeds. A scratch overflow (`BufferFull`) or I/O failure does not consume the window budget. Drop summaries and over-budget spans keep their existing behavior.

### D4 — `SpanFrame` JSON and mapping hygiene

`read_attributes` keeps the declared `attribute_count` when `attributes` is absent or not an array, but clears all attribute slots so a reused frame cannot expose stale values. `map_into_frame` zeroes `reserved[]` before publication; it already overwrites every attribute slot from the source record.

### D5 — Flush liveness uses an explicit consumer flag

A `consuming_` atomic is set before/after worker startup success and cleared when `consume_loop` exits. `flush()` checks it on every spin, so a stopped consumer fails fast instead of waiting the 10-second escape hatch. A repeated `initialize()` on a joinable-but-dead worker returns `SystemError`. The existing `worker_.joinable()` check still reports NotInitialized before initialization. A `NEXIGEN_TRACING_TESTING`-guarded `mark_consumer_stopped_for_test()` seam drives both branches without adding a production API.

### D6 — Service-name bounds match iceoryx2

The transport limit is 255 bytes. `TraceDaemonConfig` applies 255 to the three service/recovery/event names and to the published time-base segment name (a POSIX shared-memory name). `Iceoryx2TraceSinkConfig` applies 250 to the service name because the sink appends `"Event"` for its companion notifier. This preserves the “reject before ports” contract.

### D7 — Roll back mlock on startup failure

The daemon tracks whether `mlockall` succeeded. On a later startup failure, `fail()` calls `munlockall()` before returning. The session documents that memory locking is session-owned: this is process-wide, so the daemon process must not rely on locks installed by another component. A test reads `/proc/self/status` `VmLck` before and after a forced startup failure when the environment permits `mlockall`.

## Risks / Trade-offs

- **[Rejecting `..` may break a previously accepted unusual path]** → Intended safety change; the default path is unaffected.
- **[`munlockall` is process-wide]** → Only called on daemon startup failure; a successful daemon keeps the lock.
- **[`consuming_` flag ordering]** → Set with release after worker start, read with acquire in flush; worker clears with release on exit.
- **[Rate budget semantics]** → Failed writes no longer consume budget; this is the intended behavior and is covered by an overflow test.

## Migration Plan

None. Behavior changes are cold-path; rollback is a revert. No wire or on-disk layout change.

## Open Questions

None.
