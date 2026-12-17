# Proposal

## Why

The closed `decompose-exec` entry in `TODO.md` still carries a stale follow-up sentence:
it says `P3-40` remains open "через восстановленное активное изменение `latency-budget`
(измерительная половина закрыта `latency-baseline`, бюджетная остаётся открытой)".
The tree no longer matches that text: `latency-budget` is archived with all 17 tasks `[x]`,
ADR 0039 records the budget and regression gate, P3-40 is marked closed, and
`openspec list` reports no active changes. A reader of `TODO.md` would look for pending
work that is already delivered and for an active change that no longer exists.

The remaining real follow-ups after `decompose-exec` are P3-30 (`hub/http_server.cpp`
split), P3-42 (quarantine re-admission) and the `nexigen-hub` dashboard.

## What Changes

- In the `decompose-exec` `[x]` entry only, replace the closing follow-up sentence so it names
  the actual remaining items: P3-30, P3-42 and the `nexigen-hub` dashboard. State that
  `latency-budget`/P3-40 is archived/closed (ADR 0039) rather than active or pending.
- Leave the `decompose-exec` outcome text, `contracts-com-split` and every other `TODO.md`
  item byte-identical; do not mark P3-42 or P3-30 done in this change.
- Add a short `CHANGELOG.md` entry recording this documentation-only correction.
- After archiving this change, refresh the generated architecture facts with
  `python3 cmake/check_architecture_docs.py --root . --write`: archiving adds this change
  directory, so `archived_changes` moves `310 -> 311` (and a subsequent P3-42 change adds its
  own archived directory); capabilities, requirements, scenarios, headers and ADRs do not
  change. Check mode and a second `--write` must be clean.

No code, tests, specs, capabilities, behavior or build gates are changed. This is a pure
roadmap-truth correction (`.openspec.yaml` sets `skip_specs: true`).

## Capabilities

None. `TODO.md` and `CHANGELOG.md` carry no spec-level behavior; the change declares
`skip_specs: true`.

## Impact

- **Files:** `TODO.md`, `CHANGELOG.md`, and the generated facts regions in
  `docs/architecture.md`, `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md` and `README.md` after archiving (`archived_changes`
  count only).
- **Gates:** `openspec validate fix-todo-exec-followup-note --strict`,
  `python3 cmake/check_architecture_docs.py --root .`; no code gate changes.
- **Performance / latency / memory / APIs:** none; no source or installed artifact changes.
