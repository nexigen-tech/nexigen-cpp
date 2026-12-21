# Tasks

## 1. Baseline and artifact check

- [x] 1.1 Record starting facts with `python3 cmake/check_architecture_docs.py --root . --show-facts` (`modules 19`, `headers 620/567/53`, `source_cpp 249`, `cli_tools 20`, `capabilities 198`, `requirements 1521`, `scenarios 4332`, `adrs 56`, `archived_changes 332`) and baseline gate output `python3 cmake/check_docs_links.py --root .` (`docs-links: ok (275 active document(s) checked)`). Confirm `git status --porcelain` shows only `openspec/changes/docs-drift-recursive-safety/`.
- [x] 1.2 Validate the artifacts: `openspec validate docs-drift-recursive-safety --strict`; confirm `expected-facts.tsv` has header `# fact<TAB>before<TAB>after`, all 11 rows, and `before` equals current facts with `after` = `scenarios 4333`, `archived_changes 333`, other facts equal.

## 2. Extend gate scope

- [x] 2.1 In `cmake/check_docs_links.py` `active_documents()`: collect `docs/articles/**/*.md` via `articles.rglob("*.md")` and add `docs/safety/**/*.md` via `safety.rglob("*.md")` when the directories exist; keep sorted/dedup/allowlist filtering unchanged and do not recurse the whole `docs/` root (avoid the `docs/specs` symlink). Update the module docstring to list `docs/articles/**/*.md` and `docs/safety/**/*.md`.
- [x] 2.2 Extend `cmake/check_docs_links.py --self-test`: add clean fixture files `docs/articles/hw/deep.md` and `docs/safety/traceability.md`, plus failure cases for broken link, missing backticked path and forbidden token in each scope (assert paths like `docs/articles/hw/deep.md:1: ...` and `docs/safety/traceability.md:1: ...`). Keep all existing self-test cases passing.
- [x] 2.3 Extend `tests/quality/docs_drift_gate_test.py`: create clean nested article (`docs/articles/hw/deep.md`) and safety document (`docs/safety/traceability.md`) in setUp; add tests for nested article broken link/missing path/forbidden token, safety broken link/missing path/forbidden token, clean-tree pass, and read-only behavior; keep existing 32 tests green. Run `python3 tests/quality/docs_drift_gate_test.py`.

## 3. Documentation, spec and traceability

- [x] 3.1 Update `docs/agents/quality-gates.md`: `Docs drift` table row and section text replace `docs/articles/*.md` with `docs/articles/**/*.md` and add `docs/safety/**/*.md` in the active prose list. Do not change gate rules/allowlist semantics.
- [x] 3.2 Update the `quality/docs-drift` traceability note in `quality/traceability.tsv` to mention nested article and safety scope; confirm `python3 cmake/check_traceability.py --root .` remains green.
- [x] 3.3 Confirm the `quality/docs-drift` delta in this change contains the full modified requirement and one added scenario; run `python3 cmake/check_architecture_docs.py --root .` (pre-archive facts unchanged) and `python3 cmake/check_docs_links.py --root .` expecting **277 active document(s)** clean.

## 4. Verification, archive and facts

- [x] 4.1 Run pre-archive checks: `python3 cmake/check_docs_links.py --root . --self-test`, `python3 tests/quality/docs_drift_gate_test.py`, `python3 cmake/check_architecture_docs.py --root .`, `python3 cmake/check_traceability.py --root .`, `scripts/run-quality-gates.sh`; run the active closure check `python3 cmake/check_architecture_docs.py --root . --check-change-facts openspec/changes/docs-drift-recursive-safety` and verify it reports `active; before matches` with `after` showing `scenarios=4333`, `archived_changes=333` (exit 0). Confirm no C++/CMake/threshold/exclusion changes in `git status`.
- [x] 4.2 Archive the change with the project's `openspec archive` command; run `python3 cmake/check_architecture_docs.py --root . --write`; verify `--show-facts` shows only `scenarios 4332 → 4333` and `archived_changes 332 → 333` (`capabilities 198`, `requirements 1521`, `adrs 56`, headers/modules/source/tools unchanged); run `python3 cmake/check_architecture_docs.py --root . --check-change-facts openspec/changes/archive/2026-12-19-docs-drift-recursive-safety` expecting `archived; after matches` (exit 0).
- [x] 4.3 Re-run `python3 cmake/check_docs_links.py --root .` (expect 277 active documents), `python3 cmake/check_architecture_docs.py --root .`, `python3 cmake/check_traceability.py --root .`, `scripts/run-quality-gates.sh` and `openspec validate --changes --strict` after archive. Add `## Unreleased — docs-drift-recursive-safety` to `CHANGELOG.md` summarizing recursive articles + safety scope, tests/docs, and facts delta. Confirm `openspec list --json` empty and `git status` clean after commit.

## Amendment reference

See [amendment.md](amendment.md) for the append-only archived-facts correction recorded after successor archives raised the current tree facts.
