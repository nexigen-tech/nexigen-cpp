# Proposal

## Why

Two close-out tasks of the `quality-9-5` release bar are verification-only and
still open: confirm the Mull mutation run over `core` + `chrono` + `com` fits
the 120-minute nightly budget (task 8.2), and confirm the ten-gate aggregate
(`cmake/release_bar.py`) produces the same verdict locally and in CI on the same
revision (task 13.2). The mutation script and CI job already cover all three
modules, so the remaining work is measuring the runtime and checking parity,
with a fix only if a check fails.

## What Changes

- Run Mull over the three critical test binaries and record the total runtime
  against the nightly budget; if it exceeds 120 minutes, trim the mutant set or
  split the job.
- Run the aggregate release-bar gate locally and in CI on the same revision,
  compare `quality/release-bar.tsv` verdicts, and fix any divergence.
- No production code changes; implementation work is conditional on a
  verification failing.

## Capabilities

None. This is a verification and close-out change with no spec-level behavior
change; `.openspec.yaml` sets `skip_specs: true`.

## Impact

- **Code**: only CI/script changes if the mutation runtime exceeds the budget or
  the parity check diverges.
- **Quality**: closes `quality-9-5` tasks 8.2 and 13.2, leaving only the
  aggregate-coverage (5.2) and mutation-score (8.3) targets open.
- **Performance / latency / allocation**: none — measurement and CI
  configuration only.
- **Dependencies**: none added.
