# Using nexigen::chrono from an application

An application asks for the time in three different ways, and they do not cost the same. A logger stamping a record has about 20 nanoseconds — too little for a `clock_gettime`. A control loop measuring an interval has microseconds and can afford a real clock read. A report or an export needs UTC, which must not be read on the hot path at all. The whole point of `nexigen::chrono` is three tools priced to those three jobs, and to make you reach for the cheap one where the cheap one is enough.

## The cheap tool and the cold tool

The rule that follows from those three prices is one sentence: on a recording path, the only permitted time source is a calibrated stamp; everywhere else, read the clock. The cheap tool is `StampSource` — a per-producer object that turns the CPU's cycle counter into monotonic nanoseconds with one multiply and shift, no syscall. The cold tool is `Timestamp` — an 8-byte value you get from `Timestamp::now()`, one vDSO `clock_gettime` deep. The library's job is to make that boundary obvious enough that you never reach for the expensive one on the hot path.

`Timestamp` is the answer to "what time is it, exactly once, when I can afford a clock read." It is an 8-byte, trivially copyable value of monotonic-raw nanoseconds. `Timestamp::now()` is one vDSO `clock_gettime` — cheap, but not free, so it is a cold-path call. Its arithmetic is defensive: subtracting a later instant from an earlier one saturates to zero rather than wrapping, so a reversed comparison is a loud bug instead of a silent one.

```cpp
// include/nexigen/chrono/timestamp.hpp — the cold read
core::Result<Timestamp> Timestamp::now() noexcept {
    ::timespec ts{};
    if (::clock_gettime(CLOCK_MONOTONIC_RAW, &ts) != 0) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return Timestamp{static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ULL +
                     static_cast<std::uint64_t>(ts.tv_nsec)};
}
```

The hot-path tool is a different kind of thing. `StampSource::sample()` does not ask the kernel what time it is; it predicts it — `ns = mono_anchor_ns + ((ticks - tsc_anchor) * scale >> 20)` — from the CPU's cycle counter and a cached anchor pair. That is why a sample and a fresh clock read taken at the same instant can differ by microseconds, and why a stamp is non-decreasing only within one producer, never across them.

```cpp
// include/nexigen/chrono/stamp_source.hpp — the hot path
const std::uint64_t ticks = __rdtsc();
std::uint64_t delta = ticks - tsc_anchor_;
if (delta > reanchor_ticks_) { reanchor(ticks); delta = ticks - tsc_anchor_; }
std::uint64_t ns = mono_anchor_ns_ + ((delta * scale_) >> 20);
if (ns < last_ns_) { ns = last_ns_; }   // never decrease for one producer
last_ns_ = ns;
return Timestamp{ns};
```

The difference between the two is the whole point. `sample()` is a *prediction* — `__rdtsc()` plus a cached anchor pair, no syscall, a few nanoseconds — while `now()` is a *read* — one vDSO `clock_gettime`, roughly 20–25 ns. The prediction can drift from the real clock by microseconds; the read cannot. And monotonicity is per-source: a `sample()` and a `now()` taken at the same instant can disagree, so strict cross-thread ordering needs sequence numbers, not timestamps alone.

| | `sample()` | `now()` |
|---|---|---|
| Source | `__rdtsc()` + anchor pair (a model) | `clock_gettime(CLOCK_MONOTONIC_RAW)` (a read) |
| Syscall | none | one vDSO, ~20–25 ns |
| Cost | a few nanoseconds | ~20–25 ns |
| Returns | `Timestamp` (cannot fail) | `Result<Timestamp>` (can fail) |
| Threads | single-producer | any thread |

## The stampers come from a provider

You never construct a `StampSource` yourself. The stampers come from a `Provider`, a threadless authority that owns a fixed bank of them: `prepare()` calibrates the whole bank, then `acquire()` hands the next pre-calibrated stamper to each producer thread. The bank is a compile-time size; when it runs out you get `ResourceExhausted` back, never a reallocation — steady state never grows.

