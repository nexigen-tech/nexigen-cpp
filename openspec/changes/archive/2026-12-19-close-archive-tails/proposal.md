# Proposal

## Why

`openspec validate --archived` currently reports **326 passed / 5 failed**
across the 331 archived changes. Every failure is a single unchecked
administrative/verification task in a historical change whose work is already
delivered and archived:

| Archived change | Open task | Evidence the work is resolved |
|---|---|---|
| `2026-11-07-refactor-logging-json-deserialization` | `- [ ] Archive the change after the project's review requirements are satisfied.` | Change is archived at `openspec/changes/archive/2026-11-07-refactor-logging-json-deserialization` (commit `9fe318d`); all 19 substantive tasks are `[x]`. |
| `2026-11-11-refactor-complexity-hotspots` | `- [ ] 6.4 Run the project gates: cmake/check_naming.py, cmake/check_result_value.py, clang-format check, plus graphify update .` | All other tasks including full Debug/Release/TSan/ASan matrix and OpenSpec validation were `[x]`; the archived commit `a7e7929` includes `graphify-out/` refresh; the gates are green on the current tree (`check_naming.py`, `check_result_value.py`, static ladder) and the formatting check can be re-verified on surviving changed sources. |
| `2026-11-27-add-canview-view-titles` | `- [ ] 5.2 Archive this change after review.` | Archived in commit `e07140e` (2026-11-27); all 16 implementation/verification tasks are `[x]`; specs synced into `openspec/specs/hw/can/viewer/spec.md`. |
| `2026-11-27-fix-com-multi-publisher-sequence` | `- [ ] 6.2 Archive this change after review.` | Archived in commit `e07140e` (2026-11-27); all 17 implementation/verification tasks are `[x]`; specs synced into `openspec/specs/com/event-system/spec.md`. |
| `2026-12-17-app-compile-surface-wave2` | `- [ ] 5.1 Compile and pass 100% of unit/integration/CLI tests under Debug, Release, TSan and ASan ...` | Verification debt was explicitly closed by archived `2026-12-17-close-full-test-matrix`: 8/8 matrix cells PASS on `HEAD 9ab088f` plus the applied working tree (recorded in that change's `design.md` and `CHANGELOG.md`). |

The unchecked boxes are stale bookkeeping, not open implementation work.
Leaving them red makes `openspec validate --archived` noisy and hides future
archive regressions.

## What Changes

- **Close the five archive task tails in place** by turning the five `- [ ]`
  items into `- [x]` and appending a concise **Archive closure (2026-12-19)**
  evidence note to each task, naming the archive commit, follow-up change, or
  re-verified gate evidence. Do not rewrite other text, specs, designs or
  proposals in the archived changes.
- **Record the archive-closure rule** in `docs/agents/quality-gates.md`
  (`### Archive facts verification`): `openspec validate --archived` must be
  green; an archived change with an unchecked but resolved/superseded task is
  closed by marking it `[x]` with its closing evidence appended to the task,
  never by deleting the task or leaving the archive red.
- **Verify and close out.** Run `openspec validate --archived` expecting zero
  failures, re-run the static ladder and docs gates, archive this change, refresh
  generated facts (only `archived_changes 331 → 332`), and record the result in
  `CHANGELOG.md`.

## Capabilities

None. This change edits historical archived `tasks.md` checkboxes/notes,
process documentation and `CHANGELOG.md`; no OpenSpec requirement or scenario
changes, so `.openspec.yaml` sets `skip_specs: true`.

## Impact

- **Files:**
  `openspec/changes/archive/2026-11-07-refactor-logging-json-deserialization/tasks.md`,
  `openspec/changes/archive/2026-11-11-refactor-complexity-hotspots/tasks.md`,
  `openspec/changes/archive/2026-11-27-add-canview-view-titles/tasks.md`,
  `openspec/changes/archive/2026-11-27-fix-com-multi-publisher-sequence/tasks.md`,
  `openspec/changes/archive/2026-12-17-app-compile-surface-wave2/tasks.md`,
  `docs/agents/quality-gates.md`, `CHANGELOG.md`, and the generated facts
  regions after archiving this change.
- **Runtime / latency / memory:** none. No C++ source, public header, CMake
  target, spec, gate threshold, coverage floor or `.doc` binary changes.
- **Expected facts after archive:** only `archived_changes 331 → 332`;
  capabilities 198, requirements 1521, scenarios 4332, ADRs 56, modules 19,
  headers 620 (567 public + 53 detail), `source_cpp` 249 and `cli_tools` 20
  unchanged.
- **Verification:** `openspec validate close-archive-tails --strict`,
  `openspec validate --archived` (331 passed / 0 failed before this change is
  archived; 332/0 after), `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_docs_links.py --root .`,
  `scripts/run-quality-gates.sh`, and `git status` showing only the five
  archived task files, `docs/agents/quality-gates.md`, `CHANGELOG.md`, facts
  regions and this change's archive.
