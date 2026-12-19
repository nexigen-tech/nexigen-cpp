# Design

## Context

See `proposal.md`. `cmake/check_architecture_docs.py` already owns the single
tracked-file fact extractor (`collect_facts`), the covered-document facts-region
checks, module metadata and diagram checks, and is wired into
`scripts/run-quality-gates.sh`, the git hooks, `scripts/validate.sh` and CTest.
`docs/agents/quality-gates.md` now states a manual post-archive verification
rule; this change makes that rule callable as one deterministic command without
duplicating fact computation or adding a gate that cannot work across all
historical archives.

## Goals / Non-Goals

**Goals:**

- Add `--check-change-facts <dir>` to `cmake/check_architecture_docs.py` with a
  strict `expected-facts.tsv` schema and active/archived phase semantics.
- Validate archived mismatches through a complete, referenced `amendment.md`
  (the exact contract already used by the `docs-residual-sync-rus-export`
  amendment).
- Extend the existing self-test, synthetic fixture test and integration test so
  every pass/fail/exemption/fail-closed path is covered by existing CTest
  entries; keep the capability traceability binding.
- Update `docs/agents/quality-gates.md` and this change's own
  `expected-facts.tsv`; keep facts and docs consistent after archive.

**Non-Goals:**

- Running the mode automatically from `scripts/run-quality-gates.sh` or CI:
  archived changes legitimately diverge as later changes raise facts, and the
  mode applies to one selected change during close-out. It is a close-out tool,
  not a whole-tree gate.
- Parsing free-form prose in `proposal.md`/`design.md`/`tasks.md`; the
  structured `expected-facts.tsv` is the single machine-readable authority.
- Backfilling `expected-facts.tsv` into 330 historical archives.
- Changing existing check/`--write`/`--show-facts` behavior, production code,
  specs behavior outside the new two-requirement delta, thresholds or coverage.

## Decisions

### D1. `expected-facts.tsv` schema (change-local, strict)

Place `expected-facts.tsv` in the change directory (active or archived):

```
# fact	before	after
modules	19	19
headers_total	620	620
...
```

Rules: UTF-8 text; blank trailing lines allowed; the first non-blank line is
exactly `# fact<TAB>before<TAB>after`; every following non-blank line has
exactly three tab-separated fields; the key must be in `FACT_ORDER`; all 11
keys appear exactly once (same canonical set as the generated facts regions);
`before` and `after` are non-negative base-10 integers. Any violation exits 2
with `expected-facts.tsv:<line>: ...` or a missing-key diagnostic; parsing never
writes files. This mirrors the fail-closed style of other Python gates.

`before` is the facts baseline of the active tree before archive (deltas are not
merged yet; direct prose edits do not change counts); `after` is the expected
final values after the change is archived and `--write` refreshes the fact
regions. For changes that do not touch specs or ADRs, columns are primarily
`archived_changes` (+1) and unchanged values; for this change
`requirements 1519 → 1521`, `scenarios 4325 → 4332`, `archived_changes
330 → 331`, all others equal.

### D2. Command contract and phase classification

CLI: `python3 cmake/check_architecture_docs.py [--root DIR] --check-change-facts
<change-dir>`. Resolve `<change-dir>` as absolute or relative to root. Accept
only paths whose relative parts are `openspec/changes/<slug>` (active phase) or
`openspec/changes/archive/<date>-<slug>` (archived phase); anything else
(`openspec/changes/archive`, nested paths, missing directory) exits 2 naming
the path and expected layout. If `<change-dir>` is missing along with
`expected-facts.tsv`, report the missing change directory first (exit 2).

Exit codes and deterministic output:

- **Active match** (computed == `before`): exit 0, print
  `change-facts: ok (active; before matches; after: <key=value ...>)` listing
  all `after` values in `FACT_ORDER` so the operator sees what `--write` will
  produce after archive.
- **Active mismatch**: exit 1; one line per mismatch
  `change-facts: <key>: expected before <N>, actual <M>` and summary
  `change-facts: <n> mismatch(es)`. Active changes never check `amendment.md`.
- **Archived match** (computed == `after`): exit 0, print
  `change-facts: ok (archived; after matches)`.
- **Archived mismatch**: collect every differing key; if `amendment.md` passes
  validation (D3), exit 0 and print
  `change-facts: ok (archived; amended: <comma-separated keys>)`. Otherwise exit
  1 with each fact mismatch line and each amendment error line
  (`amendment.md: <reason>`), never accepting partial amendments.
- **Configuration/data errors** (bad change path, missing/malformed
  expected-facts, fact extraction errors): exit 2 and print the path/row/message.
  Existing modes (`run`, `--write`, `--show-facts`, `--self-test`) are untouched;
  `--check-change-facts` takes precedence over normal doc-check behavior and is
  incompatible with `--write` (document in argparse help; reject the combination
  with exit 2).

The helper only reads files. It reuses `collect_facts(root, table)` and prints
facts in `FACT_ORDER`; no new facts, no JSON dependency.

### D3. Amendment correctness contract

When an archived change is checked and any computed fact differs from `after`:

