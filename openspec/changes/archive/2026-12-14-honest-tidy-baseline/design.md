# Design

## Context

See `proposal.md` for the measurements. Facts that shape the approach:

- `cmake/check_tidy.py` (245 lines) parses
  `path<TAB>line<TAB>check<TAB>deadline<TAB>reason`, runs `clang-tidy -p <build> --quiet`
  per translation unit from the compilation database, and compares exact
  `(path, line, check)` keys. Unmatched baseline entries only warn; expired ones fail.
- `check_tidy.py` writes `--quiet` stdout to a per-TU log; finding parsing is the
  `DIAGNOSTIC` regex over `include/`, `src/`, `tests/`, `tools/` paths. There is no
  version check and no `--clang-tidy` path.
- ADR 0012 (the original baseline decision) already states "fails on an entry whose
  finding disappeared (stale entries must be deleted)". The implementation does not.
- CI (`tidy` job) builds in the `gcc:15` image (Debian trixie) and installs unpinned
  `clang-tidy`; Debian trixie resolves it to LLVM 19.1.x. The author machine runs
  `Ubuntu LLVM version 21.1.8`. The format job already pins its LLVM tool from PyPI
  (`clang-format==22.1.8`), so a pip pin is an established pattern here.
- The PyPI wheel `clang-tidy==19.1.0.1` is verified on this host: it installs and reports
  `LLVM version 19.1.0`. The same minor as the CI image, and an exact pin both sides can
  install.
- Today's file is 610 line rows, 161 distinct `(path, check)` groups, 34 checks, 123
  files, one reason string and one deadline.

## Goals / Non-Goals

**Goals:**

- One analyzer version, recorded and enforced, so a baseline is reproducible.
- Accepted debt keyed by `(path, check)` count and shrink-only, as ADR 0012 intended.
- Reasons that name a check family and a review rule, not a copy-pasted sentence.
- A regeneration path that is explicit and prints the totals it writes.

**Non-Goals:**

- Fixing findings, changing `.clang-tidy` check selection, or changing the `src|all` scope.
- A per-module tidy budget in `quality/ratchet.tsv`; the count-keyed baseline with the
  stale rule already makes the total shrink-only.
- Keying rows by symbol, severity or column; `(path, check)` is the stable unit.

## Decisions

### D1. Pin the analyzer to the PyPI wheel `clang-tidy==19.1.0.1` (LLVM 19.1.0)

`cmake/tidy-toolchain.txt` holds three fields:
`package<TAB>version<TAB>expected_version_string`, for example
`clang-tidy\t19.1.0.1\tLLVM version 19.1.0`. The gate runs `clang-tidy --version`,
extracts the version with `(LLVM )?version (\d+\.\d+\.\d+)`, and fails before analyzing when
it differs from the recorded string, printing the install command
(`python3 -m venv .venv-tidy && .venv-tidy/bin/pip install clang-tidy==19.1.0.1`).

*Rejected:* an apt pin such as `clang-tidy=1:19.0-63` — Debian point releases move the
version and the pin rots. *Rejected:* LLVM 21 — that is the analyzer that produced the
unreviewed 242-row refresh; accepting its findings would grow the debt, not account for it.
*Rejected:* a major-only match (`19`) — patch drift changes analyzer findings, which is the
defect being fixed.

### D2. Baseline grammar: counted `(path, check)` rows

```
# path	check	count	deadline	reason
include/nexigen/app/telemetry_core.hpp	bugprone-unchecked-optional-access	17	2027-03-31	bugprone-review; ADR 0041
```

`count` is a positive integer. The parser rejects zero, negative, duplicate `(path, check)`
rows and unknown reason families. The 610 current line rows collapse to at most 161 rows,
which is the same debt with a stable identity.

### D3. Growth fails, shrink is the only edit (ADR 0012 rule, implemented)

Actual findings are grouped by `(path, check)` and compared with the accepted count:

- `actual > count` → `tidy: new finding <path> <check> (N actual, M accepted)` and exit 1;
- `actual < count` → `tidy: stale row <path> <check> (N actual, M accepted); shrink or delete
  the row` and exit 1;
- `actual == count` → pass, subject to the row deadline;
- a row with no finding at all is stale and must be deleted, as ADR 0012 states.

Line shifts no longer create stale rows, so ordinary edits do not churn the file; only a
change in the finding count does, which is exactly the review trigger.

### D4. Check-family reasons

`--write-baseline` derives the reason from the check prefix:

| Prefix | Reason |
|---|---|
| `clang-analyzer-*` | `analyzer-review; ADR 0041` |
| `bugprone-*` | `bugprone-review; ADR 0041` |
| `performance-*` | `performance-review; ADR 0041` |
| `clang-analyzer-security*`, `cert-*` | `security-review; ADR 0041` |
| anything else | `other-review; ADR 0041` |

The deadline stays `2027-03-31`; renewing any group is a new dated decision in the ADR.

### D5. Regeneration is an explicit mode

`--write-baseline` writes the counted rows sorted by `(path, check)` with the current date,
prints `tidy: wrote N rows / M findings`, and still enforces the version pin. It is never
implicit: a normal run only reads the file. The change uses it once, under the pin, and the
diff is reviewed with the measured totals in ADR 0041.

### D6. One version, three call sites

- CI `tidy` job: create `$RUNNER_TEMP/tidy-venv`, `pip install clang-tidy==19.1.0.1`, put
  it on `PATH`, then run the gate; keep the apt `clang`/`clang++` for the build (LLVM 19,
  matching the analyzer major).
- `scripts/validate.sh --tier tidy`: forward `NEXIGEN_CLANG_TIDY` to `--clang-tidy` when set.
- `docs/agents/quality-gates.md`: state the pin, the install command and the version check.

### D7. No layout, atomic, allocation or observability surface

The change is tooling only; no `alignas`, no `std::memory_order`, no runtime boundary, no
metric or log. The only "observable" output is the gate's own error text.

## Risks / Trade-offs

- **Wheel unavailable on a non-x86_64 host** → the version check fails with the install
  command; the documented fallback is an apt/LLVM package whose `--version` matches the pin.
- **LLVM 19 reports different findings than 21** → expected; the regeneration records the
  delta, and the counted baseline reflects the pinned tool, not the author's laptop.
- **The file changes shape** → any external consumer of `tidy-baseline.tsv` is only
  `check_tidy.py` and the docs (checked); the ADR and `quality-gates.md` describe the new
  grammar.
- **Stale-is-error is stricter** → simultaneous edits to a counted file now require
  regenerating the row in the same change; that is the shrink-only property the baseline
  needs, and ADR 0012 already promised it.

## Post-implementation notes (2026-12-14)

Recorded after apply and verification; the planning text above is unchanged.

- **D1/D6 need a PCH step.** The PyPI wheel is a vanilla LLVM build, so a PCH
  written by a distro compiler is unreadable even at the same version (the PCH
  records the compiler branch). `check_tidy.py` therefore drops `-include-pch`
  from a temporary copy of the compilation database and keeps CMake's
  `-include <cmake_pch.hxx>`. This is ADR 0041 D6 and
  `docs/agents/quality-gates.md`.
- **D5's "with the current date" means the regeneration date.** Rows carry the
  D4 deadline `2027-03-31`, as task 4.1 requires.
- **D2's "at most 161 rows" became 165.** The pinned analyzer reports 28 groups
  the LLVM-21 snapshot never had and 24 snapshot groups are gone, so the
  collapse is 165 rows / 481 findings; the review table is in ADR 0041.
