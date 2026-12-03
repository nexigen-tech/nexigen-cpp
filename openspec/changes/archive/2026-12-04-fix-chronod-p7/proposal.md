# Proposal

## Why

Four remaining defects in the `nexigen::chrono` provider/sink layer: the console
sink duplicated the shared full-write loop, `Provider::prepare()` calibrated
every bank source up front (128 ms of serial sleep for sources never issued),
`StampSource` could overflow its fixed-point product if the clock kept failing
across re-anchors, and the worker used a slewed clock for its cadence. The first
three are fixed; the provider change shifts calibration from `prepare()` to
`acquire()`, which is a spec-level change.

## What Changes

- `ConsoleSink` delegates its full-write loop to `core::sink_io::write_all`.
- `Provider::prepare()` arms the gate; `Provider::acquire()` calibrates the
  issued source lazily (spec `chrono/provider` "Calibration gates issuance").
- `StampSource::reanchor()` disarms the fast path on a clock failure so the
  fixed-point product cannot overflow.
- `ChronoWorker::snapshot_loop` documents its deliberate use of `steady_clock`.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `chrono/provider`: the "Calibration gates issuance" requirement moves
  calibration from `prepare()` (all sources up front) to `acquire()` (one source
  on demand).

## Impact

- `include/nexigen/chrono/console_sink.hpp` — shared write loop.
- `include/nexigen/chrono/provider.hpp` — lazy calibration.
- `include/nexigen/chrono/stamp_source.hpp` — re-anchor disarm guard.
- `include/nexigen/chrono/worker.hpp` — cadence-clock comment.

Performance and allocation: `prepare()` drops `MaxSources` x 2 ms of serial
sleep; `acquire()` now sleeps 2 ms per issued source (cold path). The console
sink write path stays allocation-free; no new allocation anywhere.
