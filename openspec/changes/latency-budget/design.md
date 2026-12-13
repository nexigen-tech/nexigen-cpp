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

## Goals / Non-Goals

**Goals:**

- A breach that a human would call a regression fails the build; noise does not.
- Tightening the budget is a one-line, recorded edit with a date.
- The gate proves itself: the injection test fails when the rule is active and passes when the
  budget is loosened.

**Non-Goals:**

- No new scenario, no change to the measurement method (the `method` column already guards it).
- No budget for a scenario lacking 30 days of a stable series.
- No replacement of `quality/ratchet.tsv`; it keeps owning the ratios and scores it already
  owns.

## Decisions

1. **Own file, own checker mode.** `quality/latency-budget.tsv` follows `build-budget.tsv`:
   `scenario<TAB>metric<TAB>budget_ns<TAB>slack_pct<TAB>target_date<TAB>adr`. The checker reads
   it only in `--budget` mode, so `latency-baseline`'s report-only path stays intact.

2. **`budget_ns = baseline_median × (1 + slack_pct/100)` is computed, not stored twice.** The
   file stores the baseline-derived budget directly (one number per row) plus the slack that
   produced it, so a reader can see both the number and the rule that set it; `slack_pct` may
   only decrease, and the checker rejects an increase unless the ADR column names a decision.

3. **Two-criteria regression rule.** Fail when the 5-run median of p99.9 exceeds the previous
   5-run median by more than 15 % **and** by more than 2σ of those five runs. The deviation from
   P3-40's "OR" is deliberate: 2σ over five samples is ~1.5× the standard error, so on a quiet
   host either bound alone trips on ordinary variance; requiring both keeps a real regression
   (which moves both) and drops the flake.

4. **Absolute budget is a hard failure, regression is a hard failure.** Both are `FAIL` in the
   release bar; the difference is only in which number is compared. `SKIP` remains reserved for
   a missing artifact, and `--strict` turns that into a failure.

5. **Injection lives in the harness.** The benchmark's `supervisor_tick` reads
   `NEXIGEN_LATENCY_INJECT_NS` and sleeps that long inside the measured loop. No production code
   changes, so the test proves the gate works without shipping a delay switch.

6. **Metric ownership per ADR 0005.** `exec.supervisor.tick_jitter_us` is the single p99.9
   instrument for the tick path, owned by `exec`, recorded wait-free in the runtime layer. No
   counter is added to `com` or `logging`, and the harness does not duplicate it.

7. **The observation window is part of the change record.** ADR 0039 lists the dates, the run
   count and the false-red count before the budget is enabled; a budget enabled without that
   evidence is rejected in review.

## Risks

- **Host noise drifts the series.** Mitigation: same-host rule, median of repeats, 5-run median,
  and a 25 % starting slack that can only shrink.
- **A method change invalidates the history.** Mitigation: the `method` column; the checker
  refuses a regression comparison across different `method` values and asks for a fresh
  baseline.
- **The metric adds cost to the hot path.** Mitigation: ADR 0005 rules — no allocation, no
  formatting, no locks, no virtual dispatch; an allocation-trap test covers the recording call.
- **The injection test becomes the only test of the rule.** Mitigation: the checker's
  `--self-test` covers both rules with synthetic series, and the injection test adds the
  end-to-end path.

## Verification

- `python3 cmake/check_latency.py --root . --budget` passes on the captured series.
- The injection run with `NEXIGEN_LATENCY_INJECT_NS` set to the baseline p99.9 doubles the
  measured value and the gate fails, naming the scenario, the budget and the measured value.
- `python3 cmake/check_latency.py --root . --self-test` covers the absolute rule, the
  two-criteria regression rule, the slack-increase rejection and the method mismatch.
- `cmake/release_bar.py` reports `latency FAIL` on a breach and `latency PASS` otherwise.
- A 30-day window with zero false reds is recorded in ADR 0039 before the change is archived.
