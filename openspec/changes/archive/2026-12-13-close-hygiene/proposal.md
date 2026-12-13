# Proposal

## Why

The architecture review scored the tree 9.9/10 and named one remaining item: hygiene.
Nothing in it is a design defect — the layering, the surface and the JSON program are
closed — but the repository's own bookkeeping no longer matches its state:

- Two completed changes (`shim-removal`, `split-application`) are still open, so
  `openspec list` overstates the work in flight and their archived specs are missing.
- The aggregate coverage gate sits at **94.6 %** (non-COM: 27 134/28 673) and **94.8 %**
  (COM: 39 261/41 406) against the dated 95.0 target, leaving `raise-aggregate-coverage`
  at 11/15 and `quality-9-5` at 66/67. This is the last red number in the release bar.
- `quality/header-cost.tsv` no longer describes the sample the release bar measures: the
  recorded rows come from an older 30-header file whose medians sit near 460 ms, while the
  current gate reports a 948 ms median over 24 headers because the heavy `app/detail`,
  `exec/instance/detail` and `metrics/meter` headers dominate the sort.
- Baseline deadlines are inconsistent: `cmake/public-surface.tsv` (28 rows) and
  `quality/build-budget.tsv` (`header_closure_over_50`) use **2027-06-30** while the ratchet
  baselines use **2027-03-31**, and two JSON rows carry **2028-06-30** with no written reason.
- The `diagnostics` module has no recorded fate: 5 public headers, zero in-module consumers
  (Ca = 0), and a stale "merge into `chrono` or find a consumer" question.

## What Changes

- **Archive finished work.** Run `openspec archive` for `shim-removal` and
  `split-application`; both are at 100 % of their tasks and need no code change.
- **Close the coverage gap to 95 %.** Add tests for the cheapest reachable gaps that both
  coverage trees share: `exec` (296 uncovered lines, `suite_supervisor` 166), `logging`
  (49, `log_frame.cpp` 32/32), `hub` (63, `http_server` 42), `metrics` (37,
  `exponential_histogram` 21) and `chrono` (85). Hardware glue (`hw`, `tools-hw`) stays in
  its dated bucket (ADR 0013, ADR 0014) and is **not** the source of the missing lines.
  Then raise the `coverage.total` floors from 94.1/94.5 to 95.0, mark
  `raise-aggregate-coverage` 5.2/6.1/6.2/7.1 done and `quality-9-5` 5.2 done, and archive
  both changes.
- **Regenerate the recorded header cost.** Re-run `cmake/measure_header_cost.py` against the
  current `cmake/header-cost-sample.txt` and write a fresh `quality/header-cost.tsv`; refresh
  `quality/release-bar.tsv` so the row and the recorded sample describe the same measurement.
  Keep the gate informational at its 5 000 ms hard bound (ADR 0030); this change does not add
  a median ceiling.
- **Align the baseline horizon.** Move the 28 `cmake/public-surface.tsv` rows and
  `quality/build-budget.tsv header_closure_over_50` from 2027-06-30 to 2027-03-31. Write the
  reason for the two `json_*` rows that keep 2028-06-30 (the parser program is closed with
  `json_reach_share` at 10.4 % against 10.9 %, so pulling the date in would fail the gate) and
  for the `quarantine.tsv` row dated 2026-12-21.
- **Record the `diagnostics` decision** in ADR 0037: `diagnostics` stays a leaf public module.
  Ca = 0 is expected for a leaf that serves examples, tests and the packaging consumer; merging
  it into `chrono` would rename a namespace, move install entries and rewrite rank and ratchet
  rows for no runtime gain.

Non-goals: changing any runtime behaviour, opening the closed JSON program, retargeting the
13 wide headers (they need object-graph redesign), and adding coverage exclusions.
Verification added one diagnostics-only fix in `src/recorder/session_reader.cpp`; no API,
package or pass/fail behavior changed.

## Capabilities

None. Every item is bookkeeping, measurement or test coverage; `.openspec.yaml` sets
`skip_specs: true`.

## Impact

- **Tests:** new unit tests in `tests/exec`, `tests/logging`, `tests/hub`, `tests/metrics`,
  `tests/chrono`; no production code changes.
- **Quality artifacts:** `quality/ratchet.tsv` (`coverage.total` floors 94.1/94.5 → 95.0),
  `quality/header-cost.tsv`, `quality/release-bar.tsv`, `quality/build-budget.tsv`,
  `cmake/public-surface.tsv`.
- **Docs:** ADR 0037, `CHANGELOG.md`, `TODO.md` (closed coverage and JSON notes).
- **OpenSpec:** `shim-removal`, `split-application`, `raise-aggregate-coverage` and
  `quality-9-5` move to `openspec/changes/archive/`.
- **Performance / latency / memory:** none — tests and measurement only.
- **APIs / package:** none; no header moves.
