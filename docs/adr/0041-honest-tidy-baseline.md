# ADR 0041 — The clang-tidy baseline is pinned, counted and shrink-only

- **Status:** Accepted
- **Date:** 2026-12-14
- **Scope:** `cmake/check_tidy.py`, `cmake/tidy-baseline.tsv`,
  `cmake/tidy-toolchain.txt`, `.github/workflows/ci.yml`, `scripts/validate.sh`,
  `docs/agents/quality-gates.md`, `docs/adr/0012-clang-tidy-baseline.md`,
  `CHANGELOG.md`
- **Change:** `openspec/changes/honest-tidy-baseline`
- **Spec:** `quality/tidy-baseline`
- **Amends:** ADR 0012 (its expiry policy is unchanged; its grammar and stale rule
  are implemented as promised)
- **Gates:** `cmake/check_tidy.py`, `scripts/run-quality-gates.sh`,
  `scripts/validate.sh --tier tidy`

## Context

`cmake/tidy-baseline.tsv` had stopped being an honest debt record. Three defects
compounded:

1. **The analyzer was not pinned anywhere.** CI installed the Debian trixie
   package (`1:19.0-63`, LLVM 19.1.x) while the author machine ran LLVM 21.1.8,
   and the file could not say which one had accepted a row. Measured on the same
   tree, database and flags: LLVM 19.1.0 reports **481** distinct findings and
   LLVM 21.1.8 reports **395**.
2. **The file grew without review.** `extract-wire-module` changed 0 rows in
   `wire` yet added **242 rows** (368 → 610, removals 0), 51 of 58 touched files
   untouched by that change, every row carrying the copy-pasted reason
   `accepted at the release-bar introduction (quality-9-5)`.
3. **The documented stale rule was not implemented.** ADR 0012 promises that the
   gate "fails on an entry whose finding disappeared (stale entries must be
   deleted)"; `check_tidy.py` printed `baseline entry no longer observed` and
   passed.

The line-keyed grammar made all three worse: a row was `(path, line, check)`, so
a code shift orphaned the row (warning only) and a regeneration re-recorded the
same finding at its new line (duplicating it). The 610 rows collapsed to **161
distinct `(path, check)` groups** over 34 checks and 123 files — the same debt
described 3.8 times. 39 of the 60 groups whose row count differed from the
observed count held **exactly twice** the findings: `tests/core/core_test.cpp`
carried `performance-enum-size` at both line 108 and line 117, 90 lines apart.

## Decision

### D1. One pinned analyzer, recorded and enforced

`cmake/tidy-toolchain.txt`:

```
# package	version	expected_version_string
clang-tidy	19.1.0.1	LLVM version 19.1.0
```

The gate runs `clang-tidy --version`, extracts `(?:LLVM )?version X.Y.Z`,
compares it with the recorded string and **fails before analyzing** on a
mismatch, naming both versions and printing
`python3 -m venv .venv-tidy && .venv-tidy/bin/pip install clang-tidy==19.1.0.1`.
Write mode enforces the same pin before it can touch the file.

The pinned tool is the PyPI wheel `clang-tidy==19.1.0.1`, the same channel the
format job already uses for `clang-format==22.1.8`. *Rejected:* an apt pin such
as `clang-tidy=1:19.0-63` — Debian point releases move it and the pin rots.
*Rejected:* LLVM 21 — it is the analyzer that produced the unreviewed 242-row
refresh. *Rejected:* a major-only match — patch drift changes findings, which is
the defect being fixed.

### D2. Counted `(path, check)` rows

```
# path	check	count	deadline	reason
include/nexigen/app/telemetry_core.hpp	bugprone-unchecked-optional-access	7	2027-03-31	bugprone-review; ADR 0041
```

`count` is a positive integer and the gate likewise rejects duplicate
`(path, check)` rows, an unknown reason family, a reason that does not match its
check's family, a malformed or non-existent date, and trailing whitespace.

Findings are counted by **distinct `(path, line, check)` site**, then grouped by
`(path, check)`. This is not an optimization: clang-tidy reports a header finding
once per including translation unit (`include/nexigen/com/event/event.hpp` has 6
sites but 414 raw diagnostics), so counting occurrences would make the debt
depend on the number of TUs, and CMake's own build already moves TUs. ADR 0012
counted the same way ("368 distinct findings … 2 087 diagnostics in total").

