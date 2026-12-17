# Design

## Context

See `proposal.md`. Checked facts at the start of this change (2026-12-16, clean tree at
`d51989a`):

- `openspec/changes/archive/2026-12-16-decompose-exec/` has all 24 tasks `[x]` and ADR 0046.
- `openspec/changes/archive/2026-12-16-latency-budget/` has all 17 tasks `[x]`, ADR 0039 is
  present, `quality/latency-budget.tsv` exists, `TODO.md` has the `[x] P3-40` entry, and
  `openspec list --json` reports `changes: []`.
- `TODO.md` lines 18–31 contain the `decompose-exec` entry; its outcome is correct, but the
  final sentence still reads:
  `Остаются follow-up'ы: P3-30 ..., P3-40 через восстановленное активное изменение
  latency-budget (измерительная половина закрыта latency-baseline, бюджетная остаётся
  открытой), P3-42 (гигиена карантина) и дашборд nexigen-hub ...`.
- The only currently open `TODO.md` entries after the closed P3-40 are the dashboard, the
  JSON `Optional` note, the wave-numbers reproduction note, P3-30, P3-38(b) and P3-42.
- No concurrent/atomic component or memory-layout decision is involved.

## Goals / Non-Goals

**Goals:**

- Make the `decompose-exec` follow-up sentence state the real remaining items and the fact that
  P3-40/latency-budget is closed/archived.
- Keep the edit surgical: one sentence in one bullet, plus changelog and generated facts.
- Keep all docs/facts gates green and OpenSpec validation strict-clean.

**Non-Goals:**

- Do not touch the P3-42 work or mark P3-42/P3-30 open items closed; `p3-42-quarantine-
  readmission` is a separate active change prepared next.
- Do not change `decompose-exec` outcome text, `latency-budget` archive, ADR 0046/0039,
  specs, code or tests.
- Do not rewrite other `TODO.md` sections or translate/restructure the file.
- Do not add a machine check over `TODO.md`.

## Decisions

1. **One-sentence correction only.** Replace the trailing follow-up sentence of the
   `decompose-exec` entry with the real list:
   `Остаются follow-up'ы: P3-30 (разрезка hub/http_server.cpp), P3-42 (гигиена карантина) и
   дашборд nexigen-hub (первый пункт TODO).` Keep the entry `[x]`, its outcome and the ADR
   0046 link unchanged; keep the closed P3-40 entry itself unchanged.

2. **Do not rewrite history into a fake open item.** `latency-budget` is archived and P3-40 is
   closed; the follow-up note should not claim an active change exists. P3-42 remains a real
   open item handled by its own change, which the next task will prepare and apply.

3. **Changelog entry.** Add `## Unreleased — fix-todo-exec-followup-note` (or a single line in
   the changelog convention) stating that only the `decompose-exec` follow-up sentence was
   aligned with the archived `latency-budget`/closed P3-40 state; no code or behavior change.

4. **Facts refresh after archive.** Before archiving, facts are unchanged (`archived_changes
   310`). Archiving this change adds one directory under `openspec/changes/archive/`, so run
   `python3 cmake/check_architecture_docs.py --root . --write` after the archive step and
   verify `archived_changes 311` appears only in the generated facts regions. The later P3-42
   change, when archived, will raise it again; never hand-edit the facts counts.

## Risks

- **Accidentally marking P3-42 closed or removing it from the remaining list.** → Verify
  `git diff TODO.md` contains only the `decompose-exec` closing sentence; P3-42 remains `[ ]`.
- **Forgetting facts after archive.** → Task includes `--write`, a second `--write` with no
  changes, check mode, and a post-archive fact check.
- **Scope creep into P3-42 fixes.** → This change is docs-only (`skip_specs: true`); the
  P3-42 change is prepared separately and touches the tests/quarantine table.

## Verification

- `git diff TODO.md` shows only the follow-up sentence change; `grep -n '^- \[ \]' TODO.md`
  returns the same set of open items before and after.
- `grep -n 'P3-40' TODO.md` still shows the closed `[x] P3-40` entry (unchanged) and the
  `decompose-exec` sentence no longer claims it is active.
- `openspec validate fix-todo-exec-followup-note --strict` passes; `openspec list --json`
  shows only expected active changes.
- `python3 cmake/check_architecture_docs.py --root .` passes, and after archive with the facts
  writer `archived_changes` reflects the new archive directory (311 if this change is archived
  first).
- `CHANGELOG.md` contains the new docs-only entry and no code/spec files changed.
