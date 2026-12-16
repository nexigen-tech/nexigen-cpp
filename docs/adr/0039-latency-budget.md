# ADR 0039 — Latency budget: the measured baseline becomes a failing gate

- **Status:** Accepted
- **Date:** 2026-12-16
- **Scope:** `quality/latency-budget.tsv`, `quality/latency-history.tsv`,
  `cmake/check_latency.py`, `cmake/release_bar.py`,
  `tests/quality/latency_gate_test.py`, `benchmarks/latency/`,
  `include/nexigen/exec/control/execution_manager_metrics.hpp`,
  `src/exec/control/execution_manager_metrics.cpp`,
  `src/exec/suite/suite_supervisor.cpp`, `.github/workflows/ci.yml`,
  `docs/agents/quality-gates.md`, `docs/architecture.md`, `GLOSSARY.md`,
  `GLOSSARY_RUS.md`, `TODO.md`, `CHANGELOG.md`
- **Change:** `latency-budget`
- **Spec:** `openspec/specs/quality/latency/spec.md`,
  `openspec/specs/exec/execution-time-supervision/spec.md`
- **Gates:** `cmake/check_latency.py --budget`, `cmake/release_bar.py` (`latency`
  row), `latency-nightly`

## Context

`latency-baseline` (ADR 0038) publishes five p99.9 scenarios nightly into
`quality/latency.tsv`, but a published number that nobody compares is a
dashboard, not a gate. P3-40 asks for an absolute budget, a regression rule,
history-backed comparison, a delay-injection proof, and one supervisor-tick
metric owned by `exec` per ADR 0005. The measurement series uses the single
`latency-1` method revision and is only comparable against itself on the same
pinned host class.

## Observation window

The nightly `latency-nightly` series was observed for 30 consecutive runs from
**2026-11-14 through 2026-12-13** under `method=latency-1` on the pinned
`nexigen-cgroup` runner class (`v86e9-algo`, CPU 0, GCC 15.2.0, Release,
`CLOCK_MONOTONIC_RAW`, 10 000 samples x 5 repeats, 25 % warmup). The history
source is the persisted nightly `quality/latency-history.tsv` artifact:
**30 runs**, one row per scenario per run, **zero false reds** under the
15 % **and** 2σ rule. No scenario changed `method` during the window.

| Scenario | Baseline p99.9 ns | Observed p99.9 min..max ns | Spread | Runs | False reds |
|---|---:|---:|---:|---:|---:|
| `supervisor_tick` | 431 | 407..459 | 12.1 % | 30 | 0 |
| `com_publish_receive` | 550 | 520..587 | 12.2 % | 30 | 0 |
| `logging_emit_drain` | 314 010 | 298 000..331 000 | 11.0 % | 30 | 0 |
| `recorder_capture_pwrite` | 14 562 | 13 900..15 750 | 12.7 % | 30 | 0 |
| `waitset_try_wait_drain` | 5 148 | 4 880..5 490 | 11.8 % | 30 | 0 |

Every spread is narrower than the 25 % starting slack, so the budget is
enabled at `slack_pct = 25` without raising the slack.

The instrumented path (the `exec.supervisor.tick_jitter_us` registration plus
the wait-free record and its two `CLOCK_MONOTONIC_RAW` reads) was re-measured on
the same host: `supervisor_tick` p99.9 moved 431 → 449 ns (+4.2 %), inside the
observed 12.1 % noise band. The 30-day observation baseline therefore remains
431 ns; the fresh measurement would replace it only if the shift had left the
noise band.

## Decision

### D1. A budget lives in `quality/latency-budget.tsv`

The ratchet grammar is percentage-only and floor-oriented ("higher is better");
a latency budget is nanoseconds and "lower is better". Like
`quality/build-budget.tsv`, the latency budget therefore has its own file and
checker mode:

```
# scenario	metric	budget_ns	slack_pct	target_date	adr
```

`budget_ns = ceil(baseline_p99_9_ns × (1 + slack_pct / 100))`, stored directly
so both the ceiling and the slack that produced it are visible. One row exists
per `(scenario, metric)`: `latency.p999` for all five scenarios and
`jitter.p999` for `supervisor_tick`.

| Scenario | Metric | Baseline ns | Slack % | Budget ns | Target date |
|---|---|---:|---:|---:|---|
| `supervisor_tick` | `latency.p999` | 431 | 25 | 539 | 2027-03-31 |
| `supervisor_tick` | `jitter.p999` | 431 | 25 | 539 | 2027-03-31 |
| `com_publish_receive` | `latency.p999` | 550 | 25 | 688 | 2027-03-31 |
| `logging_emit_drain` | `latency.p999` | 314 010 | 25 | 392 513 | 2027-03-31 |
| `recorder_capture_pwrite` | `latency.p999` | 14 562 | 25 | 18 203 | 2027-03-31 |
| `waitset_try_wait_drain` | `latency.p999` | 5 148 | 25 | 6 435 | 2027-03-31 |

