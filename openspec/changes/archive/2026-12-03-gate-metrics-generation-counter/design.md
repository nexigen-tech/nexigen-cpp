# Design

## Context

See `proposal.md` — Why. The relevant current state:

- `metrics-change-detection-publishing` added a per-unit monotonic generation counter so `snapshot_locked` can omit unchanged records when `publish_unchanged == false`. The counter is maintained on the recording hot path: `ShardedScalar::add/sub/assign` bump `shard.generation.fetch_add(1, relaxed)`, `SeqLockBank::record` bumps `generation.fetch_add(1, relaxed)`, and each single-threaded cell bumps a plain `++generation`.
- `MetricProviderConfig::publish_unchanged` defaults to `true`, so the counter is read only when a provider opts into change-detection; in the default configuration it is pure overhead. Measured regression on the scalar paths is ~2–3 ns, and the Release latency gates were raised to absorb it.
- The provider already copies its config at construction (`config_`); `publish_unchanged` is immutable afterwards.

Constraints (from `openspec/config.yaml`): no allocation or locks on the hot path, explicit `std::memory_order`, wait-free recording. A shared read of an atomic flag plus a predictable branch is acceptable; it must not add a lock or cross-core RMW contention.

## Goals / Non-Goals

**Goals:**

- The default (`publish_unchanged == true`) recording path no longer performs the generation RMW.
- The opt-in (`publish_unchanged == false`) path is unchanged.

**Non-Goals:**

- No change to which records a batch contains (behavior-preserving).
- No per-instrument flag plumbing (the global sticky flag is the chosen trade-off; see D2).
- No change to the boundary table, occupied-slot list, or seqlock/facade refactor.

## Decisions

### D1. Module-level sticky flag `detail::change_detection_active`

Add `include/nexigen/metrics/detail/change_detection.hpp` with:

```cpp
inline std::atomic<bool> change_detection_active{false};
```

`MetricProvider`'s owning constructor sets it once, sticky:

```cpp
if (!config_.publish_unchanged) {
    detail::change_detection_active.store(true, std::memory_order_relaxed);
}
```

The flag is never cleared. It is monotonic-OR across providers: a process that ever enables detection keeps the flag on, so a detecting provider's instruments always bump; a non-detecting provider's instruments bump only when some other provider enabled detection, which is harmless because that provider never reads the generation.

**Why sticky and never reset:** resetting it would require reference-counting providers, and a race where a detecting provider's instruments stop bumping (and thus silently stop detecting) is far worse than the harmless waste of a non-detecting provider's instruments bumping a counter nobody reads.

### D2. Gate the bump inside the storage primitives

The branch lives in the shared primitives, not the calling instrument, so ST and MT are symmetric and the change touches one place per primitive:

- `ShardedScalar::add/sub/assign`: after the value update, `if (detail::change_detection_active.load(relaxed)) shard.generation.fetch_add(1, relaxed)`.
- `SeqLockBank::record`: after the `seq` publish, `if (detail::change_detection_active.load(relaxed)) generation.fetch_add(1, relaxed)`.
- Single-threaded cells (`CounterCell`, `GaugeStorage<ST>`, `StateCell`, and the statistics/histogram single-threaded generation members): `++generation` becomes `if (detail::change_detection_active.load(relaxed)) ++generation`.

The flag load is a shared-cache-line read and is independent of the value update, so the CPU can resolve the (predictable, not-taken) branch without stalling the value path. The residual default-path cost is ~1 ns (the load + branch) instead of ~2–3 ns (the RMW).

**Why a global flag and not a per-instrument flag:** threading `publish_unchanged` through the provider → meter → instrument constructor → storage touches six instruments and two shared primitives for no behavioral gain in the common single-provider deployment; the sticky flag is ~10 lines and correct under OR semantics (see D1).

**Alternative (per-kind value-as-generation for monotonic kinds):** zero cost for counters/histograms, but reintroduces per-kind special-casing and is fragile around `ResetOnRead` and gauge add-then-sub. Rejected.

### D3. Restore the latency gates

Revert `st_inc <= 2.0`, `mt_inc <= 6.0`, `gauge_set <= 8.0`, `gauge_add <= 6.0` in `tests/metrics/latency_test.cpp` (the raised values were only needed to absorb the unconditional generation cost) and re-verify in Release.

## Risks / Trade-offs

- **[Sticky waste]** once any provider enables detection, all later non-detecting providers' instruments bump a counter nobody reads. → Mitigation: harmless (a relaxed RMW to an owned cache line), and the single-provider case — the normal one — sees zero waste.
- **[Branch cost]** the flag load + branch still costs ~1 ns on the default path. → Mitigation: measured and bounded; the value update is independent of the branch, so it is not on the critical path.
- **[Flag visibility]** the flag is a global mutable that storage primitives read. → Mitigation: it is write-once (sticky) and read-relaxed; the transition false→true is a relaxed store that the recording path may observe one record late, which is irrelevant because a non-detecting provider never reads the generation and a detecting provider sets the flag before any instrument is created.
- **[Latency gate flakiness]** restoring tight gates risks flakiness. → Mitigation: re-measure in Release and confirm the restored medians sit comfortably under the old gates; if the machine is slower than assumed, keep a small margin rather than reverting blindly.

## Migration Plan

1. Add `detail/change_detection.hpp`; set the flag in `MetricProvider`'s constructor; build.
2. Gate the bump in `ShardedScalar`, `SeqLockBank`, and the single-threaded cells; build + run the metrics tests (behavior must be unchanged).
3. Restore the latency gates and re-measure in Release.
4. Full matrix: Debug/Release/ASan/TSan, `nexigen_complexity_gate`, `graphify update .`, `openspec validate`.

Rollback: revert the branch to the unconditional bump; behavior is identical either way, so the change is trivially reversible.
