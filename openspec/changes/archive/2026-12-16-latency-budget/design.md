# Design

## Context

See `proposal.md`. `latency-baseline` produces `quality/latency.tsv` nightly on the pinned
runner. This change consumes that series. The two constraints that shape it:

1. `quality/ratchet.tsv` is percentage-only and floor-oriented, so a nanosecond "lower is
   better" budget cannot live there without changing the ratchet grammar (and its spec, its
   self-test and every row's meaning). `quality/build-budget.tsv` already shows the accepted
   alternative: a metric family with its own file, rules and checker.
2. A regression rule evaluated on a single noisy run is a flake generator. The P1-15 precedent
   is a strict latency gate that fired on a ~130 ns baseline shift caused by the environment.
3. After `decompose-exec`, `exec` is one rank-6 module with `nexigen_exec_supervision` owning
   `src/exec/suite/suite_supervisor.cpp`, `ExecutionTimeMonitor` and
   `ExecutionManagerMetrics`; the suite supervisor tick is the measured path. The benchmark
   harness (`benchmarks/latency/suite_tick_benchmark.cpp`) calls the same private
   `supervisor_tick` without opening a metric provider.

## Goals / Non-Goals

**Goals:**

- A breach that a human would call a regression fails the build; noise does not.
- Tightening the budget is a one-line, recorded edit with a date.
- The gate proves itself: the injection test fails when the rule is active and passes when the
  budget is loosened.
- The regression check has an explicit, persisted run history; a missing or mixed-method
  history fails loudly instead of being guessed.

**Non-Goals:**

- No new scenario, no change to the measurement method (the `method` column already guards it).
- No budget for a scenario lacking 30 days of a stable series.
- No replacement of `quality/ratchet.tsv`; it keeps owning the ratios and scores it already
  owns; no production instrumentation beyond the one supervisor-tick histogram.

## Decisions

1. **Own budget file, own checker mode.** `quality/latency-budget.tsv` follows
   `build-budget.tsv`: `scenario<TAB>metric<TAB>budget_ns<TAB>slack_pct<TAB>target_date<TAB>adr`.
   There is one row per metric: `latency.p999` for each of the five scenarios and `jitter.p999`
   for `supervisor_tick`. The checker reads it only in `--budget` mode, so `latency-baseline`'s
   report-only path stays intact. `target_date` is an ISO date or `-`; an expired row without an
   ADR column naming an existing decision fails, matching the dated-row rule.

2. **`budget_ns = ceil(baseline_p99_9_ns × (1 + slack_pct/100))` is computed once and stored
   directly.** The row keeps the number and the slack that produced it, so a reader can see both
   the ceiling and the tightening rule. `slack_pct` starts at 25 and may only decrease; the
   checker compares the working tree against the committed budget file (`--baseline` or `git
   show <ref>:quality/latency-budget.tsv`, default `HEAD`, like `check_ratchet.py`) and rejects
   an increase unless the row's `adr` names an existing ADR that mentions the gate. A new row
   may be created with the starting slack; after its first commit tightening is the recorded
   edit.

3. **Two-criteria regression rule with an explicit history artifact.**
   `quality/latency-history.tsv` is a non-committed nightly artifact with the header
   `# last_run<TAB>method<TAB>scenario<TAB>p99_9_ns<TAB>host<TAB>cpu` and one row per scenario
   per completed run, newest last. `check_latency.py --budget --history PATH` reads the current
   `quality/latency.tsv` plus the history: the **current window** is the median of p99.9 over
   the latest five runs of a scenario (the four previous runs plus the current run), the
   **previous window** is the median of the five runs immediately before those, and the gate
   fails when the current median exceeds the previous median by more than 15 % **and** by more
   than 2σ of the previous five runs. This needs nine prior runs plus the current run; fewer
   runs, a missing history file or a row with a different `method` fails with a diagnostic
   asking for a complete history or a fresh baseline. The deviation from P3-40's "OR" is
   deliberate: 2σ over five samples is ~1.5× the standard error, so either bound alone trips on
   ordinary variance; requiring both keeps a real regression (which moves both) and drops the
   flake.

