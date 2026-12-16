# Tasks

## 0. Observation window (precondition)

- [ ] 0.1 Confirm `latency-baseline` is archived and `quality/latency.tsv` exists for at least 30 consecutive nightly runs with zero false reds; record the dates, the run count and the observed p99.9 spread. Verify the spread is narrower than the proposed 25 % slack, otherwise raise `slack_pct` before enabling the gate.
- [ ] 0.2 Verify the series uses a single `method` value; a method change since the baseline means a fresh window.

## 1. Budget file

- [ ] 1.1 Add `quality/latency-budget.tsv` with the header `# scenario	metric	budget_ns	slack_pct	target_date	adr` and one row per scenario (`latency.p999` for all five, `jitter.p999` for `supervisor_tick`), budget = measured baseline × 1.25. Verify the checker reads it and prints the computed slack.
- [ ] 1.2 Reject a `slack_pct` increase unless the row names an ADR, mirroring the ratchet's rule. Verify with a temporary copy.

## 2. Enforcement

- [ ] 2.1 Implement `check_latency.py --budget`: absolute rule (p99.9 > budget fails) and the two-criteria regression rule over the previous five runs. Verify both with synthetic series in `--self-test`.
- [ ] 2.2 Refuse a regression comparison across different `method` values and ask for a fresh baseline. Verify the error names both methods.
- [ ] 2.3 Wire `cmake/release_bar.py` to `FAIL` on a breach, `PASS` otherwise, `SKIP` only for an absent artifact. Verify all three verdicts.
- [ ] 2.4 Extend `tests/quality/latency_gate_test.py` with the absolute breach, the regression breach, the both-criteria pass on noise, the slack increase and the method mismatch. Verify all pass.

## 3. The gate proves itself

- [ ] 3.1 Add `NEXIGEN_LATENCY_INJECT_NS` to the harness `supervisor_tick` loop (benchmark-only). Verify a normal run is unaffected.
- [ ] 3.2 Run the injection at the baseline p99.9 value and verify the gate fails naming `supervisor_tick`, the budget and the measured value; loosen the budget and verify it passes. Record both runs in the change.

## 4. Observability

- [ ] 4.1 Register `exec.supervisor.tick_jitter_us` (p99.9) in the `exec` runtime layer per ADR 0005: wait-free recording, no allocation, no formatting, no duplicate counter in `com`/`logging`. Verify an allocation-trap test covers the recording call.
- [ ] 4.2 Update ADR 0005's metric index and `GLOSSARY.md`/`GLOSSARY_RUS.md` with the metric and its owner.

## 5. Close out

- [ ] 5.1 Write `docs/adr/0039-latency-budget.md`: the budget values, the 30-day evidence, the two-criteria deviation from P3-40 and its reason, and the tightening rule.
- [ ] 5.2 Update `docs/agents/quality-gates.md` (the gate now fails, not reports), `TODO.md` (P3-40 closed) and `CHANGELOG.md`.
- [ ] 5.3 Run `scripts/run-quality-gates.sh`, the gate self-test, the injection test and `python3 cmake/release_bar.py`. Verify all green, then `graphify update .` and `openspec archive latency-budget`.
