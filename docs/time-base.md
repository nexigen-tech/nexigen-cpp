# The time base: one counter, every clock

Every computer has two clocks, and they disagree about what "now" means. The wall clock (`CLOCK_REALTIME`) is what humans read — and it is corrected, by NTP, by an operator, by a leap second, so it steps and slews. The monotonic clock (`CLOCK_MONOTONIC`) only counts up. If you want to order events, measure an interval, or store "when did this happen" in a way that survives a clock correction, you need the second one.

The nexigen time base is one daemon that turns that single counting clock into every other clock on the machine — and publishes the result where every process can read it for free.

## Domains and maps

"Every clock" is a convenience. What the daemon actually publishes is not a time, but a *map*: for each clock on the machine — the raw monotonic counter, TAI, the wall clock, the CPU's cycle counter, each PTP hardware clock — a pair of anchors and a scale that translate that clock's native ticks into monotonic nanoseconds and back. Each of these clocks is a **domain**; the daemon's whole output is a table of domain maps. It never publishes "the time"; it publishes "here is how to get the time from whatever clock you happen to have."

A domain is identified by a fixed number, and the well-known ones are hard-coded:

```cpp
// include/nexigen/chrono/time_domain.hpp
enum class TimeDomain : std::uint16_t {
    MonotonicRaw = 0,  // CLOCK_MONOTONIC_RAW — the hub scale
    Monotonic   = 1,   // CLOCK_MONOTONIC
    Tai         = 2,   // CLOCK_TAI
    Realtime    = 3,   // CLOCK_REALTIME — the wall clock
    HostCounter = 4,   // the CPU cycle counter (TSC on x86)
};
```

A domain map is three numbers: an anchor pair — one native counter value and the monotonic nanosecond instant it was measured at — and a scale, the ratio of nanoseconds per tick. To convert a tick value to nanoseconds you subtract the anchor, multiply by the scale, and shift right: `ns = anchor_ns + ((ticks - anchor_ticks) * scale) >> 32`. The scale is a fixed-point fraction with 32 fractional bits, because a real clock's nanosecond-per-tick ratio is not an integer — it is about 0.333 for a 3 GHz counter. Here is that conversion as it actually lives in the code:

```cpp
// include/nexigen/chrono/domain_coefficient.hpp — forward map, native → hub
std::int64_t map_forward(std::uint64_t native, std::uint64_t native_anchor,
                         std::int64_t canonical_anchor,
                         std::uint64_t scale_fwd_q32) noexcept {
    const std::int64_t delta  = static_cast<std::int64_t>(native - native_anchor);
    const std::int64_t scaled = chrono::detail::mul_shift_i64(delta, scale_fwd_q32, 32);
    // ... saturating checks to int64 min/max ...
    return canonical_anchor + scaled;
}
```

The 64-bit product goes through a 128-bit intermediate (`mul_shift_i64`) so it cannot overflow before the shift, and the result is clamped rather than left to wrap. And every map has a reverse: the same three numbers walked the other way, computed as the reciprocal.

## UTC is not a thing

With the table of maps in hand, the cleanest surprise drops out: there is no UTC in this system, not as a thing. The wall clock is just the `realtime` domain; "what time is it in UTC" is the reverse map of that one row — monotonic nanoseconds mapped back into the wall clock's own units. UTC is not a field, not a clock, not a special case; it is a direction you can walk through one row of a table.

```cpp
// src/chrono/time_base_clock.cpp — the hot-path UTC answer (attach lookup elided)
std::optional<std::int64_t> TimeBaseClock::utc_from_canonical(std::int64_t canonical_ns) noexcept {
    const TimeBaseBlock* block = /* per-thread cached block */;
    const DomainCoefficient* realtime = block->find(k_realtime_domain_id);
    if (realtime == nullptr || !realtime->has_reverse() ||
        realtime->lock == LockState::Unsupported ||
        !contains_canonical(*realtime, static_cast<std::uint64_t>(canonical_ns)))
        return std::nullopt;
    return static_cast<std::int64_t>(native_from_canonical(*realtime, canonical_ns));
}
```

Notice what the guard clauses do: if the realtime row has no reverse map, is marked unsupported, or does not cover the requested instant, the function returns nothing rather than inventing a wall-clock value. UTC is either derivable from the published calibration, or it is omitted.

## Why the hub never slews

Here is the part that surprises people who know their clocks: the monotonic clock is corrected too. `CLOCK_MONOTONIC` never steps — but it is *slewed*: NTP and `adjtimex` change its frequency by a few parts per billion to make it converge on the wall clock. A scale you measured against a slewing clock goes stale the moment the slew changes. `CLOCK_MONOTONIC_RAW` is the one clock the kernel promises never to touch, which makes it the only stable hub for a published calibration.