1. `<change-dir>/amendment.md` must exist and be non-empty after whitespace
   strip.
2. It must contain a line matching `^Date:\s*\d{4}-\d{2}-\d{2}\s*$` and a line
   starting `^Status:\s*\S`.
3. For every mismatched fact key, the amendment text must mention the fact name
   (accepting underscores or spaces, e.g. `archived_changes` or
   `archived changes`, case-insensitive) and the actual numeric value as a
   whitespace/punctuation-delimited integer.
4. At least one of the change's `proposal.md`, `design.md` or `tasks.md` (that
   exists) must mention `amendment.md`, ensuring readers are pointed to the
   correction record.
5. Deduplicate and order error lines deterministically (file-related first,
   then per-fact missing mentions in `FACT_ORDER`); if any condition fails, exit
   1 and list all failed conditions.

The existing `2026-12-19-docs-residual-sync-rus-export/amendment.md` satisfies
this contract for its mismatch (`requirements` and `1519` are present, `Date:`
and `Status:` lines exist, and the annotated archived prose references
`amendment.md`). Older archives without `expected-facts.tsv` are not scanned by
this mode.

### D4. Tests, docs and facts update

- `cmake/check_architecture_docs.py --self-test`: add synthetic parser/
  amendment cases (valid/invalid `expected-facts.tsv`, active/archived
  classification, valid/invalid amendment) using the existing temp-directory
  self-test style; keep original self-test cases.
- `tests/quality/architecture_docs_gate_test.py`: extend the synthetic `GateTest`
  tree with change directories and `expected-facts.tsv` fixtures, computing
  actual facts through `docs_gate.collect_facts` so the fixture stays accurate.
  Cover all seven scenarios in the spec delta plus read-only/no-write and
  invalid path/config exit-2 cases; run both Python functions and CLI
  (`main([...])`) paths.
- `tests/quality/architecture_facts_integration_test.py`: add an entrypoint
  test that copies the repository (existing helper) and runs the `--check-change-facts`
  command against a temporary active change fixture (before = computed facts)
  and an archived mismatch fixture requiring amendment, verifying exit codes
  and output; keep existing facts-gate integration tests unchanged.
- `docs/agents/quality-gates.md`: add the command to the architecture-facts code
  block, replace the manual comparison wording in `### Archive facts verification`
  with the `expected-facts.tsv` + `--check-change-facts` contract (active
  `before`, post-archive `after`, valid referenced amendment on mismatch, exit
  codes, read-only), and explicitly state the fast static ladder does not run
  the mode because it is a selected-change close-out check.
- `quality/traceability.tsv`: update the `quality/architecture-facts` note to
  mention the change-closure facts/amendment mode; no new CTest name is required
  because the existing gate/self-test/integration entries cover it.
- **Facts:** this delta adds 2 requirements and 7 scenarios to
  `quality/architecture-facts`; after archive capabilities remain 198,
  requirements `1519 → 1521`, scenarios `4325 → 4332`, archived_changes
  `330 → 331`, others unchanged. Add this change's own `expected-facts.tsv`
  with those columns, run the active check before archive, refresh all five
  fact regions with `--write` after archive, and run the archived check
  afterwards.

## Risks / Trade-offs

- **Requiring an extra `expected-facts.tsv` per change** → the file is small
  (12 lines), generated by the same fact list, and replaces free-form drift;
  authors copy the template from `docs/agents/quality-gates.md`. Missing file
  exits 2 with an actionable message.
- **Free-form amendment matching can be fooled or over-strict** → the contract
  checks presence of each mismatched fact/value, required `Date:`/`Status:` and
  an artifact reference; prose semantics remain review responsibility. Fixture
  tests cover missing fact/value/reference and misplaced header cases.
- **Checking an old archived change after later changes** would legitimately
  mismatch again; this is a close-out command, documented as such and not
  wired into whole-tree gates. It is still deterministic and can be run on a
  fresh archive immediately.
- **Direct main-spec count edits during an active change** change computed
  facts before archive; author records the close-out baseline in `before`
  explicitly (the active check verifies it), and `after` predicts the post-merge
  state. No false pass because both phases are explicit in the TSV.
- **No production/behavior change** → no ADR required; no coverage/build run
  needed beyond static gates and Python tests.

## Verification

- `openspec validate change-closure-facts --strict`.
- `python3 cmake/check_architecture_docs.py --root . --self-test` — passes.
- `python3 tests/quality/architecture_docs_gate_test.py` and
  `python3 tests/quality/architecture_facts_integration_test.py` — all pass.
- `python3 cmake/check_architecture_docs.py --root . --check-change-facts
  openspec/changes/change-closure-facts` — active check passes before archive
  (`before = 198 / 1519 / 4325 / 330`), prints expected after; after archive and
  `--write`, the same command on the archived path passes with `after = 198 /
  1521 / 4332 / 331`.
- `python3 cmake/check_architecture_docs.py --root .` and
  `scripts/run-quality-gates.sh` — green; `git status` contains only intended
  docs/change/script/test/facts files.
