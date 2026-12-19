# Design

## Context

See `proposal.md`. `cmake/check_architecture_docs.py` already owns the canonical
facts extractor, the `--check-change-facts <dir>` phase comparator and the
strict `expected-facts.tsv` parser. The normal architecture-docs check is wired
into `scripts/run-quality-gates.sh` (and therefore `.githooks/pre-commit`,
`.githooks/pre-push`, CI static checks), CTest `nexigen_architecture_docs_gate`
and `scripts/validate.sh`. It currently does not validate active change
records, and `validate_amendment()` uses a substring check for `amendment.md`.

## Goals / Non-Goals

**Goals:**

- Make `scripts/run-quality-gates.sh` / pre-commit fail when any active change
  directory under `openspec/changes/<slug>` lacks a valid `expected-facts.tsv`,
  while archived legacy changes without the file remain accepted.
- Tighten the amendment reference check to exact `amendment.md` filename/path
  tokens (reject `old-amendment.md`, `amendment.md.bak`, etc.).
- Cover both behaviors in self-test, fixture tests and integration tests, and
  document them in `docs/agents/quality-gates.md`.

**Non-Goals:**

- Running the full phase comparison (`before`/`after` or archived amendment
  semantics) for every active/archived change in the fast ladder;
  `--check-change-facts` remains the explicit close-out comparator because
  archived expectations legitimately diverge after later changes.
- Changing `expected-facts.tsv` schema, `--check-change-facts` phase semantics,
  amendment content rules (fact/value/Date/Status) beyond exact reference
  matching, or the allowlists/gates.
- Production code, CMake targets, thresholds, coverage or ADR changes.

## Decisions

### D1. Active-change validation function and wiring

Add to `cmake/check_architecture_docs.py`:

- `parse_expected_facts(text, source=EXPECTED_FACTS_NAME)`: accept an optional
  source label so errors name the full change-relative path when parsing active
  records (`openspec/changes/<slug>/expected-facts.tsv:<line>: ...`); default
  preserves existing `expected-facts.tsv:<line>` messages and tests.
- `check_active_changes(root) -> list[str]`: if `root/openspec/changes` exists,
  iterate its immediate subdirectories in sorted name order; skip `archive`.
  For each directory, require `<change>/expected-facts.tsv` and parse it with
  `parse_expected_facts`. Missing file error:
  `openspec/changes/<slug>/expected-facts.tsv: file not found (active change requires expected-facts.tsv)`.
  Malformed file errors carry the full path and line/missing-key text from the
  parser. Non-directory entries are ignored; archived changes are never read.
- `run()`: call `check_active_changes(root)` before writing/checking. In check
  mode append the errors to the existing `errors` list (normal failure summary
  `architecture-docs: N mismatch(es)` includes them); in `--write` mode print
  errors and fail before rewriting any region. `--show-facts`,
  `--check-change-facts` and `--self-test` modes are unchanged and do not scan
  active changes. Because `run()` is invoked by
  `scripts/run-quality-gates.sh`, `.githooks/*`, CTest
  `nexigen_architecture_docs_gate` and `scripts/validate.sh`, no new script or
  CTest registration is needed; a malformed/missing active record fails all of
  them.

When the change is active, its own `expected-facts.tsv` satisfies this check;
when archived, no active directory remains (and older archives lacking the file
are accepted).

### D2. Exact amendment reference token

Add:
```
AMENDMENT_REFERENCE = re.compile(
    r"(?<![A-Za-z0-9_.-])(?:[A-Za-z0-9_.-]+/)*amendment\.md(?![A-Za-z0-9_.-])")
```
In `validate_amendment`, replace the substring scan (`"amendment.md" in text`)
with `AMENDMENT_REFERENCE.search(text)` for each of `proposal.md`, `design.md`,
`tasks.md`; if none match, emit the existing reason
`not referenced as amendment.md in proposal.md, design.md or tasks.md`.
Matches `amendment.md`, `` `amendment.md` ``, `[amendment.md](amendment.md)`,
`./amendment.md`, `dir/amendment.md`; rejects `old-amendment.md`,
`amendment.md.bak`, `myamendment.md`, `amendment.mdx`. Keep fact-name/value,
`Date:`/`Status:` and non-empty checks unchanged. Existing real amendment
regression fixture continues to pass.