Every read of the hub goes through that one clock, and only that one:

```cpp
// include/nexigen/chrono/timestamp.hpp
core::Result<Timestamp> Timestamp::now() noexcept {
    ::timespec ts{};
    if (::clock_gettime(CLOCK_MONOTONIC_RAW, &ts) != 0) {   // not CLOCK_MONOTONIC
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return Timestamp{static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ULL +
                     static_cast<std::uint64_t>(ts.tv_nsec)};
}
```

## Measuring the scale

The map is only as good as the scale, and the scale has to be measured. The daemon reads a hardware clock and, in the same breath, reads the hub, to get a **correlation pair** — "when the device counter said X, the monotonic clock said Y." It collects these pairs and fits a map to them. But the fit has to know something a textbook least-squares does not: a read across PCIe can only be delayed, never sped up, so the pair whose canonical side is smallest is the least polluted one — the estimator anchors the map there, and takes the scale from the two furthest-apart samples.

The scale is the ratio of the two spans, computed in fixed point:

```cpp
// src/chrono/time_base_estimator.cpp — scale from the window endpoints
const std::uint64_t scale_fwd_q32 =
    chrono::detail::divide_u128_u64(
        chrono::detail::multiply_u64(canonical_span, 1ULL << 32), native_span);
```

And then the anchor is chosen, not averaged — the sample whose residual is smallest:

```cpp
// src/chrono/time_base_estimator.cpp — the anchor is the least-delayed sample
Fit result{};
result.min_residual = std::numeric_limits<std::uint64_t>::max();
for (std::size_t i = 0; i < count_; ++i) {
    const Sample& sample = samples_[i];
    const std::int64_t predicted = detail::map_forward(
        sample.native, summary.min_native, summary.min_native_canonical, scale_fwd_q32);
    const std::uint64_t residual = magnitude(sample.canonical - predicted);
    if (residual < result.min_residual) { result.min_residual = residual; result.anchor = i; }
    if (residual > result.max_residual) { result.max_residual = residual; }
}
```

Here is where the design splits in two, and it splits because of what is being measured. A hardware counter is read through PCIe, and its latency is one-sided, so the min-residual anchor and endpoint scale are exactly right for it. But the system offsets — `MONOTONIC - hub`, `TAI - hub`, `REALTIME - hub` — are different: they are slow drift plus symmetric read noise on every sample, with no "least delayed" sample to trust. Those go through a Kalman filter, a two-state (offset, drift) estimator that smooths the noise and predicts the drift. One fit for the devices, one for the offsets, and the difference is the latency, not a preference.

```cpp
// include/nexigen/chrono/detail/kalman2.hpp — two-state (offset, drift), integer Q12
class Kalman2 {
    std::int64_t offset_ns_;   // offset state
    std::int64_t drift_q20_;   // drift state (ns/s, scaled by 2^20)
    std::int64_t p00_, p01_, p11_;  // 2×2 covariance, Q12
};
```

The Kalman is integer fixed point with no soft-float, so two runs produce bit-for-bit identical rows.

The spread between the best and worst residual is itself information: it is the map's **uncertainty**, the bound on how far off the map may be. When the uncertainty is small the row is **locked** — the map is good. When it grows past a threshold the row is **holdover**: still a usable map, but one the daemon no longer vouches for. The lock state is not a measurement, it is a verdict about the measurement.

## The block and the seqlock

The table of maps lives in one fixed 5120-byte struct in shared memory, mapped read-only by every process. One daemon writes it; every reader just copies it and checks a counter to know whether the copy is intact. There is no lock a reader takes, no syscall, no waiting on the writer — reading the time is a `memcpy` and a compare.

```cpp
// include/nexigen/chrono/time_base_block.hpp — the published value (trimmed)
struct alignas(64) TimeBaseBlock {
    std::uint64_t magic{time_base_magic};     // "NXTB"
    std::uint32_t version{time_base_version};
    std::uint32_t capacity{32};               // max domain rows
    TimeBaseStatus status{...};
    SyncMode sync_mode{...};
    std::uint16_t domain_count{0};
    ServiceFlags service_flags{};
    std::uint64_t generation{0};              // seqlock word; even when stable
    std::uint64_t boot_token{0};
    std::int64_t tai_offset_ns{0};
    std::int64_t utc_offset_ns{0};
    std::uint64_t utc_unc_ns{0};
    alignas(64) std::uint64_t heartbeat_ns{0}; // last successful publish
    std::array<DomainCoefficient, 32> rows{};
    TimeSnapshot last_snapshot{};
};
static_assert(offsetof(TimeBaseBlock, generation) == 24U, "wire constant");
static_assert(offsetof(TimeBaseBlock, heartbeat_ns) == 64U, "heartbeat owns its cache line");
static_assert(sizeof(TimeBaseBlock) == 5120U, "block size is a wire constant");
```