### D3. Growth fails, shrink is the only edit

- `actual > count` → `tidy: new finding <path> <check> (N observed, M accepted)`, exit 1;
- `actual < count` → `tidy: stale row … ; shrink or delete the row`, exit 1;
- no finding at all → `tidy: stale row … ; delete the row`, exit 1;
- deadline passed → `tidy: expired row …`, exit 1;
- equal → pass.

This implements ADR 0012's stale rule for real. Line shifts no longer churn the
file; only a change in the finding count does, which is the review trigger. The
failure message repeats the five largest growth and stale rows so the next action
is visible without reading the whole list.

### D4. Check-family reasons

`--write-baseline` derives `reason` from the check prefix:

| Prefix | Reason |
|---|---|
| `clang-analyzer-security*`, `cert-*` | `security-review; ADR 0041` |
| `clang-analyzer-*` | `analyzer-review; ADR 0041` |
| `bugprone-*` | `bugprone-review; ADR 0041` |
| `performance-*` | `performance-review; ADR 0041` |
| anything else | `other-review; ADR 0041` |

The security row must win over the generic `clang-analyzer-` prefix. The deadline
stays **2027-03-31**; renewing a group is a new dated decision here.

### D5. Regeneration is explicit and reproducible

`--write-baseline` runs the analysis, writes one row per `(path, check)` sorted
by that key, prints `tidy: wrote N row(s) / M finding(s)`, and is never invoked
implicitly. A normal run only reads the file. The procedure:

```
python3 -m venv .venv-tidy
.venv-tidy/bin/pip install clang-tidy==19.1.0.1
# a fresh compilation database for the tree under review
python3 cmake/check_tidy.py --build-dir build-tidy --scope all \
    --clang-tidy .venv-tidy/bin/clang-tidy --write-baseline
```

### D6. The pinned analyzer parses precompiled headers from source

Discovered during implementation and decided here. A PCH records the branch of
the compiler that built it, and the pinned wheel is a vanilla LLVM build with an
empty branch. A distro-built PCH is therefore unreadable **even at the same
version**: a clang-21 PCH fails with `PCH file uses a newer PCH format that
cannot be read`, and an Ubuntu clang 19.1.7 PCH fails with `PCH file built from
a different branch ((20ubuntu4)) than the compiler ()`. Leaving the database
untouched would fail the CI tidy job on all 317 PCH-using translation units and
would make `scripts/validate.sh --tier tidy` unrunnable on a developer machine
whose compiler differs from the wheel.

The gate therefore rewrites a *copy* of `compile_commands.json` in a temporary
directory, dropping the `-include-pch <file>` pair while keeping CMake's
`-include <cmake_pch.hxx>` (whose only content is
`#include <nexigen/core/pch.hpp>`). The preprocessed input is identical, so the
analysis is unchanged, and it no longer depends on the compiler that built the
tree. The build itself keeps its PCH; only the analyzer's view of it changes.
The gate prints `parsed N precompiled header(s) from source` so the
substitution is never silent.

*Rejected:* configuring the tidy tree with `CMAKE_DISABLE_PRECOMPILE_HEADERS` —
it would need `tests/logging/iceoryx2_logger_test.cpp` to include
`<nlohmann/json.hpp>` (it currently relies on the PCH) and would slow the CI
build. *Rejected:* pinning the distro `clang-tidy` instead of the wheel — the pin
rots with point releases and a developer with a different compiler still cannot
run the gate.

### D7. One version, three call sites

- CI `tidy` job: unpinned apt `clang-tidy` removed; the job creates
  `$RUNNER_TEMP/tidy-venv`, installs `clang-tidy==19.1.0.1`, puts it on
  `$GITHUB_PATH` and prints its version. The apt `clang`/`clang++` stay for the
  build.
- `scripts/validate.sh --tier tidy`: forwards `NEXIGEN_CLANG_TIDY` to
  `--clang-tidy` when set, otherwise uses the `PATH` binary (which the version
  check then polices).
