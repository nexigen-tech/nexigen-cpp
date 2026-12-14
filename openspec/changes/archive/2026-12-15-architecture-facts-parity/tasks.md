# Tasks

Build and test with `-j 64`. This change is Python tooling + documentation: no C++ headers,
sources or runtime paths change, so the latency/allocation and Doxygen rules apply only as
"verify no header changed". The oracle is: the gate computes facts from tracked files, every
covered document matches, `--write` is idempotent, and the existing rank checks still pass.

## 1. Fact extraction and canonical facts region

- [x] 1.1 In `cmake/check_architecture_docs.py`, add the pure fact extractor with the D1 definitions (`modules`, `headers_total`, `headers_public`, `headers_detail`, `source_cpp`, `cli_tools`, `capabilities`, `requirements`, `scenarios`, `adrs`, `archived_changes`). Verify by running it on the repo and comparing each value with independent shell counts (`cmake/layering.tsv`, `find include/nexigen -name '*.hpp' -o -name '*.h'`, detail split, `find src -name '*.cpp'`, `tools/nexigen-*` dirs, `openspec/specs/**/spec.md` and `### Requirement`/`#### Scenario` lines, `docs/adr/*.md`, direct dirs under `openspec/changes/archive/`); verify two runs print identical output and missing source dirs fail loudly.
- [x] 1.2 Add the canonical renderer and marker handling (`<!-- architecture-facts:begin -->` / `<!-- architecture-facts:end -->`), the check-mode comparison errors (document, line, key, documented vs computed value) and the explicit `--write` mode. Verify with unit/fixture cases: stale value fails, missing/duplicated/nested/unbalanced markers fail, `--write` rewrites only region content, a second `--write` is byte-identical, default check never writes, and `--write` refuses a document without a region.
- [x] 1.3 Update the gate's module docstring/usage and keep the existing text-parser `--self-test` passing; verify `python3 cmake/check_architecture_docs.py --self-test` and `python3 cmake/check_architecture_docs.py --root .` behave as expected on the fixture tree.

## 2. Facts regions in the covered documents and stale-prose cleanup

- [x] 2.1 Insert the facts marker shell in `docs/architecture.md`, `docs/project-brief.md`, `docs/project-overview-rus.md`, `docs/project-overview.md` and `README.md`, run `python3 cmake/check_architecture_docs.py --root . --write`, and verify each block matches the canonical table and a second run changes nothing.
- [x] 2.2 Remove or replace stale hardcoded counts outside the regions and point prose to the block: architecture intro/summary (601 headers, 129/929/2409, second copy), project-brief ("Модули (18)", 160 specs/185 archived, 19 binaries if it conflicts with `cli_tools`), overview-rus structure/snapshot values (496 public headers, 177 `.cpp`, 15/16 modules, 171 specs, 13 ADR, 269 archived), README "68 capabilities and 1 344 executable scenarios", and overview.md "15 модулей". Verify `grep -R` finds no stale tracked counts in those five docs and the gate passes with stale-claim fixture tests.
- [x] 2.3 Re-date or relabel remaining historical snapshot metrics in `docs/project-overview-rus.md` and `docs/project-overview.md` as dated snapshots rather than current values; verify the documents read coherently and no current-state claim contradicts the facts region.

## 3. Module table metadata parity

- [x] 3.1 Extend the markdown module-table parser to read header aliases (`Цель`/`Target`, `Тип`/`Type`, `Заголовки`/`Headers`) and validate target against the primary row of `cmake/link-targets.tsv`, library type against `add_library(<target> <TYPE>)` across `CMakeLists.txt`/`src/**/CMakeLists.txt` (ignoring `ALIAS`), and per-module header count against `include/nexigen/<module>/`. Verify failure cases: wrong target, wrong type (`INTERFACE` vs `STATIC`), wrong header count, absent/ambiguous target/type; verify a document with only rank/module columns still passes rank checks.
- [x] 3.2 Add `docs/project-overview.md` to the ranked default documents and rewrite its module inventory as the standard `R<n>` table with current target/type/header-count/role columns (19 modules, including `wire`/`canopen`/`synchro`/`runtime`/`contracts`). Verify `check_architecture_docs.py --root .` reports rank and metadata errors until the table matches `cmake/layering.tsv`, `cmake/link-targets.tsv`, CMake types and header trees, then passes.
- [x] 3.3 Fix the remaining module tables in `docs/architecture.md` and `docs/project-brief.md` (`core` and `contracts` types `STATIC`, all targets/header counts/ranks current; header counts include `detail/` as the column does today) and verify every metadata cell passes the gate.

