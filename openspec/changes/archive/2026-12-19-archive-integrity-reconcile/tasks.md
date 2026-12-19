# Tasks

## 1. Baseline and amendment record

- [x] 1.1 Confirm the current facts with `python3 cmake/check_architecture_docs.py --root . --show-facts` (`198 / 1519 / 4325 / 329`) and list the stale claims: `grep -n "1517" openspec/changes/archive/2026-12-19-docs-residual-sync-rus-export/{proposal,design,tasks}.md` should show proposal line ~158, design lines ~158 and ~207, tasks line ~43. Also compare the archived `specs/quality/docs-drift/spec.md` (3 MODIFIED blocks, pre-split titles) with `openspec/specs/quality/docs-drift/spec.md` (6 requirements, 14 scenarios).
- [x] 1.2 Create `openspec/changes/archive/2026-12-19-docs-residual-sync-rus-export/amendment.md` (append-only post-archive amendment, dated 2026-12-19) recording:
  - actual facts at closure: capabilities `198`, requirements `1519`, scenarios `4325`, ADRs `56`, archived changes `329` (and note that the `archive-integrity-reconcile` archive makes it `330`);
  - the post-archive split of `quality/docs-drift` from the pre-split shape through the archived 3-block delta (`Active documentation is checked...`, `Forbidden legacy tokens fail...`, `The gate integrates...`) into the final 6 requirements / 14 scenarios;
  - the final requirement names (`Active prose documentation...`, `Normative specifications...`, `Forbidden legacy tokens fail in active prose and specifications`, `Legacy token exemptions...`, `The drift allowlist...`, `The gate integrates...`) and that `openspec/specs/quality/docs-drift/spec.md` is authoritative while the archived delta is the pre-archive plan;
  - explicit statement that `1517` in the archived `proposal.md`/`design.md`/`tasks.md` is superseded by `1519` and that this amendment is the correction record.
- [x] 1.3 Annotate every stale `1517` claim in the archived prose with a short post-archive note pointing to `amendment.md` and naming the actual `1519`:
  - `proposal.md` "Expected facts after archive" paragraph;
  - `design.md` D5 "Requirements: ... 1517" bullet and Verification `198 / 1517 / 4325 / 329` line;
  - `tasks.md` task 6.3.
  Leave original expected numbers and completed task states untouched; verify grep for `1517` in those files shows each occurrence in a paragraph containing or immediately followed by the amendment note/`1519`.

## 2. Document the archive-integrity rule

- [x] 2.1 Add an `### Archive facts verification` subsection to `docs/agents/quality-gates.md` after the architecture documentation parity text, stating:
  - before close-out/archiving, run `python3 cmake/check_architecture_docs.py --root . --show-facts` and compare with the change's expected facts; after archive refresh with `--write` and verify the final values;
  - post-archive spec restructures (split/rename/remove requirements/scenarios) are separate changes; if folded into an archived change they require an append-only `amendment.md` with actual facts and annotations at stale expected-fact lines, never unqualified stale numbers;
  - archived delta specs and as-planned expectations are historical and current `openspec/specs/` is authoritative.
- [x] 2.2 Keep `CHANGELOG.md` current: prepend `## Unreleased — archive-integrity-reconcile` recording the archived change amendment, the 1517→1519 reconciliation, and the new process rule; note no runtime/code/spec behavior changes.

## 3. Verification and closure

- [x] 3.1 Run `openspec validate archive-integrity-reconcile --strict`, `python3 cmake/check_docs_links.py --root .` (expect 275 active documents unchanged), `python3 cmake/check_docs_links.py --self-test`, `python3 cmake/check_architecture_docs.py --root .` and `scripts/run-quality-gates.sh`; all must pass. Verify no `openspec/specs/**` or production files changed with `git status --porcelain`.
- [x] 3.2 Archive the change with the project's `openspec archive` command for `archive-integrity-reconcile`, then run `python3 cmake/check_architecture_docs.py --root . --write` and confirm facts show only `archived_changes 329 → 330` (capabilities 198, requirements 1519, scenarios 4325, ADRs 56 unchanged). Re-run `python3 cmake/check_architecture_docs.py --root .`, `python3 cmake/check_docs_links.py --root .` and `scripts/run-quality-gates.sh`; confirm `openspec list --json` has no active changes and `git status` is clean after commit.
- [x] 3.3 Confirm the final record: `amendment.md` exists in the archived `docs-residual-sync-rus-export`; every `1517` in its proposal/design/tasks is annotated with `1519`/amendment; `docs/agents/quality-gates.md` states the post-archive facts rule; `README.md`/facts regions report `archived_changes 330`.
