# `nexigen::chrono` — timers and time scales

An RT system has four distinct ways of asking "when". You order events, you
measure an interval, you schedule an absolute deadline, and you stamp a wall
time for a human. Each of those needs a different clock, and using the wrong one
is how real-time systems get subtle bugs: a deadline that slips after NTP steps
the wall clock, an interval that drifts because the counter was frequency-
disciplined, a timestamp that disagrees across a reboot.

`nexigen::chrono` is the module that sorts this out. Its central idea is to
separate the two things that are usually conflated:

* a **timer** answers "when": it produces a value at an instant;
* a **time scale** answers "in whose coordinates": it is a coordinate system,
  plus a measured map that translates one clock's ticks into another's.

Every timer in the module produces its value in some scale; every scale is
related to one canonical scale by a map. The relationship between timers and
time scales *is* that map, and this article is about it.

This is a companion to [`time-base.md`](time-base.md), which tells the daemon's
side of the story; here the emphasis is the producer's and the consumer's side —
which timer to reach for, and how a timer's value moves across scales.

## 1. Which clock for which job

| You want to | Use | Scale it produces |
|---|---|---|
| order events, measure an interval | `Timestamp` | canonical ns |
| stamp hot-path records at minimum cost | `StampSource` | canonical ns |
| sleep until an absolute deadline | TAI deadline | absolute TAI |
| read current wall time in one process | `Provider` | canonical + UTC |
| translate between any two clocks | `TimeBaseClient` | any published domain |

The last row is the point of the whole module: a client can take a value from
*any* clock the platform knows — the CPU cycle counter, a PTP hardware clock, a
device register — and convert it into any other. The rest of this article
builds up to that, bottom to top.

## 2. The canonical scale, and why it is not `CLOCK_MONOTONIC`

Every time scale in the module is anchored to one hub scale: `CLOCK_MONOTONIC_RAW`
nanoseconds. The code calls this the **canonical** scale. It is an adjective,
never a type: you will not find a `Canonical` class.

The choice of raw over ordinary monotonic matters, and it matters for exactly
the reason an RT developer expects. `CLOCK_MONOTONIC` never steps — but it is
*slewed*: NTP and `adjtimex` change its frequency by a few parts per billion so
that it converges on the wall clock. A scale you measured against a slewing
clock goes stale the moment the slew changes. `CLOCK_MONOTONIC_RAW` is the one
clock the kernel promises never to touch, so it is the only stable hub a
published calibration can trust. This is also why a raw-monotonic timestamp is
right for intervals and deadlines and wrong for absolute-time scheduling.

```cpp
// include/nexigen/chrono/timestamp.hpp — the hub read
[[nodiscard]] static core::Result<Timestamp> now() noexcept {
    ::timespec ts{};
    if (::clock_gettime(CLOCK_MONOTONIC_RAW, &ts) != 0) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return Timestamp{static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ULL +
                     static_cast<std::uint64_t>(ts.tv_nsec)};
}
```

`Timestamp` is an 8-byte, trivially copyable value. Reading it costs one
`clock_gettime` — a vDSO call on Linux/x86-64, on the order of 20 nanoseconds,
no syscall trap, no lock. A clock failure surfaces in the `Result`'s error arm,
never as a silent zero and never as a throw.

Ordering and deadline arithmetic come for free: `operator<=>` orders by the
stored count, `operator+(offset)` advances a deadline, and both
`operator-(offset)` and `a - b` saturate at zero, so a reversed subtraction is a
detectable bug rather than an unsigned wrap some 584 years later.

## 3. The three ways to say "now"

### 3.1 `Timestamp` — the direct read

`Timestamp::now()` is the general-purpose "now". Use it for ordering, for
interval measurement, and for deadline arithmetic on the control path and any
path that can afford ~20 ns. It is safe to call from any thread.

### 3.2 `StampSource` — the calibrated cycle counter

For a hot path that stamps every record, 20 ns is the entire budget, so a fresh
`clock_gettime` per record does not fit. On x86-64, `StampSource` replaces it
with the CPU's cycle counter converted through a producer-owned calibration:

