# Design

## Context

See `proposal.md`. `cmake/Coverage.cmake` maps ratchet rows to the tree that enforces them:

- `coverage.total` uses scope `-` (non-COM) or `com`;
- `coverage.module` applies to a scope in the tree's scored list, unless a
  `coverage.module.com` row overrides that scope in the COM tree;
- `coverage.branch` applies whenever the scope is scored in that tree.

So a `coverage.module` row is enforced in **both** trees for every module without a `.com`
override, and the floor must hold in both. This is the trap the proposal names: `tools` measures
93.4 % non-COM and 91.4 % COM, and a floor of 93.4 would fail the COM tier.

## Goals / Non-Goals

**Goals:**

- Every raised floor is measured, enforced and passes in every tree that applies it.
- The file stays coherent: `target >= floor`, a target above the floor keeps its date, and no row
  is lowered.
- One reviewable table of changes.

**Non-Goals:**

- No new tests and no new measurement method: a tier whose log predates the last commit is
  re-run, and the floors come from that green run.
- No aggregate change (`coverage.total` is already 95.0/95.0).
- No changes to viewer scopes, `coverage.file` rows, exclusions or dated coverage targets.

## Decisions

1. **Floor = minimum measured across enforcing trees.** The rule is mechanical and safe:
   `coverage.module X` rises to `min(non-COM, COM)` for rows without a `.com` override, and to the
   single measured value for rows that are scored in one tree only (`com`, `synchro`, `tools-hw`)
   or that have an override (`logging`, `metrics`, `tracing`, `app`, `exec`, `recorder`, `hw`,
   `contracts`).

2. **Displayed value is the floor.** `coverage_report.py` prints one decimal and allows half of
   it (`TOLERANCE = 0.05`) so a value that displays as the floor passes. Every proposed floor is
   the displayed measurement; the unrounded ratios are all within 0.05 of it.

3. **An achieved target collapses; a future target stays.** Where the old target is below the new
   floor (`logging` 94.0, `metrics` 95.8, `tracing` 95.3, `app` 96.7, `exec` 93.3, `hub` 95.9,
   `phm` 96.7, `canopen` 95.0, `recorder` 96.1, `chrono` 96.3, and the `.com` rows for `logging`,
   `metrics`, `tracing`, `exec`, `recorder`, plus branch `chrono`/`canopen`), set target = floor and
   clear the date: there is no work left behind the old number. Where the target is a genuine
   future goal above the floor (`tools` 94.0, `com` 97.0, `hw` 88.0, `tools-hw` 88.0, branch `com`
   85.0, `.com app` 96.7, `.com hw` 88.0), keep target and date.

4. **The `adr` column is untouched.** Only a decrease needs a decision record; a rise is the
   ratchet doing its job. Removing the reference would also weaken the link from the row to the
   rationale that set it.

5. **Two coverage runs, not one.** The COM tier is the reason the rule is "minimum": only running
   `--tier coverage-com` proves the floor holds where it is lowest.

## Proposed rows

Plain `coverage.module` rows (floor old → new, target action); `com`, `phm` and `tools-hw` are
scored only in the COM tree:

| Scope | Old | New | Target |
|---|---:|---:|---|
| `chrono` | 96.3 | 96.5 | collapse |
| `logging` | 91.7 | 96.4 | collapse |
| `metrics` | 95.8 | 96.4 | collapse |
| `tracing` | 95.3 | 95.4 | collapse |
| `app` | 96.7 | 96.9 | collapse |
| `exec` | 93.3 | 96.2 | collapse |
| `hub` | 95.9 | 97.0 | collapse |
| `phm` | 96.7 | 96.8 | collapse |
| `recorder` | 96.1 | 96.9 | collapse |
| `canopen` | 95.0 | 96.9 | collapse |
| `com` | 94.5 | 94.9 | keep 97.0 |
| `tools` | 91.1 | 91.4 | keep 94.0 |
| `tools-hw` | 37.4 | 38.6 | keep 88.0 |
| `hw` | 57.5 | 69.7 | keep 88.0 |

COM module rows:

| Scope | Old | New | Target |
|---|---:|---:|---|
| `app` | 93.8 | 94.8 | keep 96.7 |
| `logging` | 96.0 | 96.1 | collapse |
| `metrics` | 95.9 | 96.6 | collapse |
| `tracing` | 96.0 | 96.9 | collapse |
| `exec` | 95.0 | 95.6 | collapse |
| `recorder` | 95.9 | 96.7 | collapse |
| `hw` | 83.0 | 84.6 | keep 88.0 |

Branch rows:

| Scope | Old | New | Target |
|---|---:|---:|---|
| `core` | 88.5 | 89.0 | keep 89.0, clear date |
| `chrono` | 85.5 | 86.1 | collapse |
| `com` | 80.0 | 81.2 | keep 85.0 |
| `canopen` | 85.0 | 86.3 | collapse |

Unchanged: `core`, `diagnostics`, `contracts`, `sm`, `runtime`, `metrics`/`contracts` in COM,
`synchro`, `canview`, `logview`, `videoview`, and branch `runtime` (90.1 in both trees).

## Risks

- **A measurement was taken in the wrong tree.** Mitigation: the table is derived per scope from
  both logs, and both tiers run in the change.
- **Rounding bites.** Mitigation: the 0.05 tolerance is documented in `coverage_report.py`; every
  unrounded ratio is within it (for example `core` branch 557/626 = 88.98 → 89.0).
- **Measured values move between identical runs.** Five rows sit close enough to their displayed
  floor that a one- or two-line swing changes the printed tenth: `logging` line coverage and the
  COM `hw` line coverage follow test inputs the tree does not fully control
  (`console_logger_test.cpp` stamps its record from `Timestamp::now()`, so the zero-padding body in
  `console_sink.hpp:122` only runs when the sub-second remainder has fewer than nine digits), and
  `hub`, `.com metrics` and branch `chrono` swing with their own timing-dependent tests. Across
  three non-COM and four COM runs of the same tree:
  `logging` 1886–1887/1956, `hub` 1481–1483/1527, `.com metrics` 3052–3053/3158,
  branch `chrono` 1554–1556/1804, `.com hw` 1117–1118/1319–1320. The floors from the earlier run
  (`logging` 96.5, `hub` 97.1, `.com metrics` 96.7, branch `chrono` 86.2, `.com hw` 84.7) would
  fail a clean CI on the low sample. Mitigation: those five floors use the **lowest observed
  value** (`logging` 96.4, `hub` 97.0, `.com metrics` 96.6, branch `chrono` 86.1, `.com hw` 84.6),
  each passing every sample with at least 0.03 of slack. Stabilising the tests is out of scope
  (non-goal: no test changes); a future change can fix the clock-derived inputs and raise the five
  floors.
- **A floor hides a future regression in the other tree.** Mitigation: that is the intended
  ratchet — the floor is a tested claim, and a COM-only regression still fails the COM tier.

## Verification

- `python3 cmake/check_ratchet.py --root .` accepts 50 gates and reports no decrease.
- `scripts/validate.sh --tier coverage --j 64` and `--tier coverage-com --j 64` both report every
  module at or above its new floor, with `TOTAL` at 95.6 % and 95.0 %.
- `grep -E '^coverage\.(module|branch)' quality/ratchet.tsv | awk` check: every row has
  `target >= floor`, and a target above the floor has a date.
- `scripts/run-quality-gates.sh` stays green.