### D3. Tests

- `cmake/check_architecture_docs.py --self-test`: add synthetic active-change
  directory checks (missing file -> error naming path; valid expected-facts ->
  no errors; malformed -> parse error) and exact-reference checks (accepted
  `./amendment.md`, rejected `old-amendment.md` and `amendment.md.bak`), keeping
  all existing scenarios.
- `tests/quality/architecture_docs_gate_test.py`:
  - create `openspec/changes/active-one/proposal.md` and run normal `run_gate()`
    -> fail with `openspec/changes/active-one/expected-facts.tsv: file not found`;
    write valid expected-facts via existing helper `write_change_facts` and
    confirm normal gate passes; add a malformed active `expected-facts.tsv` case
    failing with the full path and parser line/error; confirm existing
    `openspec/changes/archive/*` dirs without files do not trigger active errors;
  - in amendment tests, verify substring references (`old-amendment.md`,
    `amendment.md.bak`) fail with the unreferenced error while exact
    `./amendment.md` / `[amendment.md](amendment.md)` pass; preserve all existing
    tests.
- `tests/quality/architecture_facts_integration_test.py`: add an entrypoint test
  that copies the repository, creates `openspec/changes/missing-facts/proposal.md`
  without `expected-facts.tsv`, runs `scripts/run-quality-gates.sh` (or the
  direct gate + shared runner) and asserts non-zero with
  `openspec/changes/missing-facts/expected-facts.tsv`; keep existing tests.
- `docs/agents/quality-gates.md`: rewrite the Archive facts verification intro
  and numbering to state that the normal static check enforces
  `expected-facts.tsv` for every active change directory (missing/malformed
  fails hooks/CI naming full path; archived legacy without file accepted), while
  `--check-change-facts` remains the selected-change phase comparator not run
  by the fast ladder; amend item 3 to require an exact `amendment.md`
  filename/path token (substrings such as `old-amendment.md` or
  `amendment.md.bak` do not count). Keep all other rules intact.
- `quality/traceability.tsv`: update the `quality/architecture-facts` note to
  mention active-change expected-facts enforcement and exact amendment
  reference; no new CTest names.
- **Facts:** delta adds 1 requirement (`Active changes require expected-facts.tsv
  in static gates`, 3 scenarios) and modifies the amendment requirement (+1
  scenario `Substring reference does not count`), so pre-archive facts are
  198/1521/4333/56/333 and post-archive are 198/1522/4337/56/334. Add
  `expected-facts.tsv` for this change; run `--check-change-facts` active before
  archive and archived after archive; refresh the five fact regions with
  `--write`.

## Risks / Trade-offs

- **Active change creation before expected-facts exists** → the change's
  artifacts must include `expected-facts.tsv` from the start; the gate failure
  message names the exact missing file, and `--check-change-facts` prints the
  schema contract. No active changes exist at this commit.
- **Too-strict reference matching** → regex accepts relative/prefixed paths and
  markdown link/backtick forms, and existing real amendment fixture is a
  regression test; substring false positives are rejected explicitly.
- **Historical archives without expected-facts** → `check_active_changes` skips
  `openspec/changes/archive`, so legacy archives remain valid; `--check-change-facts`
  on old archives without the file still exits 2 by design (documented).
- **No behavior/performance impact** → Python-only checks in the existing gate;
  no C++/CMake/threshold changes.

## Verification

- `openspec validate enforce-change-closure --strict`.
- `python3 cmake/check_architecture_docs.py --root . --self-test` — passes.
- `python3 tests/quality/architecture_docs_gate_test.py` and
  `python3 tests/quality/architecture_facts_integration_test.py` — pass.
- `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_docs_links.py --root .`,
  `scripts/run-quality-gates.sh` — green; active change missing file fails the
  shared runner before fix and passes with valid expected-facts.
- `--check-change-facts` active pass before archive (`198/1521/4333/333`) and
  archived pass after archive (`198/1522/4337/334`).