```text
ns = mono_anchor_ns + ((ticks - tsc_anchor) * scale >> 20)
```

`scale` is the fixed-point nanoseconds-per-tick ratio sampled once at
calibration. The 64-bit product is kept far from overflow by re-anchoring the
`(ticks, mono)` pair every `2^42` ticks — about 24 minutes at 3 GHz — which
amortizes the two clock reads of a re-anchor to zero for practical purposes.

```cpp
// include/nexigen/chrono/stamp_source.hpp — the hot path
if (calibrated_) {
    const std::uint64_t ticks = __rdtsc();
    if (ticks - tsc_anchor_ > reanchor_ticks_) { reanchor(ticks); }
    if (calibrated_) {
        const std::uint64_t delta = ticks - tsc_anchor_;
        std::uint64_t ns = mono_anchor_ns_ + ((delta * scale_) >> 20);
        if (ns < last_ns_) { ns = last_ns_; }
        last_ns_ = ns;
        return Timestamp{ns};
    }
}
```

Three properties make it real-time safe, and three make it a contract you must
honour:

* a `last_ns_` clamp makes successive samples non-decreasing, which also
  absorbs the sub-microsecond lag between the anchor pair's reads;
* the object is `alignas(64)` and never shares a cache line with neighbouring
  hot cells;
* on non-x86 targets, or before calibration, every sample pays one
  `Timestamp::now()` — correctness first.

The contract is **single-producer**: copy and move are deleted, and one object
serves one thread. If a clock read fails during a re-anchor, the fast path is
disarmed and `sample()` falls back to the direct clock, returning the previous
stamp rather than a stale zero. It never terminates.

### 3.3 The TAI deadline — absolute sleep

An interval measured in the canonical scale is a *relative* deadline. For an
*absolute* deadline on a wall-clock-independent scale, the module has TAI: the
leap-second-free timescale behind UTC. On a kernel that exposes `CLOCK_TAI`,
sleeping against it needs no conversion and never touches the hub or any
published row.

```cpp
// include/nexigen/chrono/tai_deadline.hpp
[[nodiscard]] inline std::optional<timespec> tai_deadline(std::int64_t tai_ns) noexcept;
[[nodiscard]] core::Status sleep_until_tai(std::int64_t tai_ns) noexcept;
```

`sleep_until_tai` retries on `EINTR`, so a signal does not shorten the
deadline. It requires `CLOCK_TAI`; a client that declared TAI must fail fast if
the kernel does not provide it, rather than silently sleeping on the wrong
clock.

### 3.4 `Provider` — the per-process clock authority

`Provider` is the UTC authority of one process. It owns a fixed, compile-time
bank of stampers and issues them on the cold path, so each producer gets a
calibrated `StampSource` without paying for calibration itself.

```cpp
// include/nexigen/chrono/provider.hpp (usage shape)
nexigen::chrono::Provider<64> provider{config, sink};
provider.prepare();                                   // arm the issuance gate
auto stamper = provider.acquire();                    // calibrates on this thread
if (!stamper) { /* NotInitialized | ResourceExhausted | clock error */ }
const Timestamp t = (*stamper)->sample();             // the producer hot path
```

Calibration is deferred to `acquire()` deliberately: calibrating the whole bank
up front costs `MaxSources` × ~2 ms of serial sleep for sources that are never
issued. The bank is fixed at compile time; an overdraft is a modelled
`ResourceExhausted`, never silent growth.

The provider also samples the signed UTC offset on the cold path and can deliver
an offset snapshot synchronously (`snapshot_now()`). Its counters — a meter's
`calibration_failed`, `acquire_exhausted`, `snapshot_failed` — make the
authority's own failures observable.

## 4. The scales

A scale has a name and a role. `TimeDomain` names the well-known scales and
reserves a range for hardware:

```cpp
// include/nexigen/chrono/time_domain.hpp
enum class TimeDomain : std::uint16_t {
    MonotonicRaw = 0,  // CLOCK_MONOTONIC_RAW — the hub
    Monotonic   = 1,   // CLOCK_MONOTONIC
    Tai         = 2,   // CLOCK_TAI
    Realtime    = 3,   // CLOCK_REALTIME — the wall clock
    HostCounter = 4,   // the CPU cycle counter (TSC on x86)
};
// device domains live in 16..47 and are named by their declaration
```

