# Spec Delta

## ADDED Requirements

### Requirement: Test scheduling reserves exclusive execution for timing-sensitive tests

CTest `RUN_SERIAL TRUE` SHALL be assigned only through a reviewed helper and `quality/run-serial-allowlist.tsv` entry for tests requiring exclusive machine access (wall-clock, latency, affinity or timing isolation); other tests SHALL use `RESOURCE_LOCK` only. A compiler-free check SHALL reject raw `RUN_SERIAL` outside the helper, unlisted or stale exclusive tests and rows without a reason. Test names, counts, assertions, skips and timeouts SHALL stay unchanged.

#### Scenario: Exclusive scheduling is allowlisted

- **WHEN** the compiler-free scheduling policy check inspects the CMake test declarations and `quality/run-serial-allowlist.tsv`
- **THEN** every test assigned exclusive execution through the scheduling helper appears in the allowlist with a non-empty reason, every allowlist row names an existing registered test, and raw `RUN_SERIAL` assignments outside `cmake/TestScheduling.cmake` fail naming the offending file and test

#### Scenario: Mutual exclusion does not block unrelated tests

- **WHEN** a heavy e2e, smoke, CLI or example test only needs serialization against its heavy peers
- **THEN** it carries `RESOURCE_LOCK` without `RUN_SERIAL`, and CTest can run it concurrently with unrelated tests; per-test example working directories remain isolated and no test loses its resource lock before repeated parallel runs prove it safe

#### Scenario: Parallel suite preserves tests and timing contracts

- **WHEN** the full registered suite runs with `-j 64` in Debug, Release, TSan and ASan with COM on and off
- **THEN** test names, counts, assertions and existing named skips are unchanged, tests that assert timing, latency or affinity isolation retain exclusive execution, and every cell passes with no new flakes, retries or quarantine rows

### Requirement: Static quality gates run with bounded parallelism and deterministic fail-fast output

The shared static gate runner SHALL execute the same independent gates with the same commands and thresholds using bounded process-level parallelism (default at most four workers, overridable by an explicit jobs setting). Output SHALL follow deterministic manifest order; the first failing gate in manifest order SHALL determine the non-zero exit and print its diagnostics. The runner SHALL remain compiler-free and preserve `SKIP_QUALITY_GATES=1` and `--format-staged` behaviour.

#### Scenario: Every gate runs and a failure sets the verdict

- **WHEN** the shared runner executes a fixture whose gates mix passes and a controlled failure
- **THEN** every configured gate executes exactly once, the failing gate's diagnostics are reported and the runner exits non-zero, while an all-pass fixture exits zero

#### Scenario: Deterministic output and first failure order

- **WHEN** the shared runner executes the same fixture repeatedly with gates completing out of order
- **THEN** stdout and stderr are emitted in the fixed manifest order, and when multiple gates fail the first failing gate in manifest order is the one named by the failure verdict

#### Scenario: Skip and staged-format modes remain compatible

- **WHEN** the runner is invoked with `SKIP_QUALITY_GATES=1` or `--format-staged`
- **THEN** the skip path reports that gates were skipped and exits zero, the staged-format path formats/rejects staged C++ files as before, and neither path requires a compiler or build tree

### Requirement: CI validation tier excludes analyzer passes incompatible with its build tree

`scripts/validate.sh --tier ci` SHALL NOT invoke `clang-tidy` against the GCC build tree, its compilation database or precompiled headers. Static analysis SHALL remain available through the dedicated `--tier tidy` tier using `cmake/check_tidy.py`, `build-tidy`, the pinned analyzer and `NEXIGEN_CLANG_TIDY` forwarding. The ci tier SHALL retain sequential Debug/Release/ASan/TSan build-and-test order, default `-j 64` and missing-tree failure.

#### Scenario: CI tier omits incompatible analyzer pass

- **WHEN** `scripts/validate.sh --tier ci` runs with changed tracked `src/*.cpp` files and a failing/recording stub `clang-tidy` on `PATH`
- **THEN** the ci tier does not invoke clang-tidy, completes its sequential build and test steps with the configured jobs, and reports that clang-tidy analysis belongs to `--tier tidy`

#### Scenario: Tidy tier remains pinned analyzer entrypoint

- **WHEN** `scripts/validate.sh --tier tidy` runs with `NEXIGEN_CLANG_TIDY` set and stub configure/build tools
- **THEN** it invokes `cmake/check_tidy.py` self-test and analysis against `build-tidy` with the pinned analyzer forwarded, preserving the existing version and precompiled-header contract
