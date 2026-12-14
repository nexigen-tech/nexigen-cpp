# Tasks

Build and test with `-j 64`. The gate work is Python plus CI YAML; the analyzer runs are the
slow part (`scripts/validate.sh --tier tidy --j 64`). The oracle is: the same findings under
the pinned tool produce the same baseline, and the gate fails on growth, on a stale row and
on a version mismatch.

## 1. Measure the pinned tool against the current tree

- [x] 1.1 Install the pin in a throwaway venv (`python3 -m venv /tmp/tidy-pin && /tmp/tidy-pin/bin/pip install clang-tidy==19.1.0.1`), confirm it prints `LLVM version 19.1.0`, and record the exact string.
- [x] 1.2 Run the current gate with the pinned binary over the existing `build-tidy` database (`check_tidy.py --build-dir build-tidy --scope all --clang-tidy /tmp/tidy-pin/bin/clang-tidy`, or the pre-change script with `PATH` prefixed) and record: total findings, distinct `(path, check)` groups, per-check totals, and the delta against the current 610-row file. Verify the delta explains the 242 rows added by `extract-wire-module` (21-only noise, or genuine undercount).
- [x] 1.3 Run the same measurement with the local LLVM 21.1.8 and record the per-check difference in ADR 0041. Verify the three largest deltas are named (expected candidates: `bugprone-unchecked-optional-access`, `clang-analyzer-optin.core.EnumCastOutOfRange`, `clang-analyzer-cplusplus.NewDeleteLeaks`).

## 2. Pin the toolchain

- [x] 2.1 Add `cmake/tidy-toolchain.txt` with the header `# package<TAB>version<TAB>expected_version_string` and the row `clang-tidy<TAB>19.1.0.1<TAB>LLVM version 19.1.0`. Verify the gate reads it and rejects an unknown field count.
- [x] 2.2 In `.github/workflows/ci.yml`, make the `tidy` job create `$RUNNER_TEMP/tidy-venv`, `pip install clang-tidy==19.1.0.1` from it, put the venv on `PATH` and print `clang-tidy --version`; keep the apt `clang`/`clang++` for the build (LLVM 19). Verify the job YAML parses and the version line appears in the job log.
- [x] 2.3 In `scripts/validate.sh --tier tidy`, forward `NEXIGEN_CLANG_TIDY` to `--clang-tidy` when set, and verify a run with the variable unset still uses the `PATH` binary and fails with the version message when it is 21.

## 3. Rewrite the baseline grammar and matching

- [x] 3.1 Change `load_entries` to the `path<TAB>check<TAB>count<TAB>deadline<TAB>reason` grammar: reject a non-positive count, a duplicate `(path, check)` row, an unknown reason family, a malformed deadline and a trailing-whitespace line. Verify with `--self-test` cases for each.
- [x] 3.2 Group observed findings by `(path, check)` and implement D3: growth fails as a new finding with both counts, a shortfall fails as a stale row, an absent finding fails as a row to delete, and an expired row fails. Verify each branch in `--self-test` with synthetic baselines and finding lists.
- [x] 3.3 Add the version check: parse `(LLVM )?version X.Y.Z` from `clang-tidy --version`, compare with `cmake/tidy-toolchain.txt`, and fail before analysis with the install command on mismatch. Verify with an injected version string in `--self-test` and with the real 21.1.8 binary.
- [x] 3.4 Add `--clang-tidy PATH` (default `clang-tidy`) and use it in `run_one`; add `--write-baseline` that writes counted rows sorted by `(path, check)` with the D4 family reasons and prints the row and finding totals. Verify write mode refuses to write on a version mismatch and that a normal run never writes.
- [x] 3.5 Keep the run output useful: print `tidy: N translation unit(s), M finding(s), K accepted rows, T accepted findings` and list the largest stale/growth rows in the failure message. Verify the numbers add up on a full run.

## 4. Regenerate and review the baseline

- [x] 4.1 Run `check_tidy.py --write-baseline` under the pinned analyzer over `--scope all` and replace `cmake/tidy-baseline.tsv`. Verify the file has one row per `(path, check)`, no line column, the D4 reasons and the 2027-03-31 deadline, and that the printed finding total equals task 1.2.
- [x] 4.2 Review the diff: every removed row must be explained by the line-keying (same path/check still present as a count) or by a 21-only finding; every added row must be a real undercount at HEAD. Record the counts (`rows before 610 / after N`, `findings before 610 / after M`) in ADR 0041.
- [x] 4.3 Prove the shrink-only rule on the real tree: temporarily raise one row's count by one and verify the gate fails as a stale row; temporarily add one to a count and verify a new-finding failure; restore the file and verify the gate passes.

## 5. Documentation and decision record

- [x] 5.1 Write `docs/adr/0041-honest-tidy-baseline.md`: the three defects, the measured LLVM 19 vs 21 delta, the pin and why the wheel rather than apt, the count grammar, the stale-is-error rule (implementing ADR 0012's promise), the reason families, and the regeneration procedure. Reference ADR 0012 as amended, not superseded in its expiry policy.
- [x] 5.2 Update `docs/agents/quality-gates.md` (the clang-tidy section: pin, install command, version check, count grammar, stale failure) and `cmake/check_tidy.py`'s module docstring; update `CHANGELOG.md`. Verify `check_vocabulary.py` and the docs gates pass.
- [x] 5.3 Update `docs/adr/0012-clang-tidy-baseline.md` with a pointer to ADR 0041 for the grammar and stale rule; do not rewrite its history.

## 6. Verify and close

- [x] 6.1 Run `python3 cmake/check_tidy.py --self-test` and `scripts/validate.sh --tier tidy --j 64` with the pin; verify green and the printed totals match the baseline.
- [x] 6.2 Run `scripts/run-quality-gates.sh` and `openspec validate honest-tidy-baseline --strict`; verify all green. Confirm no library source, header or `.clang-tidy` check changed (`git diff --stat` limited to the gate, the baseline, the toolchain file, CI, scripts and docs).
- [x] 6.3 Run `graphify update .`, then `openspec archive honest-tidy-baseline` and verify the delta syncs into `openspec/specs/quality/tidy-baseline/spec.md`.
