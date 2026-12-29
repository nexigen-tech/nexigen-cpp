# ADR 0134: Documentation record integrity

- **Status:** Accepted
- **Date:** 2026-12-29
- **Deciders:** nexigen-cpp maintainers
- **Related:** ADR 0071, ADR 0084, ADR 0127, ADR 0133

## Context

The `retire-nexigen-hub` closeout left three documentation-record defects:

1. `openspec/changes/archive/2026-12-29-retire-nexigen-hub/expected-facts.tsv`
   rewrote its `before` column to the post-change values
   (`18/534/480/54/274/22/247/1903/5840/132/423`) instead of the original
   baseline from creation commit `676b5ea0`
   (`19/548/494/54/283/23/250/1942/5956/131/423`), hiding the removal delta.
   Its `after` column is correct
   (`18/534/480/54/274/22/247/1903/5840/132/424`).
2. `quality/archive-fact-corrections.tsv` contained 894 data rows including 92
   superseded `retire-nexigen-hub-preflight` snapshots whose `successor`
   resolved to no active or archived change. The parser validated only slug
   syntax, not successor existence; the remaining 802 rows carry eight valid
   successors.
3. Active quality prose still reported pre-ADR-0133 numbers: `TODO.md` claimed
   `9 из 10` scopes `OVER` and matrix wall sum `1652 s` instead of the current
   `5 из 10` and `1213 s`; `quality/traceability-risk.tsv` and
   `quality/traceability.tsv` still described 494 public / 548 total headers
   and an `at-most-494` ceiling instead of 480 / 534.

These are record-integrity defects only; no production header, source unit,
target, runtime library, schema, contract, budget or floor changes.

## Decision

### D1 — Restore the archived `retire-nexigen-hub` baseline

Restore only the `before` column of
`openspec/changes/archive/2026-12-29-retire-nexigen-hub/expected-facts.tsv` to
the original creation-commit (`676b5ea0`) baseline and keep the actual
post-archive `after` values unchanged:

| Fact | Wrong before | Restored before | After |
|---|---:|---:|---:|
| `modules` | 18 | 19 | 18 |
| `headers_total` | 534 | 548 | 534 |
| `headers_public` | 480 | 494 | 480 |
| `headers_detail` | 54 | 54 | 54 |
| `source_cpp` | 274 | 283 | 274 |
| `cli_tools` | 22 | 23 | 22 |
| `capabilities` | 247 | 250 | 247 |
| `requirements` | 1903 | 1942 | 1903 |
| `scenarios` | 5840 | 5956 | 5840 |
| `adrs` | 132 | 131 | 132 |
| `archived_changes` | 423 | 423 | 424 |

No other archived change, ADR or spec is edited. The documentation-integrity
test asserts the exact restored table and rejects a temporary fixture whose
`before` column is rewritten to post-change values; the existing archived
`after`/amendment/ledger verification remains strict and unchanged.

### D2 — Clean and harden the archive-fact corrections ledger

Delete the 92 `retire-nexigen-hub-preflight` rows from
`quality/archive-fact-corrections.tsv` (`894 → 802` data rows), preserving
every earlier row in order and the final 92 `retire-nexigen-hub` rows
(18/534/480/54/274/22/247/1903/5840/132/424). After cleanup all eight
successors resolve to archived changes.

Add a shared successor-resolution rule to `cmake/archive_fact_corrections.py`:
a valid slug resolves when `openspec/changes/<successor>` is an active change
directory or an archive directory under `openspec/changes/archive/` equals
`<successor>` or ends with `-<successor>`. The parser rejects unknown or
preflight successors naming ledger path, line, cell and successor;
`cmake/record_archive_fact_corrections.py` reuses the same rule at write time
and writes nothing on rejection. Both helpers expose `--self-test` coverage for
active, archived exact/suffix, unknown and preflight successors, and both keep
exact-duplicate rejection and latest-row-wins semantics. After this one-time
authorized cleanup, the ledger remains append-only.

### D3 — Synchronize active quality prose and traceability notes

