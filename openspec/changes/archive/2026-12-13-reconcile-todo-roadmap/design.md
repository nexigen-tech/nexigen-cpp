# Design

## Context

See `proposal.md`. The layering section of `TODO.md` was written when `layering-contracts`
landed and was not revisited after the follow-up series. `promote-core-shared-utilities` was
already ticked by `gate-stale-layering-rows`; the other four bullets were not.

## Goals / Non-Goals

**Goals:**

- One `[ ]` item in the section, and it is real (`decompose-exec`).
- The delivered work is still findable: a reader can see which change closed each bullet.

**Non-Goals:**

- Introducing a gate over `TODO.md`. A markdown roadmap cannot be checked mechanically without
  turning it into a list of openspec changes; the honest fix is reconciliation, not a linter.
- Restructuring the file or translating it.

## Decisions

1. **Collapse to one `[x]` line, do not delete.** The file's own convention keeps completed work
   as `[x]` with an outcome (the JSON waves do exactly this). One line per delivered change would
   keep four dead headers; one summary line with the archive dates keeps the record without the
   false open state.

2. **Name the archives, not just the change slugs.** "Archived 2026-12-12, ADR 0024" is checkable
   in one step; "done" is not. The line also names the gate that prevents regression
   (`check_layering.py` rank rules, `check_link_graph.py`, the explicit instantiations in
   `src/app/`).

3. **`decompose-exec` keeps its full text.** It is the only item where the tree still shows the
   gap (two large headers, exec sub-areas partly split: `control/`, `instance/`, `process/`,
   `resource/`, `state/`, `state_client/`, `suite/`). Trimming its wording would lose the
   remaining scope.

4. **Other sections are untouched, including the JSON "Optional" bullet.** The parser programme
   is closed with its target met; the optional continuation is a real, explicitly optional
   future, and `close-json-reach-target` already corrected its wording.

## Risks

- **A delivered item is actually incomplete.** Mitigation: each of the four is backed by an
  archived change, an ADR or a mechanical gate; the task list verifies the archive entry before
  the bullet is collapsed.
- **`decompose-exec` looks smaller than it is.** Mitigation: the bullet keeps the header sizes in
  its text so the next reader sees the scale.

## Verification

- `grep -n '^- \[ \]' TODO.md` in the layering section returns only `decompose-exec`.
- For each collapsed bullet, the archive that delivered it is present. The
  delivering slug can differ from the TODO slug (`per-module-cmake` landed in
  `2026-12-12-module-surface`, `application-slimming` in
  `2026-12-13-split-application`), so check the archive named on the TODO line
  rather than grepping the bullet name.
- `scripts/run-quality-gates.sh` stays green (no gate reads `TODO.md`, which is the point of the
  change).
