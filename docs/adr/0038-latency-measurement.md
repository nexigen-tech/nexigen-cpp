# ADR 0038 — Latency measurement: five pinned scenarios, a versioned artifact and no budget yet

- **Status:** Accepted
- **Date:** 2026-12-13
- **Scope:** `benchmarks/latency/`, `cmake/check_latency.py`,
  `cmake/release_bar.py`, `scripts/run-latency.sh`, `.github/workflows/ci.yml`,
  `quality/latency.tsv`, `docs/agents/quality-gates.md`, `TODO.md`, `CHANGELOG.md`
- **Change:** `openspec/changes/latency-baseline`
- **Spec:** `openspec/specs/quality/latency/spec.md`
- **Gates:** `cmake/check_latency.py`, `cmake/release_bar.py` (`latency` row),
  `latency-nightly`

## Context

The release bar covered coverage, mutation, tidy, fuzzing, traceability,
vocabulary, build, supply chain, header cost and layering. None of those gates
answered the platform's central promise — p99.9 latency and jitter — and the
storage benchmark only printed a publish-path percentile. A realtime platform
that cannot answer "did this change make the supervisor tick slower?" is
measuring the wrong things.

The measurement half of P3-40 therefore lands first: a pinned-host harness for
the five declared scenarios, a versioned artifact, a freshness/schema checker, a
schedule-only nightly job and a report-only release-bar row. A threshold on an
uncalibrated host is a flake generator (precedent P1-15: a strict environment
gate once fired on a ~130 ns baseline shift), so the budget is deferred to
`latency-budget` until an observation series exists.

## Baseline

Measured on 2026-12-13 on host `v86e9-algo`, CPU 0 (pinned with
`sched_setaffinity`), GCC 15.2.0, `-DCMAKE_BUILD_TYPE=Release`,
`CLOCK_MONOTONIC_RAW`, 10 000 samples per repeat, five repeats, 25 % warmup;
the values are the median of the repeats:

| Scenario | p50 ns | p99 ns | p99.9 ns | max ns |
|---|---:|---:|---:|---:|
| `supervisor_tick` | 240 | 320 | 431 | 3 746 |
| `com_publish_receive` | 301 | 421 | 550 | 10 296 |
| `logging_emit_drain` | 248 455 | 312 878 | 314 010 | 314 070 |
| `recorder_capture_pwrite` | 80 | 91 | 14 562 | 22 573 |
| `waitset_try_wait_drain` | 2 014 | 2 454 | 5 148 | 190 365 |

These numbers describe one host and one harness revision (`latency-1`); they are
not a target and they are not comparable with a laptop or another runner.

## Decision

### D1. Five scenarios, each calling the shipped path

| Row | Measured path |
|---|---|
| `supervisor_tick` | One in-process `nexigen::exec` suite tick with an injected clock. The harness owns a minimal suite whose single application is parked on a future restart timer, so the tick scans the stop file, reaps children, walks the application vector and samples the (empty) execution-time probe set. |
| `com_publish_receive` | `Publisher::send_copy()` followed by the `Subscriber::receive()` that returns the sample. COM-only; a COM-free build exits 2 naming `NEXIGEN_ENABLE_COM`. |
| `logging_emit_drain` | `LoggerCore::log()` into the production producer/shard/worker pipeline; a benchmark-local sink records the raw-monotonic delay between the record stamp and `on_event`. The drain must consume every record or the run fails. The scenario drives `logging::detail::LoggerCore` with a benchmark-local sink because `on_event` is the only place a drain timestamp exists; the benchmark is a measurement tool, not a production consumer. |
| `recorder_capture_pwrite` | `SessionWriter::append()` into a session under the build directory; the preallocated segment buffer is flushed with the writer's segment write. The session tree is removed after the run. |
| `waitset_try_wait_drain` | `EventNotifier::notify()` followed by `EventListener::try_wait()`, with the callback draining every pending activation. The loop exits on the wake; the deadline is a failure guard, not a wake source. The row name follows P3-40; `com::WaitSet` has no `try_wait`, so the measured API is the event listener's. |

