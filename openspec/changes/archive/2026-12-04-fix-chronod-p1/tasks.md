# Tasks

## 1. Publish-before-history ordering

- [x] 1.1 In `TimeBasePublisher::publish()`, move `writer_.publish` (with the
  staged status/generation and `fill_snapshot`) before the history appends.
  Verify: `time_base_publisher` suite passes and `ctest -R nexigen_chronod` passes.

## 2. Shutdown history entry

- [x] 2.1 In `TimeBasePublisher::mark_lost()`, append a `{gap: true, status: Lost}`
  history entry after publishing.
  Verify: `time_base_publisher` asserts the appended gap entry (38 checks).

## 3. Fail-closed TSC certification

- [x] 3.1 In `cpu_offsets_agree`, return `have_reference` instead of `true` so a
  probe that sampled no CPU does not certify the counter.
  Verify: `tsc_probe_skew` / `host_domains` suites still pass.

## 4. Verification

- [x] 4.1 Compile and pass `nexigen_chrono_time_base_tests` and `nexigen-chronod`
  under Debug with ASan+UBSan (`build-asan-com`): 758 checks, 0 failed.
- [x] 4.2 Compile and pass the same targets under Release (`build-verify-lto`)
  and ThreadSanitizer (`build-verify-tsan`): 758 checks, 0 failed, 0 TSan warnings.
- [x] 4.3 Pass `ctest -R nexigen_chronod` (help + smoke) under ASan.

## Workflow follow-up

- Archive the change after the project's review requirements are met.
