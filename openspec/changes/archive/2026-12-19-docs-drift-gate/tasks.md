# Tasks

## 1. Drift gate implementation

- [x] 1.1 Create `cmake/docs-drift-allowlist.txt` with a documented TSV header and narrow categories for historical files, runtime artifacts, external dependencies and legitimate term exceptions (including synchro `runner` terminology and manifest keys); verify the file parses with the gate and a missing/malformed row fails closed.
- [x] 1.2 Implement `cmake/check_docs_links.py` with `--root`, `--allowlist` and `--self-test`: active-document discovery, optional exclusion of historical files and closed `TODO.md` entries, relative Markdown link resolution, backticked source/documentation path resolution, and forbidden legacy-token scanning with deterministic `path:line: kind: detail` output; verify `python3 cmake/check_docs_links.py --root .` exits 0 on the clean tree and reports each synthetic failure in `--self-test`.
- [x] 1.3 Ensure the gate is read-only and stdlib-only, skips external URLs/anchors/globs/placeholders and runtime-generated artifact names, and exits non-zero on missing allowlist or invalid configuration; verify temporary-root fixture runs do not modify files and missing allowlist exits non-zero naming the path.

## 2. Fixtures, static wiring and documentation

- [x] 2.1 Add `tests/quality/docs_drift_gate_test.py` covering broken Markdown links, missing backticked paths, forbidden legacy tokens, historical-file exclusion, closed-`TODO.md` exclusion, each allowlist category, missing/malformed allowlist and clean-tree success; verify `python3 tests/quality/docs_drift_gate_test.py` passes.
- [x] 2.2 Register `nexigen_docs_links_gate` and `nexigen_docs_links_gate_selftest` in `tests/CMakeLists.txt` (with the Python-absent skip fallback used by other gates), add `check_docs_links` to the gate loop in `scripts/run-quality-gates.sh`, and verify `ctest -R "docs_links"` reports both tests passing and the shared runner executes the gate.
- [x] 2.3 Update `docs/agents/quality-gates.md` (gate table and a Docs drift section), the static-depth gate descriptions/counts in `docs/project-overview-rus.md` and `docs/architecture.md` §11, and add the `quality/docs-drift` binding to `quality/traceability.tsv`; verify `python3 cmake/check_traceability.py --root .` and the documentation gate pass.
- [x] 2.4 Run `python3 cmake/check_architecture_docs.py --root . --write` to refresh facts for the new capability and verify `python3 cmake/check_architecture_docs.py --root .` passes with only the expected fact deltas.

## 3. Verification

- [x] 3.1 Run `openspec validate docs-drift-gate --strict`, `python3 cmake/check_docs_links.py --root .`, `python3 tests/quality/docs_drift_gate_test.py`, `python3 cmake/check_architecture_docs.py --root .` and `scripts/run-quality-gates.sh`; verify all pass.
- [x] 3.2 Run the full sequential test matrix `scripts/run-test-matrix.sh -j 64` and verify 100% unit tests pass under Debug, Release (`-O3 -march=native -flto` with latency gates), TSan and ASan/UBSan in both COM-free and COM cells; confirm no `include/` header changes (no Doxygen updates required) and that the architecture Mermaid diagram is unchanged (`git diff --name-only -- include/ docs/architecture.md` shows no header or diagram edits).
- [x] 3.3 Confirm `git status --porcelain` and `git diff --stat` show only the new gate/allowlist/fixture files, static-runner/CTest wiring, gate documentation, traceability row and generated fact updates.

## Workflow follow-up

- Archive the change after review and record the final fact counts in the archive flow.
- Re-run `openspec validate --strict` and `scripts/run-quality-gates.sh` after archive.