`TimeDomainClass` records the role: `SystemClock` for host `CLOCK_*` scales,
`CycleCounter` for the host cycle counter, `DeviceClock` for a hardware timer,
PHC, or register device.

### The map: one row per scale

The relationship between any scale and the canonical scale is a single
`DomainCoefficient` row — a measured anchor pair and a scale, both directions.

```cpp
// include/nexigen/chrono/domain_coefficient.hpp — trimmed
struct alignas(64) DomainCoefficient {
    std::uint16_t domain_id{0};
    TimeDomainClass domain_class{...};
    LockState lock{LockState::Unsupported};
    std::uint64_t epoch{0};
    std::uint64_t native_anchor{0};          // native value of the anchor pair
    std::int64_t canonical_anchor_ns{0};     // hub instant of the anchor pair
    std::uint64_t scale_fwd_q32{1ULL << 32}; // hub ns per native unit, Q32
    std::uint64_t scale_rev_q32{1ULL << 32}; // native units per hub ns, Q32
    std::uint64_t unc_ns{0};                 // map uncertainty, nanoseconds
    std::uint64_t valid_from_native{0};
    std::uint64_t valid_to_native{UINT64_MAX};
    std::uint64_t valid_from_canonical{0};
    std::uint64_t valid_to_canonical{UINT64_MAX};
    char name[16]{};
    // flags: has_reverse, latched, ptm_capable, manual_pair
};
static_assert(sizeof(DomainCoefficient) == 128U, "a coefficient row is two cache lines");
```

Conversion is pure integer arithmetic through a 128-bit intermediate, so it
cannot overflow before the shift and it clamps instead of wrapping:

```cpp
// include/nexigen/chrono/domain_coefficient.hpp — forward map, native → hub
[[nodiscard]] inline std::int64_t canonical_from_native(const DomainCoefficient& c,
                                                        std::uint64_t native) noexcept {
    return detail::map_forward(native, c.native_anchor, c.canonical_anchor_ns, c.scale_fwd_q32);
}
```

The scale is Q32 fixed point because a real clock's nanosecond-per-tick ratio
is not an integer — about 0.333 for a 3 GHz counter. The reverse map is the
same three numbers walked the other way; a row without a reverse map simply
returns nothing. Hot-path conversion allocates nothing, takes no lock and reads
no clock.

## 5. Where maps come from: measuring the scale

The map is only as good as the measurement, and the measurement is a
**correlation pair** — "when the device counter said X, the hub said Y":

```cpp
// include/nexigen/chrono/time_base_device.hpp
struct TimeBaseCorrelationPair {
    std::uint64_t native_ticks{0};    // raw device counter
    std::int64_t canonical_ns{0};     // hub instant of the same edge
    std::uint64_t read_latency_ns{0}; // software read window (manual pairs)
    std::uint64_t uncertainty_ns{0};  // one-sided uncertainty of the pair
    bool latched{false};
    bool ptm_capable{false};
};
```

How a pair is obtained is deliberately the backend's business, behind a
type-erased function pointer:

* **PHC cross-timestamp** — a PTP hardware clock read through the
  `PTP_SYS_OFFSET_PRECISE` ioctl, whose driver captures both sides atomically;
* **register pair** — a latched D1-D3 register block read through UIO/VFIO or a
  vendor device, accepted only when its sequence and CRC prove the two reads saw
  the same edge;
* **manual pair** — legacy hardware without a latch, where the counter and
  `CLOCK_MONOTONIC_RAW` are read in software and the read window *becomes* the
  pair's latency and uncertainty.

Then two different estimators turn pairs into rows, and the split is not a
preference — it is the physics of the measurement:

* A device counter is read across PCIe, whose latency is **one-sided**: it can
  only ever add delay to the canonical side. So the estimate anchors the map at
  the sample with the smallest residual, and takes the scale from the two
  furthest-apart samples (minimizing the influence of any single delayed
  sample). The residual spread is the published **uncertainty**.
