# Proposal

## Why

The `mutation.score` ratchet rows sit at floor 0.0 with a dated target of 65 %
(2027-03-31), so the mutation gate currently enforces nothing. The nightly Mull
run already reports scores above the target (`core` 75, `chrono` 71, `com` 100),
but the report's `mutants`/`killed` columns are 0 — a parsing gap in
`scripts/run-mutation.sh` — so the numbers are not yet trustworthy enough to
lock in. This change makes the report honest and raises the floors to 65 %.

## What Changes

- Fix `scripts/run-mutation.sh` so it captures `mutants` and `killed` from
  Mull's output, not just the `Mutation score` line.
- Re-run Mull over `core`, `chrono`, `com` to produce an honest
  `quality/mutation.tsv`.
- Raise the `mutation.score` floors in `quality/ratchet.tsv` from 0.0 to 65.0,
  locking in the dated target.
- If an honest re-measure shows any module below 65 %, raise it by strengthening
  tests or trimming equivalent mutants (an ADR names the trim), instead of
  shipping a floor the code cannot meet.
- No production code changes.

## Capabilities

None. This is a measurement-integrity and ratchet change with no spec-level
behavior change; `.openspec.yaml` sets `skip_specs: true`.

## Impact

- **Code**: `scripts/run-mutation.sh` (parsing) and `quality/ratchet.tsv`
  (floors) only; conditional test additions if a module is under 65 %.
- **Quality**: closes `quality-9-5` task 8.3, leaving only the aggregate
  coverage target (5.2) open.
- **Performance / latency / allocation**: none — nightly measurement and
  ratchet configuration only.
- **Dependencies**: none added.
