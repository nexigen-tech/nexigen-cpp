# Design

## Context

See `proposal.md` - Why. The current file benchmark measures the right end-to-end
path but its fixture and gate are weak:

```text
/tmp/opencode/nexigen-throughput-<pid>
floor = 250'000 records/s
measured locally ~4.3M records/s
```

There is no console number and no iceoryx2 number, and `FileSink` assumes
`json_scratch_capacity <= batch_capacity` without a compile-time proof.

## Goals / Non-Goals

**Goals:**

- Make the file gate catch a meaningful batching/worker regression.
- Make the fixture collision-free and clean.
- Measure console and iceoryx2 end-to-end throughput.
- Pin the batch/scratch size relationship at compile time.
- Keep the current 64-record worker batch unless evidence says otherwise.

**Non-Goals:**

- Changing the worker batch size, file/console formats, or sink semantics.
- Removing the shutdown `fsync`.
- Adding a new benchmark build option or non-test runner.
- Enforcing an iceoryx2 throughput floor; transport timing is environment-heavy.

## Decisions

### D1: File throughput fixture and floor

Use `unique_path("throughput-file")` from `logging_test_support.hpp` and
`std::filesystem::remove_all` before `initialize()` and after `quiesce()`. This
removes the raw `/tmp/opencode/...` `snprintf` and stale previous-run files.

Raise the strict Release floor to **1,000,000 records/s**. Locally measured
throughput is ~4.3M records/s, so the new floor keeps roughly 4x headroom while
being high enough to catch a return to per-record writes. Debug/ASan/TSan remain
print-only.

### D2: Console benchmark

Add a console case to `tests/logging/throughput_test.cpp`:

- `ConsoleLogger<131072, 128, 1>`;
- redirect fd 1 to `/dev/null` with `dup`/`dup2` around the measured window;
- warm up, emit `kRecords` `Info` records, `flush()`, restore fd 1;
- print `throughput: console <n> records/s`;
- under strict Release, assert a conservative **100,000 records/s** floor
  (one write per line, formatting on the worker).

The redirect uses the same fd pattern as the existing console tests; the worker
thread inherits the process fd table, so redirection covers its writes.

### D3: Iceoryx2 benchmark

Add a COM-gated `test_throughput` suite to `iceoryx2_logger_test.cpp`:

- unique service name per process, default `Iceoryx2Logger<131072, 128, 1>`;
- zero subscribers, so the measurement covers producer packing, ring drain,
  frame rendering and `send_copy` without subscriber backpressure;
- emit `kRecords` records, `flush()`, `quiesce()`;
- print `throughput: ice <n> records/s (no subscribers)`;
- no numeric floor; the number is a baseline and the COM suite already has
  correctness/overflow coverage.

A subscriber-drain variant would measure the consumer as well, but it couples
the result to shared-memory scheduling and is intentionally left out.

### D4: Compile-time batch/scratch guard

Add beside the `FileSink` constants:

```cpp
static_assert(json_scratch_capacity <= batch_capacity,
              "one complete JSON line must always fit the file batch");
```

This is a compile-time proof of the invariant already documented at the
`memcpy` site.

### D5: Batch size stays 64

The worker batch is named as a constant (or kept as the documented literal) at
64. The new benchmarks establish the baseline; changing to 128/256 without a
measured win is out of scope. If a later measurement shows a clear gain, that is
a separate behavior change with its own spec review.

### D6: Tests and docs

- Verify the file benchmark creates no stale directory and passes its new floor
  in Release.
- Verify the console benchmark restores fd 1 even on a failed assertion path
  (scope guard) and prints a number in all configurations.
- Verify the ice benchmark runs in `nexigen_logging_com_tests` and prints in
  both Release and sanitizer builds.
- Update `docs/articles/logging.md` with the three commands, floor values and
  the "64 stays until measured" rationale.

## Risks / Trade-offs

- **1M floor on slower CI** -> the local measurement has ~4x headroom; strict
  gating remains Release-only. If a CI host cannot sustain it, lower the floor
  with recorded evidence rather than removing the gate.
- **Console floor is syscall-bound** -> 100k is deliberately conservative; the
  printed number is the useful benchmark.
- **Ice benchmark without a subscriber** -> measures the publish path but not
  subscriber drain; documented in the output.
- **`/dev/null` redirection** -> must restore fd 1 with a scope guard; the
  existing console tests provide the pattern.
- **No production behavior change** -> `.openspec.yaml` sets `skip_specs: true`;
  the only production edit is a compile-time assertion.

## Migration Plan

1. Add the static assertion.
2. Rework the file fixture/floor.
3. Add console and ice benchmarks.
4. Update the article and run the Release/sanitizer/com matrices.

Rollback is a revert; no runtime behavior or data format changes.

## Open Questions

None.