* The system offsets (`MONOTONIC − hub`, `TAI − hub`, `REALTIME − hub`) are
  different: slow drift plus symmetric read noise on every sample, with no
  "least delayed" sample to trust. Those go through a two-state Kalman filter
  (offset + drift) in integer fixed point, so two runs are bit-for-bit
  identical.

Lock state is the verdict over that measurement: `Locked` when the map is
current, `Holdover` when it is extrapolated from the last good fit, `FreeRun`
when the device is on its own counter, `Unsupported` when the hardware cannot
be related to the canonical scale at all. `FreeRun` and `Unsupported` are normal
states, not errors — a module without PTM is expected.

## 6. The published base

The table of rows lives in one fixed 5120-byte, pointer-free struct in shared
memory, written by one daemon and mapped read-only by every process. Reading it
is a `memcpy` under a seqlock: the writer bumps a generation word to odd, writes,
and returns it to even; a reader accepts a copy only if the word stayed even
across the copy. The heartbeat — the hub instant of the last successful publish
— sits on its own cache line so a consumer can test freshness with a single
load.

Two more numbers make "the same clock" well-posed. The **epoch** is a device's
lifecycle: when a hardware clock resets or is replaced, its counter restarts and
every cached map of it is garbage, so a consumer treats an epoch change as a
dead domain. The **boot token** is the same idea at machine scope — a 64-bit
fingerprint of the kernel's boot id — so a reader can tell "the daemon
restarted" from "the machine rebooted". This is the daemon's story; the full
account is in [`time-base.md`](time-base.md).

## 7. The client: where timers and scales actually meet

The application side of the relationship is `TimeBaseClient`, a read-only
attachment to the published block. It caches the rows it declared as required
and refreshes only when the generation moves.

```cpp
// include/nexigen/chrono/time_base_client.hpp — the hot-path conversions
[[nodiscard]] std::optional<std::int64_t>
canonical_from_native(std::uint16_t domain_id, std::uint64_t native) const noexcept;

[[nodiscard]] std::optional<std::int64_t>
utc_from_canonical(std::int64_t canonical_ns) const noexcept;

[[nodiscard]] std::optional<DomainInstant>
convert(DomainInstant from, std::uint16_t to_domain) const noexcept;
```

These are the moments where a timer's value changes coordinates. A value
recorded in a device counter becomes canonical nanoseconds; a canonical instant
becomes UTC; any domain instant becomes any other — always through the hub, and
always `std::nullopt` when a row is absent, the epoch differs, or the interval
is not covered. The client never invents a conversion it cannot vouch for.

The client also owns the failure policy, and it is deliberately fail-fast. On
each tick it evaluates three states: **Attached** when the heartbeat is fresh
and every required domain is present; **Holdover** while it is stale but inside
the grace window; **Lost** beyond it — and `Lost` means stop. A required domain
that disappears, a domain whose epoch changes, or a heartbeat older than the
holdover window ends in `Lost`, and the application stops with `time_base_lost`
rather than retrying on its own. A time source that cannot vouch for itself is
one the application refuses to use.

## 8. The wall clock is just another scale

Once the table of maps exists, the cleanest consequence falls out: **there is no
UTC in this system as a thing**. The wall clock is the `realtime` domain, and
"what time is it in UTC" is the reverse map of that one row. UTC is not a
field, not a clock, not a special case — it is a direction you can walk through
one row of the table.

This is why the producer never reads `CLOCK_REALTIME`. On the cold path, the
provider (or a plain `sample_utc_offset`) samples the signed
`realtime − monotonic_raw` offset at one instant; the consumer re-binds any
monotonic event to wall time with pure addition:

```cpp
// include/nexigen/chrono/utc_offset.hpp
[[nodiscard]] inline std::int64_t utc_from_mono_ns(std::uint64_t mono_ns,
                                                    std::int64_t offset_ns) noexcept {
    return static_cast<std::int64_t>(mono_ns) + offset_ns;
}
```

