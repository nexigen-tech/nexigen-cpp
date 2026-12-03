# One clock to rule them: time-base implementation notes

Assignment: mine the chrono component (`tools/nexigen-chronod` + `include/nexigen/chrono` + `src/chrono`) for the non-obvious implementation details, the render/materialization optimizations, and the state handling.

---

Leading word — **UTC is a domain row, not a special case.** `TimeBaseClock::utc_from_canonical` never touches a "UTC" field. It finds the realtime row, checks it has a reverse map and is not `Unsupported`, and reverse-maps canonical nanoseconds into native units — and the realtime domain's native units *are* UTC. UTC is literally the reverse map of one row in a table of maps. There is no `utc` anywhere in the hot path; there is just "realtime, reversed".

---

Leading word — **a stamp is a calibrated model of the clock, not a read of it.** `StampSource::sample()` computes `ns = mono_anchor_ns + ((ticks - tsc_anchor) * scale >> 20)`. It does not ask the kernel what time it is; it predicts it from a cached anchor pair and the cycle counter. The consequence that keeps biting: a sample and a fresh `clock_gettime` taken at the same instant differ, and under drift they differ by microseconds. Monotonicity is per-source, not global.

---

The seqlock read is three `memcpy`s that deliberately **copy around the two atomic words**. The block has `generation` at offset 24 and `heartbeat_ns` at offset 64. The reader memcpys `[0,24)`, writes `out.generation` by hand, memcpys `[32,64)`, writes `out.heartbeat_ns` by hand, then memcpys `[reserved1, end)`. A plain access can never touch an atomic field, and vice versa — that split is the whole trick, and it is why the offsets are `static_assert`ed as wire constants.

---

The heartbeat is a **separate relaxed atomic on its own cache line** so a consumer can test freshness with one load without ever copying the table. `generation` (the seqlock word) and `heartbeat_ns` are the only two atomic words in a struct that is otherwise copied as raw bytes. Freshness and consistency are two different reads with two different costs.

---

A crashed writer leaves `generation` odd **forever** — the kernel never "unpublishes" a half-written block. So the reader does not spin: it retries a bounded 64 times and reports failure, and the segment layer / stale-heartbeat rule treats that as a lost base. A seqlock's worst case is not contention, it's a dead writer mid-word; the answer is a budget, not patience.

---

ThreadSanitizer cannot model a seqlock's mixed atomic/plain access, so the code annotates it by hand: `__tsan_acquire`/`__tsan_release` on the block address, and `no_sanitize_thread` on `publish`/`read`. The acquire fence in the reader is wrapped in `#if !defined(__SANITIZE_THREAD__)` with the comment "ThreadSanitizer does not model standalone fences." This is the kind of thing that looks like a bug and is in fact load-bearing.

---

`flock` is the ownership token, and **the kernel is the crash-cleanup**. `create()` takes `LOCK_EX | LOCK_NB`; `EWOULDBLOCK` maps to `Conflict` (a live daemon), and a leftover segment from a dead daemon succeeds by takeover because the kernel already dropped the lock. No pid file, no stale-pid-file failure mode, no cleanup protocol. Ownership is decided by who holds a lock that death itself releases.

---

`initialize_block` clears `magic` first, restores it last, and sets `generation = 2` (even, non-zero). Two things ride on that: a reader that copies during init sees `magic == 0` and rejects the copy instead of accepting a half-written table; and a reader that cached the previous incarnation (whose generation was 0 at first creation) sees a non-zero change and refreshes. Magic-clear-first is the "no torn init" trick; generation=2 is the "force a refresh" trick.

---

The block is **pointer-free by construction**. Each row carries `char name[16]`, NUL-terminated, instead of a `std::string`; there is no pointer anywhere in the 5120 bytes. That is what makes it a wire object: it can be `mmap`ed into a hundred processes and read as raw bytes, because nothing in it points at anything. The whole shared-memory contract is conditional on "no pointers, no std::string, fixed offsets".

---

Every field layout decision is a `static_assert` that looks like documentation: `offsetof(TimeBaseBlock, generation) == 24`, `heartbeat_ns == 64`, `rows == 128`, `last_snapshot == 4224`, `sizeof == 5120`, `alignof == 64`. The comment says what they are: "wire constants." A layout change is not a refactor, it is a version bump — the compiler enforces that you treat it as one.

---

