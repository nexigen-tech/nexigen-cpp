# Tasks

## 1. Cadence loop and signal handling

- [x] 1.1 In `run_loop`, reset the deadline from now after an overrun (skip, not
  chase) and extract an `add_interval` helper.
  Verify: `nexigen-chronod` builds; the live smoke test still publishes on cadence.
- [x] 1.2 Make `g_stop` `volatile std::sig_atomic_t` and re-check it in the
  `clock_nanosleep` `EINTR` retry.
  Verify: `ctest -R nexigen_chronod` passes (SIGTERM path).

## 2. Segment lifecycle and device ids

- [x] 2.1 `shm_unlink` the segment on `ftruncate`/`mmap` failure in
  `TimeBaseSegment::create`.
  Verify: `time_base_segment` suite passes.
- [x] 2.2 Advance the device id per declared domain in `bind_declared_devices`.
  Verify: `nexigen-chronod` builds; `device_domain_id(index)` stays consistent.

## 3. Startup ordering

- [x] 3.1 Move `apply_runtime` after segment/publisher/device construction so
  all heap allocation precedes `mlockall(MCL_FUTURE)`.
  Verify: `nexigen-chronod` builds; smoke test passes.

## 4. Verification

- [x] 4.1 Compile and pass `nexigen_chrono_time_base_tests` and `nexigen-chronod`
  under Debug with ASan+UBSan (`build-asan-com`): 757 checks, 0 failed.
- [x] 4.2 Compile and pass the same targets under Release (`build-verify-lto`)
  and ThreadSanitizer (`build-verify-tsan`): 757 checks, 0 failed, 0 TSan warnings.
- [x] 4.3 Pass `ctest -R nexigen_chronod` (help + smoke) under ASan.

## Workflow follow-up

- Archive the change after the project's review requirements are met.
