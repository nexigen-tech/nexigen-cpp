# Proposal

## Why

`latency-baseline` publishes the numbers but enforces nothing. A published p99.9 that nobody
compares is a dashboard, not a gate: a regression reaches `main` and the nightly artifact
records it until someone reads the file. This change turns the artifact into a budget with a
regression rule that fails the build, and it closes P3-40.

It starts only after the observation window: the budget's floor is the measured baseline, and
the regression rule has to be calibrated against real week-to-week noise, not against a guess.

## What Changes

- **Budgets in `quality/latency-budget.tsv`**, not in `quality/ratchet.tsv`. P3-40 proposed
  ratchet rows, but the ratchet grammar is percentage-only (`floor`/`target` in `[0, 100]`) and
  floor-oriented ("higher is better"); a latency budget is nanoseconds and "lower is better".
  `quality/build-budget.tsv` is the precedent for a metric family with its own rule set and its
  own checker, so the latency budget follows it:
  `scenario<TAB>metric<TAB>budget_ns<TAB>slack_pct<TAB>target_date<TAB>adr`.
- **Two rules in `cmake/check_latency.py --budget`:**
  - *absolute*: p99.9 > `budget_ns` fails;
  - *regression*: the 5-run median of p99.9 fails when it is worse than the previous 5-run
    median by more than **both** 15 % and 2σ of those five runs. P3-40 said "OR"; requiring
    both is a deliberate deviation, because either criterion alone fires on the noise floor
    (precedent P1-15).
- **The budget is `baseline × (1 + slack_pct)`** where `slack_pct` starts at 25 and can only
  shrink, in the same file, so tightening is a recorded edit.
- **The delay-injection test**: an environment-driven ×2 delay in the benchmark's
  `supervisor_tick` harness (benchmark-only, no production hook) must fail the gate; the test
  asserts the failure so the rule cannot silently stop working.
- **One observability metric** per ADR 0005: `exec.supervisor.tick_jitter_us` (p99.9) owned by
  `exec`, emitted by the runtime layer, with no duplicate counter in `com` or `logging`.
- **30-day evidence**: the change records the observation window (dates, run count, false reds)
  in ADR 0039 and only then is archived.

Non-goals: new scenarios (the five from `latency-baseline` are fixed), budgets for scenarios
without a stable baseline, and any change to production instrumentation.

## Capabilities

### Modified Capabilities

- `quality/latency`: the artifact stops being report-only. A measured budget gates a p99.9
  regression, and the release bar fails instead of reporting when the budget is exceeded.

## Impact

- **Files:** `quality/latency-budget.tsv` (new), `cmake/check_latency.py` (budget mode),
  `tests/quality/latency_gate_test.py`, `cmake/release_bar.py` (FAIL on budget breach),
  `benchmarks/latency/*` (injection hook in the harness only), `docs/adr/0039-*.md`,
  `docs/agents/quality-gates.md`, `CHANGELOG.md`, `TODO.md`.
- **CI:** the nightly job fails on a budget breach or a regression; pull requests are unaffected.
- **Performance / latency / memory:** one counter on the supervisor tick path, wait-free
  recording, no allocation and no formatting on the hot path (ADR 0005 rules).
- **Risk:** a budget tuned too tight turns the nightly red on host noise. Mitigation: the
  observation window, the two-criteria regression rule, and `slack_pct` frozen at the measured
  noise band.
