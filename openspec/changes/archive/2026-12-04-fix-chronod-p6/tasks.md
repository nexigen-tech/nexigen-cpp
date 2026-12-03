# Tasks

## 1. Single-writer UTC offset

- [x] 1.1 Remove `set_utc_calibration` and the daemon's `sample_utc_offset` call;
  derive `utc_offset_ns` from the Realtime row in `publish()`/`mark_lost()`.
  Verify: `time_base_publisher`, `time_base_step_detection` pass; smoke passes.

## 2. Same-domain convert validity

- [x] 2.1 Check `contains_native` in the `from == to` branch of `convert`.
  Verify: `time_base_client` passes (58 checks).

## 3. Testable adjtimex flags

- [x] 3.1 Extract `adjtimex_verdict` (pure) and apply it in `apply_adjtimex_flags`.
  Verify: `adjtimex_verdict` suite passes (10 checks).

## 4. Complete seqlock copy

- [x] 4.1 Copy the block body via `memcpy` in `TimeBaseWriter::publish`, silenced
  for TSan with `__tsan_ignore_thread_begin/end`.
  Verify: `time_base_seqlock`, `time_base_layout` pass; TSan reports 0 warnings.

## 5. Verification

- [x] 5.1 Compile and pass `nexigen_chrono_time_base_tests` and `nexigen-chronod`
  under Debug with ASan+UBSan (`build-asan-com`): 779 checks, 0 failed.
- [x] 5.2 Compile and pass the same targets under Release (`build-verify-lto`)
  and ThreadSanitizer (`build-verify-tsan`): 779 checks, 0 failed, 0 TSan warnings.
- [x] 5.3 Pass `ctest -R nexigen_chronod` (help + smoke) under ASan.

## Workflow follow-up

- Archive the change after the project's review requirements are met.
