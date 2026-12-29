# ADR 0135: Repair record-integrity closeout

- **Status:** Accepted
- **Date:** 2026-12-29
- **Deciders:** nexigen-cpp maintainers
- **Related:** ADR 0071, ADR 0084, ADR 0127, ADR 0134

## Context

The `docs-record-integrity` closeout (ADR 0134) left two concrete
record-integrity defects at `HEAD 9aeecdca`:

1. `openspec/changes/archive/2026-12-29-docs-record-integrity/expected-facts.tsv`
   again rewrote its `before` column to post-change values
   (`capabilities 248`, `requirements 1908`, `scenarios 5860`, `adrs 133`,
   `archived_changes 424`) instead of the original pre-change baseline
   (`capabilities 247`, `requirements 1903`, `scenarios 5840`, `adrs 132`,
   `archived_changes 424`); the structural facts `modules 18`,
   `headers_total 534`, `headers_public 480`, `headers_detail 54`,
   `source_cpp 274`, `cli_tools 22` were unchanged and correct. The archived
   record therefore hid the actual delta
   (`247/1903/5840/132 → 248/1908/5860/133`).
2. `tests/quality/documentation_integrity_test.py`
   (`test_other_historical_archives_stay_frozen`, 1 of 20 tests) failed at
   `HEAD`: `git diff --name-only b2fba659 -- openspec/changes/archive` included
   every file of the newly added archive directory
   `2026-12-29-docs-record-integrity`, while the test expected only the
   repaired `retire-nexigen-hub/expected-facts.tsv`. The recorded matrix
   (`build-matrix/test-matrix-summary.tsv`, 190/340 tests) predated the archive
   commit, so its eight-cell PASS evidence was stale for current `HEAD`; all
   Python CTest cells would fail `nexigen_documentation_integrity_test` until
   this was repaired.

Both are documentation/specification/ADR record defects; no production header,
source unit, target, runtime library, schema, contract, budget or floor is
involved.

## Decision

### D1 — Restore the archived `docs-record-integrity` baseline

Restore only the `before` column of
`openspec/changes/archive/2026-12-29-docs-record-integrity/expected-facts.tsv`
to the original pre-change baseline and keep the actual post-archive `after`
values unchanged:

| Fact | Wrong before | Restored before | After |
|---|---:|---:|---:|
| `modules` | 18 | 18 | 18 |
| `headers_total` | 534 | 534 | 534 |
| `headers_public` | 480 | 480 | 480 |
| `headers_detail` | 54 | 54 | 54 |
| `source_cpp` | 274 | 274 | 274 |
| `cli_tools` | 22 | 22 | 22 |
| `capabilities` | 248 | 247 | 248 |
| `requirements` | 1908 | 1903 | 1908 |
| `scenarios` | 5860 | 5840 | 5860 |
| `adrs` | 133 | 132 | 133 |
| `archived_changes` | 424 | 424 | 425 |

The restored baseline is `18/534/480/54/274/22/247/1903/5840/132/424` and the
unchanged `after` is `18/534/480/54/274/22/248/1908/5860/133/425`. No other
archived change, ADR or spec is edited.

### D2 — Fix the post-archive guard without weakening archive freeze

`test_other_historical_archives_stay_frozen` now uses the modified-files-only
archive diff `git diff --name-only --diff-filter=M b2fba659 --
openspec/changes/archive`: newly added archive directories are ignored while
unauthorized modifications or deletions of pre-existing archives still fail.
The test continues to assert that the only authorized modification is
`2026-12-29-retire-nexigen-hub/expected-facts.tsv`, and asserts both repaired
archived baseline tables (`retire-nexigen-hub` and `docs-record-integrity`)
plus a rewrite fixture rejection for each. Current-fact and ledger
expectations are updated to `134` ADRs, `426` archived changes after this
closeout, and `989` ledger data rows (`895 + 94`), with `92`
`retire-nexigen-hub`, `93` `docs-record-integrity` and `94`
`fix-record-integrity-closeout` rows, zero preflight rows and every successor
resolving to an active or archived change. The test stays at most 500 lines
with exactly 20 `@scenario quality/documentation-integrity#...` annotations
and both Python CTest branches.

### D3 — Record the one-time closeout and facts

`docs/agents/quality-gates.md`, `docs/adr/README.md`,
`docs/agents/architecture-rules.md`, `AGENTS.md`, `openspec/config.yaml`,
`CHANGELOG.md`, `README.md`/glossaries and the main
`quality/documentation-integrity` spec record ADR 0135 and the updated
policy. The structural facts stay 18 modules, 534 headers (480 public + 54
detail), 274 `source_cpp`, 22 CLI, 248 capabilities, 1 908 requirements and
5 860 scenarios; ADRs move `133 → 134` and archived changes `425 → 426`.
Risk rows stay 248 (critical 103 / standard 95 / low 50), ratchet rows 68
and scenario map 4 065 bound scenarios, with no floor or budget lowered.

## Rejected alternatives

- **Leave the archived baseline mutated and add commentary** — rejected: the
  archived table is the authoritative delta record, a note cannot restore the
  lost delta, and the post-change rewrite would keep passing trivially.
- **Loosen the archived `after` check** — rejected: `after`/amendment/ledger
  validation must stay strict; only the `before` column was wrong.
- **Delete or filter the archive freeze test** — rejected: deleting weakens
  the check, and filtering only the own archive name would still fail on
  future added archives; `--diff-filter=M` is precise and future-proof.
- **Rewrite archive history broadly** — rejected: only two authorized
  baseline repairs exist (`retire-nexigen-hub` under ADR 0134 and
  `docs-record-integrity` under this ADR); all other archives stay
  byte-identical.

## Verification

`openspec validate fix-record-integrity-closeout --strict`,
`openspec validate --specs --strict`, `openspec validate --archived --strict`,
`python3 cmake/check_architecture_docs.py --root .` with
`--check-change-facts` for both repaired archives,
`scripts/run-quality-gates.sh`, targeted documentation/ledger/archive tests,
`scripts/validate.sh --tier ci`, both coverage tiers
(`--tier coverage`, `--tier coverage-com`) and the canonical sequential
eight-cell `scripts/run-test-matrix.sh -j 64` are the acceptance bar. Fresh
matrix verification is recorded in `build-matrix/test-matrix-summary.tsv`
with wall sum 1211 s and the refreshed report-only over-budget scopes
(`debug-com` 228/166, `release-com` 221/163, `tsan-com` 262/203, `asan-com`
265/195, `coverage-com` 382.88/327); if a rerun differs, TODO residual
values and test tokens are updated together, and `graphify update .`
refreshes the knowledge graph. Final archived facts are `18/534/480/54/274/22/
248/1908/5860/134/426` with 989 ledger data rows. No production C++ header/
source, build target, schema, contract, budget or floor is changed, so runtime
latency, allocation and memory-layout impact are zero.
