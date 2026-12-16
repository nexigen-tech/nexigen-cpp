# Tasks

Build with `-j 64` when compiling the metric/benchmark changes. Update Doxygen comments in
every touched header and the metric entry in `docs/architecture.md`.

## 0. Observation window (precondition)

- [x] 0.1 Confirm `latency-baseline` is archived and that the nightly job has at least 30
  consecutive runs with zero false reds; `quality/latency.tsv` is a non-committed nightly
  artifact, so record the evidence from the nightly artifacts/history in ADR 0039 (dates, run
  count, observed p99.9 spread and false-red count). Verify the spread is narrower than the
  proposed 25 % slack, otherwise raise `slack_pct` before enabling the gate.
- [x] 0.2 Verify the series and its history use a single `method` value per scenario; a method
  change since the baseline means a fresh observation window.

## 1. Budget and history files

- [x] 1.1 Add `quality/latency-budget.tsv` with the header
  `# scenario<TAB>metric<TAB>budget_ns<TAB>slack_pct<TAB>target_date<TAB>adr` and one row per
  `(scenario, metric)`: `latency.p999` for all five scenarios and `jitter.p999` for
  `supervisor_tick` (six rows). Set `slack_pct = 25`; use the ADR 0038 baseline values
  (`supervisor_tick` 431 ns, `com_publish_receive` 550 ns, `logging_emit_drain` 314010 ns,
  `recorder_capture_pwrite` 14562 ns, `waitset_try_wait_drain` 5148 ns) as the initial
  candidate, then replace them with the observation baseline from the instrumented path
  recorded in ADR 0039 (see 4.1) and set `budget_ns = ceil(baseline_p99_9_ns × 1.25)`;
  `target_date` an ISO date or `-`, and `adr` naming ADR 0039 when required. Verify the
  checker reads the file and prints the computed slack.
- [x] 1.2 Reject a `slack_pct` increase against the committed budget file (`HEAD` or
  `--baseline`, mirroring `check_ratchet.py`) unless the row's `adr` names an existing ADR
  that mentions the gate, and reject an expired `target_date` without such an ADR. Verify both
  with temporary copies/fixtures.
- [x] 1.3 Define `quality/latency-history.tsv` as a non-committed nightly artifact with header
  `# last_run<TAB>method<TAB>scenario<TAB>p99_9_ns<TAB>host<TAB>cpu`, one row per scenario per
  completed nightly run, newest last. Verify the checker can load it with `--history` and that
  a missing/short mixed-method history produces a non-zero diagnostic asking for a complete
  history or a fresh baseline.

## 2. Enforcement and history maintenance

- [x] 2.1 Implement `check_latency.py --budget` with the absolute rule (p99.9 > `budget_ns`
  fails) and the two-criteria regression rule over `quality/latency-history.tsv`: current
  window = median of the latest five runs (four previous + current), previous window = median
  of the five runs immediately before; fail only when the current median exceeds the previous
  median by both >15 % and >2σ of the previous five runs. Require the nine prior runs and a
  single matching `method`; verify with synthetic history in `--self-test`.
- [x] 2.2 Refuse a regression comparison across different `method` values (current artifact or
  history) and ask for a fresh baseline; verify the error names both methods.
- [x] 2.3 Wire `cmake/release_bar.py` to `FAIL` on a budget breach or missing budget file,
  `PASS` otherwise, `SKIP` only for an absent current artifact; verify all verdicts and keep
  the report-only baseline path for the non-budget checker.
- [x] 2.4 Extend `tests/quality/latency_gate_test.py` with the absolute breach, the regression
  breach, the both-criteria pass on noise, the one-bound-pass case, the insufficient-history
  and mixed-method failures, the slack increase and the expired `target_date`, and update
  `cmake/release_bar.py --self-test` for the new verdicts. Verify all pass and
  `check_traceability.py` remains green.
- [x] 2.5 Update `.github/workflows/ci.yml` `latency-nightly` to restore the previous
  `quality/latency-history.tsv` (Actions cache or artifact store), append the validated current
  run, upload/save the updated history even on failure, and run
  `python3 cmake/check_latency.py --root . --budget --history quality/latency-history.tsv`
  after the schema/freshness check. Verify a breach/regression fails the nightly job while pull
  requests do not run the budget gate.

## 3. The gate proves itself

- [x] 3.1 Add `NEXIGEN_LATENCY_INJECT_NS` to the benchmark `supervisor_tick` loop (benchmark
  harness only, no production hook). Verify a normal run is unaffected and its allocation trap
  remains clean.
- [x] 3.2 Run the injection at the baseline p99.9 value and verify the gate fails naming
  `supervisor_tick`, the budget and the measured value; loosen the budget and verify it passes.
  Record both runs in the change.

## 4. Observability

- [x] 4.1 Add `exec.supervisor.tick_jitter_us` in the `nexigen_exec_supervision` suite
  supervisor (`src/exec/suite/suite_supervisor.cpp` / `ExecutionManagerMetrics` surface): a
  `MultiThreaded`/`Readable`/`Cumulative` `ExplicitBucketHistogram` with fixed microsecond
  bounds on meter `exec`/`1.0.0`, registered before the control transport opens (reserve
  provider histogram capacity; fail startup naming the instrument on failure). Record the
  supervisor tick service duration in microseconds on every tick with no allocation,
  formatting, locks or virtual dispatch; add an allocation-trap test covering the recording
  call and verify `com`/`logging` add no duplicate counter and the benchmark harness registers
  no instrument. Re-measure `supervisor_tick` with the instrument registered and record the
  shift in ADR 0039; if it is outside noise, use the fresh observed baseline for the budget
  and observation evidence.
- [x] 4.2 Update `docs/architecture.md` (exec metric map/diagram), `GLOSSARY.md` and
  `GLOSSARY_RUS.md` with the metric, its unit, instrument and single `exec` owner; record the
  ownership decision in ADR 0039 (ADR 0005 rule 4; there is no metric-index list to edit in
  ADR 0005).

## 5. Close out

- [x] 5.1 Write `docs/adr/0039-latency-budget.md`: the budget values, the 30-day evidence and
  history source, the two-criteria deviation from P3-40 and its reason, the 5-run history
  window, the tightening/target-date rule, the metric ownership and the nightly job wiring.
- [x] 5.2 Update `docs/agents/quality-gates.md` (gate table row and latency section: budget
  mode, history file, release-bar verdict, nightly job), `TODO.md` (close P3-40 with the
  outcome), and `CHANGELOG.md`; verify the document facts/links stay coherent.
- [x] 5.3 Run `python3 cmake/check_latency.py --root . --self-test`,
  `python3 cmake/check_latency.py --root . --budget --history quality/latency-history.tsv`,
  `tests/quality/latency_gate_test.py`, the injection test,
  `python3 cmake/release_bar.py --self-test`, `scripts/run-quality-gates.sh`,
  `python3 cmake/release_bar.py --strict` with the required artifacts, and
  `python3 cmake/check_architecture_docs.py --root .`; verify all green, then
  `graphify update .`, `openspec validate latency-budget --strict`, and
  `openspec archive latency-budget` after review.

## Workflow follow-up

- Archive the change only after the 30-day observation evidence is recorded in ADR 0039 and
  the nightly job has produced the budget/history artifacts; verify the synced
  `quality/latency` and `exec/execution-time-supervision` specs and traceability remain valid.
- Do not lower `quality/ratchet.tsv` floors for this change; the latency budget lives in its
  own file and ceiling rules.
