# Proposal

## Why

`cmake/layering.tsv` is the authority for module ranks: 18 modules, ranks 0–7. Two overview
documents still describe a five-level scheme that predates `runtime`, `contracts`, the
`canopen`/`hub` move and the application split:

| Module | `layering.tsv` | `docs/project-brief.md` | `docs/project-overview-rus.md` |
|---|---:|---|---|
| `runtime` | 1 | missing | missing |
| `contracts` | 3 | missing | missing |
| `recorder` | 4 | L2 | L2 |
| `phm`, `sm` | 4 | L3 | L3 |
| `app`, `synchro` | 5 | L3 | L3 |
| `exec` | 6 | L3 | L3 |
| `hw::can` | 6 | L1 | L1 |
| `hub` | 7 | L3 | L3 |
| `canopen` | 7 | L1 | L1 |

`project-brief.md` also says "Модули (16)" and gives `core` the `SpscRingBuffer`,
`ShardPool`, `thread_management` and `worker_thread` — all moved to `runtime` on 2026-12-12.
`docs/architecture.md` itself is correct (18 rows, `R0`–`R7`, zero mismatches against the
table), so the defect is in the documents around it, not in the main one.

Rule 1.5 in `docs/agents/architecture-rules.md` says the documented layers and the rank table
"must say the same thing", but it is marked `[review]` and names only `docs/architecture.md`,
so nothing checks the two documents that actually drifted. A rule that is not mechanical
drifts again the next time a module moves.

## What Changes

- **Make rule 1.5 mechanical.** Add `cmake/check_architecture_docs.py`, which reads
  `cmake/layering.tsv` and verifies, for each of the three documents, that every ranked module
  appears exactly once with its real rank, that no module outside the table appears, that the
  layer cell uses the `R<n>` notation, and that the `docs/architecture.md` mermaid subgraphs
  place each module in the subgraph whose label names its rank. `--self-test` covers each rule.
- **Fix the two documents.** `docs/project-brief.md` becomes an 18-row table with `R0`–`R7`,
  gains `runtime` (R1) and `contracts` (R3), loses the runtime primitives from the `core`
  description, and drops the stale "(16)". `docs/project-overview-rus.md` becomes `R0`–`R7`
  with `runtime` and `contracts`, and its `L4` tools row becomes explicitly "outside the
  ranks".
- **Fix the diagram's subgraph identifiers.** `docs/architecture.md` labels a subgraph
  `subgraph R6["ранг 7 …"]`; the identifiers collide with the rank notation. Rename them to
  `rank0`…`rank7` so the id and the label cannot be confused, and let the gate check the
  labels.
- **Register the gate** in `scripts/run-quality-gates.sh`, in `docs/agents/quality-gates.md`,
  and as a CTest self-test with `tests/quality/architecture_docs_gate_test.py`.
- **Promote rule 1.5** from `[review]` to `[now]` in `docs/agents/architecture-rules.md`,
  naming the gate, and record the amendment in ADR 0015.

Non-goals: changing any rank, adding a module, restructuring the documents, and checking prose
that is not a module row (purpose text is free-form and stays that way).

## Capabilities

### Modified Capabilities

- `quality/module-layering`: the rank table's authority extends to the documents — every
  documented module rank must match `cmake/layering.tsv`, in every listed document, checked by
  a static gate rather than by review.

## Impact

- **Files:** `cmake/check_architecture_docs.py`, `tests/quality/architecture_docs_gate_test.py`,
  `scripts/run-quality-gates.sh`, `tests/CMakeLists.txt`, `docs/architecture.md`,
  `docs/project-brief.md`, `docs/project-overview-rus.md`, `docs/agents/architecture-rules.md`,
  `docs/agents/quality-gates.md`, `docs/adr/0015-module-layering.md`, `CHANGELOG.md`.
- **Gates:** one new fast static gate (no build, no network); the pre-commit hook gains one
  check.
- **Performance / latency / memory / APIs:** none.
