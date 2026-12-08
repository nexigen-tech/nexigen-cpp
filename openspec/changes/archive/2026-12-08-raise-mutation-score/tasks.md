# Tasks

## 1. Fix the Mull parsing and re-measure

- [x] 1.1 Inspect `mull-runner` output for one module (build the mutation tree, run `mull-runner` on `nexigen_core_tests`, capture the log) and identify the exact "killed/total" line format. Verify the current `Killed mutants (X/Y)` regex in `scripts/run-mutation.sh` does not match it.
- [x] 1.2 Correct the `mutants`/`killed` extraction in `scripts/run-mutation.sh` to parse the actual Mull format, keeping the 0-score fallback on unparsable output. Verify `scripts/run-mutation.sh build/mutation` writes non-zero `mutants` and `killed` for `core`, `chrono`, and `com`.
- [x] 1.3 Re-run Mull over the three modules and confirm `quality/mutation.tsv` now has honest `mutants`/`killed`/`score` rows. Verify each module's score is above 65 %.

## 2. Raise the floors and verify the gate

- [x] 2.1 Raise the `mutation.score` floor for `core`, `chrono`, and `com` from 0.0 to 65.0 in `quality/ratchet.tsv`. Verify `python3 cmake/check_ratchet.py --root .` accepts the rise.
- [x] 2.2 Run `python3 cmake/check_mutation.py --root .` and confirm it passes with the new floors and the fresh report. Verify no "below the floor" or "older than seven days" errors.

## 3. Fix-on-failure (only if a module is under 65 %)

- [x] 3.1 If the honest re-measure shows `core`, `chrono`, or `com` below 65 %, add or strengthen unit tests that kill surviving mutants until the module reaches 65 %. Verify the module's score rises above 65 % in `quality/mutation.tsv`.
- [x] 3.2 For genuinely equivalent mutants that no test can kill, trim them and record the module and reason in an ADR. Verify `check_mutation.py` passes and the ADR names the gate.

## 4. Close out quality-9-5

- [x] 4.1 Mark `quality-9-5` task 8.3 complete after the floors are raised and the gate passes. Verify `openspec list` shows `quality-9-5` at 66/67 with only task 5.2 open.