The forward and reverse maps are Q32 fixed-point through a 128-bit intermediate: `hub = c_anchor + ((native - n_anchor) * scale_fwd_q32 >> 32)`. The 64×64 product is done in `int128` (`mul_shift_i64`) so it can't overflow before the shift, and both ends clamp/saturate to the int64/uint64 range. The reciprocal scale is `divide_u128_u64(2^64, scale)` — integer division of a 128-bit numerator, because `1/scale` in Q32 needs more than 64 bits of headroom.

---

Three different fixed-point scales live in one component, each chosen for its range: Q20 for the TSC stamp (`ns-per-tick << 20`, re-anchored before it overflows), Q32 for the domain maps (full nanosecond precision at hardware-counter rates), and Q12 for the Kalman covariance (sub-nanosecond squared). "Just use a double" would collapse them all into one range and lose the reproducibility guarantee.

---

**Min-residual anchor: latency only ever adds.** PCIe/device read latency is one-sided — it can only add delay to the canonical side of a correlation pair, never subtract. So the sample whose canonical instant is *smallest* relative to its counter value is the one least polluted by delay, and the estimator anchors the map there. The residual spread (max − min) becomes the row's uncertainty. This is why a device row is not a regression line: the anchor is one chosen sample, not a best-fit midpoint.

---

The scale comes from the **window endpoints**, not from any regression: `(max_native_canonical − min_native_canonical) / (max_native − min_native)`, with the dividend scaled by 2^32 before dividing. Using the two furthest-apart samples maximizes the native span and minimizes the influence of any single delayed sample. The estimator is deliberately two summary points plus one chosen anchor, and it fits in a 64-entry ring.

---

The fit has two degenerate rejections worth knowing: `canonical_span <= 0` ("the clock did not advance") and `scale_fwd_q32 == 0` ("a counter slower than one tick per megananosecond"). The second is a real hardware case — a counter so slow that its forward scale rounds to zero in Q32 — and the answer is to refuse the map rather than publish a divide-by-zero in disguise.

---

Two filters for two noise shapes. Device rows get the endpoint/min-residual fit (one-sided latency). System offsets (`MONOTONIC − hub`, `TAI − hub`, `REALTIME − hub`) get a two-state `Kalman2` (offset + drift) because they are slow drift plus symmetric read noise. A Kalman would be wrong for the devices (it assumes symmetric noise); an endpoint fit would be wrong for the offsets (it amplifies the latest read). The surprise is that there are two, and the reason is the latency, not the preference.

---

The Kalman is **integer Q12 fixed point, bit-for-bit reproducible, no soft-float**. State is `(offset, drift)` with a 2×2 covariance in Q12 sub-nanosecond². This matters less for speed than for determinism: two runs produce identical rows, which is what makes the history stream comparable across restarts. The REALTIME filter's variance also *widens* the published `utc_unc_ns` — the UTC uncertainty is not configured, it is fed from the filter.

---

The publisher is a **fold over staged state with no allocation anywhere**. One `publish()` is: sample host domains → sample system domains → apply time-sync verdict → feed the three Kalman filters → apply adjtimex flags → append device rows → derive sync mode → drop unpublishable rows → append history changes → write the block under the seqlock. Every stage mutates a `TimeBaseBlock` on the stack; nothing calls `new`, nothing formats.

---

History records **change, not state**, and "change" is a threshold. Host rows re-anchor every interval but still represent the same affine map, so `row_changed` only flags a scale move over 1 ppm, or a lock/epoch/class change; device rows additionally flag an anchor drift beyond the published uncertainty. The entire history stream exists so offline analysis can resolve a stored monotonic instant to UTC — and it stays small because "the same map, re-anchored" is not news.

---

A domain that disappears is written out as an `Unsupported` **tombstone**, never silently dropped. The publisher appends a history entry whose lock state is `Unsupported` and whose validity is a zero-width interval (`valid_to = valid_from = now_ns`). A reader must be able to see the moment a domain stopped being valid; "it vanished" is itself an event with a timestamp.

---

The **gap entry**: if more than three publish periods have elapsed since the last publication, the daemon appends a `gap` history entry rather than let offline analysis bridge the hole. The daemon admits "I was not running," with the generation it would have had, so a reader does not invent continuity that never existed.

---

