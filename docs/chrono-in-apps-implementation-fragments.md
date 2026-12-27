# Using nexigen::chrono from an application

Assignment: document the application-facing surface of `nexigen::chrono` — how a program that runs on the platform gets the time, stamps records, and resolves UTC — for a reader with no prior nexigen knowledge. Not the daemon internals (that is `docs/time-base.md`).

---

Leading word — **two modes: own the clock, or attach to it.** An application gets its time one of two ways. *Standalone*: it owns a `Provider<>` that issues calibrated stampers, and resolves UTC by sampling the wall-clock offset itself. *Attached*: it maps the daemon's published time base and reads every clock — including UTC — out of a shared-memory table. The split is the first thing to know about using the library, because every "which API do I call" answer depends on it.

---

Leading word — **the hot path gets a stamp, not a clock read.** The one rule that overrides everything else: on a recording path (a log record, a metric, a trace span) the only permitted time source is `StampSource::sample()`. No `clock_gettime`, no `CLOCK_REALTIME`, no UTC conversion, no syscall, no allocation. The reason is a number: a fresh `clock_gettime` costs ~20–25 ns, which is the entire budget of one record enqueue.

---

`Timestamp` is a **value, not a clock read**. It is an 8-byte, trivially copyable wrapper around monotonic-raw nanoseconds. `Timestamp::now()` reads the clock once through the vDSO — cheap, but not free, so it belongs on the cold path (startup, control plane, consumer side). Its backward subtraction saturates at zero, so a reversed `earlier - later` is a loud bug, not a silent 584-year wraparound.

---

`StampSource` is a **calibrated model of the clock, not a read of it.** `sample()` computes `ns = mono_anchor_ns + ((ticks - tsc_anchor) * scale >> 20)` from `__rdtsc()` — a prediction from a cached anchor pair, not a kernel round-trip. The consequence that keeps biting: a sample and a fresh clock read taken at the same instant differ, and under drift they differ by microseconds. Monotonicity is per-source, not global: two producers can disagree on "now".

---

A `StampSource` is **single-producer by contract**. One thread owns it and writes every field, which is what lets `sample()` skip atomics entirely; the object is `alignas(64)` so it never shares a cache line with a neighbour. It re-anchors every 2^42 ticks (~24 minutes at 3 GHz) to keep the 64-bit `delta × scale` product from overflowing. On non-x86, or before calibration, every sample just pays one `Timestamp::now()` — correctness first.

---

The `Provider` is a **threadless authority over a fixed bank of stampers**. You don't construct a `StampSource` yourself; the provider owns a compile-time-sized array of them (`MaxSources`, default 64), `prepare()` calibrates the whole bank, and `acquire()` hands out the next pre-calibrated stamper. Overdraft is a returned `ResourceExhausted`, never a silent reallocation — steady state never grows.

---

Acquired stampers are **owned by the provider, and their addresses are load-bearing**. The pointer you get from `acquire()` is valid only for the provider's lifetime, and the provider is neither copyable nor movable precisely so that issued stamper addresses stay stable. The issuer and the issuer's bank are one fixed thing; producers only ever borrow from it.

---

The `Provider` is threadless; the **thread is an optional wrapper** called `ChronoWorker`. A zero `collect_interval` starts no thread and leaves explicit `snapshot_now()` calls as the only trigger. The worker loop is cold: it never touches a producer stamper, it just triggers one snapshot per period and delivers it. Its loop is fixed-rate and skips a missed deadline rather than chasing it, so a stalled sink cannot build a backlog.

---

`ValidatedProviderConfig::kind()` names the mode: **`daemon` or `manual`**. Daemon means "wrap me in a `ChronoWorker` and deliver snapshots on a timer"; manual means "I call `snapshot_now()` myself." It is the same provider either way — the thread is the only thing that changes.

---

