# ADR 0012 — clang-tidy starts from an expiring baseline

- **Status:** Accepted
- **Date:** 2026-12-08
- **Scope:** `cmake/tidy-baseline.tsv`, `.clang-tidy`
- **Change:** `openspec/changes/quality-9-5`
- **Amended by:** [ADR 0041](0041-honest-tidy-baseline.md) — the baseline is now
  counted per `(path, check)`, the analyzer is pinned and the stale rule below is
  enforced as written. The expiry policy in this record is unchanged.

## Context

The release bar requires clang-tidy with `--warnings-as-errors` over the
maintained tree. Enabling it on `HEAD` surfaced 368 distinct findings across `include/nexigen/`,
`src/`, `tests/` and `tools/` (the same finding is reported once per including
translation unit, 2 087 diagnostics in total). The include/src subset is 65:

- 78 `bugprone-use-after-move` diagnostics from the iceoryx2 builder idiom
  (`std::move(builder).max_notifiers(...)`): the methods are ref-qualified and
  return `std::move(*this)`, so the object is mutated in place, not consumed —
  a false positive of the check;
- `bugprone-implicit-widening-of-multiplication-result` on `256U * 1024U`
  style constants;
- `bugprone-unchecked-optional-access`, `performance-move-const-arg`,
  `performance-enum-size`, `bugprone-crtp-constructor-accessibility`,
  `bugprone-macro-parentheses`, `bugprone-suspicious-stringview-data-usage`.

Fixing all of them in one change would either alter ABI decisions (enum base
types), fight a ref-qualified upstream builder API, or hide behind a second
large refactor. The design already anticipated this for `-fanalyzer`: an
expiring baseline keeps the gate meaningful on day one.

This change also found and fixed two real blockers on the way:

- `include/nexigen/recorder/wire_types.hpp` declared `TimeBasePayload`
  `alignas(8)` while the documented wire layout and its `DomainCoefficient`
  rows require 64-byte alignment; Clang rejects the reduction.
- 25 enum headers defined the `EnumTraits` specialization after the first
  `enum_name` use, which Clang rejects as "specialization after
  instantiation". The specialization now sits immediately after the enum.

## Decision

`cmake/tidy-baseline.tsv` lists each accepted finding as
`path<TAB>line<TAB>check<TAB>deadline<TAB>reason`, all with a **2027-03-31**
deadline. `cmake/check_tidy.py`:

- runs clang-tidy over the translation units in the compilation database;
- fails on a finding that is not in the baseline;
- fails on an entry whose deadline has passed or whose finding disappeared
  (stale entries must be deleted);
- prints the remaining accepted count, so the debt is visible.

The baseline is not a permanent exemption: every entry expires, and the CI
`tidy` job plus `scripts/validate.sh --tier tidy` enforce it. Fixing an entry
means deleting its row; renewing it requires a new dated decision.

## Consequences

- The gate is green on `HEAD` and blocks new findings immediately.
- The accepted set is countable and dated (368 entries: 65 in include/src,
  303 in tests/tools).
- A future cleanup change removes rows as it fixes them; an expired row fails
  the job instead of silently staying accepted.

## Amendments

- **2026-12-14, ADR 0041.** The row grammar became
  `path<TAB>check<TAB>count<TAB>deadline<TAB>reason`, keyed by count instead of
  line, because the line key duplicated every finding across edits. The stale
  rule stated above ("fails on an entry whose finding disappeared") is now
  implemented, the checker version is pinned, and every row carries a
  check-family reason. The 2027-03-31 deadline and the expiry policy are
  unchanged.