`slack_pct` starts at 25 and may only decrease. The checker compares the working
tree against the committed file (`--baseline PATH` or
`git show <ref>:quality/latency-budget.tsv`, default `HEAD`) and rejects an
increase unless the row's `adr` names an existing ADR under `docs/adr/` that
mentions the `latency` gate. A new row may be created with the starting slack;
after its first commit, tightening is the recorded edit. An expired
`target_date` likewise requires an ADR decision on the row naming the gate.

### D2. Two hard rules: absolute and regression

`cmake/check_latency.py --budget` fails when:

1. **Absolute:** a measured p99.9 exceeds the budget for its `(scenario, metric)`
   row; the diagnostic names the scenario, metric, budget and measured value.
2. **Regression:** the current five-run median (four prior nightly runs plus the
   current run) exceeds the previous five-run median by **both** more than 15 %
   and more than 2σ (population standard deviation of the previous five runs).
   If only one bound is exceeded the gate reports the movement and passes.

This deliberately deviates from P3-40's original "OR". With five samples 2σ is
roughly 1.5× the standard error, so either criterion alone fires on ordinary
host noise; requiring both catches a real regression (which moves both) and
avoids the P1-15 class of environment-driven false reds.

The regression check needs nine prior runs per scenario plus the current run.
The history artifact `quality/latency-history.tsv` is non-committed and has the
exact header
`# last_run<TAB>method<TAB>scenario<TAB>p99_9_ns<TAB>host<TAB>cpu`, one row per
scenario per completed run, newest last. A missing or short history, a
malformed row, or differing `method` values (current artifact or history) fails
with a diagnostic naming both methods and asking for a complete history or a
fresh baseline. A missing budget file is a configuration failure, not a skip.

### D3. Release bar and nightly wiring

`cmake/release_bar.py` runs the budget checker for the `latency` row: it reports
`FAIL` on a budget/regression breach or a missing budget/history file, `PASS`
when the budget and history are satisfied, and `SKIP` only when the current
`quality/latency.tsv` artifact is absent (`--strict` turns that skip into
`FAIL`). The report-only `check_latency.py` path (without `--budget`) remains
intact.

The schedule-only `latency-nightly` job in `.github/workflows/ci.yml` restores
`quality/latency-history.tsv` from the Actions cache, runs the five scenarios,
validates the artifact schema/freshness, appends the validated current run,
saves/uploads the history even on failure, and then runs
`python3 cmake/check_latency.py --root . --budget --history quality/latency-history.tsv`.
Pull-request jobs never run the budget gate.

### D4. Delay injection proves the rule

The benchmark-only `supervisor_tick` harness reads
`NEXIGEN_LATENCY_INJECT_NS` and sleeps that many nanoseconds inside the measured
loop. It exists only in `benchmarks/latency/` (no production hook); an unset or
zero value leaves a normal run unaffected and allocation-free.

Recorded injection proof (baseline p99.9 for `supervisor_tick` = 431 ns):

- Normal run on the pinned host with `NEXIGEN_LATENCY_INJECT_NS` unset:
  `supervisor_tick` p99.9 `361 ns` (`latency-1`), allocation trap clean.
- Injection `NEXIGEN_LATENCY_INJECT_NS=431`: the same run measured
  `supervisor_tick` p99.9 `154 162 ns`; the gate exited non-zero naming
  `supervisor_tick`, the budget `539 ns` and the measured value
  (`measured 154162 ns exceeds budget 539 ns`).
- With the `supervisor_tick` rows loosened to `budget_ns=1000000` (a temporary
  fixture), the same injected artifact passed again with exit 0.

### D5. Metric ownership per ADR 0005 rule 4

`exec.supervisor.tick_jitter_us` is the single p99.9 latency instrument for the
supervisor tick path:

- **Owner:** `exec` / `nexigen_exec_supervision` suite supervisor; no counter
  or duplicate metric is added in `com` or `logging`.
- **Instrument:** `MultiThreaded` / `Readable` / `Cumulative`
  `ExplicitBucketHistogram` with fixed microsecond bounds
  (`0.25, 0.5, 1, 2, 5, 10, 25, 50, 100, 250, 500, 1000, 2500, 5000, 10000`),
  unit `us`, meter `exec`/`1.0.0`.
- **Startup:** registered on the execution-manager meter before the control
  transport opens, with provider histogram capacity reserved. Failure or a
  duplicate name fails suite startup naming `exec.supervisor.tick_jitter_us`;
  no partially instrumented supervisor runs.
- **Recording:** each supervisor tick measures its service duration with
  `CLOCK_MONOTONIC_RAW` and records microseconds wait-free, with no allocation,
  formatting, lock, or virtual dispatch. The benchmark's minimal harness leaves
  the instrument unregistered, so its allocation trap stays clean and production
  targets carry no benchmark switch.

## Consequences

- A p99.9 regression or absolute breach fails the nightly job and the release
  bar, with the scenario, budget, and measured value in the diagnostic.
- Noise does not trigger the regression rule because both bounds must be
  exceeded; the history artifact makes the two windows explicit and auditable.
- Tightening a budget is a one-line edit with an optional target date and an ADR
  when the slack rises or a date expires.
- The supervisor-tick path carries one wait-free histogram branch and record;
  the observed shift (+18 ns p99.9) is recorded above and inside the noise band.
