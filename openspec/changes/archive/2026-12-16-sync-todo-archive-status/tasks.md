# Tasks

This change is a roadmap/archive/spec-sync correction. No source code is edited; build with
`-j 64` is not required, and no runtime tests are added.

## 1. Verify the archive state

- [x] 1.1 Confirm `openspec/changes/archive/2026-12-16-decompose-exec/` exists with all 24 task
  checkboxes `[x]`, ADR 0046 exists, and `TODO.md` has the `[x] decompose-exec` outcome; verify
  the tree matches (32 targets in 19 modules, 68 direct edges, 612 headers = 567 public + 45
  detail, 247 `src/` `.cpp`, `exec`/`app` rows `INTERFACE`/33 headers). Record the check.
- [x] 1.2 Confirm `openspec/changes/archive/2026-12-16-latency-budget/` exists with five files
  and all 15 tasks unchecked (`grep -c '^- \[ \]' .../tasks.md` = 15); confirm the tree lacks
  `quality/latency-budget.tsv`, `docs/adr/0039-latency-budget.md`, `check_latency.py --budget`
  / regression mode, a release-bar threshold, a benchmark delay injection and the
  `exec.supervisor.tick_jitter_us` metric; confirm `openspec/specs/quality/latency/spec.md`
  contains the five budget requirements appended by the archive (not present in `763d95c^`).
- [x] 1.3 Confirm current facts (`check_architecture_docs.py --root . --show-facts`):
  requirements 1494, scenarios 4251, archived_changes 309, capabilities 196, and record the
  expected deltas after the restore/revert (requirements 1489, scenarios 4245,
  archived_changes 308; capabilities unchanged).

## 2. Restore `latency-budget` and undo the premature spec sync

- [x] 2.1 Move `openspec/changes/archive/2026-12-16-latency-budget/` to
  `openspec/changes/latency-budget/` preserving all five files unchanged (`.openspec.yaml`
  `created: 2026-12-13`, all 15 tasks `[ ]`, proposal/design/delta spec intact); verify
  `openspec list --json` reports `latency-budget` in-progress with 0/15 tasks and the archive
  no longer contains it.
- [x] 2.2 Revert only the prematurely archived requirements in
  `openspec/specs/quality/latency/spec.md`: remove everything from
  `### Requirement: A budget is recorded per scenario` to EOF (the five budget/injection
  requirements and their scenarios), restoring the six measurement requirements; verify the
  file equals `git show 763d95c^:openspec/specs/quality/latency/spec.md` and the restored
  change's `specs/quality/latency/spec.md` delta file is untouched.
- [x] 2.3 Verify `openspec validate latency-budget --strict` passes (valid, 15 open tasks) and
  `openspec list --json` shows only the active `sync-todo-archive-status` and
  `latency-budget`; `decompose-exec` remains archived.

## 3. Synchronize `TODO.md`

- [x] 3.1 Keep the `decompose-exec` entry `[x]` with its outcome and ADR 0046 reference; update
  only its trailing follow-up sentence so the remaining items are named truthfully (P3-30,
  P3-40 via the restored active `latency-budget`, P3-42, and the `nexigen-hub` dashboard). Do
  not edit the other completed layering entries.
- [x] 3.2 Keep `P3-40` as `[ ]`; replace its stale `**Статус 2026-12-13:** ... принадлежат
  изменению latency-budget.` tail with the 2026-12-16 status: `latency-baseline` done (ADR
  0038; five scenarios, `quality/latency.tsv`, checker, nightly, report-only release bar);
  `latency-budget` archived prematurely with 0/15 tasks and no budget file/ADR 0039/`--budget`
  mode/injection/metric; restored to active `openspec/changes/latency-budget/` and its
  premature main-spec requirements removed; P3-40 remains open and closes only after that
  change is implemented (proposal refinements: budget in `quality/latency-budget.tsv`, 15 %
  AND 2σ rule, 25 % starting slack, 30-day window, ADR 0039).
- [x] 3.3 Verify `git diff TODO.md` shows only the `decompose-exec` follow-up note and the
  P3-40 status tail; `grep -n '^- \[ \] P3-40' TODO.md` still matches; the dashboard, JSON
  `Optional` note, P3-30, P3-38(b) and P3-42 entries are byte-identical and open/closed states
  are unchanged.

## 4. Docs facts and changelog

- [x] 4.1 Run `python3 cmake/check_architecture_docs.py --root . --write`; verify only the
  generated facts regions change in `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md` and `README.md`, with
  `capabilities 196` unchanged, `requirements 1489`, `scenarios 4245`,
  `archived_changes 308`; run `--write` a second time and verify zero changes, then run check
  mode and verify it passes.
- [x] 4.2 Add a `CHANGELOG.md` entry `## Unreleased — sync-todo-archive-status` recording the
  roadmap/archive truth sync: `latency-budget` restored to active (0/15) and main latency spec
  reverted to the measurement-only contract; `TODO.md` P3-40 kept open with accurate status and
  `decompose-exec` note aligned; generated facts counts updated; no code/runtime/API change.
- [x] 4.3 Run `python3 cmake/check_traceability.py`, `python3 cmake/check_vocabulary.py`,
  `python3 cmake/check_ratchet.py`, `python3 cmake/check_public_surface.py` and the relevant
  architecture-docs gate; verify all pass with no code/spec binding changes beyond the facts
  and restored latency spec.

## 5. Close out

- [x] 5.1 Inspect `git diff --name-status` and verify only the planned paths changed:
  `TODO.md`, `CHANGELOG.md`, `openspec/specs/quality/latency/spec.md`,
  `openspec/changes/sync-todo-archive-status/**`, the rename of
  `openspec/changes/archive/2026-12-16-latency-budget` -> `openspec/changes/latency-budget`,
  and the five generated facts regions. Verify no `src/`, `include/`, `tests/`, `tools/`,
  `quality/` or `cmake/` files changed.
- [x] 5.2 Run `openspec validate latency-budget --strict` and
  `openspec validate sync-todo-archive-status --strict`; verify both are valid and
  `openspec list --json` shows `latency-budget` in-progress 0/15 and the sync change
  in-progress.
- [x] 5.3 Archive `sync-todo-archive-status` with `openspec-archive` after review; verify the
  archive contains it (skip_specs) and `openspec list --json` leaves only `latency-budget`
  active at 0/15. Archiving this change adds one archive directory, so run
  `python3 cmake/check_architecture_docs.py --root . --write` again and verify the facts
  regions now show `archived_changes 309` (all other facts unchanged), check mode passes, and
  `TODO.md` still has P3-40 open and the restored change is untouched.

## Workflow follow-up

- Do not implement `latency-budget` inside this cleanup change; that work belongs to the
  restored active `latency-budget` change (its 15 tasks remain the checklist).
- After archiving, verify the generated facts (`archived_changes 309`, `requirements 1489`,
  `scenarios 4245`) are refreshed in the same commit; the restore itself is complete when
  `openspec list` shows `latency-budget` at 0/15 and the docs gate is green.
