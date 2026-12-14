# honest-tidy-baseline — measurements (task 1.1–1.3)

Host: Ubuntu 26.04, Python 3.14.8. Date: 2026-12-14.

## 1.1 The pin

```
python3 -m venv /tmp/opencode/tidy-pin
/tmp/opencode/tidy-pin/bin/pip install clang-tidy==19.1.0.1
/tmp/opencode/tidy-pin/bin/clang-tidy --version
```
prints exactly:

```
LLVM (http://llvm.org/):
  LLVM version 19.1.0
  Optimized build.
```

The version line to pin is `LLVM version 19.1.0`.

## Measurement database

`build-tidy` was configured with `clang++` 21 and carries a clang-21 PCH:
clang-tidy 19 fails 316 of 448 translation units with
`PCH file uses a newer PCH format that cannot be read`. No LLVM 19 compiler is
installed, so the PCH cannot be regenerated for the analyzer.

Measurement database `/tmp/opencode/db-pchfree/compile_commands.json` is
`build-tidy/compile_commands.json` with the `-Xclang -include-pch -Xclang <pch>`
pair removed (317 commands). The compilation unit still gets
`-Xclang -include -Xclang cmake_pch.hxx`, whose only content is
`#include <nexigen/core/pch.hpp>`, so the preprocessed source is unchanged while
the PCH is parsed instead of loaded. Result: 448 TUs, 0 analyze failures, 0
`clang-diagnostic-error` sites.

Findings are deduplicated by `(path, line, check)` before grouping, because
clang-tidy reports a header finding once per including translation unit
(`include/nexigen/com/event/event.hpp` has 6 distinct sites, reported 414 times
across the tree). That multiplicity is exactly what the counted grammar must not
record.

## 1.2 Pinned LLVM 19.1.0, `--scope all`

| metric | value |
|---|---|
| translation units | 448 |
| distinct findings `(path, line, check)` | 481 |
| distinct `(path, check)` groups | 165 |
| checks | 32 |
| files | 129 |
| current `tidy-baseline.tsv` | 610 line rows, 161 groups, 34 checks, 123 files |

Per-check totals, LLVM 19 (top):

| check | count |
|---|---|
| bugprone-unchecked-optional-access | 214 |
| clang-analyzer-optin.core.EnumCastOutOfRange | 64 |
| clang-analyzer-cplusplus.NewDeleteLeaks | 38 |
| bugprone-use-after-move | 33 |
| bugprone-implicit-widening-of-multiplication-result | 22 |
| clang-analyzer-unix.StdCLibraryFunctions | 18 |
| bugprone-suspicious-stringview-data-usage | 14 |
| performance-enum-size | 14 |
| bugprone-integer-division | 10 |
| performance-move-const-arg | 10 |

Delta against the current file (group level):

- 28 groups (61 findings) observed by 19 are absent from the file, and **all 28
  are also absent under 21**: they are the pinned analyzer's stricter findings,
  not a rename artefact. The single largest is
  `tests/com/com_test.cpp bugprone-unchecked-optional-access` (19 findings under
  19, none under 21).
- 24 groups (49 findings) in the file are not observed by 19; 16 of them are also
  not observed by 21 (deleted or renamed paths, e.g. `.../logging/detail/...` →
  `.../logging/...`), the other 8 are 21-only findings.
- 60 shared groups have a different count, and **39 of the 60 hold exactly twice
  the number of line rows**. Example: `tests/core/core_test.cpp` has
  `performance-enum-size` at both line 108 and line 117 — the same finding
  recorded before and after a code shift, 90 lines apart. This is the
  line-keying defect visible in the file itself: `extract-wire-module`
  re-recorded findings at their new lines instead of moving the rows.

### The 242 rows added by `extract-wire-module`

`git diff HEAD -- cmake/tidy-baseline.tsv` is exactly `+242 / -0` rows spanning
85 `(path, check)` groups. All 85 groups are genuine findings at HEAD under
LLVM 21, and 81 of 85 are also genuine under LLVM 19; the 4 groups that LLVM 19
does not report are 7 rows total. Conclusion: the 242 rows were **not** 21-only
noise and not a lie about the debt — they were a genuine undercount at HEAD
(the snapshot predated a batch of findings and several file renames), inflated
3.8× by being recorded per line on top of the surviving old rows.

## 1.3 LLVM 19.1.0 vs LLVM 21.1.8 on the same database

| metric | LLVM 19.1.0 | LLVM 21.1.8 |
|---|---|---|
| distinct findings | 481 | 395 |
| groups | 165 | 145 |
| checks | 32 | 33 |
| files | 129 | 111 |

Per-check difference (19 − 21), largest first:

| check | 19 | 21 | delta |
|---|---|---|---|
| bugprone-unchecked-optional-access | 214 | 145 | +69 |
| clang-analyzer-optin.core.EnumCastOutOfRange | 64 | 57 | +7 |
| clang-analyzer-unix.StdCLibraryFunctions | 18 | 12 | +6 |
| clang-analyzer-cplusplus.NewDeleteLeaks | 38 | 33 | +5 |
| clang-analyzer-unix.BlockInCriticalSection | 2 | 0 | +2 |
| bugprone-crtp-constructor-accessibility | 4 | 2 | +2 |
| bugprone-string-constructor | 2 | 1 | +1 |
| clang-analyzer-core.CallAndMessage | 3 | 6 | −3 |
| clang-analyzer-security.ArrayBound | 0 | 2 | −2 |
| clang-analyzer-core.NullDereference | 0 | 1 | −1 |
| everything else (22 checks) | | | 0 |

The three largest deltas are `bugprone-unchecked-optional-access` (+69),
`clang-analyzer-optin.core.EnumCastOutOfRange` (+7) and
`clang-analyzer-unix.StdCLibraryFunctions` (+6);
`clang-analyzer-cplusplus.NewDeleteLeaks` (+5) is the fourth and matches the
expected candidate list. The pinned analyzer is therefore strictly stricter than
the author laptop on the dominant check: a 21-produced baseline would
under-accept 69 `bugprone-unchecked-optional-access` findings.