The `supervisor_tick` row needs a seam the production surface did not have: the
tick lives in an anonymous namespace. The runtime suite state and the tick
declaration live in a private, non-installed header
(`nexigen/exec/suite/detail/suite_runtime_state.hpp`); the harness class is a
benchmark-only object (`benchmarks/latency/suite_tick_benchmark.cpp`) that calls
the private `supervisor_tick` symbol. No benchmark code is compiled into
`nexigen_exec`, no object or installed header changes, and default builds are
unaffected.

The row name `recorder_capture_pwrite` follows P3-40. The shipped writer's
segment write is `write(2)`, not `pwrite(2)`; the measured path is the real
capture→segment-write path, and `method` records the harness revision rather
than implying a different syscall.

### D2. Raw monotonic, pinned inside the harness

Every sample is a difference of `CLOCK_MONOTONIC_RAW` reads. `steady_clock`
maps to `CLOCK_MONOTONIC`, which `adjtime`/NTP can slew; raw monotonic is immune,
which is the difference between a 1 ns measurement and the P1-15 artefact.

The measuring thread is pinned with `sched_setaffinity` to `--cpu` or, by
default, the lowest CPU in the process's allowed set. A refused pin prints the
CPU and errno, exits non-zero and writes no row; the CI job needs no `taskset`
wrapper.

### D3. Warmup, samples, repeats and the median

Each repeat is 25 % untimed warmup followed by 10 000 measured samples; each
scenario runs five repeats. The reported p50, p99, p99.9 and max are the median
across repeats, which suppresses a single cold repeat. Samples and repeats are
part of the artifact, so a reader can tell a 10 000-sample run from a short one.

### D4. The artifact schema and freshness rule

`quality/latency.tsv` is written by `scripts/run-latency.sh` with exactly:

```
# scenario	method	samples	p50_ns	p99_ns	p99_9_ns	max_ns	repeats	host	cpu	last_run
```

One row per scenario. `method` is `latency-1` and is bumped by hand when the
measured path, the clock, the pinning or the sample/repeat policy changes.
`host` and `cpu` are part of the row because comparisons are only ever
same-host. The file is a nightly artifact and is never committed. The checker
requires the header, one row per declared scenario, non-negative integers,
samples ≥ 10 000, repeats ≥ 5 and every `last_run` within seven days; a differing
`method` between rows is a warning, because a method change resets the series.

### D5. Report-only in the release bar

`cmake/release_bar.py` reports `latency SKIP` naming the absent artifact and
`latency PASS` with the worst p99.9 and the host otherwise. It evaluates no
threshold: a PASS says the artifact exists and is readable, not that the numbers
are good. `--strict` turns every absent artifact into a failure, so a release run
can require the file.

### D6. The nightly job

`.github/workflows/ci.yml` runs `latency-nightly` on
`[self-hosted, linux, nexigen-cgroup]`, schedule-only. It configures with
`NEXIGEN_BUILD_LATENCY_BENCHMARKS=ON` and `NEXIGEN_ENABLE_COM=ON`, builds only
`nexigen-latency`, runs `scripts/run-latency.sh` and enforces the artifact. The
uploaded `quality/latency.tsv` is the report; a failed scenario fails the job and
leaves no partial file.

### D7. No budget until `latency-budget` has a series

This change deliberately adds no threshold, no ratchet row, no regression rule,
no delay-injection test and no `exec.supervisor.tick_jitter_us` metric. The
budget's floor must be the measured baseline, and the regression rule must be
calibrated against real week-to-week noise. `latency-budget` starts only after
the observation window and owns all of those.

## Consequences

- A nightly number exists that can be compared with itself next week on the same
  host, with the host, CPU and method visible in the row.
- A broken harness fails loudly: a refused pin, a missing scenario, a short
  sample count or an old timestamp never produces a misleading row.
- Default builds, installed headers and production target sets are unchanged;
  the benchmark tree is opt-in, and the only library-side change is that the
  private `supervisor_tick` function carries external detail linkage instead of
  an anonymous-namespace one.
- The logging row is queue dwell under an unthrottled producer and is dominated
  by the worker's 100 µs poll ceiling; it is a pipeline-latency number, not a
  producer-cost number. A future change that wants producer cost should add a
  distinct scenario rather than reinterpret this row.
- A machine change, a kernel change or a CPU-frequency change invalidates
  cross-run comparison. The same-host rule is the contract, and the budget
  change will enforce it mechanically.
