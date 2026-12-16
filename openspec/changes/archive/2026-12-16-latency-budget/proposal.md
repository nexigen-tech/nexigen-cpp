# Proposal

## Why

`latency-baseline` publishes the numbers but enforces nothing. A published p99.9 that nobody
compares is a dashboard, not a gate: a regression reaches `main` and the nightly artifact
records it until someone reads the file. This change turns the artifact into a budget with a
regression rule that fails the build, and it closes P3-40.

It starts only after the observation window: the budget's floor is the measured baseline, and
the regression rule has to be calibrated against real week-to-week noise, not against a guess.
`quality/latency.tsv` is a nightly artifact and is never committed; the regression rule
therefore also needs a non-committed history artifact maintained by the nightly job.

## What Changes

- **Budgets in `quality/latency-budget.tsv`**, not in `quality/ratchet.tsv`. P3-40 proposed
  ratchet rows, but the ratchet grammar is percentage-only (`floor`/`target` in `[0, 100]`) and
  floor-oriented ("higher is better"); a latency budget is nanoseconds and "lower is better".
  `quality/build-budget.tsv` is the precedent for a metric family with its own rule set and its
  own checker, so the latency budget follows it:
  `scenario<TAB>metric<TAB>budget_ns<TAB>slack_pct<TAB>target_date<TAB>adr`.
  It records one row per metric: `latency.p999` for all five scenarios and `jitter.p999` for
  `supervisor_tick`. `budget_ns` is the rounded-up baseline-derived ceiling
  (`ceil(baseline_p99_9_ns × (1 + slack_pct/100))`); `slack_pct` starts at 25 and can only
  shrink, and `target_date` is the review/tightening deadline (`-` or an ISO date).
- **Two rules in `cmake/check_latency.py --budget`:**
  - *absolute*: p99.9 > `budget_ns` fails;
  - *regression*: the 5-run median of p99.9 fails when it is worse than the previous 5-run
    median by more than **both** 15 % and 2σ of those five runs. P3-40 said "OR"; requiring
    both is a deliberate deviation, because either criterion alone fires on the noise floor
    (precedent P1-15). The current window is the latest five nightly runs (including the
    current one), the previous window is the five runs before it; a differing `method`, an
    insufficient history or a `slack_pct` increase without an ADR fails the gate rather than
    silently passing.
- **Run history in `quality/latency-history.tsv`:** the nightly job restores the previous
  history, appends the validated current run, and uploads/persists it; the checker reads it in
  `--budget` mode to compute the two 5-run windows. The single-run `quality/latency.tsv` schema
  and report-only mode stay intact. `slack_pct` is compared with the committed budget file
  (`HEAD` or `--baseline`, mirroring the ratchet rule), and an expired `target_date` requires
  an ADR decision on the row.
- **The delay-injection test**: an environment-driven ×2 delay in the benchmark's
  `supervisor_tick` harness (benchmark-only, no production hook) must fail the gate; the test
  asserts the failure so the rule cannot silently stop working.
- **One observability metric** per ADR 0005: `exec.supervisor.tick_jitter_us` (tick service
  duration, p99.9 snapshot from a cumulative `ExplicitBucketHistogram`) owned by the
  `exec`/`nexigen_exec_supervision` suite supervisor, registered before the control transport
  opens, recorded wait-free with no allocation, formatting or lock, and with no duplicate
  counter in `com` or `logging`.
- **30-day evidence**: the change records the observation window (dates, run count, false
  reds) in ADR 0039 and only then is archived.

Non-goals: new scenarios (the five from `latency-baseline` are fixed), budgets for scenarios
without a stable baseline, and any change to production instrumentation beyond the one
supervisor-tick histogram.

## Capabilities

### Modified Capabilities

- `quality/latency`: the artifact stops being report-only. A measured budget gates a p99.9
  regression, a history-backed regression window and the nightly job enforce the budget, and
  the release bar fails instead of reporting when the budget is exceeded.
- `exec/execution-time-supervision`: the suite supervisor adds the single
  `exec.supervisor.tick_jitter_us` p99.9 histogram, registered before transport open and
  wait-free on the tick path.

## Impact

- **Files:** `quality/latency-budget.tsv` (new), `quality/latency-history.tsv` (nightly
  artifact, not committed), `cmake/check_latency.py` (budget/history mode),
  `tests/quality/latency_gate_test.py`, `cmake/release_bar.py` (FAIL on budget breach),
  `benchmarks/latency/*` (injection hook in the harness only),
  `src/exec/suite/suite_supervisor.cpp`,
  `include/nexigen/exec/control/execution_manager_metrics.hpp` (+ implementation) and
  `exec` tests, `.github/workflows/ci.yml` (`latency-nightly` history cache + budget step),
  `docs/adr/0039-latency-budget.md`, `docs/agents/quality-gates.md`, `docs/architecture.md`
  (exec metric map), `GLOSSARY.md`/`GLOSSARY_RUS.md`, `CHANGELOG.md`, `TODO.md`.
- **CI:** the nightly job keeps the run history and fails on a budget breach or regression;
  pull requests are unaffected.
- **Performance / latency / memory:** one histogram instrument on the supervisor tick path,
  wait-free recording, no allocation and no formatting on the hot path (ADR 0005 rules); the
  benchmark harness registers no instrument so its allocation trap is unchanged.
- **Risk:** a budget tuned too tight turns the nightly red on host noise. Mitigation: the
  observation window, the two-criteria regression rule, the history window, and `slack_pct`
  frozen at the measured noise band.