The trick that makes this safe is a seqlock: the writer bumps a version word to an odd number, writes, and bumps it back to even; a reader only trusts a copy it took across an even word that stayed even.

```cpp
// include/nexigen/chrono/time_base_seqlock.hpp — the read side
bool TimeBaseReader::read(TimeBaseBlock& out) const noexcept {
    for (unsigned attempt = 0; attempt < 64; ++attempt) {
        const std::uint64_t before = generation();
        if (before & 1U) continue;                 // writer in flight
        // copy in three pieces, skipping the two atomic words
        std::memcpy(&out, block_, offsetof(TimeBaseBlock, generation));
        out.generation = before;
        std::memcpy(/* bytes after generation */);
        out.heartbeat_ns = heartbeat_ns();
        std::memcpy(/* reserved1 .. end */);
        std::atomic_thread_fence(std::memory_order_acquire);
        if (before == generation())                // stable: accept the copy
            return out.magic == time_base_magic && out.version == time_base_version;
    }
    return false;   // a writer died mid-word; the base is lost
}
```

The three `memcpy`s deliberately skip the two atomic words — `generation` and `heartbeat_ns` — so a plain access never touches an atomic field. The heartbeat lives on its own cache line so a consumer can test freshness with a single load without copying the table.

The 5120 bytes are not just fixed; they are *pointer-free*. Each row carries its name as sixteen raw bytes, NUL-terminated, where a normal C++ struct would carry a `std::string` and therefore a pointer:

```cpp
// include/nexigen/chrono/domain_coefficient.hpp — one row, no pointers anywhere
struct alignas(64) DomainCoefficient {
    std::uint16_t domain_id{0};
    TimeDomainClass domain_class{...};
    LockState lock{LockState::Unsupported};
    std::uint64_t epoch{0};
    std::uint64_t native_anchor{0};
    std::int64_t canonical_anchor_ns{0};
    std::uint64_t scale_fwd_q32{1ULL << 32};
    std::uint64_t scale_rev_q32{1ULL << 32};
    std::uint64_t unc_ns{0};
    // ... validity bounds ...
    char name[16]{};                 // fixed bytes, not a std::string
    std::uint8_t reserved[24]{};
};
static_assert(sizeof(DomainCoefficient) == 128U, "a coefficient row is two cache lines");
```

There are no pointers anywhere in the block. That is the whole reason a hundred processes can map the same bytes and read them as raw memory: nothing in the block points at anything else. Changing the layout is not a refactor; it is a version bump.

## Who gets to write

"One daemon writes it" hides a hard question: which daemon? When the daemon crashes, who is the writer next time? The answer is a file lock. The writer holds an exclusive `flock` on the shared-memory object for its whole life, and the kernel releases that lock the instant the process dies — so a new daemon that finds a leftover segment simply takes it over, while a second daemon that starts against a still-running one is refused with a conflict.

```cpp
// src/chrono/time_base_segment.cpp — ownership is the advisory lock
const int fd = ::shm_open(owned_name.c_str(), O_CREAT | O_RDWR, 0644);
if (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
    ::close(fd);
    return std::unexpected(errno == EWOULDBLOCK ? core::ErrorCode::Conflict   // live daemon
                                                : core::ErrorCode::SystemError);
}
```

There is no pid file to go stale, no cleanup protocol: the kernel does the cleanup.

## Freshness, holdover, and fail-fast

The block has one more word that matters: the **heartbeat** — the hub instant of the last successful publish, stored on its own cache line so a consumer can read it with a single load. A client is in one of three states: **attached** when the heartbeat is fresh and every domain it requires is present; **holdover** while it is stale but inside a grace window; **lost** beyond it — and lost means stop.

```cpp
// include/nexigen/chrono/time_base_client.hpp
enum class ClientState : std::uint8_t {
    Attached,   // heartbeat fresh, required domains present
    Holdover,   // stale, inside the grace window
    Lost,       // do not use; stop
};
```

The client does not retry, does not reconnect, does not heal itself: a time source that cannot vouch for itself is one the application refuses to use.

The whole base has a posture of its own, separate from any single row's lock state: the **sync mode**. A deployment declares `standalone` or `ptp_synced`, and for `ptp_synced` the daemon does not just trust the declaration — every interval it checks whether TAI is actually disciplined and no step was detected, and *derives* the published mode.

