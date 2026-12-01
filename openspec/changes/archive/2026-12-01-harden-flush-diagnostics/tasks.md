# Tasks

## 1. Bounded flush wait and diagnostics

- [x] 1.1 Add a worker `flush_timeout` member (default 10 s) and the cold
      `set_flush_timeout()` test hook; verify existing flush tests still use the
      default.
- [x] 1.2 Change `flush()` to use one deadline, `try_lock_until()` for
      `flush_mutex_`, and the remaining budget for the condition-variable wait;
      return `SystemError` with a busy/timeout diagnostic instead of blocking on
      the mutex.
- [x] 1.3 Add `FlushFailure`, the atomic failure/code cells, `set_flush_failure()`
      and `flush_diagnostic()`; set/clear them for not-initialized, busy,
      timeout, sink-error and success outcomes.
- [x] 1.4 Forward `flush_diagnostic()` through `LoggerCore` so Console/File/Ice
      expose it; update Doxygen and the logging article.

## 2. Abandoned-target supersede

- [x] 2.1 Let the worker capture a newer request when `requested > active_seq`
      even if `flush_active` is true; verify a normal active barrier is not
      disturbed when no new request exists.
- [x] 2.2 Add a timeout-then-success test: a blocking sink makes the first flush
      time out, then a later flush after release completes and clears the
      diagnostic.

## 3. Tests

- [x] 3.1 Add a blocking test sink and a busy-caller test using a short
      `set_flush_timeout`: the second caller returns `SystemError` within a
      bounded time and does not wait for the first caller's sink.
- [x] 3.2 Add sink-failure diagnostic coverage: a sink `flush()` returning
      `SystemError` is named by `flush_diagnostic()`; the following clean flush
      clears it.
- [x] 3.3 Add logger-surface checks for `flush_diagnostic()` on
      `ConsoleLogger`, `FileLogger` and `Iceoryx2Logger`.

## 4. Documentation

- [x] 4.1 Update `docs/articles/logging.md` and touched Doxygen for the bounded
      mutex wait, last-failure diagnostic and superseded barrier target.

## 5. Integration verification

- [x] 5.1 Build and run Debug/Release (`-O3 -march=native -flto`, strict gates)
      with `scripts/build.sh build-debug build-release`; run logging/core suites
      and verify 0 failures.
- [x] 5.2 Build and run TSan/ASan (`-DNEXIGEN_ENABLE_TSAN=ON` /
      `-DNEXIGEN_ENABLE_ASAN=ON`); verify 0 failures, including busy/timeout
      tests.
- [x] 5.3 Run `clang-format` and `clang-tidy` on the changed sources (or
      `scripts/validate.sh`) and verify the gates are clean.
- [x] 5.4 Run `openspec validate --strict harden-flush-diagnostics` and verify
      the change is valid.
- [x] 5.5 Run `graphify update .` after the code changes and verify the graph
      refresh completes.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived specs and the graph output.
