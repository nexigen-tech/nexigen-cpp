# Design

## Context

See `proposal.md`. The existing benchmark tree (`benchmarks/recorder`) already prints
`p50/p99/p99.9/max` and carries a `TscClock`, but it measures storage throughput on a
workstation-class path, is not versioned as an artifact and is not run nightly. The latency
gate needs a different discipline: same host, pinned CPU, raw monotonic time, many samples,
repeats, and an artifact that a checker can read.

## Goals / Non-Goals

**Goals:**

- A number that is comparable with itself next week on the same host.
- A failure mode that is loud when the harness breaks (no misleading rows).
- Zero effect on default builds, installed headers and production paths.

**Non-Goals:**

- Any threshold, budget, ratchet row or regression rule (that is `latency-budget`).
- Any runtime metric or counter; no `metrics`/`tracing` instrument is added here.
- Statistical rigour beyond percentiles: no confidence intervals, no distribution fitting.

## Decisions

1. **Separate opt-in tree `benchmarks/latency/`.** The storage benchmark's spec already
   requires isolation; reusing that tree would mix two opt-in switches and two workloads.
   `NEXIGEN_BUILD_LATENCY_BENCHMARKS` defaults to OFF and only adds the `nexigen-latency`
   target.

2. **`CLOCK_MONOTONIC_RAW`, not `steady_clock`.** `steady_clock` maps to `CLOCK_MONOTONIC`,
   which `adjtime`/NTP can slew. Raw monotonic is immune, which is the difference between a
   1 ns measurement and a 130 ns artefact — the P1-15 precedent.

3. **Pin inside the harness.** `sched_setaffinity` to the CPU given by `--cpu` (default: the
   lowest CPU in the allowed set). If pinning fails, the run exits non-zero instead of
   producing an unpinned row. The CI job therefore needs no `taskset` wrapper, and a local run
   gets the same guarantee.

4. **Preallocate the sample buffer; never allocate on the measured path.** Each iteration
   stores a `std::uint64_t` delta into a vector sized before the loop. The scenarios themselves
   call production code as-is; if a production path allocates, the measurement records that
   honestly rather than hiding it.

5. **Warmup 25 %, N ≥ 10 000, ≥ 5 repeats, median of repeats.** The report value is the median
   across repeats of each percentile, which suppresses a single cold repeat. The artifact keeps
   the sample count and repeat count, so a reader can tell a 10 000-sample run from a 100-sample
   one.

6. **A scenario that cannot run fails the run.** `com_publish_receive` requires
   `NEXIGEN_ENABLE_COM`; without it the executable exits 2 with a message. A silent `skipped`
   row would let the artifact claim coverage it does not have — the same mistake the coverage
   exclusions table exists to prevent.

7. **Artifact schema and freshness.** `# scenario	method	samples	p50_ns	p99_ns	p99_9_ns	max_ns
   repeats	host	cpu	last_run`. `method` is the harness revision string so a method change is
   visible in the history. Freshness is 7 days: the job runs daily, so a week-old file means
   the job has been broken for days.

8. **Report-only in the release bar.** The row is `SKIP` when the artifact is absent (like
   `fuzzing` and `mutation`) and `PASS` with the worst p99.9 and the host otherwise.
   `--strict` requires the artifact. No threshold is evaluated: the budget arrives with
   `latency-budget` after the observation window, because enforcing now would gate on an
   uncalibrated number.

9. **Host identity is part of the artifact.** Comparisons are only ever same-host; the checker
   prints the host so a reader cannot accidentally compare a laptop with the runner. The
   budget change will enforce that rule mechanically.

10. **ADR 0038 holds the method and the baseline.** Ratchet precedents (ADR 0010 for coverage,
    ADR 0030 for header cost) record the measured baseline next to the rule; ADR 0038 does the
    same so the phase-2 budget can cite a number rather than a memory.

## Risks

- **The self-hosted runner is noisy.** Mitigation: pinning, warmup, repeats and the median of
  repeats; the artifact carries host and CPU so a noisy day is visible instead of interpolated.
- **CPU frequency scaling or turbo shifts the baseline.** Mitigation: same-host comparison is
  the rule; the budget change will compare against the previous five runs, not against a
  constant.
- **iceoryx2 shared memory inside CI.** Mitigation: the job runs on the same host class as the
  existing COM tests and the harness fails loudly if the transport cannot start; this is
  measured in phase 1, before any threshold exists.
- **A method change silently resets the series.** Mitigation: the `method` column changes with
  the harness revision, and the checker warns when two artifact generations differ.

## Verification

- `cmake -DNEXIGEN_BUILD_LATENCY_BENCHMARKS=ON` builds `nexigen-latency`; the default build
  does not.
- A local run on the pinned host writes `quality/latency.tsv` with five scenario rows and a
  `method` value; `python3 cmake/check_latency.py --root .` passes and `--report` prints the
  p99.9 per scenario.
- A stale `last_run` fails the checker; a missing scenario row fails it; `--self-test` passes.
- `python3 cmake/release_bar.py` shows `latency SKIP` without the artifact and `latency PASS`
  with it.
- `scripts/run-quality-gates.sh` stays green (the new gate is artifact-only).