## 4. Diagram edge parity

- [x] 4.1 Compute direct module include edges from headers under `include/nexigen/` (all `.hpp`/`.h`, including guarded optional headers, skipping self-targets and the `tools/*` pseudo-node) and compare them exactly with the mermaid arrows (`-->` and `-.->`) mapped to module names. Verify failure messages name `docs/architecture.md` plus `missing edge A -> B` / `extra edge A -> B`; verify tools arrows and node-rank checks do not interfere.
- [x] 4.2 Update the mermaid map in `docs/architecture.md` to the computed graph: remove the non-existent `recorder -> contracts`, add the missing real edges (current tree expects all 70 direct include edges, including COM-guarded edges such as `logging -> com`, `exec -> com`, `app -> com`), and keep every node under its rank subgraph with only `core` carrying its rank in the label. Verify `check_architecture_docs.py --root .` passes both rank placement and edge parity.

## 5. Scenario tests and process documentation

- [x] 5.1 Extend `tests/quality/architecture_docs_gate_test.py` synthetic tree (`cmake/layering.tsv`, `cmake/link-targets.tsv`, module `CMakeLists.txt`, headers + `detail/`, `src/*.cpp`, `tools/nexigen-*`, `openspec/specs`, `docs/adr`, archive dirs, five covered docs with markers) with scenarios for every new failure and `--write`; keep all existing rank/placement tests. Verify the gate test file passes from `python3 tests/quality/architecture_docs_gate_test.py` and from CTest (`ctest -R 'nexigen_architecture_docs_gate' --output-on-failure`).
- [x] 5.2 Record the decision and enforcement: write `docs/adr/0042-architecture-facts-parity.md`; extend/add rules in `docs/agents/architecture-rules.md` as `[now]` with a Refinement-log entry; update the architecture-docs parity section in `docs/agents/quality-gates.md` (covered docs, facts table, `--write`, metadata/edge checks); add `quality/architecture-facts` to `quality/traceability.tsv` bound to `nexigen_architecture_docs_gate,nexigen_architecture_docs_gate_selftest`; update `CHANGELOG.md`. Verify `check_traceability.py`, `check_vocabulary.py`, `check_architecture_docs.py` and the docs checks pass.
- [x] 5.3 Add any needed CTest registration or fixture updates in `tests/CMakeLists.txt` only if the existing `nexigen_architecture_docs_gate` / `..._selftest` commands need new inputs; verify `ctest -N | grep architecture_docs` lists the gate and selftest and both pass.

## 6. Verification and closure

- [x] 6.1 Run the complete static gate ladder and the architecture-doc scenarios: `scripts/run-quality-gates.sh`, `python3 cmake/check_architecture_docs.py --root .`, `python3 cmake/check_architecture_docs.py --self-test`, `python3 tests/quality/architecture_docs_gate_test.py`, `ctest -R 'nexigen_architecture_docs' --output-on-failure`. Verify all exit 0 and the gate runs inside pre-commit/pre-push.
- [x] 6.2 Compile and pass 100% of unit tests under Debug, Release (`-O3 -march=native -flto` with latency gates), ThreadSanitizer (`-DNEXIGEN_ENABLE_TSAN=ON`) and AddressSanitizer (`-DNEXIGEN_ENABLE_ASAN=ON`), for example via `scripts/validate.sh --tier ci --j 64` plus the Release/TSan/ASan builds already present; verify 0 failed tests in each configuration.
- [x] 6.3 Verify no C++ header changed (`git diff --name-only -- include/` is empty); therefore update Doxygen comments only if a header change slipped in (none expected). Verify the Mermaid diagram in `docs/architecture.md` is updated and matches the computed include edges.
- [x] 6.4 Run `graphify update .` and verify `openspec validate architecture-facts-parity --strict` (or archive validation) plus `git status` show only expected changed files.

## Workflow follow-up

- Archive the change with `openspec-archive` after implementation and review, sync the delta spec into `openspec/specs/quality/architecture-facts/spec.md`, and re-run the gate ladder on the archived tree.
- Verify the archived change's spec delta merges cleanly and the new capability row remains valid in `quality/traceability.tsv`.
