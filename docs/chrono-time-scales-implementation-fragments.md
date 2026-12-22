# nexigen::chrono — timers and time scales (implementation fragments)

Raw material for `docs/chrono-time-scales.md`. Audience: an RT/systems developer
who knows clocks, PTP, lock-free code, but not this project. Every fact below is
anchored to a file:line; the article derives from these.

## The one-liner

A **timer** answers "when" (produces a value in *some* scale); a **time scale**
answers "in whose coordinates". The canonical scale is `CLOCK_MONOTONIC_RAW`
nanoseconds; every other clock is a **domain** mapped into it by a
`DomainCoefficient` row. Timers and scales meet at that map.

## Timers (the "now" producers)

| Type | Source | Scale produced | Cost / contract |
|---|---|---|---|
| `Timestamp` (`timestamp.hpp`) | `clock_gettime(CLOCK_MONOTONIC_RAW)` | canonical ns | vDSO (~20 ns), `Result`, never throws |
| `StampSource` (`stamp_source.hpp`) | `__rdtsc()` through a cached anchor | canonical ns | single-producer, `alignas(64)`, ~few ns |
| TAI deadline (`tai_deadline.hpp`) | `CLOCK_TAI` via `clock_nanosleep` | absolute TAI | retries `EINTR`; requires `CLOCK_TAI` |
| `Provider` (`provider.hpp`) | bank of `StampSource` + UTC offset | canonical + UTC | threadless; cold `prepare()`/`acquire()` |

### Timestamp (timestamp.hpp)
- 8-byte `uint64_t` wrapping monotonic-raw ns (`static_assert(sizeof == 8)`).
- `Timestamp::now()` → `clock_gettime(CLOCK_MONOTONIC_RAW)`, error arm
  `SystemError` on clock failure (never silent zero, never throws).
- Ordering via `operator<=>`; deadline arithmetic `operator+(uint64)` wraps,
  `operator-(uint64)` saturates at zero; `a - b` saturates at zero (reversed
  subtraction is a detectable bug, not a ~584-year wrap).

### StampSource (stamp_source.hpp)
- `ns = mono_anchor_ns + ((ticks - tsc_anchor) * scale >> 20)`,
  `scale = ns-per-tick << 20`. Re-anchor every `2^42` ticks (~24 min @ 3 GHz) to
  keep the 64-bit product far from overflow.
- `last_ns_` clamp makes successive samples non-decreasing.
- `sample()` hot path: `__rdtsc` + anchor arithmetic + one local store; no
  atomic, no wall clock, no call through the provider.
- Non-x86: `calibrated_` stays false, `sample()` pays one `Timestamp::now()`.
- Clock failure during re-anchor disarms the fast path (falls back to direct
  clock) rather than overflowing the fixed-point product.
- Single-producer: copy/move deleted, `static_assert(sizeof <= 64)` (own cache
  line).

### TAI deadline (tai_deadline.hpp)
- `tai_deadline(int64 tai_ns) -> optional<timespec>`; negative → `nullopt`.
- `sleep_until_tai(tai_ns)` retries on `EINTR`; `SystemError` if kernel lacks
  `CLOCK_TAI`; a client that declared TAI must fail fast if absent.

### Provider (provider.hpp)
- `Provider<MaxSources=64, M = NullMeter>`; `alignas(64)` fixed bank of
  `StampSource`.
- `prepare()` (release gate) then `acquire()` (calibrates the claimed slot on
  the acquiring thread); `ResourceExhausted` past `MaxSources`; `NotInitialized`
  before `prepare()`.
- Cold UTC authority: `utc_offset()` (two clock reads, not cached),
  `utc_now_ns()` (mono once + offset), `snapshot_now()` (mono + `CLOCK_REALTIME`,
  delivers a `Snapshot` under `snapshot_mutex_`).
- Optional counters via a `Meter`: `calibration_failed`, `acquire_exhausted`,
  `snapshot_failed`.

## Scales (the coordinate systems)

### TimeDomain (time_domain.hpp) — well-known ids
`MonotonicRaw=0` (hub), `Monotonic=1`, `Tai=2`, `Realtime=3`, `HostCounter=4`;
device domains `device_domain_base=16 .. device_domain_last=47`.
`template<class T> time_domain = MonotonicRaw` (compile-time declaration).

### TimeDomainClass (time_domain_class.hpp)
`SystemClock`, `CycleCounter`, `DeviceClock`.

### DomainCoefficient (domain_coefficient.hpp) — the map
128 bytes, `alignas(64)`: `native_anchor`, `canonical_anchor_ns` (one measured
pair), `scale_fwd_q32`, `scale_rev_q32` (both Q32), `unc_ns`, validity bounds
(`valid_from/to_native`, `valid_from/to_canonical`), `epoch`, `name[16]`,
`flags` (`has_reverse`, `latched`, `ptm_capable`, `manual_pair`).
Forward: `canonical = canonical_anchor + (native - native_anchor) * scale_fwd >> 32`
via `detail::map_forward` (int128, saturating). Reverse walks the reciprocal.
Hot path: pure integer arithmetic, no clock read/lock/alloc.

## Where the maps come from