A `Snapshot` is the smallest possible such binding — 16 bytes, a stamp and the
offset sampled at that instant — so a stored monotonic event can be re-bound to
UTC after the fact. The hot-path form is `TimeBaseClock::utc_from_canonical`,
which walks the published realtime row and returns `std::nullopt` when the
calibration does not cover the instant. UTC is either derivable, or omitted —
never fabricated.

## 9. Watching a scale for health

A time scale is a thing you trust, and trust is observable. The lock state of
each row is one view; the aggregate is `TimeBaseStatus`:

| Status | Meaning |
|---|---|
| `NotReady` | initializing or calibrating; no map is trustworthy yet |
| `Ready` | every declared domain locked (or none declared) |
| `Degraded` | canonical scale usable, but a declared domain is absent, free-running or in holdover |
| `Lost` | canonical scale or a required domain unusable; maps must not be applied |

The base also has a **sync mode** — `standalone`, `ptp_synced`, or `holdover` —
which the daemon *derives* rather than trusts: in `ptp_synced` it re-checks each
interval whether TAI is actually disciplined and no step was detected, and it
only claims synced when the hardware agrees.

Finally, the wall clock gets its own supervisor. The `TimeSyncMonitor` classifies
every realtime/monotonic offset transition against a `TimeSyncPolicy` (defaults:
a step above 1 ms, a slew above 500 ppm, a rate window of at least 100 ms) into
`Ok`, `Stepped`, `GoingBackwards` or `RateExceeded`. The monitor never acts — it
reports, and an application or PHM decides whether to log, degrade or reset. An
RT system cares about this because a wall-clock step or an excessive slew is
exactly the kind of event that corrupts a deadline if anyone is still deriving
scheduling from the wall clock.

## 10. The traps, in one place

1. Raw monotonic is for intervals, ordering and *relative* deadlines — not for
   absolute scheduling; that is TAI's job.
2. `CLOCK_MONOTONIC` is slewed; the hub is `CLOCK_MONOTONIC_RAW` because it is
   the one clock the kernel never touches.
3. `StampSource` is single-producer and cache-line-owned — issue one per
   producer from a `Provider`, never share it.
4. Clock failures return the previous stamp or an error arm; never a silent
   zero, never a throw, never call `value()`.
5. The producer never reads `CLOCK_REALTIME`; UTC is a consumer-side map.
6. `utc_from_canonical` returns `std::nullopt` when the calibration does not
   cover the instant — treat the result as *absent*, not as epoch zero.
7. `sleep_until_tai` requires `CLOCK_TAI`; fail fast if the kernel lacks it.
8. An epoch change (device reset) or a boot-token change (reboot) invalidates
   every cached map.
9. `FreeRun` and `Unsupported` are normal states, not errors.
10. A `Lost` base is stop: the client does not retry or heal itself.

## 11. A worked loop

```cpp
// Producer: stamp every frame without a clock_gettime.
auto stamper = provider.acquire();
for (;;) {
    const Timestamp t = (*stamper)->sample();   // canonical ns, ~few ns
    emit_frame(t);
}

// Consumer: render wall time only when the calibration covers it.
const auto utc = TimeBaseClock::utc_from_canonical(
    static_cast<std::int64_t>(t.nanoseconds()));
if (utc) {
    render_utc(*utc);                            // real UTC
} else {
    render_mono_only(t);                         // omit, never fabricate
}

// Scheduler: an absolute, wall-clock-independent deadline.
const auto d = tai_deadline(next_tai_ns);
if (d) {
    sleep_until_tai(next_tai_ns);                // retries EINTR
}
```

## Where to go next

* [`time-base.md`](time-base.md) — the daemon's side: the block, the seqlock,
  the estimators, ownership and identity.
* `GLOSSARY.md` / `GLOSSARY_RUS.md`, "Time" section — the fixed vocabulary
  (canonical, time domain, domain class, lock state, uncertainty, holdover,
  heartbeat, boot token).
* `docs/adr/0006-time-base-publication-substrate.md`, `0007-estimation-regimes.md`,
  `0008-hardware-domain-access-seam.md` — the recorded decisions.
* `docs/firmware-time-base-register-map.md` — the D1-D3 hardware contract.
