# Design

## Context

See `proposal.md`. `openspec validate --archived` checks that every task in
archived changes is complete. The repository has five old archived changes with
one unchecked task each; none represents unfinished code, specs or migrations.
They are stale checkboxes for work that is already delivered or superseded by a
later archived change. This change closes them with evidence rather than
rewriting history or adding new behavior.

## Goals / Non-Goals

**Goals:**

- Make `openspec validate --archived` green over the whole archive by closing
  exactly the five known tasks with a short evidence note.
- Keep historical proposals, designs, specs and all other archived text
  untouched; only the unchecked task lines change from `[ ]` to `[x]` with an
  appended resolution note.
- Record the closure convention in `docs/agents/quality-gates.md` so future
  archive tails are reconciled instead of left red.

**Non-Goals:**

- Re-running or claiming a fresh full eight-cell test matrix for historical
  changes; use existing recorded evidence (`close-full-test-matrix`, archive
  commits) and current-tree gate re-verification where applicable.
- Editing any archived spec, proposal, design or README; deleting tasks;
  changing production code, tests, CMake, thresholds, coverage or ADRs.
- Backfilling `expected-facts.tsv` or amendments into old archives.

## Decisions

### D1. Close each task in place with evidence

For each file, change only the one `- [ ]` line to `- [x]` and append an
explicit `Archive closure (2026-12-19):` note on the same task (wrapped across
lines as needed):

1. `2026-11-07-refactor-logging-json-deserialization/tasks.md` — "Archive the
   change..." → evidence: archived at this path (commit `9fe318d`); all 19
   implementation tasks complete.
2. `2026-11-11-refactor-complexity-hotspots/tasks.md` — task 6.4 gates →
   evidence: `cmake/check_naming.py` and `cmake/check_result_value.py` exit 0 on
   the current tree, `scripts/run-quality-gates.sh` is green, and
   `clang-format --dry-run --Werror` is clean on the surviving files changed by
   `a7e7929`; `graphify-out/` was refreshed in `a7e7929` and remains current.
   (Tasks must actually run these checks before marking `[x]`; if a check fails,
   fix nothing unrelated silently — record the exact gate status in the note and
   stop. The expected state is green.)
3. `2026-11-27-add-canview-view-titles/tasks.md` — task 5.2 archive → evidence:
   archived in `e07140e`; 16/16 substantive tasks complete; spec synced at
   `openspec/specs/hw/can/viewer/spec.md`.
4. `2026-11-27-fix-com-multi-publisher-sequence/tasks.md` — task 6.2 archive →
   evidence: archived in `e07140e`; 17/17 substantive tasks complete; spec
   synced at `openspec/specs/com/event-system/spec.md`.
5. `2026-12-17-app-compile-surface-wave2/tasks.md` — task 5.1 matrix
   verification → evidence: closed by archived
   `openspec/changes/archive/2026-12-17-close-full-test-matrix` (8/8 cells PASS
   on `HEAD 9ab088f` plus applied working tree, recorded in its `design.md` and
   `CHANGELOG.md`); this closure edit changes no code or tests.

Format example:

```
- [x] 5.2 Archive this change after review. **Archive closure (2026-12-19):**
  archived in `e07140e`; see the archive directory for the merged spec.
```

Do not add new `amendment.md` files: these are incomplete checkbox states, not
facts disagreements; `amendment.md` remains reserved for post-archive fact/spec
restructure records per `quality-gates.md`. No facts count changes from editing
archived task text (only the archived directory count changes when this change
archives).

### D2. Process documentation

Append a numbered item to `### Archive facts verification` in
`docs/agents/quality-gates.md`:

> **Archived task tails:** `openspec validate --archived` must stay green. An
> archived change whose remaining unchecked task is already complete or
> superseded is closed by marking that task `[x]` with a short evidence note
> (archive commit, follow-up change, or re-verified gate) appended to the task;
> never delete the task or leave the archive red.

This is intentionally docs-only: the authoritative enforcement is
`openspec validate --archived` in the OpenSpec verification loop, not a new
custom gate. `scripts/run-quality-gates.sh` and `docs-drift` are unchanged.

### D3. Facts and verification

- No spec deltas: capabilities 198, requirements 1521, scenarios 4332, ADRs 56
  stay unchanged.
- Archiving this change adds one archive directory:
  `archived_changes 331 → 332`; refresh the five facts regions with
  `python3 cmake/check_architecture_docs.py --root . --write`.
- Verification:
  - `python3 cmake/check_naming.py`, `python3 cmake/check_result_value.py`,
    surviving-source `clang-format --dry-run --Werror`, and
    `scripts/run-quality-gates.sh` all green before/after edits;
  - `openspec validate close-archive-tails --strict`;
  - `openspec validate --archived` — expected **331 passed / 0 failed** after
    closing the five tasks and before archiving this change; **332/0** after
    archiving it;
  - `python3 cmake/check_architecture_docs.py --root .`,
    `python3 cmake/check_docs_links.py --root .`.
  - No C++ build or coverage rerun is required; `git status` shows only the
    five archived task files, `docs/agents/quality-gates.md`, `CHANGELOG.md`,
    generated fact rows and the new change/archive.

## Risks / Trade-offs

- **Marking a task `[x]` without running its stated verification.** Mitigation:
  D1 item 2 explicitly runs the current gates/format check before closing; item
  5 references the already recorded archived matrix evidence; other items were
  archiving-only tasks whose archive presence is direct proof.
- **Rewriting frozen archive history.** Mitigation: only the five stale task
  lines change (plus appended evidence note); proposals, designs, specs, other
  tasks and facts are untouched.
- **Facts drift.** Mitigation: `--write` after archive and expected `archived_changes
  331 → 332` verified with `--show-facts`; all other counters predicted
  unchanged.