```cpp
// include/nexigen/chrono/provider.hpp — issue the next pre-calibrated stamper
core::Result<Stamper*> acquire() noexcept {
    if (!prepared_.load(std::memory_order_acquire)) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    const std::size_t slot = next_free_.fetch_add(1, std::memory_order_relaxed);
    if (slot >= MaxSources) {
        return std::unexpected(core::ErrorCode::ResourceExhausted);
    }
    return &bank_[slot];
}
```

The cheapness of `StampSource` comes with a contract: it is single-producer. One thread owns it and writes every field, which is what lets `sample()` skip atomics entirely; the object is cache-line-aligned so it never shares a line with a neighbour. On non-x86, or before calibration, every sample simply falls back to one `Timestamp::now()` — correctness first, the fast path only arms where it is actually fast.

The pointer you get from `acquire()` is owned by the provider and valid only for the provider's lifetime — and the provider is neither copyable nor movable, precisely so those issued addresses stay stable. The issuer and its bank are one fixed thing; producers only ever borrow from it, never own it.

## Delivery: a worker and a snapshot

The `Provider` itself starts no thread. If you want periodic snapshots — a background beat that samples the clocks and delivers one value per period — you wrap the provider in a `ChronoWorker`. A zero `collect_interval` starts nothing and leaves your own `snapshot_now()` calls as the only trigger. The loop is fixed-rate and skips a missed deadline rather than chasing it, so a stalled consumer cannot build a backlog.

```cpp
// include/nexigen/chrono/worker.hpp — fixed-rate, no backlog chase
next += config_.collect_interval;
if (next < std::chrono::steady_clock::now()) {
    next = std::chrono::steady_clock::now() + config_.collect_interval; // skip, don't chase
}
```

What the provider delivers — on your `snapshot_now()` or the worker's beat — is a 16-byte `Snapshot`: a monotonic stamp plus a signed `realtime_offset_ns`. The stamp orders the series; the offset re-binds any event stamp to wall time as `stamp + offset`. A consumer never reads the wall clock itself — it adds the offset it was given.

```cpp
// include/nexigen/chrono/snapshot.hpp — the 16-byte deliverable
struct Snapshot {
    chrono::Timestamp stamp{};          // monotonic-raw nanoseconds (series key)
    std::int64_t realtime_offset_ns{0}; // realtime − monotonic_raw (signed)
};
static_assert(sizeof(Snapshot) == 16, "snapshot must stay two register-sized fields");
```

## UTC, two ways

Now the third job from the opening: UTC. The producer never reads `CLOCK_REALTIME`; instead the offset is sampled cold and applied on the consumer side. Standalone, that is `sample_utc_offset()` — two clock reads at one instant — plus `utc_from_mono_ns(mono, offset)`, a pure addition any thread can run. The wall clock appears exactly once, at a boundary, never on a recording path.

```cpp
// include/nexigen/chrono/utc_offset.hpp — consumer-side conversion
std::int64_t utc_from_mono_ns(std::uint64_t mono_ns, std::int64_t offset_ns) noexcept {
    return static_cast<std::int64_t>(mono_ns) + offset_ns;
}
```

The standalone path is only half the story. The other half is the platform's published time base: a single daemon that publishes every clock — including UTC — into shared memory, which the application maps and reads. Then the offset sampling above becomes a fallback, and UTC comes out of a shared table instead of a wall-clock read.

In the attached mode, `TimeBaseClock` is the process-wide UTC source. `attach()` maps the published block once; after that `utc_from_canonical()` is hot-path safe — one acquire load, one relaxed generation load, and a copy only when the generation moved. When the base is unbound, uncalibrated, or the instant lies beyond its horizon, it returns nothing: UTC is omitted, never fabricated.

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

## The client is a health gate