```cpp
// src/chrono/time_base_publisher.cpp — the mode is derived, not configured
SyncMode TimeBasePublisher::derive_sync_mode(/* ... */) {
    if (policy_mode_ != SyncMode::PtpSynced) return policy_mode_;
    const bool tai_ok = flags.has(TaiSynchronized) && !flags.has(StepDetected);
    if (tai_ok) { was_synced_ = true; holdover_since_ns_ = 0; return SyncMode::PtpSynced; }
    if (was_synced_ && now_ns - holdover_since_ns_ <= holdover_window)
        return SyncMode::Holdover;
    return SyncMode::Standalone;
}
```

Synced, then after a loss a grace period of holdover, then `standalone`. The mode is not configured; it is observed.

## Identity: epoch and boot token

Two more numbers make "the same clock" a well-posed question. The **epoch** is the device's lifecycle: when a hardware clock is reset or replaced, its counter restarts, and every cached map of it is suddenly garbage — so the block stamps each row with the epoch it was measured in, and a consumer treats an epoch change as a dead domain. The **boot token** is the same idea at machine scope: a 64-bit fingerprint of the kernel's boot id — the daemon reads `/proc/sys/kernel/random/boot_id` and keeps the first 16 hex digits — so a reader can tell "the daemon restarted" from "the whole machine rebooted."

## The producer's private clock

The daemon is not the only thing that needs the time. A logger stamping a record, a metric recording an event — they need "now" too, and they cannot afford the ~20 nanoseconds of a `clock_gettime`, because that is their entire budget. So each producer keeps its own calibration: the CPU's cycle counter read by `__rdtsc`, converted through a locally cached anchor pair — `ns = anchor_ns + ((ticks - anchor_ticks) * scale) >> 20` — re-anchored about every 24 minutes so the 64-bit product never overflows. It is the same map idea, shrunk to one cache line and owned by one thread.

```cpp
// include/nexigen/chrono/stamp_source.hpp — the producer hot path
const std::uint64_t ticks = __rdtsc();
std::uint64_t delta = ticks - tsc_anchor_;
if (delta > reanchor_ticks_) { reanchor(ticks); delta = ticks - tsc_anchor_; }
std::uint64_t ns = mono_anchor_ns_ + ((delta * scale_) >> 20);
if (ns < last_ns_) { ns = last_ns_; }   // never decrease for one producer
last_ns_ = ns;
return Timestamp{ns};
```

And that is the whole trick, at three scales. One daemon samples the clocks, fits a map for each, and publishes a pointer-free block under a seqlock; every other process maps it once and reads it for free; a producer that cannot afford even that keeps the same idea in one cache line. The result is that "what time is it" stops being a question with many answers — and becomes one counter, one table, and one rule: never trust a time that cannot vouch for itself.

## Daemon observability

`nexigen-chronod` is a COM-only infrastructure executable that accepts
`--app-id` and `--telemetry-settings`; its `ValidatedTimeBaseDaemonConfig`
exposes `telemetry_spool_path()` (empty resolves to
`<instance_dir>/telemetry-spool`) and `telemetry_spool_max_bytes()` (default
16 MiB). The daemon publishes its durable
history to `chrono.jsonl` and no longer creates its own recorder session;
`record_session_path` remains parseable but is deprecated and ignored with one
warning. The common `.nxrec` session receives time-base history through the
recorder's late attach.

The `chronod`/`1.0.0` meter publishes `chronod.publish_total`,
`clock_read_failures_total`, `domain_bind_failures_total`,
`history_entries_total`, `history_write_failures_total`, `domains_bound`,
`publish_latency_ns`, `domain_uncertainty_ns`, state gauges
`chronod.time_base_status`/`chronod.sync_mode`, and telemetry counters for
mirror failures, spool drops, and replay records. `ValidatedTimeBaseDaemonConfig`
also exposes `main_thread()` (default empty/inherit), `bg_thread()` (default
empty/inherit) and `lock_memory()` (default `true`); invalid specs such as
priority 200, FIFO priority 0 or an unknown policy fail config load with
`InvalidArgument` and exit 1. Startup validates the config, starts telemetry,
spool, history and device backends with the resolved background affinity
(`bg_thread.cpus` > `NEXIGEN_BACKGROUND_CPUS` > inherited baseline),
applies `main_thread`, attempts `mlockall` only when `lock_memory` is true,
records `rt_sched_applied`/`rt_sched_failed`/`mlock_applied`, and only then
creates/publishes the time-base block. A required placement failure aborts
before segment creation and publishes no block; a best-effort partial failure
logs `event=thread_spec_warning thread=main ...` and continues. `mlockall`
failure logs `event=mlockall_failed` and stays non-fatal; `lock_memory: false`
skips the call. `--once` creates no telemetry/spool, and the daemon emits no
spans or `Events`.