Update only current/editorial active records:

- `TODO.md` residual-risk section names ADR 0133, states `5 из 10` scopes
  `OVER`, matrix wall sum `1213 s`, and the five current over-budget scopes
  (`debug-com` 229/166, `release-com` 221/163, `tsan-com` 260/203, `asan-com`
  267/195, `coverage-com` 384.27/327), while keeping the 48-header cost note and
  other residual items.
- `quality/traceability-risk.tsv` public-surface reasons use current
  480 public / 534 total headers; `quality/traceability.tsv`
  `quality/public-surface` note says `at-most-480`.
- `docs/agents/quality-gates.md` archive-facts/ledger prose records the 802-row
  ledger, successor-resolution rule and this ADR baseline repair.
- `docs/adr/README.md`, `docs/agents/architecture-rules.md`, `AGENTS.md`,
  `openspec/config.yaml`, `README.md`, `CHANGELOG.md`, `GLOSSARY.md` and
  `GLOSSARY_RUS.md` record ADR 0134 and the current record-integrity policy.
  Historical specs, ADRs and archives (other than the one authorized baseline
  repair) stay frozen.

### D4 — Register capability, ADR and tests

Add capability `quality/documentation-integrity` (5 requirements / 20
scenarios), `tests/quality/documentation_integrity_test.py` (≤500 lines,
exactly 20 `@scenario quality/documentation-integrity#...` annotations, stdlib
only, temporary fixtures for baseline-rewrite rejection, successor
parser/writer negatives, ledger cleanup and prose truth), and the
`nexigen_documentation_integrity_test` CTest in both Python branches with
`quality` label, timeout 120 and `SKIP_RETURN_CODE 77`. Traceability/risk rows
add the capability at standard floor 100.0 (20/20); scenario map and floors
are regenerated by script without lowering any floor.

### Facts and closeout

Documentation/tooling-only changes keep all structural facts at 18 modules,
534 headers (480 public + 54 detail), 274 `source_cpp` and 22 CLI tools. The
new capability, ADR and archived change move capabilities 247 → 248,
requirements 1903 → 1908, scenarios 5840 → 5860, ADRs 132 → 133 and archived
changes 424 → 425; risk rows become 248 (critical 103, standard 95, low 50)
with 68 ratchet gates. Closeout stages the fact-changing ADR/main-spec/archive
updates and exactly one final ledger wave (`802 + 93 = 895` data rows) in the
archive commit, with no `retire-nexigen-hub-preflight` or
`docs-record-integrity-preflight` rows.

## Rejected alternatives

- **Leave the archived baseline mutated and add commentary** — rejected: the
  archive table is authoritative, a note cannot restore the lost delta, and the
  after-check would keep passing trivially.
- **Keep the 92 preflight ledger rows and document them** — rejected: their
  successors resolve to no change, they inflate the ledger by 11.5 %, and the
  parser would remain unable to reject the same mistake.
- **Rewrite archive history broadly or weaken the archived check** — rejected:
  only one archived baseline was corrupted; rewriting all archives or relaxing
  `after` enforcement would erase audit history and make recurrence likely.
- **Delete all historical ledger rows and start fresh** — rejected: audit
  history must stay append-only after the one authorized preflight cleanup.

## Verification

`openspec validate docs-record-integrity --strict`,
`openspec validate --specs --strict`, `openspec validate --archived --strict`,
`python3 cmake/check_architecture_docs.py --root .`,
`--check-change-facts` for the restored archive, the helper self-tests and
targeted Python quality tests, `scripts/run-quality-gates.sh`,
`scripts/validate.sh --tier ci`, both coverage tiers
(`--tier coverage`, `--tier coverage-com`) and the canonical sequential
eight-cell `scripts/run-test-matrix.sh -j 64` (Debug/Release/TSan/ASan ×
COM/COM-free) are the acceptance bar. No production C++ header/source, build
target, schema, contract, budget or floor is changed, so runtime latency,
allocation and memory-layout impact are zero.