The richer attached client is `TimeBaseClient`. It attaches with a list of required domains and two windows — `stale_after` (when the heartbeat stops being fresh) and `holdover` (when it becomes lost) — and `on_tick(now)` returns `Attached`, `Holdover`, or `Lost`. `Lost` means stop: the client does not retry or heal itself, because a time source that cannot vouch for itself is one the application refuses to use.

```cpp
// include/nexigen/chrono/time_base_client.hpp — the three states
enum class ClientState : std::uint8_t {
    Attached,   // heartbeat fresh, required domains present
    Holdover,   // stale, inside the grace window
    Lost,       // do not use; stop
};
```

The client's conversions are hot-path arithmetic over rows it cached at attach: `canonical_from_native()`, `utc_from_canonical()`, and `convert()` are pure integer math, and `refresh()` is one generation load in the common case. The expensive part — mapping the shared memory and validating the required domains — happens once, at startup.

## The application doesn't wire it

A nexigen application does not wire any of this by hand. `Infrastructure` attaches the `TimeBaseClient` (required domains from settings) and `TimeBaseClock` at bootstrap, ticks the client on its own cadence, and on `Lost` stops the process with the exit code `time_base_lost`. A restart that preserves every required epoch is transparent; a lost domain or an epoch change is a hard stop.

## A complete example (application)

Here is the application flow in one program: a calibrated stamper for the hot path, a cold clock read when you can afford it, and UTC resolved from the published time base. There is no sink and no worker, because an application *consumes* time — it does not produce it.

```cpp
// An application reading time: hot stamp, cold read, and UTC from the base.
#include <cstdio>

#include <nexigen/chrono/stamp_source.hpp>
#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/chrono/time_base_clock.hpp>

int main() {
    using namespace nexigen;

    // 1. The hot path: a calibrated per-thread stamper, one multiply and shift.
    chrono::StampSource stamper{};
    if (!stamper.calibrate()) {
        return 1;
    }
    const chrono::Timestamp hot = stamper.sample();

    // 2. The cold path: a real vDSO clock_gettime(CLOCK_MONOTONIC_RAW).
    const auto cold = chrono::Timestamp::now();
    if (!cold) {
        return 1;
    }

    // 3. UTC comes from the published base, not a local wall-clock read.
    if (!chrono::TimeBaseClock::attach("/nexigen-timebase")) {
        std::printf("no time base; UTC will be unresolved\n");
    }
    const auto utc = chrono::TimeBaseClock::utc_from_canonical(
        static_cast<std::int64_t>(hot.nanoseconds()));

    std::printf("hot  = %llu ns (monotonic raw)\n",
                static_cast<unsigned long long>(hot.nanoseconds()));
    std::printf("cold = %llu ns (monotonic raw)\n",
                static_cast<unsigned long long>(cold->nanoseconds()));
    if (utc) {
        std::printf("utc  = %lld ns since epoch\n", static_cast<long long>(*utc));
    } else {
        std::printf("utc  = unresolved (no calibration covers the instant)\n");
    }

    return 0;
}
```

`hot` and `cold` are monotonic-raw nanoseconds; `utc` is the wall clock resolved from the base, or nothing when no calibration covers the instant. An application owns only the stamper on the hot path — UTC is read, never produced.

The `Provider`/`Sink`/`ChronoWorker` machinery from the sections above is the *producer* side: the shape the `nexigen-chronod` daemon (or a standalone tool that is itself the clock authority) takes when it samples clocks and publishes them. An ordinary application never owns those — it attaches to what the producer publishes. In practice even this is mostly wired for you: `Infrastructure` attaches the base and gates on `TimeBaseClient` at bootstrap, so most applications write none of the above.

So the three jobs from the opening map to three answers. The logger stamps a record with `StampSource::sample()` — one multiply and shift, no syscall. The control loop reads the clock with `Timestamp::now()`. The export resolves UTC — either by adding the offset it was given, or by walking the published table through `TimeBaseClock`. The library never asks you to pay a syscall for what a cached anchor can predict, and it never invents a wall time it cannot vouch for.
