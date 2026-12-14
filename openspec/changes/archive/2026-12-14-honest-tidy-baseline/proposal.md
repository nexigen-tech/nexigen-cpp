# Proposal

## Why

`cmake/tidy-baseline.tsv` stopped being an honest debt record. Three defects compound:

1. **The tool is not pinned anywhere.** The CI `tidy` job installs `clang-tidy` from
   Debian trixie (`1:19.0-63`, LLVM 19.1.x), while a developer machine runs LLVM 21.1.8.
   The baseline is a line-keyed snapshot of *one* of those toolchains, so the same tree
   produces different findings depending on who runs the gate. There is no record of
   which version a row was accepted under.
2. **The baseline grew without review.** `extract-wire-module` changed 0 rows in the
   `wire` module yet added **242 rows** (368 → 610, removals 0). 51 of the 58 touched
   files were not modified by that change at all; every added row carries the same
   copy-pasted reason, `accepted at the release-bar introduction (quality-9-5)`. The
   rows were regenerated with LLVM 21 and absorbed silently into a pure move.
3. **The documented stale rule is not implemented.** ADR 0012 promises that the gate
   "fails on an entry whose finding disappeared"; `check_tidy.py` only prints
   `baseline entry no longer observed` and passes. A line-keyed row therefore dies
   silently when code moves, and dead rows can only accumulate.

The grammar makes the third defect worse: a row is keyed by `(path, line, check)`, so any
edit that shifts a line orphans the row (warning) and any regeneration that re-records the
same finding at the new line duplicates it. The current file is 610 line rows that collapse
to **161 distinct `(path, check)` groups** over 34 checks and 123 files — the same debt,
described 3.8 times.

Now is the right moment: the tree is green and the only recent change that touched the file
is the one whose rows are suspect, so the honest count can be established once, against a
pinned analyzer.

## What Changes

- **Pin the analyzer.** A new `cmake/tidy-toolchain.txt` records the exact package pin and
  the exact `--version` string. The gate refuses to run when the running `clang-tidy` does
  not match, and names the install command. The pinned tool is the PyPI wheel
  `clang-tidy==19.1.0.1` (`LLVM version 19.1.0`), the same channel the format job already
  uses for `clang-format==22.1.8`; it matches the LLVM 19 the CI image installs today.
- **Key the baseline by count, not by line.** The row becomes
  `path<TAB>check<TAB>count<TAB>deadline<TAB>reason`, where `count` is the number of
  accepted findings of that check in that file. Line drift no longer changes acceptance.
- **Make the baseline shrink-only for real.** More findings than the accepted count fails
  as a new finding; fewer fails as a stale row (the ADR 0012 rule, now implemented). The
  only way to change the total is a reviewed edit of the file.
- **Give every row a check-family reason.** The single generic string becomes one of
  `analyzer`, `bugprone`, `performance`, `security`, `other`, each naming the review rule
  and ADR 0041, so the debt is triageable by kind instead of by line number.
- **Regenerate under the pin.** `check_tidy.py --write-baseline` rebuilds the file from a
  real run under the pinned tool and prints the totals; the resulting diff is reviewed.
  The change records the LLVM 19 vs LLVM 21 delta, so the 242 rows either disappear
  (they were 21-only noise) or become an explicit, counted intake.
- **Wire the pin into CI, `scripts/validate.sh` and the docs.** The tidy job installs the
  wheel into a venv instead of an unpinned apt package; `validate.sh --tier tidy` forwards
  `NEXIGEN_CLANG_TIDY` when set; `docs/agents/quality-gates.md` states the install command.

Non-goals: fixing the accepted findings, enabling or disabling checks, changing the
`src|all` scope, adding per-module tidy budgets, or touching production code.

## Capabilities

### New Capabilities

- `quality/tidy-baseline`: the clang-tidy gate runs one pinned analyzer version, records
  accepted debt as counted `(path, check)` rows with deadlines and check-family reasons,
  fails on growth and on stale rows, and regenerates only through an explicit reviewed
  mode.

### Modified Capabilities

None. `quality/module-layering` and the other gate specs are unaffected; the analyzer's
check set (`.clang-tidy`) and the gate's file scope do not change.

## Impact

- **Performance / latency / memory:** none. The change touches a CI/developer-static-analysis
  gate; no library code, no runtime path, no allocation, no atomic, no layout.
- **Observability:** none. No metric, log event or span is added or changed.
- **CI:** the tidy job gains a venv and a pinned wheel install (one extra download, seconds)
  and its analyzer version becomes deterministic. Local runs must install the same pin; the
  gate's error message gives the exact command.
- **Debt:** the accepted total is re-established under the pin and becomes visible as counts.
  If LLVM 19 reports the same findings as LLVM 21 the total stays 610 but the file shrinks
  from 610 line rows to at most 161 count rows; if the 242 refreshed rows were 21-only, the
  total drops back toward 368. Either outcome is recorded in ADR 0041.
- **Risk:** a developer with LLVM 21 now gets a version error instead of a silently
  different baseline — intended, and the message names the fix. The wheel is x86_64-linux;
  other platforms must use an `apt`/LLVM package whose `--version` matches (the gate enforces
  the same rule). A triage of the 161 groups is a follow-up, not part of this change.
