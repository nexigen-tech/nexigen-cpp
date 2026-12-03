# ADR 0006 — Time base publication substrate and canonical scale

- **Status:** Accepted
- **Date:** 2026-12-03
- **Scope:** `nexigen::chrono`, `nexigen::logging`, `nexigen::metrics`,
  `nexigen::tracing`, `nexigen::recorder`, `nexigen::app`
- **Change:** `openspec/changes/archive/2026-11-19-add-time-base-service`

## Context

The platform needs one published time authority that every process reads:
log/metric/trace sinks resolve UTC from it, the recorder resolves stored
instants from it, and applications attach to it. `nexigen-chronod` forms the
scale; everything else consumes it. The consumer path is hot (a log or metric
record must not pay a syscall to learn UTC), and the daemon can crash or be
restarted independently of its readers.

The project already has a message/event bus (`nexigen::com`) and a policy in
ADR 0001 that every stored or transported stamp is `CLOCK_MONOTONIC_RAW`
nanoseconds. What was never written down is *how* the base is published, *why*
raw monotonic specifically, and what a consumer is allowed to assume.

## Decision

1. **Single-writer POSIX shared memory under a seqlock.** Exactly one daemon
   writes one fixed-size `TimeBaseBlock`; every consumer maps it read-only.
   The block's `generation` word is the seqlock: even when stable, so a reader
   that sees the same even value on both sides of a copy knows the copy is not
   torn. Publication is `mmap` + a generation check — no socket, no syscall on
   the reader path.

2. **Ownership is an advisory `flock`, not a pid file.** The kernel releases
   the lock when the owner dies, so `TimeBaseSegment::create()` on a leftover
   segment from a crashed daemon succeeds by takeover, while `create()` against
   a live daemon fails with `Conflict`. A takeover re-initializes the block
   with a non-zero generation so a reader that cached the previous incarnation
   refreshes instead of trusting stale coefficients.

3. **The hub scale is `CLOCK_MONOTONIC_RAW`, not `CLOCK_MONOTONIC`.**
   `CLOCK_MONOTONIC` is slewed by `adjtime`/NTP — its rate changes under
   discipline, so an affine map from a hardware counter published against it
   would silently drift. `CLOCK_MONOTONIC_RAW` is the only POSIX clock that is
   never adjusted, so it is the only stable hub for a published calibration.

4. **The block is a fixed-size wire format.** 5120 bytes, cache-line aligned,
   with 128-byte coefficient rows and a `magic` + `version` header. Offsets are
   pinned by `static_assert` (`time_base_block.hpp`) so a version bump is the
   explicit, deliberate cost of changing the layout, and an incompatible block
   is rejected as `CorruptData` rather than misread.

5. **The consumer read contract is wait-free.** `TimeBaseClock` keeps one
   cached copy of the block per thread: one acquire load of the binding, one
   relaxed `generation` load, and a 4224-byte copy only when the generation
   moved. No lock, no allocation, no syscall on the hot path; `utc_from_canonical`
   returns `nullopt` when the cached calibration does not cover the instant.

6. **The block carries a 64-bit boot token, not the full UUID.** The block
   stores the 64-bit prefix of `/proc/sys/kernel/random/boot_id`; the full UUID
   appears only in the history stream and the recorder session, where durable
   correlation needs it. The prefix is enough to distinguish a daemon restart
   from a reboot inside a fixed 8-byte wire field.

## Consequences

**Positive**

- Readers are wait-free and need no IPC setup, credentials exchange, or
  subscriber registration.
- Crash-safe ownership with no stale-pid-file failure mode.
- The calibration stays valid under NTP/PTP discipline because the hub never
  slews.
- One self-describing, version-gated value; a torn or incompatible read is
  detectable, not silently wrong.

**Negative / accepted**

- The capacity is fixed (32 domain rows); growing it is a wire-format version
  bump, not a runtime option.
- Readers must handle an absent, torn, or stale base; the block can outlive the
  daemon until the kernel reclaims the mapping.
- The boot token is only a prefix: a consumer that needs the full boot identity
  must read the history or recorder session, not the block.

## Alternatives considered

- **Publish through the COM event bus or a socket.** Rejected: a reader pays a
  syscall and a subscription handshake, there is no single authoritative writer
  guarantee, and it adds latency to the telemetry hot path.
- **Use `CLOCK_MONOTONIC` as the hub.** Rejected: it is slewed, so published
  maps drift and the "no frequency adjustment" property of the hub is lost.
- **Record ownership in a pid file.** Rejected: a stale pid file after a crash
  blocks restart; `flock` is released by the kernel and needs no cleanup.
- **Self-describing, variable-length block.** Rejected: breaks the fixed-size,
  one-copy seqlock semantics and the zero-copy reader contract.
- **Store the full 128-bit boot UUID in the block.** Rejected: the wire field
  is fixed at 8 bytes, and the prefix answers every in-block question.

## References

- `openspec/specs/chrono/time-base/spec.md` — shared-memory publication
  contract, client attach, required domains.
- `openspec/specs/chrono/time-domain/spec.md` — well-known and device domain ids.
- `docs/adr/0001-time-source-policy.md` — the storage-domain and hot/cold
  source policy this substrate serves.
- `include/nexigen/chrono/time_base_block.hpp`,
  `include/nexigen/chrono/detail/time_base_segment.hpp`,
  `include/nexigen/chrono/time_base_clock.hpp`,
  `src/chrono/time_base_clock.cpp`, `tools/nexigen-chronod/main.cpp`.
