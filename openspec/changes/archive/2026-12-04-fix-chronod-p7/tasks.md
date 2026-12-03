# Tasks

## 1. Console sink write loop

- [x] 1.1 Replace the local `write_all` in `ConsoleSink` with
  `core::sink_io::write_all`.
  Verify: `sinks` and `sink_edges` suites pass.

## 2. Lazy provider calibration

- [x] 2.1 Make `prepare()` arm the gate and `acquire()` calibrate the source.
  Verify: `provider` suite passes (1082 checks).

## 3. Re-anchor guard

- [x] 3.1 Disarm the fast path on a failed re-anchor in `StampSource::reanchor`.
  Verify: `stamp` suite passes.

## 4. Worker cadence comment

- [x] 4.1 Document the `steady_clock` choice in `snapshot_loop`.
  Verify: `chrono_worker_thread_settings` suite passes.

## 5. Verification

- [x] 5.1 Compile and pass `nexigen_chrono_tests` (1524 checks) and
  `nexigen_chrono_time_base_tests` (779 checks) under Debug with ASan+UBSan.
- [x] 5.2 Same targets under Release and ThreadSanitizer: 0 failures, 0 TSan warnings.
- [x] 5.3 Pass `ctest -R nexigen_chronod` (help + smoke).

## Workflow follow-up

- Archive the change to apply the `chrono/provider` spec delta.
