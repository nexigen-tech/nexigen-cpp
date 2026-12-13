# Tasks

## 1. The checker

- [x] 1.1 Add `cmake/check_architecture_docs.py` with `--root`, `--table`, `--docs` and `--self-test`; read ranks from `cmake/layering.tsv` and the three documents from a constant list. Verify it runs on the current tree and reports every mismatch it should find.
- [x] 1.2 Implement the row grammar: `| R<n> | \`mod\` |`, a comma-separated list of backticked modules, and the `hw::can` → `hw` mapping by leading segment. Verify a grouped row and a single-module row both parse.
- [x] 1.3 Implement completeness and uniqueness per document, and reject any rank cell in `L<n>` notation with a message pointing at the rank table. Verify each failure names the document and the line.
- [x] 1.4 Implement the mermaid check: `subgraph <id>["ранг <n> · …"]` blocks, node labels `["<module><br/>…"]`, the standalone `core · ранг 0` node, and `tools` skipped. Verify a node in the wrong subgraph fails and an unparsable diagram fails rather than passing.
- [x] 1.5 Add `--self-test` with synthetic documents covering the six failure modes. Verify `python3 cmake/check_architecture_docs.py --self-test` passes.

## 2. Tests and registration

- [x] 2.1 Add `tests/quality/architecture_docs_gate_test.py` following the layering gate test pattern: fixtures for a wrong rank, a missing module, a duplicate row, an `L<n>` cell, a misplaced diagram node and an unparsable diagram, plus the passing tree. Verify all cases pass.
- [x] 2.2 Register `nexigen_architecture_docs_gate` and `nexigen_architecture_docs_gate_selftest` in `tests/CMakeLists.txt` beside the layering entries, with the same working directory and timeout conventions. Verify `ctest -R nexigen_architecture` finds both.

## 3. Fix the documents

- [x] 3.1 In `docs/architecture.md`, rename the mermaid subgraph identifiers to `rank0`…`rank7` so they no longer shadow the rank notation, and move nothing else. Verify the module table still has 18 rows with `R0`–`R7` and the diagram renders with unchanged labels.
- [x] 3.2 In `docs/project-brief.md`, rewrite the module table as 18 rows with `R0`–`R7`: add `runtime` (R1) and `contracts` (R3), set `hw::can` 6, `canopen` 7, `recorder` 4, `phm`/`sm` 4, `app`/`synchro` 5, `exec` 6, `hub` 7, and change the heading "(16)" to "(18)". Remove `SpscRingBuffer`, `ShardPool`, `thread_management` and `worker_thread` from the `core` description and point to `runtime`.
- [x] 3.3 In `docs/project-overview-rus.md`, replace the `L0`–`L4` table with `R0`–`R7`: `core`; `runtime`; `chrono`, `com`; `contracts`, `diagnostics`, `logging`, `metrics`, `tracing`; `recorder`, `phm`, `sm`; `app`, `synchro`; `exec`, `hw::can`; `hub`, `canopen`. Turn the tools row into an explicit "вне рангов" row and remove "SPSC-очереди, потоки и affinity" from the `core` description.
- [x] 3.4 Run `python3 cmake/check_architecture_docs.py` and confirm zero mismatches across 18 modules × 3 documents and the diagram.

## 4. Wire the gate and the rule

- [x] 4.1 Add `check_architecture_docs` to the gate loop in `scripts/run-quality-gates.sh` and to that file's header comment. Verify `scripts/run-quality-gates.sh` is green.
- [x] 4.2 Add the gate to the table and a short section in `docs/agents/quality-gates.md`, stating that `cmake/layering.tsv` is the authority and the three documents are checked against it.
- [x] 4.3 Promote rule 1.5 in `docs/agents/architecture-rules.md` from `[review]` to `[now]`, name `cmake/check_architecture_docs.py`, and extend the rule's scope to the three documents. Verify the rule table and the "today" column agree.
- [x] 4.4 Append a dated amendment to `docs/adr/0015-module-layering.md`: the documented ranks are now machine-checked against the table in three documents and the diagram.

## 5. Prove it bites

- [x] 5.1 Temporarily set `exec` to `R3` in `docs/project-brief.md` and run the gate. Verify it fails naming the document, the line, `exec`, `R3` and `R6`, then revert.
- [x] 5.2 Temporarily change one `R<n>` cell to `L<n>` and run the gate. Verify it fails with the "rank table is the only numbering" message, then revert.

## 6. Close out

- [x] 6.1 Add a `CHANGELOG.md` entry: the two documents now state the real ranks, the missing modules are added, and rule 1.5 is mechanical.
- [x] 6.2 Run `scripts/run-quality-gates.sh` and `python3 cmake/check_ratchet.py --root .`. Verify both are green.
- [x] 6.3 Run `graphify update .`, then archive the change with `openspec archive architecture-docs-parity` and verify `openspec list` shows only the intended in-flight changes.
