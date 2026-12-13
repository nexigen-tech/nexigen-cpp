# Design

## Context

See `proposal.md`. `cmake/check_layering.py` builds `count_rows` (one row per module, keyed
by the row's `file` column) and `core_detail` (actual includes, keyed by the module that owns
the file, `"?"` for a file outside the ranked modules). The current check visits
`core_detail` and looks up a row; it never visits a row that has no includes. The baseline has
16 such rows, allowing 73 includes over a tree that has 0.

`cmake/layering-baseline.tsv` becomes header-only in this change, so the new branch is not
exercised by the real tree — which is exactly why it needs scenario tests.

## Goals / Non-Goals

**Goals:**

- A row without an include and an include without a row fail with the same class of message.
- One row per module; a duplicate is named instead of silently shadowed.
- The baseline, the spec, the docs and `TODO.md` all state the same end state: zero rows.

**Non-Goals:**

- Removing the `core-detail-count` mechanism or turning `core/detail` into a hard failure. The
  mechanism is the documented escape hatch for a legacy promotion; with the stale rule it can
  no longer hide dead permission.
- Touching `cmake/detail-api-baseline.tsv`, `cmake/link-graph-baseline.tsv`,
  `cmake/tidy-baseline.tsv` or their deadlines.
- Cleaning the remaining stale `TODO.md` lines (separate change).

## Decisions

1. **Stale means `core_detail.get(module, 0) == 0`, not "module is absent".** Absence is how
   the dict behaves today, but the explicit zero makes the condition independent of that:
   if `scan` ever writes a zero entry, the row is still stale.

2. **Mirror the existing message.** The rank baseline prints
   `baseline:{n}: stale row, the violation no longer exists: {file} {rule} {include} (delete the row)`.
   The count-row branch prints the same shape with `{module} core-detail-count nexigen/core/detail`,
   so one message teaches both rules and the existing tests keep their `assert_fails` style.

3. **Duplicate rows fail at parse time of the count table.** `count_rows[module] = row` keeps
   the last row; the earlier one is invisible to every later check. Detecting the collision
   when filling the dict is the only place that can see both rows.

4. **The deadline rule stays independent.** An expired row still fails as expired; a stale row
   also fails regardless of its date. Both messages may appear for one row, which is correct:
   the row is wrong on two counts, and the user fixes it once.

5. **The spec delta keeps the historical scenario and adds a new one.**
   `The baseline is empty at the end of this change` is scoped to the `layering-contracts`
   archive and stays true of that moment ("only `core/detail` count rows remain"); it is not
   rewritten to describe today. The new `The baseline holds no rows` scenario is scoped to this
   change and records the current end state. `openspec validate --strict` rejects a MODIFIED
   block that drops an existing scenario, which is the right rule: a reader of the main spec
   sees both the history and the present rule.

6. **The docs follow the code in the same commit.** `docs/agents/quality-gates.md` currently
   says "`core-detail-count` rows are per-module ceilings; they may only shrink" — it must add
   "a row with no remaining include fails as stale". `docs/agents/architecture-rules.md` gets a
   new dated refinement-log entry; its 2026-12-10 line stays, because it records what was true
   then.

## Risks

- **A legitimate row is reported stale because the include moved into a tool file.** Mitigation:
  `core_detail` keys a tool-owned include under `"?"`, so a row for a named module with no
  includes really is dead; the new test covers the tool path only if needed, and the real tree
  has 0 includes, so the delete is verified by the gate itself.
- **Someone adds a row to silence the stale error.** Mitigation: a row with no include fails
  again on the next run, and the requirement forbids adding rows after the gate lands.
- **The spec delta removes a scenario another change relies on.** Mitigation: the archived
  change keeps it; `openspec validate --strict` must pass before implementation.

## Verification

- `python3 cmake/check_layering.py` prints `0 baseline row(s)`, `0 core/detail include(s)` and
  exits 0 after the 16 rows are deleted.
- `python3 tests/quality/layering_gate_test.py` passes, including the new stale and duplicate
  cases; `ctest -R nexigen_layering_gate` passes in a configured tree.
- A temporary baseline with one `core-detail-count` row and no includes fails with
  "stale row, the violation no longer exists"; two rows for one module fail with the duplicate
  message.
- `scripts/run-quality-gates.sh` stays green, and `cmake/check_ratchet.py` still accepts 50
  gates (no threshold moves).
- `openspec validate gate-stale-layering-rows --strict` passes.
