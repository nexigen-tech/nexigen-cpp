# ADR 0010 — Honest coverage baseline and the one sanctioned floor decrease

- **Status:** Accepted
- **Date:** 2026-12-07
- **Scope:** `quality/ratchet.tsv` (`coverage.total`, `coverage.module`, `coverage.file`)
- **Change:** `openspec/changes/quality-9-5`

## Context

Until this decision the coverage denominator was the set of files gcov happened
to report. A compiled source that no test executed produced no `.gcda`, no
report entry, and silently left the denominator. The published 92/91 aggregate
and the module floors were therefore measured over the *executed* subset of the
tree, not over the tree the build compiles.

`quality/coverage` now requires the denominator to be the built source set:
every source named by `compile_commands.json` under `include/`, `src/` or
`tools/`, with an unexecuted compiled file scored as 0 %. The first run under
that rule is naturally lower than the old numbers. Lowering the floors once, in
a recorded decision, is the ratchet working as designed; every later change is
upward-only.

## Decision

The starting floors in `quality/ratchet.tsv` are set to the measured honest
baseline (rounded down to 0.1 points), not to the old aspirational values. This
is the single sanctioned decrease of the ratchet. Every row that changes names
this ADR in its `adr` column.

Measured on 2026-12-07, `Debug` + `--coverage`, full suite, GCC 15.2:

| module | without COM | with COM |
|---|---:|---:|
| core | 96.5 | 96.5 |
| chrono | 92.9 | 92.9 |
| logging | 90.9 | 95.3 |
| metrics | 94.4 | 94.9 |
| tracing | 94.9 | 95.5 |
| diagnostics | 93.4 | 93.4 |
| app | 89.0 | 87.9 |
| exec | 82.9 | 87.3 |
| hub | 95.3 | 95.3 |
| com | — | 87.8 |
| phm | — | 91.3 |
| sm | — | 83.9 |
| tools | — | 16.9 |
| **TOTAL** | **82.0** | **79.7** |

The COM figure is the configuration that also builds the three headless viewers;
their tests execute a few more `com` headers, which is why `com` reads 87.8 here
(87.9 without the viewers). The viewer buckets themselves are seeded from that
same run: `canview` 89.2, `logview` 85.5, `videoview` 85.3, each with 88.0 as
its target (the canview floor is already above 88, so its target equals the
floor until new tests raise it).

The `coverage.total`, `coverage.module` and `coverage.file` floors are lowered
to those values. The tool binaries are the largest honest drop (`tools` 16.9):
their `main.cpp` entry points are built but not driven by a test, and the
viewer/daemon test sources under `tools/` count in the same bucket until their
own buckets land.

The target for every lowered floor stays the change's declared goal:

- aggregate `coverage.total`: 95.0 % by 2027-03-31;
- `coverage.module exec`: 88.0 % by 2027-03-31; the same 88.0 % date applies to
  `com`, `sm` and `tools`, and to `logging`, `metrics`, `tracing` where the
  measured value is already above 88 but below its old floor;
- `coverage.file` rows: 99.0 % (the PHC/claim path) by 2027-03-31.

No behaviour, API or hot path changes with this decision. It only makes the
measurement honest and the next increase visible.

## Consequences

- A local coverage run now reaches the same verdict as CI for the same
  configuration; the duplicated `-DNEXIGEN_COVERAGE_FAIL_UNDER` values are gone.
- Raising any floor requires tests, because the honest denominator no longer
  forgives an unexecuted file.
- The exempt viewer `ui/` layers are declared in `cmake/coverage-exclusions.tsv`
  with the window requirement as the reason and are printed in every report;
  they are not silently absent.
- A future floor decrease needs its own ADR that names the gate, exactly like
  this one.
