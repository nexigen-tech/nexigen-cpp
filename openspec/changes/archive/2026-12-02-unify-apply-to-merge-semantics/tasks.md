# Tasks

## 1. Unify the apply_to contract

- [x] 1.1 Remove `out = FileLoggerConfig{};` from `FileLoggerConfig::apply_to` in `src/logging/file_logger_config.cpp`. Verify: the three `apply_to` mappers now all merge, and no caller regresses.

## 2. Verification

- [x] 2.1 Debug build (`scripts/build.sh build-debug`) and full `ctest` green, including `nexigen_complexity_gate`. Verify: 100% pass.

- [x] 2.2 Build the four trees (`scripts/build.sh build-debug build-release build-tsan build-asan`) and run the logging + app + exec suites in each (`ctest -R 'logging|app|exec'`). Verify: all pass.

- [x] 2.3 `openspec validate "unify-apply-to-merge-semantics"` clean. Verify: change remains valid with `skip_specs: true`.

## Workflow follow-up

- Archive the change after review; `skip_specs: true` means the archive performs no spec-update operations.
