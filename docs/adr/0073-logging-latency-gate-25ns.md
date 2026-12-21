# ADR 0073: Logging latency gate is 25 ns on dedicated hardware

- **Status:** Accepted
- **Date:** 2026-12-21
- **Change:** `logging-latency-gate-25ns`
- **Decision:** The strict logging hot-path latency gate is **25 ns** median
  for both the accepted enqueue and the metered+anti-spam accepted window in
  Release/RelWithDebInfo builds with `NEXIGEN_STRICT_LATENCY_TESTS=ON` on
  dedicated hardware. The filtered short-circuit ceiling (median ≤ 3 ns,
  p99.9 ≤ 2 ns), zero-allocation/non-blocking guarantees and other modules'
  20 ns gates are unchanged.
- **Spec:** `logging/log-record` (`Hot-path latency budget`)
- **Gates:** `tests/logging/latency_test.cpp` (`kAcceptedGateNs = 25.0`),
  `scripts/run-quality-gates.sh`, `openspec validate
  logging-latency-gate-25ns --strict`
- **Amends:** ADR 0061 (historical 20 ns measurement notes remain unchanged)

## Context

`tests/logging/latency_test.cpp` historically asserted `medians.accepted <=
20.0` and `metered_ns <= 20.0` under the strict Release logging gate. Commit
`8e118f0d` widened both assertions to a shared `kAcceptedGateNs = 25.0` and
updated the test comment: the 20 ns boundary was sensitive to host
frequency-step noise while structural latency regressions remained visible
at 25 ns. ADR 0061 had already observed a single 20.03 ns reading on the
metered window after fixing benchmark placement; the 20 ns gate was kept at
that time.

The 25 ns test change landed without a matching ADR, spec delta or active
documentation update, leaving `logging/log-record` at ≤ 20 ns while the test
asserted ≤ 25 ns and README/articles/quality-gates/CMake comments still
described the 20 ns gate. This record resolves that contract drift explicitly
rather than leaving an unreviewed relaxation.

## Decision

### D1. 25 ns strict logging gate

Under `NEXIGEN_LOGGING_STRICT_LATENCY && !NX_SANITIZER_BUILD` (Release and
RelWithDebInfo builds configured with `NEXIGEN_STRICT_LATENCY_TESTS=ON`), the
logging benchmark SHALL enforce:

- accepted enqueue median `<= 25 ns` (`medians.accepted`);
- metered + anti-spam accepted median `<= 25 ns` (`metered_ns`);
- filtered short-circuit median `<= 3 ns` and p99.9 `<= 2 ns` (unchanged).

The 25 ns boundary is a deliberate 5 ns tolerance for host frequency-step
noise and measurement-environment variance, not a relaxation of the
zero-allocation, non-blocking, wait-free or filtered-path contracts. The
benchmark retains pinned producer/consumer cores, best-of-3 strict passes,
measurement-overhead subtraction and allocation checks.

### D2. Applicability boundary

The numeric gate applies only to dedicated hardware running the strict
Release/RelWithDebInfo configuration with pinned cores and no sanitizers.
Shared CI runners continue to configure `NEXIGEN_STRICT_LATENCY_TESTS=OFF` and
run correctness, bounded-time, allocation and non-blocking checks without a
numeric nanosecond ceiling. Debug and sanitizer builds remain correctness-only.
This decision is scoped to the logging producer path: tracing lifecycle
(20 ns), diagnostics calibrated gates (20 ns) and the latency budget artifact
(`quality/latency-budget.tsv`) are unchanged.

### D3. Synchronization and records

Update `openspec/specs/logging/log-record/spec.md` (`Hot-path latency budget`
requirement and `Release benchmark proves the bound` scenario) to 25 ns and
the dedicated-hardware boundary; keep `Budget excludes background work`
unchanged. Synchronize `README.md`, `docs/articles/logging.md`,
`docs/articles/platform.md`, `docs/project-analysis.md`,
`docs/agents/quality-gates.md`, the logging comment in
`tests/CMakeLists.txt`, the comment in `tests/logging/latency_test.cpp` and
`CHANGELOG.md`. Historical ADR 0061 stays immutable.

### Rejected alternatives

- **Revert to 20 ns and chase host noise again:** the 20.03 ns observation and
  frequency-step variance already showed the boundary is too tight for the
  dedicated-host benchmark; reverting would restore flaky failures without a
  code regression.
- **Keep the test at 25 ns as an undocumented tolerance:** rejected because
  spec and active documentation would contradict the gate.
- **Use a report-only 25 ns warning with a hard 20 ns gate:** would still
  fail on the same frequency-step noise or hide it behind a soft signal; a
  single reviewed boundary is simpler and enforceable.
- **Widen all latency gates to 25 ns:** rejected; only the logging producer
  gate has this frequency-step evidence. Tracing, diagnostics and metrics
  gates stay at their current values.
- **Retries, quarantine or timeout inflation:** rejected; they hide timing
  behavior instead of documenting the boundary.

## Consequences

- `logging/log-record` spec, test, comments and active documentation agree on
  the 25 ns strict logging gate and its dedicated-hardware boundary.
- The filtered-path ceilings, allocation/non-blocking guarantees and other
  modules' gates remain unchanged.
- Historical ADR 0061 and older change records keep the then-current 20 ns
  context; readers see ADR 0073 as the current logging gate decision.
- No production code, test behavior (beyond the already-committed constant),
  ratchet threshold, coverage exclusion, compile budget or test-cycle budget
  changes.
- After archive: requirements 1 526 and scenarios 4 356 unchanged; ADRs
  71 → 72; archived changes 355 → 356; predecessor archive facts receive
  append-only `adrs: 72` / `archived_changes: 356` corrections.
