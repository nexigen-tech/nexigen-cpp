# Tasks

## 1. `TraceDaemonConfig::from_json` field-by-field update

- [x] 1.1 In `src/tracing/trace_daemon_config.cpp`, rewrite `from_json` to call `core::detail::read_string`/`read_unsigned`/`read_bool`/`read_object` directly on `out` (no `parsed{}` staging, no `out = std::move(parsed)`), preserving the existing field set and the `bg_cpu_affinity` nested read. Verify: the existing `tests/tracing/trace_daemon_test.cpp` `test_config` round-trip and hostile-document checks still pass.
- [x] 1.2 Add a regression case to `tests/tracing/trace_daemon_test.cpp` `test_config`: populate a `TraceDaemonConfig` with non-default values, `from_json` a valid object that omits some fields (e.g. only `service_name`), and assert the omitted fields keep their prior values. Verify: `test_config` passes and the case fails against the previous reset-to-default implementation.

## 2. `Iceoryx2TraceSinkConfig::from_json` field-by-field update

- [x] 2.1 In `src/tracing/iceoryx2_trace_sink_config.cpp`, rewrite `from_json` to update `out` directly; assign `out.app_id` only when `app_id` is present and `core::AppId::create` succeeds (drop the `else AppId{}` reset). Verify: the existing `tests/tracing/iceoryx2_trace_sink_test.cpp` config round-trip still passes.
- [x] 2.2 Add a regression case to `tests/tracing/iceoryx2_trace_sink_test.cpp`: populate a config with non-default `service_name`/`subscriber_max_buffer_depth`/`app_id`, parse a valid object omitting `subscriber_max_buffer_depth` (and a separate case with a malformed `app_id`), and assert the omitted/malformed fields keep their prior values. Verify: the new case passes and fails against the previous implementation.

## 3. Full build and verification matrix

- [x] 3.1 Build Debug and run the tracing suite: `scripts/build.sh build-debug-com && ctest -R tracing`. Verify: 0 failures.
- [x] 3.2 Build Release (`-O3 -march=native -flto`, latency gates) and run the tracing suite. Verify: 0 failures and all latency gates pass.
- [x] 3.3 Build with ThreadSanitizer (`-DNEXIGEN_ENABLE_TSAN=ON`) and run the tracing suite. Verify: 0 failures, no TSan reports.
- [x] 3.4 Build with AddressSanitizer (`-DNEXIGEN_ENABLE_ASAN=ON`) and run the tracing suite. Verify: 0 failures, no ASan reports.

## Workflow follow-up

- Archive the change after review and a green verification matrix (task group 3).
