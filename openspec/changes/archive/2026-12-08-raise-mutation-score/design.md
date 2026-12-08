# Design

## Context

`quality/mutation.tsv` (from the 8.2 verification) reports scores `core` 75,
`chrono` 71, `com` 100, but `mutants`/`killed` are all 0. `scripts/run-mutation.sh`
parsed only the `Mutation score: X%` line; its `Killed mutants (X/Y)` regex matches
nothing because Mull 0.39.1 never prints that line — it reports counts only for
non-empty statuses (`Survived mutants (X/Y)`), so a fully killed module (`com`)
prints no mutant numbers at all. The ratchet `mutation.score` rows are at floor
0.0 / target 65.0, so the gate currently enforces nothing.

## Goals / Non-Goals

**Goals:**

- Make `quality/mutation.tsv` honest (real `mutants`, `killed`, and `score`).
- Raise the `mutation.score` floors to 65.0 and prove the gate passes.

**Non-Goals:**

- Do not change the mutation gate, the trimming rule, or the spec.
- Do not chase scores above the 65 % target.

## Decisions

### D1 — Read Mull's machine report, then re-measure

Inspect `mull-runner` output for `core`/`chrono`/`com` and replace the stdout
scraping in `scripts/run-mutation.sh` with Mull's Elements JSON report
(`--reporters Elements`), then re-run to produce a report with non-zero
`mutants`/`killed`. The JSON is the only format that yields the total for every
module: Mull's stdout omits counts entirely when no mutant survives.

The report lists each mutant's status (`Killed`, `Survived`, `Timeout`, runtime
errors). Mull's own mutation score treats a timed-out mutant as detected, so the
report records `killed = mutants - survived` (detected, not merely status
`Killed`) and derives `score = killed / mutants`, matching the score Mull prints.
The current 75/71/100 scores are treated as unverified until the re-measure
confirms them.

- *Alternative*: keep the stdout parse and read the total from the progress bar —
  rejected as fragile and absent from a fully killed module's report.
- *Alternative*: count only status `Killed` — rejected; timeouts swap with kills
  run-to-run (core measured 253–306 kills against a stable ~122–130 survivors),
  so that score is unstable and understates detection.

### D2 — Raise the floor to the target, not the measured value

Set each `mutation.score` floor to 65.0 (the dated target), since the measured
scores already exceed it. Raising a floor needs no ADR; the `target >= floor`
ratchet rule stays satisfied because floor and target are both 65.0.

- *Alternative*: floor = measured (76.2/75.1/100) — would force `target` up too,
  over-committing beyond the release-bar's stated 65 % goal; rejected.

### D3 — Fix-on-failure if any module is genuinely below 65 %

If the honest re-measure shows a module under 65 %, raise it by strengthening
its tests (kill more mutants) or, for genuinely equivalent mutants, trim them
with an ADR that names the module and reason. No floor is raised above what the
code can hold.

## Risks / Trade-offs

- [The 75/71/100 scores were misleading] → the re-measure in D1 is the source of
  truth (76.2/75.1/100); D3 covers the below-65 case.
- [Mull output format varies by version] → read the Elements JSON report and, on
  an unparsable report, write a 0-score row so the gate fails loudly rather than
  recording a phantom score.

## Open Questions

None that would change the task breakdown; the below-65 branch is scoped by the
re-measure outcome.
