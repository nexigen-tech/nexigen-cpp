# Design

## Context

See `proposal.md`. The documentation series ended with a clean main tree and
green gates, but the archived `docs-residual-sync-rus-export` record diverged
from the final `quality/docs-drift` main spec after a post-archive requirement
split. The facts table correctly reports `requirements 1519`, while the archived
change still says `1517` and its archived delta still describes the pre-split
3-block delta. This is an integrity debt in the historical record, not in
production code or current specifications.

## Goals / Non-Goals

**Goals:**

- Make the archived `docs-residual-sync-rus-export` record self-explanatory:
  an append-only `amendment.md` records the actual facts and the split, and
  every stale `1517` in its `proposal.md`, `design.md`, `tasks.md` is annotated
  with the actual `1519` and a pointer to the amendment.
- State the mandatory post-archive facts verification and the amendment rule
  in the canonical quality documentation (`docs/agents/quality-gates.md`).
- Refresh facts only through `check_architecture_docs.py --write` after
  archiving this change; no other fact changes.

**Non-Goals:**

- Rewriting archived proposal/design/tasks numbers or the archived delta as if
  the split had been planned (history stays as-planned; the amendment explains
  the actual final state).
- Editing `openspec/specs/quality/docs-drift/spec.md` (the current main spec is
  already correct and strict-valid with 6 requirements / 14 scenarios).
- Adding a new gate or test for archival consistency: an archived change's
  expected facts are historical and later changes legitimately raise counts, so
  a persistent current-facts gate would false-positive on every older archive.
  Verification is a documented close-out step, with grep/script checks in the
  change tasks; a future dedicated archive audit tool is out of scope.
- Changing production code, CMake targets, thresholds, coverage floors, ADRs or
  capabilities.

## Decisions

### D1. Append-only amendment instead of rewriting history

The archived `/proposal.md`, `design.md`, `tasks.md` and archived delta specs
are historical evidence. Do not change the original expectation `1517` or the
delta blocks to make them look prescient. Instead add
`openspec/changes/archive/2026-12-19-docs-residual-sync-rus-export/amendment.md`
containing:

- date and relation to the original change (`2026-12-19`, post-archive
  split);
- actual fact values at closure: capabilities `198`, requirements `1519`,
  scenarios `4325`, ADRs `56`, archived changes `329` (and note that
  archived_changes becomes `330` when this reconciliation change is archived);
- exact statement that `quality/docs-drift` was split after archive from 4
  requirements/11 scenarios (pre-change) through 3 MODIFIED delta blocks into
  the final 6 requirements/14 scenarios, with the mapping of the three
  pre-split blocks to the six final requirements and the authoritative path
  `openspec/specs/quality/docs-drift/spec.md`;
- explicit statement that expected `1517` in the archived proposal/design/tasks
  is superseded by `1519`, and that archived delta specs are the pre-archive
  plan, not the final main spec.

### D2. Annotate every stale facts claim in archived prose

Add a consistent one-line note next to each `1517` occurrence in the archived
files:

- `proposal.md` "Expected facts after archive" paragraph;
- `design.md` D5 "Requirements: ... 1517" bullet and Verification `198 / 1517 /
  4325 / 329` line;
- `tasks.md` task 6.3.

Use wording such as `**Post-archive amendment:** actual final requirements are
1519; see [amendment.md](amendment.md).` Do not change any `[x]` task states or
the original expected numbers. Ensure a grep for `1517` in those three files
returns only lines that meet an accompanying `1519`/`amendment.md` annotation
(paragraph context; check both occurrences in `design.md`).

### D3. Process rule in `docs/agents/quality-gates.md`

Add a subsection (e.g. `### Archive facts verification`) after the
architecture documentation parity gate text, documenting:

1. **Before completing close-out tasks/archiving:** run
   `python3 cmake/check_architecture_docs.py --root . --show-facts` and compare
   every expected fact in the change's proposal/design/tasks with the actual
   output; after archive, refresh facts with `--write` and repeat the check.
2. **Post-archive spec changes:** a split/rename/removal of requirements or
   scenarios is a new change with its own delta specs. If it is folded into an
   archived change after the fact, the archived change MUST get an append-only
   `amendment.md` recording the actual facts and the restructure, and its
   stale expected-fact lines MUST be annotated with the actual value and a
   pointer to that amendment; never leave a stale expected number unqualified.
3. **Immutability:** archived delta specs and original expectations stay
   historical; the current `openspec/specs/` is authoritative for merged
   behavior.

The rule is documentation-only; `scripts/run-quality-gates.sh` and the docs
drift gate do not parse archived changes and remain unchanged.

### D4. Facts and verification

- No spec deltas, so capabilities/requirements/scenarios/adrs stay
  `198 / 1519 / 4325 / 56`.
- Archiving this change adds one directory under
  `openspec/changes/archive/`, so `archived_changes 329 → 330` and the five
  facts regions must be refreshed with `check_architecture_docs.py --root .
  --write`.
- `check_docs_links.py --root .` scans only active docs/specs (archived changes
  are outside scope), so it remains at 275 active documents and green; the
  documented amendment text in archive is not retroactively gated by it.
- No C++ build or coverage run is required for this Markdown/process change;
  run the static ladder and OpenSpec validation.

## Risks / Trade-offs

- **Editing archive records can look like rewriting history.** Mitigation:
  append-only `amendment.md`; original expectations stay; only annotations
  point to actual values and the archived delta is explicitly labelled as
  pre-archive plan.
- **A process rule without automation can be skipped again.** Mitigation: the
  rule names exact commands (`--show-facts`, `--write`) and is placed next to
  the architecture-facts gate docs used by agents; the change tasks verify
  grep coverage of the stale `1517` claims and the expected facts match.
- **Current main spec remains 6 requirements / 14 scenarios, not delta shape.**
  Mitigation: amendment states this explicitly and links the authoritative main
  spec; no functional spec edits are made.

## Verification

- `openspec validate archive-integrity-reconcile --strict`.
- `grep -n "1517"` in archived `proposal.md`, `design.md`, `tasks.md`: each
  occurrence is adjacent to the `1519`/amendment annotation; `amendment.md`
  exists and records `1519`, `198`, `4325`, the split map and authoritative
  main spec.
- `python3 cmake/check_architecture_docs.py --root . --show-facts` after
  archive reports `archived_changes 330` with all other facts unchanged;
  `python3 cmake/check_architecture_docs.py --root .` and
  `python3 cmake/check_docs_links.py --root .` pass.
- `scripts/run-quality-gates.sh` green; `git status` shows only the listed
  Markdown/archive/CHANGELOG changes and the new change directory.
