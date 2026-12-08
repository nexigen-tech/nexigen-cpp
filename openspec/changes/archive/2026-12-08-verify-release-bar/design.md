# Design

## Context

`quality-9-5` is at 63/67 tasks. The remaining tail is: 5.2 (aggregate 95 %),
8.2 (mutation runtime for `chrono`/`com`), 8.3 (mutation score 65 %), and 13.2
(local/CI parity). This change closes the two verification tasks, 8.2 and 13.2.

- `scripts/run-mutation.sh` already loops `for module in core chrono com`, and
  the `mutation-nightly` CI job already configures `NEXIGEN_ENABLE_COM=ON` and
  builds `nexigen_core_tests`, `nexigen_chrono_tests`, `nexigen_com_tests`.
- `cmake/release_bar.py` runs the ten gates and emits `quality/release-bar.tsv`;
  the `Release bar (aggregate)` CI job runs it with `--skip-heavy` (coverage
  deferred to the dedicated coverage jobs).

## Goals / Non-Goals

**Goals:**

- Prove Mull over the three modules fits the nightly budget, or bound it.
- Prove the aggregate gate's verdict is identical locally and in CI.

**Non-Goals:**

- Do not raise mutation scores (8.3) or aggregate coverage (5.2) here.
- Do not change the gate definitions, the ratchet, or the spec.

## Decisions

### D1 — 8.2 is a measurement first, a fix only on failure

Because the script and CI job already cover `core`+`chrono`+`com`, the task is
to record the Mull runtime and compare it with the 120-minute budget. A fix
(trim the mutant set via Mull's exclude options, or split the job by module) is
applied only if the budget is exceeded.

- *Alternative*: pre-emptively trim mutants — unnecessary work without the
  runtime measurement; rejected.

### D2 — 13.2 parity is local-first, CI-confirmed

Run `python3 cmake/release_bar.py --skip-heavy` locally to produce
`quality/release-bar.tsv`, then compare with the CI `release-bar` artifact on
the same revision. A divergence means the local and CI environments differ
(missing tool, different dependency version, order dependence) and is fixed at
the source of the difference.

- *Alternative*: trust the CI artifact alone — misses the local parity the task
  is specifically about; rejected.

## Risks / Trade-offs

- [Mull on three modules is slow] → measure first; if over budget, trim mutants
  or split the job, keeping the ratchet rows intact.
- [Parity depends on environment] → capture the exact local toolchain and note
  any `SKIP` rows (e.g., nightly-only artifacts) that are expected to differ.

## Open Questions

None that would change the task breakdown; the fix-on-failure branch is scoped
by the measurement outcome, which is the task itself.

## Verification record

Measured on 2026-12-08 at revision `c8515d3` (local host: Ubuntu 26.04, 32C/64T).

**Mutation runtime (8.2).** Mull 0.39.1 with the LLVM 18 plugin, 64 workers:
`core` 513 mutants 75 % (14.95 s), `chrono` 506 mutants 71 % (11.62 s), `com`
481 mutants 100 % (14.64 s) — 41.4 s total against the 120-minute budget. At one
worker the measured per-mutant cost bounds the same run at about 21 minutes, so
the budget holds either way and no mutant trimming or job split is needed.
Two script defects surfaced but were left alone as out of scope: Mull ≥ 0.21
exits non-zero on surviving mutants (the script needs `--allow-surviving`), and
the script still parses the pre-0.21 `Killed mutants (x/y)` line, so the
`mutants`/`killed` columns are `0` while the score parses correctly.

**Aggregate gate (13.2).** Clean checkout of `c8515d3`, `--skip-heavy`, both
sides run on the same tree:

| Environment | PASS | SKIP | FAIL |
|---|---|---|---|
| Local: Python 3.14.8, lizard 1.25.1 | 6 | 4 | 0 |
| CI-equivalent: ubuntu:24.04, Python 3.12.3, lizard 1.26.1 | 6 | 4 | 0 |

Every gate's verdict matches; only the elapsed times differ. The first
CI-equivalent run, without `lizard`, failed `static-depth`, so the
`Release bar (aggregate)` job now installs `python3-pip` and `lizard` the same
way the `Complexity` job does. `coverage`, `fuzzing`, `mutation` and
`supply-chain` are `SKIP` in a clean checkout by design; the working-tree run
also reports `supply-chain PASS` only because a locally generated
`quality/sbom.cdx.json` exists, which is artifact presence rather than gate
divergence.

The `Release bar (aggregate)` job is `schedule`/`workflow_dispatch` only and has
never run, so parity was checked by running the job's exact steps in an
`ubuntu:24.04` container at the same revision instead of a CI artifact. The
nightly mutation job has the same trigger gap and also installs Debian's
`clang` (19.x in `gcc:15`) against the LLVM 18 plugin path, so it cannot build
as written; that toolchain pin is a separate fix, not applied here.