### Correlation pairs (time_base_device.hpp)
`TimeBaseCorrelationPair{native_ticks, canonical_ns, read_latency_ns,
uncertainty_ns, latched, ptm_capable}`. Backends (type-erased `TimeBaseDeviceBackend`):
- `PhcCrossTimestampClock` — `PTP_SYS_OFFSET_PRECISE` ioctl, latched pair.
- `RegisterPairDevice` — D1-D3 latched register block, sequence/CRC acceptance
  (torn/stale reads discarded, never averaged).
- `ManualPairDevice` — software read of counter + `CLOCK_MONOTONIC_RAW`; the read
  window is the pair's latency/uncertainty.

### Two estimators
- **Device maps** (`TimeBaseEstimator`, `time_base_estimator.hpp`): fixed 64-sample
  window; PCIe read latency is one-sided, so anchor = sample with smallest
  residual; scale from the two window endpoints. Uncertainty = residual spread;
  `Locked` vs `Holdover` by `max_residual_ns`.
- **System offsets** (monotonic−hub, TAI−hub, realtime−hub) go through
  `Kalman2` (`chrono/detail/kalman2.hpp`): two-state (offset, drift) integer Q12/Q20,
  bit-for-bit reproducible.

## The published base (time_base_block.hpp)
`TimeBaseBlock` 5120 bytes, `alignas(64)`: magic `"NXTB"` `0x4E58'5442`, version 2,
capacity 32 rows, `status`, `sync_mode`, `domain_count`, `service_flags`,
`generation` (seqlock word, even when stable), `boot_token`, `tai_offset_ns`,
`utc_offset_ns`, `utc_unc_ns`, `heartbeat_ns` (own cache line), `rows[32]`,
`last_snapshot` (`TimeSnapshot` 896 bytes: `monotonic_raw_ns`, `monotonic_ns`,
`tai_ns`, `realtime_ns`, offsets, per-domain values).
Seqlock read (in `chrono/time_base_block.hpp`): copy in three pieces skipping the
two atomic words, accept only when generation stayed even across the copy (≤64
attempts).

## Client (time_base_client.hpp)
`TimeBaseClient::attach(segment, config)` — required domains, `stale_after`
(default 1 s), `holdover` (default 2 s). Hot: `refresh()` (one generation load
common case), `on_tick(now_ns)` → `ClientState{Attached, Holdover, Lost}`,
`canonical_from_native`, `utc_from_canonical`, `convert(from, to)` (via hub),
`coefficient(id)`. Fail-fast: epoch change / missing required domain / stale
heartbeat → `Lost`, application stops with `time_base_lost`.

## Wall clock is a scale (utc_offset.hpp, snapshot.hpp, time_base_clock.hpp)
- `Snapshot` = 16 bytes `{Timestamp stamp, int64 realtime_offset_ns}`.
- `sample_utc_offset(out)` reads `realtime − monotonic_raw` at one instant (cold).
- `utc_from_mono_ns(mono, offset) = mono + offset` (pure consumer arithmetic).
- Producer never reads `CLOCK_REALTIME`; consumer applies the offset.
- `TimeBaseClock` = process-wide read-only view: `attach`/`detach`,
  `utc_from_canonical` (returns `nullopt` when uncalibrated/unbound/beyond
  horizon — UTC is omitted, never fabricated).

## Health (lock_state.hpp, time_base_status.hpp, sync_mode.hpp, time_sync_*.hpp)
- `LockState{Locked, Holdover, FreeRun, Unsupported}`.
- `TimeBaseStatus{NotReady, Ready, Degraded, Lost}`.
- `SyncMode{Standalone, PtpSynced, Holdover}` — mode is derived, not configured.
- `TimeSyncStatus{Ok, Stepped, GoingBackwards, RateExceeded}`;
  `TimeSyncPolicy` defaults `max_step_ns=1 ms`, `max_rate_ppm=500`,
  `min_window_ns=100 ms`.

## Cross-references
- Canonical article: `docs/time-base.md` ("one counter, every clock").
- GLOSSARY (EN/RU) "Time" section — the fixed vocabulary.
- ADR 0006 (publication substrate), 0007 (estimation regimes), 0008 (hardware
  domain access seam).

## Traps to surface
1. `Timestamp` is monotonic-raw: fine for intervals/order/deadlines, wrong for
   absolute scheduling.
2. `CLOCK_MONOTONIC` (not raw) is slewed — a scale measured against it goes
   stale; that is why the hub is `CLOCK_MONOTONIC_RAW`.
3. `StampSource` is single-producer and cache-line-owned; one per producer.
4. Clock failures return the previous stamp / error arm — never a silent zero,
   never a throw; never call `value()`.
5. The producer never calls `CLOCK_REALTIME`; UTC is a consumer-side map.
6. `utc_from_canonical` returns `nullopt` — treat `utc_ns` as absent, not epoch 0.
7. `sleep_until_tai` needs `CLOCK_TAI`; fail fast if the kernel lacks it.
8. Epoch (device reset) and boot token (reboot) invalidate cached maps.
9. `FreeRun`/`Unsupported` are normal states, not errors.
10. A `Lost` base is stop — the client does not retry or heal itself.