The deliverable is a **16-byte `Snapshot`**: `{ stamp, realtime_offset_ns }`. The stamp orders the series in the monotonic-raw domain; the signed offset re-binds any event stamp to wall time as `stamp + offset`. Copying it copies no ownership, so it can cross threads by value. A consumer never reads the wall clock itself — it adds the offset it was given.

---

UTC is a **cold-path concern, two ways**. Standalone: `sample_utc_offset()` reads `CLOCK_REALTIME − CLOCK_MONOTONIC_RAW` (two reads, one instant) and `utc_from_mono_ns(mono, offset)` is a pure addition any thread can run. Attached: `TimeBaseClock::utc_from_canonical()` reverse-maps the published realtime row. Either way, the producer path never reads `CLOCK_REALTIME`; the offset is captured cold and applied on the consumer side.

---

`sample_utc_offset` is a **fallback, not the default**. The rule (ADR 0001): raw offset sampling is for contexts with no published time base — offline tools, standalone daemons that don't attach, tests. A runtime that *has* a time base resolves UTC through it, and the offset's precision is bounded by its own two-read latency, so it is the worse tool when the base is available.

---

`TimeBaseClock` is the **process-wide UTC source when attached**. `attach()` maps the published block once (cold); after that `utc_from_canonical()` is hot-path safe — one acquire load of the binding, one relaxed generation load, and a 4224-byte copy only when the generation moved. When the base is unbound, uncalibrated, or the instant lies beyond its horizon, it returns nothing: UTC is **omitted, never fabricated**.

---

`TimeBaseClient` is the **health gate, not just a clock**. It attaches with a list of required domains and two windows — `stale_after` (when the heartbeat stops being fresh) and `holdover` (when it becomes lost) — and `on_tick(now)` returns `Attached`, `Holdover`, or `Lost`. `Lost` means stop: the client does not retry, reconnect, or heal itself, because a time source that cannot vouch for itself is one the application refuses to use.

---

The client's conversions are **hot-path arithmetic over cached rows**. `canonical_from_native()`, `utc_from_canonical()`, and `convert()` are pure integer math on the rows the client cached at attach; `refresh()` is one generation load in the common case. The expensive part — mapping the shared memory — happens once, at startup.

---

The application does not wire this by hand: **`TelemetryCore` does it**. It attaches the `TimeBaseClient` (required domains from settings) and `TimeBaseClock` at bootstrap, ticks the client on its own cadence, and on `Lost` stops the process with the exit code `time_base_lost` (75). A restart that preserves every required epoch is transparent; a lost domain or an epoch change is a hard stop.

---

Why the wall clock is the wrong tool in the first place: **it is corrected.** `CLOCK_REALTIME` steps (NTP, operator, leap second); `CLOCK_MONOTONIC` slews (its frequency is nudged to converge on the wall clock); only `CLOCK_MONOTONIC_RAW` is never touched. A measured scale goes stale the moment the slew changes, so every timestamp the platform stores is monotonic-raw, and wall time is derived later. This is the one fact that explains the whole library's shape.

---

A systems programmer can map the whole surface to **three clocks**: the wall clock (`CLOCK_REALTIME`), the counting clock (`CLOCK_MONOTONIC_RAW`, the hub), and a fast counter (`__rdtsc`, or a PTP hardware clock). The library is a set of answers to "how do I get from the counter I have to the time I need," and each answer is either a cheap local calibration (stamp) or a shared published map (the time base).

---

The **render path is split too**. On the hot path, "rendering" a timestamp is integer-only — one multiply and shift, or one addition. The cold path is where the heavy rendering lives: every type renders itself four ways (member `to_string`, free `to_string`, ADL `to_json`/`from_json`, and a `std::formatter`), always allocating, always diagnostic. The split is the point: a type can afford a rich diagnostic precisely because it is never asked for one on the hot path.

---

`ChronoWorker`'s destruction is the **only path that drains**: it stops and joins the thread, delivers one final snapshot, and flushes the sink. The worker object is the last member of its class for the same reason — it must join before the provider it borrows is gone. Shutdown is a fixed order, not an afterthought.
