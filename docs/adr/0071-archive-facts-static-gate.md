# ADR 0071: Archive facts enforced by the normal static gate

- **Status:** Accepted
- **Date:** 2026-12-21
- **Change:** `enforce-archived-facts`
- **Decision:** The normal architecture-docs gate
  (`python3 cmake/check_architecture_docs.py --root .`) validates every
  archived change carrying `expected-facts.tsv` against computed facts,
  accepts a mismatch only through the existing append-only `amendment.md`
  rules, keeps legacy archives without the file accepted, and refuses
  `--write` while any active or archived change-fact error exists.
  `--check-change-facts <dir>` remains the read-only selected-change
  comparator.

## Context

The `quality/architecture-facts` capability already required managed active
changes to carry `expected-facts.tsv` and checked active `before` values in the
default architecture-docs gate. Archived changes were checked only by the
explicit `--check-change-facts <dir>` helper, which the fast
`scripts/run-quality-gates.sh` ladder deliberately did not invoke because later
changes legitimately raise the canonical facts.

That rule was therefore disciplinary. `mutation-wave1` archived with
`adrs 68 → 69` and `archived_changes 352 → 353` while leaving **21 archived
changes** failing `--check-change-facts` (including the immediately preceding
`tidy-critical-burndown`, which had no amendment at all). The defect surfaced
only in a post-change architecture review and was repaired by a separate
bookkeeping commit (`b976b2e`) with append-only amendments and exact
`amendment.md` references. A prose rule in `docs/agents/quality-gates.md`
alone cannot prevent the next archive from silently leaving a stale tail.

The existing gate already centralizes fact collection, strict
`expected-facts.tsv` parsing (`parse_expected_facts`) and amendment validation
(`validate_amendment`). The missing piece was a scanner over archived changes
called from `run()`, which is shared by `scripts/run-quality-gates.sh`, both
git hooks, CTest `nexigen_architecture_docs_gate` and `scripts/validate.sh`.

## Decision

### D1. Scan archived changes in the default gate

`check_archived_changes(root, facts)` scans directories directly under
`openspec/changes/archive/`:

1. It skips non-directories and archives without `expected-facts.tsv`
   (legacy archives remain accepted).
2. It parses present files with `parse_expected_facts` using the
   archive-relative source path
   `openspec/changes/archive/<date>-<slug>/expected-facts.tsv`; malformed
   headers, missing/duplicate/unknown facts and non-integers fail closed naming
   the path and row/key.
3. It compares the `after` value with each computed canonical fact.
4. A matching archive passes. On mismatch it delegates to
   `validate_amendment(change_dir, mismatches)`.
5. A valid amendment passes; otherwise the gate reports the archive path, each
   `expected after <want>, actual <actual>` fact mismatch and each
   `amendment.md: <reason>` error.

`run()` evaluates active and archived change errors together. In check mode
either list fails the gate with the existing mismatch summary. In `--write`
mode any active or archived error refuses all facts-region rewrites, prints
the errors and exits 1. The success summary and the selected-change
`--check-change-facts <dir>` code path and messages stay unchanged.

### D2. Reuse amendment validation, do not duplicate it

`validate_amendment` remains the single authority for non-empty
`amendment.md`, `Date: YYYY-MM-DD`, `Status:`, structured
`<fact>: <actual>` / `<fact> = <actual>` lines (bullets, backticks, bold and
underscore/space spellings) and the exact `amendment.md` reference token in
`proposal.md`, `design.md` or `tasks.md`. Both the normal gate and the
selected-change helper therefore accept and reject exactly the same records.

### D3. Gates, documentation and tests

No new runner step or CLI flag is needed: the shared runner, hooks, CTest and
`scripts/validate.sh` already invoke the default gate. The
`quality/architecture-facts` capability gains one requirement and five
scenarios for stale archives, valid amendments, legacy archives, malformed
archives and `--write` refusal. `scripts/run-quality-gates.sh` header,
`docs/agents/quality-gates.md`, `quality/traceability.tsv`, `CHANGELOG.md`
and the generated facts regions are updated. Self-tests, scenario tests and
entrypoint integration tests cover the archived-change paths through the
shared runner and CTest command. Because the archived-facts requirement adds
five scenarios, the scenario-map scanner also accepts `# @scenario` annotations
in Python test sources and the five new scenarios are bound to the Python gate
tests, keeping the existing scenario-binding share above its locked floor
without changing any ratchet threshold.

### Rejected alternatives

- **Keep the disciplinary close-out rule alone:** already failed once when a
  successor archive was merged without amendments.
- **Add a CI-only archived-facts step:** would leave local hooks, CTest and
  `scripts/validate.sh` blind and duplicate the gate entrypoint.
- **Require `expected-facts.tsv` in legacy archives:** historical archives
  without the file are immutable legacy records; keeping them accepted avoids
  rewriting history.
- **Auto-write amendments or facts:** amendments are reviewed, append-only
  historical evidence; a generator could mask drift instead of forcing an
  explicit record.
- **Merge `--check-change-facts` into the scanner:** its selected-change exit
  codes, output and read-only diagnostics are an existing contract.

## Consequences

- Archived `expected-facts.tsv` drift fails automatically in the normal static
  gate, pre-commit/pre-push hooks, CTest and `scripts/validate.sh`; a stale
  tail can no longer be archived silently.
- A new archive that raises canonical facts requires append-only amendments
  and exact `amendment.md` references for affected predecessor archives in the
  same commit.
- `--write` becomes fail-closed on archived drift as well as active drift, and
  `--check-change-facts <dir>` keeps its behavior for close-out diagnostics.
- Legacy archives without `expected-facts.tsv` continue to pass unchanged.
- The scenario-binding share remains above its locked ratio (776 / 4 356 =
  17.81 % against floor 17.72 %) with the five new spec scenarios bound to the
  new Python gate tests; no ratchet threshold changes.
- No production code, headers, `src/`, `tools/`, CMake targets, coverage
  exclusions, compile/test-cycle budgets or ratchet thresholds change.