Sync mode: `Standalone` and `Holdover` are published **verbatim from config**, but `PtpSynced` is *derived every interval*. The derivation: while TAI is disciplined and no step was detected → `PtpSynced`; once it was synced and then loses TAI → `Holdover` for `holdover_window`; then → `Standalone`. A `was_synced_` latch remembers that it was ever synced, so the holdover countdown only ever starts from a real sync, never from "never synced."

---

The time-sync verdict **edits the realtime row in place**. `apply_time_sync_verdict` feeds the realtime row's anchor into `TimeSyncMonitor` and maps the classification back: `Stepped`/`GoingBackwards` → set `StepDetected` flag + force the realtime row to `Holdover`; `RateExceeded` → set `SlewActive`; `Ok` → the row is at best `Holdover`, never auto-restored to `Locked`. The monitor is conservative and passive — it classifies, the publisher does the demoting.

---

Holdover is "reuse the last map, but say so." If no fresh pair arrives for a device that was previously published, `append_device_rows` keeps the last row, sets `lock = Holdover`, and extends validity to `now + interval`. The row is stale-but-honest: the map may still be good, and the lock state is the apology for "no new evidence."

---

The client is **fail-fast, not self-healing**. `TimeBaseClient` has exactly three states — `Attached`, `Holdover`, `Lost`. A daemon restart that preserves every required epoch is transparent; but a lost required domain, an epoch change, or a heartbeat older than the holdover window ends in `Lost`, and the application stops with `time_base_lost` and does not retry on its own. The philosophy: a time source must not be coaxed back from a state it cannot vouch for.

---

Epoch is the answer to **"when is a counter the same counter?"** Each domain row carries an `epoch` (device lifecycle). The client captures the epoch of each required domain at attach and treats an epoch change as `Lost` — the device was reset or replaced, its counter restarted, and any cached map is now garbage even though the domain id is identical. A counter value is only meaningful relative to "which life of the counter."

---

The thread-local cache's **epoch guard** is a pointer-lifetime trick. `attach`/`detach` bump a global `g_binding_epoch`; each thread's cache stores `(state pointer, epoch, generation, valid)`. On detach the epoch bump makes every thread drop its dangling pointer *before* the state is destroyed, so no thread-local cache can hold a freed binding across a re-attach. The cache is per-thread so concurrent writer threads never share mutable state — and it never allocates.

---

`StampSource` is `alignas(64)` and `sizeof <= 64` (static_asserted): **one producer, one cache line**. Every field is written by the owning thread only — the single-producer contract is what lets `sample()` skip atomics entirely. Re-anchor happens every 2^42 ticks (~24 min at 3 GHz) to keep the 64-bit `delta × scale` product far from overflow; it is two clock reads amortized to zero. On non-x86, or before calibration, every sample just pays one `Timestamp::now()` — correctness first.

---

`Timestamp`'s backwards subtraction **saturates at zero** instead of wrapping (~584 years). `operator-(earlier)` returns 0 when `earlier > *this`, with the comment that a reversed subtraction "stays a detectable bug" rather than silently producing a huge number. The type is 8 bytes and trivially copyable (static_asserted), because it is a wire and ring-buffer value, not an object.

---

The 1 Hz **service snapshot** is recomputed once a second and otherwise re-published verbatim. `fill_snapshot` only rebuilds `last_snapshot` when ≥1 s has passed since the last build; in between it copies the previous snapshot into the block. It exists so a consumer can get "current stamp + wall-clock offset in one read" — a single coherent (generation, monotonic, TAI, UTC) tuple that was all sampled at the same instant, rather than four fields stitched from four different publications.

---

Serialization is **everywhere no-throw**. `from_json` guards with `j.is_object()`, reads strings through `j.get_ptr<const json::string_t*>()`, and reads numbers through `core::detail::read_*` helpers; it never calls an accessor that throws, because the build is `-fno-exceptions` with `JSON_NOEXCEPTION=1`. The cost is visible: every parse is a sequence of "if the shape is wrong, leave the field alone" checks.

---

Every type renders itself, four times. The project mandate: a member `to_string()`, a free `to_string`, ADL `to_json`/`from_json`, and a `std::formatter` specialization. For `Timestamp` the formatter formats the raw nanosecond count as an integer; for `DomainCoefficient` the row renders its maps; for `StampSource` the diagnostic dumps the calibration pair "for post-mortem debugging of a mis-calibrated clock." Diagnostics are always cold-path and always allocate; that split is the point — a type can render itself richly precisely because it is never asked to on the hot path.