- `docs/agents/quality-gates.md`: states the pin, the install command, the
  version check and the count grammar.

### D8. No runtime surface

Tooling only: no library source, header, `.clang-tidy` check, scope or build
option changed. No layout, atomic, allocation or observability surface exists
here; the only "observable" output is the gate's own text.

## Measured delta: LLVM 19.1.0 vs LLVM 21.1.8

Same tree, same 448 translation units, same flags:

| check | 19.1.0 | 21.1.8 | delta |
|---|---:|---:|---:|
| bugprone-unchecked-optional-access | 214 | 145 | +69 |
| clang-analyzer-optin.core.EnumCastOutOfRange | 64 | 57 | +7 |
| clang-analyzer-unix.StdCLibraryFunctions | 18 | 12 | +6 |
| clang-analyzer-cplusplus.NewDeleteLeaks | 38 | 33 | +5 |
| clang-analyzer-unix.BlockInCriticalSection | 2 | 0 | +2 |
| bugprone-crtp-constructor-accessibility | 4 | 2 | +2 |
| clang-analyzer-core.CallAndMessage | 3 | 6 | −3 |
| clang-analyzer-security.ArrayBound | 0 | 2 | −2 |
| total | 481 | 395 | +86 |

The three largest deltas are `bugprone-unchecked-optional-access` (+69),
`clang-analyzer-optin.core.EnumCastOutOfRange` (+7) and
`clang-analyzer-unix.StdCLibraryFunctions` (+6), with
`clang-analyzer-cplusplus.NewDeleteLeaks` (+5) fourth. A 21-produced baseline
would under-accept 69 findings of the dominant check, which is why the pin is
the wheel and not the author's laptop.

## Review of the regeneration

| metric | before | after |
|---|---:|---:|
| baseline rows | 610 | 165 |
| accepted findings | 610 | 481 |
| distinct `(path, check)` groups | 161 | 165 |
| checks | 34 | 32 |
| files | 123 | 129 |

Every removed row is explained:

- 39 of the 60 shared groups held exactly twice their observed findings — the
  same site recorded before and after a line shift (the line-keying defect);
- 24 groups (49 rows) are not observed at `HEAD`: 16 are absent under both
  analyzers (deleted or renamed paths, e.g. `.../logging/detail/...` →
  `.../logging/...`) and 8 are LLVM-21-only findings the pin correctly drops.

Every added row is a real undercount at `HEAD` under the pinned analyzer:
28 groups (61 findings) that the old snapshot lacked, all absent under LLVM 21
and all observed under LLVM 19; the largest is
`tests/com/com_pubsub_test.cpp bugprone-unchecked-optional-access` (19 sites).

The 242 rows added by `extract-wire-module` were **not** 21-only noise: all 85
`(path, check)` groups they span are genuine findings under LLVM 21, 81 of 85
under LLVM 19 too. They were a genuine undercount at `HEAD`, inflated 3.8× by
being recorded per line on top of the surviving old rows.

The proof of the shrink-only rule on the real tree: raising one row's count by
one fails as a stale row (`7 observed, 8 accepted`), lowering it by one fails as
a new finding (`7 observed, 6 accepted`), and restoring the file passes with
`448 translation unit(s), 481 finding(s), 165 accepted row(s), 481 accepted
finding(s)`.

## Consequences

- The gate is deterministic: one analyzer version, enforced before analysis,
  with the install command in the message.
- The accepted set is countable, dated and shrink-only. Line drift no longer
  churns the file; a change in the finding count is the only review trigger.
- Regeneration prints what it wrote and is never implicit.
- A developer whose `clang-tidy` is not the pin gets a version error instead of a
  silently different baseline — intended, and the message names the fix.
- The wheel is x86_64-linux. Other platforms must use an `apt`/LLVM package whose
  `--version` matches the pin; the gate enforces the same rule, and the PCH
  substitution keeps the build compiler independent of the analyzer.
- ADR 0012's expiry policy stands unchanged: every row still expires on
  2027-03-31, and renewing a group is a new dated decision in this record.
- Triaging the 165 groups is a follow-up, not part of this change.
