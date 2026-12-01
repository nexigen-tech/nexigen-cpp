# Design

## Context

See `proposal.md` - Why. Logging tests build per-run roots from `getpid()`:

```text
/tmp/opencode/nexigen-fl-<pid>       (file logger suite)
/tmp/opencode/nexigen-comp-<pid>     (composite)
/tmp/opencode/nexigen-core-<pid>     (logger core)
...
```

Most tests remove their leaves at the end, but not before use. A reused PID can
therefore expose stale files to a new run, which is what the soak line-count
assertion observed. The throughput fixture was already fixed with
`unique_path` + explicit removal; the helper should become reusable.

## Goals / Non-Goals

**Goals:**

- Make every logging suite start from a clean per-run root.
- Keep the helpers test-only and error-tolerant.
- Add a deterministic regression test for stale-path removal.
- Leave production logging code untouched.

**Non-Goals:**

- Changing `/tmp/opencode` or production scratch policy.
- Cleaning unrelated test suites.
- Changing test assertions or adding retries.
- Creating a general-purpose temporary-directory framework.

## Decisions

### D1: Two small helpers in a harness-free header

```cpp
inline void reset_path(std::string_view path) {
    std::error_code error;
    std::filesystem::remove_all(std::string{path}, error);
}

inline std::string fresh_path(std::string_view prefix) {
    std::string path = unique_path(prefix);
    reset_path(path);
    return path;
}
```

They live in `tests/logging/logging_test_paths.hpp`, together with
`unique_path`. `logging_test_support.hpp` includes that header, and
`log_daemon_test.cpp` includes it directly: the daemon suite has its own
`NX_CHECK`/`run_suite` harness and cannot include the full support header
without macro collisions.

`unique_path` remains the single PID-based naming convention. `fresh_path` adds
pre-use cleanup; callers still remove the path after the test where practical.
Both ignore filesystem errors: a cleanup problem must not make a logging test
fail for the wrong reason.

### D2: Apply to static per-run roots

For static root functions (`file_logger_base`, `composite_base`, `core_base`,
`quiesce_base`, `stress_base`, suppression bases), call `reset_path(base)`
inside the one-time initializer, before `mkdir`/use. Rotation's base and the
worker bases are built in a per-test local instead, so their `reset_path(base)`
runs once per test function. Either way the reset happens before any file this
suite writes and cannot remove files a later test in the same run expects.

The `file_logger_test` suite also owns sibling roots that are not descendants
of `file_logger_base()` (`nexigen-fl-batch-`, `nexigen-fs-skip-`,
`nexigen-fs-stop-`, `nexigen-fs-rot-`, `nexigen-fs-size-`, `nexigen-fl-cont-`
and the `-tb-offset`/`-tb-uncal`/`-tb-wall` suffixes), so resetting the base
cannot reach them; each gets its own `reset_path(path)` immediately after the
path is built.

For the soak and throughput leaf fixtures, use
`const std::string base = fresh_path("...")` and remove it at the end. This also
makes the tests safe if their assertion is reached independently.

The soak burst can also cross `FileLoggerConfig::max_file_size_bytes` (100 MiB
default) on a fast machine, which starts a second segment and makes a
single-file line count read short even with a clean root. The soak fixture
therefore sets `max_file_size_bytes = 0` so the whole run lands in one file;
size rotation is covered by `test_file_size_rotation`.

For `log_daemon_test` roots, call `reset_path(root)` immediately after building
the per-test string and before writing config/output files; the existing
end-of-test cleanup remains.

### D3: Regression test

Add a test that:

1. creates a stale directory with a file at a `unique_path` location;
2. calls `reset_path` and asserts the directory is gone;
3. calls `fresh_path` on the same prefix and asserts the returned path does not
   exist;
4. writes/removes it and asserts cleanup still works.

This pins the helper behavior without depending on PID reuse.

### D4: Verification

- Run the logging suite twice; the second run must not inherit first-run files.
- The committed stale-path regression test is the deterministic guard for the
  helpers. A PID cannot be chosen portably, so the end-to-end check was a
  one-off fork/pipe replay used during verification only: a child was blocked
  before `exec`, every per-PID logging fixture was polluted for that child's PID,
  and the suite then ran on that PID. The pre-change binary failed 15 assertions;
  the fixed binary reported 0. This replay harness is not a committed test.
- Run Debug/Release, TSan/ASan and the usual clang/format gates.

## Risks / Trade-offs

- **Deleting a live test path** -> roots are reset only in static one-time
  initializers or immediately before a new test's use; logging tests are
  single-process serial.
- **Cleanup errors swallowed** -> intentional; the test's actual assertion is
  the signal, and a stale path is the only thing cleanup is defending against.
- **PID still shared across concurrent processes** -> PIDs are unique while
  processes are alive; the stale case is sequential reuse, which pre-use cleanup
  handles.
- **No production behavior** -> `.openspec.yaml` sets `skip_specs: true`.

## Migration Plan

1. Add the helpers and regression test.
2. Fix the file-logger soak/throughput fixtures.
3. Apply `reset_path` to the other logging per-run roots.
4. Run the logging suite twice and the full verification matrix.

Rollback is a revert; no runtime or data-format changes.

## Open Questions

None.
