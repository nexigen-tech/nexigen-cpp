# Tasks

This is a documentation-only correction. No source files or C++ builds are changed.

## 1. Verify the status mismatch

- [x] 1.1 Confirm `openspec/changes/archive/2026-12-16-decompose-exec/` has all 24 tasks
  `[x]`, `openspec/changes/archive/2026-12-16-latency-budget/` has all 17 tasks `[x]`, ADR
  0039 exists, `quality/latency-budget.tsv` exists, `TODO.md` has the closed `[x] P3-40`
  entry and `openspec list --json` reports no active changes.
- [x] 1.2 Confirm the stale sentence is only in the `decompose-exec` entry of `TODO.md`
  (`P3-40 через восстановленное активное изменение latency-budget ... бюджетная остаётся
  открытой`) and that the real remaining items are P3-30, P3-42 and the dashboard.

## 2. Edit TODO.md surgically

- [x] 2.1 In the `[x] decompose-exec` entry, replace only the trailing follow-up sentence so it
  reads that the remaining follow-ups are P3-30 (`hub/http_server.cpp` split), P3-42
  (quarantine hygiene) and the `nexigen-hub` dashboard, and does not claim P3-40 or
  `latency-budget` is active/open. Keep the entry `[x]`, the outcome text and ADR 0046 link
  unchanged; keep the closed `[x] P3-40` entry itself unchanged.
- [x] 2.2 Verify `git diff TODO.md` contains only that sentence hunk; the set of `^- \[ \]`
  lines is unchanged and still includes P3-42 and P3-30; do not touch any other TODO item.

## 3. Changelog and verification

- [x] 3.1 Add a `CHANGELOG.md` entry recording that the `decompose-exec` follow-up sentence
  was aligned with the archived `latency-budget`/closed P3-40 state; no code, spec, API or
  behavior changes.
- [x] 3.2 Run `openspec validate fix-todo-exec-followup-note --strict`,
  `python3 cmake/check_architecture_docs.py --root .`, and inspect
  `git diff --name-status` to verify only `TODO.md` and `CHANGELOG.md` changed (before
  archiving). No facts change yet.
- [x] 3.3 Archive `fix-todo-exec-followup-note` with `openspec-archive` after review; then run
  `python3 cmake/check_architecture_docs.py --root . --write`, verify the only fact delta is
  `archived_changes 310 -> 311` in the generated facts regions, run `--write` a second time
  and confirm zero changes, and run check mode to confirm it passes.

## Workflow follow-up

- After archiving, `openspec list --json` should show no active changes until the separate
  `p3-42-quarantine-readmission` change is applied.
- The P3-42 change will refresh facts again when it archives; do not combine that change's
  test/quarantine edits with this docs-only change.
