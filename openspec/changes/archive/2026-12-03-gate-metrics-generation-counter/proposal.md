# Proposal

## Why

The change-detection generation counter introduced in `metrics-change-detection-publishing` is bumped unconditionally on the recording hot path (`ShardedScalar::add/sub/assign`, `SeqLockBank::record`, and every single-threaded cell), even though it is read only when `publish_unchanged == false`. In the default configuration (detection off) the counter is therefore pure overhead — measured at ~2–3 ns on the scalar paths (`st_inc` ~2.4 ns, `mt_inc`/`gauge_add` ~8.8 ns, `gauge_set` ~11.2 ns), which is why the Release latency gates had to be raised. This change makes the counter's maintenance conditional so the default path stops paying for a feature it does not use.

## What Changes

- Add a module-level `detail::change_detection_active` flag (a sticky `std::atomic<bool>`), set once by a provider whose `publish_unchanged` is `false`.
- Gate the generation bump in `ShardedScalar`, `SeqLockBank`, and every single-threaded cell behind that flag, so the default hot path is one predictable branch + a shared read instead of an unconditional relaxed RMW.
- Restore the Release latency gates to their pre-change values (`st_inc` 2.0, `mt_inc` 6.0, `gauge_set` 8.0, `gauge_add` 6.0 ns) and re-verify.

No observable behavior changes: which records a batch contains is identical in every configuration (a provider that does not read the generation never observes whether it was bumped).

## Capabilities

### New Capabilities

None — behavior-preserving performance optimization.

### Modified Capabilities

None — see `skip_specs: true` in `.openspec.yaml`.

## Impact

- **Code**: new `include/nexigen/metrics/detail/change_detection.hpp`, `src/metrics/provider.cpp` (set the flag), `include/nexigen/metrics/detail/sharded_scalar.hpp`, `seq_lock_bank.hpp`, and the six instrument headers (single-threaded cells).
- **Performance / latency**: default recording path drops from an unconditional relaxed RMW to one predictable branch + shared read (~1 ns), recovering most of the ~2–3 ns regression; the opt-in detection path is unchanged.
- **Memory**: none.
- **Tests**: all existing suites must pass unchanged; the Release latency gates are restored to their prior values.
