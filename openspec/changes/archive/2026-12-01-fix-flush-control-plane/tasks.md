# Tasks

## 1. Ring and shard targets

- [x] 1.1 Add relaxed `producer_position()` and `consumer_position()` snapshots to
      `SpscRingBuffer` with Doxygen; add core tests proving both advance on
      push/pop and are readable from a third thread.
- [x] 1.2 Add `ShardPool::FlushTargets` (`std::array<std::size_t, MaxThreads>`),
      `capture_flush_targets()` and `drained_to()`; test active, free and
      draining slots, including a target captured while a producer keeps
      pushing.
- [x] 1.3 Expose `Producer::FlushTargets`, `capture_flush_targets()` and
      `drained_to()` as cold forwarding helpers; verify a producer's own accepted
      records are covered by the captured target.

## 2. AsyncWorker barrier

- [x] 2.1 Add `std::mutex flush_mutex_` and serialize `flush()` from request
      through status read; verify two concurrent callers with one sink failure
      receive exactly one error and one OK.
- [x] 2.2 Integrate the target into `run_loop`: capture on request, publish when
      `producer_->drained_to(targets)`, synthesize the summary and batch boundary
      before `publish_sync`, and ignore records accepted after the snapshot. Add
      sustained-producer and late-record tests.
- [x] 2.3 Replace the 200 us caller polling and worker `sleep_for` with
      `requested`/`drained` wait/notify (timed condition-variable waits over the
      atomic counters, since `std::atomic::wait` has no timed overload); wake
      `stop()` as well. Add an idle high-poll-ceiling flush test and a stop-wake
      test.
- [x] 2.4 Update `AsyncWorker` Doxygen and its spec references for the bounded
      target, serialized callers and wake behavior.

## 3. Logger behavior and documentation

- [x] 3.1 Add a `file_logger_test` where a producer keeps enqueueing while
      `flush()` runs: pre-barrier records are durable, later records are drained
      by the next flush, and the call returns without the 10 s escape hatch.
- [x] 3.2 Add the equivalent `console_logger_test`: pre-barrier records are
      visible before the call returns and later records are handled next.
- [x] 3.3 Keep the existing iceoryx2 publish-failure and batch tests green under
      the shared worker barrier; add a scenario-level check that a failure is
      reported once to its own caller.
- [x] 3.4 Update `docs/articles/logging.md` and the touched Doxygen to describe
      the accepted-position barrier, serialized callers, wake-up and the
      unchanged 10 s stuck-worker escape hatch.

## 4. Integration verification

- [x] 4.1 Build and run the full suite in Debug and Release (`-O3
      -march=native -flto`, latency/throughput gates) using
      `scripts/build.sh build-debug build-release` and `ctest`; verify 0
      failures, the configured 20 ns latency gate and the throughput gate still
      pass.
- [x] 4.2 Build and run under TSan and ASan
      (`-DNEXIGEN_ENABLE_TSAN=ON` / `-DNEXIGEN_ENABLE_ASAN=ON`); verify 0
      failures, including the concurrent-flush and sustained-producer tests.
- [x] 4.3 Run `clang-format` and `clang-tidy` on the changed sources (or
      `scripts/validate.sh`) and verify the gates are clean.
- [x] 4.4 Run `openspec validate --strict fix-flush-control-plane` and verify the
      change is valid.
- [x] 4.5 Run `graphify update .` after the code changes and verify the graph
      refresh completes.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived specs and the graph output.