4. **Absolute budget and regression are both hard failures.** Both are `FAIL` in the release
   bar; the difference is only in which number is compared. `SKIP` remains reserved for a
   missing current artifact; `--strict` turns that into a failure. A missing budget file is a
   configuration error (FAIL), not a skip.

5. **Injection lives in the harness.** The benchmark's `supervisor_tick` scenario reads
   `NEXIGEN_LATENCY_INJECT_NS` and sleeps that long inside the measured loop only when the
   harness option is built. No production code changes, so the test proves the gate works
   without shipping a delay switch. A normal run is unaffected and remains allocation-free.

6. **Metric ownership per ADR 0005.** `exec.supervisor.tick_jitter_us` is the single p99.9
   instrument for the tick path, owned by the `exec` module's `nexigen_exec_supervision`
   target and created on the execution-manager meter `exec`/`1.0.0` before the control
   transport opens (same registration site as `ExecutionManagerMetrics`, with provider
   histogram capacity reserved). It is a `MultiThreaded`/`Readable`/`Cumulative`
   `ExplicitBucketHistogram` with fixed microsecond bounds supplied at startup; each supervisor
   tick records its service duration in microseconds with no allocation, formatting, locks or
   virtual dispatch. Registration failure fails suite startup naming the instrument. No counter
   is added to `com` or `logging`, and the harness does not duplicate it; the benchmark's
   minimal suite leaves the instrument unregistered, so its allocation trap remains unchanged.
   Because the instrument adds a branch and a wait-free record on the shipped tick path,
   re-measure `supervisor_tick` with the instrument registered and record the result in
   ADR 0039 before fixing `budget_ns`; the budget's 30-day observation baseline SHALL come from
   the instrumented path if the shift is outside noise.

7. **The observation window is part of the change record.** ADR 0039 lists the dates, the run
   count, the observed p99.9 spread and the false-red count before the budget is enabled; a
   budget enabled without that evidence is rejected in review. The nightly job restores
   `quality/latency-history.tsv` from the Actions cache/artifact store, appends the validated
   current run, uploads the updated history, and then runs `check_latency.py --budget --history`
   after the schema/freshness check; pull-request jobs do not run the budget gate.

## Risks

- **Host noise drifts the series.** Mitigation: same-host rule, median of repeats, two
  non-overlapping 5-run windows, and a 25 % starting slack that can only shrink.
- **A method change invalidates the history.** Mitigation: the `method` column in both the
  current artifact and history; the checker refuses a regression comparison across differing
  methods and asks for a fresh baseline.
- **A missing history silently disables the regression rule.** Mitigation: `--budget` fails
  when the history has fewer than the required prior runs or a differing method; the nightly
  job persists the history before evaluating and uploads it even on failure.
- **The metric adds cost to the tick path.** Mitigation: ADR 0005 rules — no allocation, no
  formatting, no locks, no virtual dispatch; register at startup with fixed bounds and an
  allocation-trap test covers the recording call; the benchmark isolation test keeps the
  benchmark-only switch out of production targets.
- **The injection test becomes the only test of the rule.** Mitigation: the checker's
  `--self-test` covers the absolute rule, the two history windows (both bounds, only one
  bound, insufficient history, mixed method), the slack-increase and target-date rejections,
  and the binary-level injection test adds the end-to-end path.

## Verification

- `python3 cmake/check_latency.py --root . --self-test` covers the absolute rule, both
  regression bounds with synthetic history, the slack-increase and target-date rejections, and
  the method/history failures.
- `python3 cmake/check_latency.py --root . --budget --history quality/latency-history.tsv`
  passes on the captured observation series and fails on an injected breach.
- The injection run with `NEXIGEN_LATENCY_INJECT_NS` set to the baseline p99.9 doubles the
  measured value and the gate fails, naming the scenario, the budget and the measured value;
  loosening the budget makes it pass.
- `cmake/release_bar.py` reports `latency FAIL` on a breach and `latency PASS` otherwise;
  `tests/quality/latency_gate_test.py` and `nexigen_release_bar_selftest` cover the verdicts.
- The nightly job keeps the history and fails on a budget breach; a 30-day window with zero
  false reds is recorded in ADR 0039 before the change is archived.
