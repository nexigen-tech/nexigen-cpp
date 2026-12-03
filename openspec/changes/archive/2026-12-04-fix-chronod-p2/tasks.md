# Tasks

## 1. Remove the dead provider

- [x] 1.1 In `nexigen-chronod` `main.cpp`, drop `NullSink`/`Provider<>` and call
  `chrono::sample_utc_offset` directly; drop the `null_sink.hpp`/`provider.hpp`
  includes.
  Verify: `nexigen-chronod` builds; `ctest -R nexigen_chronod` passes.

## 2. Deduplicate boot identity

- [x] 2.1 Replace local `read_boot_uuid()` + `boot_token_from_uuid()` with
  `chrono::read_boot_identity()` and drop the `fstream` include.
  Verify: `nexigen-chronod` builds; the smoke test still emits a valid `boot_uuid`.

## 3. Remove the dead fit_window field

- [x] 3.1 Remove `TimeBaseDaemonConfig::fit_window` and its
  parse/validate/serialize/to_string surface.
  Verify: `nexigen_chrono_time_base_tests` builds; `time_base_daemon_config` suite
  passes.
- [x] 3.2 Drop the `fit_window` assertions and `fit_window_ns` JSON from
  `test_time_base_daemon_config`.
  Verify: `time_base_daemon_config` suite passes (one fewer check).

## 4. Verification

- [x] 4.1 Compile and pass `nexigen_chrono_time_base_tests` and `nexigen-chronod`
  under Debug with ASan+UBSan (`build-asan-com`): 757 checks, 0 failed.
- [x] 4.2 Compile and pass the same targets under Release (`build-verify-lto`)
  and ThreadSanitizer (`build-verify-tsan`): 757 checks, 0 failed, 0 TSan warnings.
- [x] 4.3 Pass `ctest -R nexigen_chronod` (help + smoke) under ASan.

## Workflow follow-up

- Archive the change after the project's review requirements are met.
