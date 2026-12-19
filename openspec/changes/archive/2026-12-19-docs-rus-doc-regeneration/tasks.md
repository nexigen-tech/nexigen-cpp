# Tasks

## 1. Export helper

- [x] 1.1 Add `scripts/regenerate-rus-docs.py` with deterministic Markdown-to-HTML conversion (headings, fenced code, inline markup, tables, paragraphs), discovery of paired `docs/*-rus.md`/`docs/*-rus.doc` files, explicit name selection, a `--self-test` mode, fresh temporary LibreOffice profile/output directories, `--convert-to "doc:MS Word 97"`, OLE2 magic/`Composite Document File V2` validation and atomic replacement of targets; verify `python3 scripts/regenerate-rus-docs.py --self-test` passes and missing `soffice` produces a clear diagnostic before modifying files.
- [x] 1.2 Update `.opencode/skills/component-docs/SKILL.md` to document the committed helper invocation, its prerequisites and the existing LibreOffice fresh-profile/atomic-move gotcha; verify the documented command matches `python3 scripts/regenerate-rus-docs.py --help`.

## 2. Regenerate Russian Word exports

- [x] 2.1 Run `python3 scripts/regenerate-rus-docs.py` to regenerate all fifteen paired `docs/*-rus.doc` files; verify `file docs/*-rus.doc` reports `Composite Document File V2 Document` for every file and that all `docs/*-rus.md` sources are unchanged (`git diff --name-only -- 'docs/*-rus.md'` is empty).
- [x] 2.2 Verify the generated documents contain rendered headings, tables and code blocks (spot-check extracted text from representative outputs such as `docs/metrics-rus.doc`, `docs/time-base-rus.doc` and `docs/project-overview-rus.doc`) and confirm `git diff --stat` shows only the `.doc` outputs, the new helper, the updated skill instructions and the generated `graphify-out/` refresh required by repository policy.

## 3. Verification

- [x] 3.1 Run `openspec validate docs-rus-doc-regeneration --strict`, `python3 cmake/check_architecture_docs.py --root .`, and `scripts/run-quality-gates.sh`; verify all pass with facts unchanged.
- [x] 3.2 Run the full sequential test matrix `scripts/run-test-matrix.sh -j 64` and verify 100% unit tests pass under Debug, Release (`-O3 -march=native -flto` with latency gates), TSan and ASan/UBSan in both COM-free and COM cells; confirm no `include/` header changes (no Doxygen updates required) and no architecture Mermaid changes.
- [x] 3.3 Confirm `git status --porcelain` and `git diff --stat` show no production C++, CMake, gate threshold or Markdown source changes (the generated `graphify-out/` refresh required by repository policy is expected).

## Workflow follow-up

- Archive the change after review and re-run `openspec validate --strict` and `scripts/run-quality-gates.sh`.
