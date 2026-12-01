# Proposal

## Why

The logging throughput work is functionally complete, but its measurement
surface still has gaps:

- the file benchmark uses a hard-coded `/tmp/opencode` path and a 250k
  records/s floor with ~17x headroom, so a large regression can pass;
- there is no console or iceoryx2 end-to-end throughput number;
- the 64-record worker batch is untested against larger batches;
- `FileSink` lacks a compile-time guard that the JSON scratch always fits the
  batch buffer.

This change is **measurement and test hygiene only**. It does not change any
durable logging behavior.

## What Changes

- Add `static_assert(json_scratch_capacity <= batch_capacity)` to `FileSink`.
- Move the file throughput fixture to `unique_path`, clean stale output before
  and after, and raise the strict Release floor to a measured-significant value.
- Add a console end-to-end benchmark writing to `/dev/null`, with a conservative
  strict floor.
- Add a COM-gated iceoryx2 publish benchmark; print records/s without a hard
  transport floor.
- Keep the worker batch at 64 unless the new measurements justify a change; no
  speculative batching change.
- Update the throughput section of `docs/articles/logging.md` with the new
  commands, outputs and floor rationale.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None — `.openspec.yaml` sets `skip_specs: true`. The change only alters tests,
benchmark fixtures, a compile-time assertion, and documentation; no requirement
behavior changes.

## Impact

- **Code:** `include/nexigen/logging/detail/file_sink.hpp` (compile-time assert),
  `tests/logging/throughput_test.cpp`,
  `tests/logging/iceoryx2_logger_test.cpp`, and the logging article.
- **Performance:** no production hot-path change. `static_assert` is compiled
  away; benchmarks only run under the test targets. The shutdown double `fsync`
  is explicitly out of scope.
- **Memory/allocation:** none; the console benchmark redirects fd 1 to
  `/dev/null` and the ice benchmark uses the existing fixed `LogFrame` storage.
- **APIs:** none.
- **Dependencies:** none.
- **Test time:** two additional measured windows; the strict floor remains
  Release/RelWithDebInfo-only and sanitizer builds stay print-only.

## Non-Goals

- Changing the worker batch from 64 without measured evidence.
- Removing the double `fsync` in `FileSink::stop()`.
- Adding a new benchmark framework or changing sink formats.
- Changing the file/console/ice data paths, settings, flush or drop accounting.
