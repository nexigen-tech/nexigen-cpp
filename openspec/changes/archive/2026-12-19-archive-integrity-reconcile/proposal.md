# Proposal

## Why

The archived change `2026-12-19-docs-residual-sync-rus-export` and the tree
disagree on its own outcome:

- Its `proposal.md`, `design.md` and `tasks.md` record expected post-archive
  requirements as `1515 → 1517` (plus `1517` in the verification line), while
  the actual fact table is `requirements = 1519`.
- The cause is recorded only in `CHANGELOG.md`: after archive, the two long
  requirements of `quality/docs-drift` were split into behavior-scoped
  requirements. The final main spec `openspec/specs/quality/docs-drift/spec.md`
  has 6 requirements / 14 scenarios, but the archived delta
  `openspec/changes/archive/2026-12-19-docs-residual-sync-rus-export/specs/quality/docs-drift/spec.md`
  still contains 3 MODIFIED blocks with the pre-split titles. The archived delta
  therefore no longer matches the spec it is supposed to explain.
- Task 6.3 in the archived `tasks.md` is marked `[x]` while asserting the
  outdated `1515 → 1517` expectation, so a reader (or the next agent) cannot
  tell whether the change closed at 1517 or 1519 without reading the changelog.

There is also no documented process rule that makes post-archive facts
verification mandatory or tells an implementer what to do when a merged spec is
restructured after archive. Left as-is, archive records are not trustworthy
evidence of what was delivered.

## What Changes

- **Add a post-archive amendment record** to
  `openspec/changes/archive/2026-12-19-docs-residual-sync-rus-export/amendment.md`
  (append-only) stating the actual facts (`capabilities 198`,
  `requirements 1519`, `scenarios 4325`, `archived_changes 329` at that time),
  the split of `quality/docs-drift` into 6 requirements / 14 scenarios, the
  pre-split archived delta versus authoritative main spec, and that the
  expected `1517` numbers are superseded by `1519`.
- **Annotate the archived proposal/design/tasks** at every place they state
  `1517` with a short `Post-archive amendment: actual requirements 1519; see
  amendment.md` note, without rewriting the historical as-planned expectations
  or the archived delta.
- **Record the process rule** in `docs/agents/quality-gates.md` (under the
  architecture fact-parity section):
  - before marking close-out tasks complete, run
    `python3 cmake/check_architecture_docs.py --root . --show-facts` and compare
    the printed facts with the expected facts recorded in the active change;
  - after archive, refresh fact regions with `--write` and verify the final
    values against the archived change's expected numbers;
  - a post-archive spec restructure (split/rename/remove requirements or
    scenarios) is a new change with its own spec delta; if it is ever folded
    into an archived change, the archived change must carry an append-only
    `amendment.md` with the actual facts and the archived prose must point to
    it — never leave stale expected numbers unqualified.
- **No code, spec, gate or behaviour change.** Historical archive artifacts and
  the current main spec stay in place; only an amendment file, factual notes,
  process documentation, `CHANGELOG.md` and refreshed generated facts change.

## Capabilities

None. No OpenSpec requirement or scenario changes; `.openspec.yaml` sets
`skip_specs: true`.

## Impact

- **Files:** new
  `openspec/changes/archive/2026-12-19-docs-residual-sync-rus-export/amendment.md`;
  modified archived `proposal.md`, `design.md`, `tasks.md` (annotations only);
  `docs/agents/quality-gates.md`; `CHANGELOG.md`; generated facts regions after
  archive (`archived_changes 329 → 330`). No `include/`, `src/`, `tools/`,
  `cmake/`, `scripts/`, `tests/`, `quality/` or `openspec/specs/` changes.
- **Runtime / latency / memory:** none.
- **Expected facts after archive:** only `archived_changes 329 → 330`;
  capabilities 198, requirements 1519, scenarios 4325, ADRs 56, modules 19,
  headers 620 (567 public + 53 detail), `source_cpp` 249 and `cli_tools` 20
  stay unchanged.
- **Verification:** `openspec validate archive-integrity-reconcile --strict`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_architecture_docs.py --root .`,
  `scripts/run-quality-gates.sh`, plus a grep/check that every `1517` in the
  archived proposal/design/tasks is accompanied by the `1519` amendment note
  and that the amendment file exists.
