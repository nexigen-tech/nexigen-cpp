# Design

## Context

See `proposal.md`. The rank table is data (`cmake/layering.tsv`); the documents are prose with
one module table each. `docs/architecture.md` uses `R<rank>` in a "Слой" column and a mermaid
diagram with `subgraph` blocks; `docs/project-brief.md` uses `L<level>` per module;
`docs/project-overview-rus.md` groups several modules per row in one layer.

Rule 1.5 already states the invariant but is marked `[review]`. The change turns the invariant
into one script, so the rule can be `[now]`.

## Goals / Non-Goals

**Goals:**

- One authority (`cmake/layering.tsv`), three documents, zero drift.
- A failure message that names the document, the line, the module, the documented rank and the
  real rank.
- The diagram is checked too: it is the part a reader trusts first.

**Non-Goals:**

- Checking prose, purpose cells or the tools list.
- Deriving the documents from the table: prose carries context the table does not, and a
  generator would flatten it.
- Enforcing anything about `docs/architecture.md` sections other than the module map and the
  diagram.

## Decisions

1. **Parity is one-directional.** `cmake/layering.tsv` is the authority; the documents are
   checked against it and never the reverse. A module missing from the table is a different
   problem (rule 1.1/1.2) and is out of scope here.

2. **Row grammar is explicit.** A validated row is `| R<n> | modules | ...` where `modules` is
   one backticked name or a comma-separated list of backticked names. A name maps to a module
   by its leading segment before `::`, so `hw::can` maps to `hw`. A row whose first cell is not
   `R<n>` is not a rank row and is skipped — except that an `L<n>` cell is an error by itself,
   because it means the old numbering came back.

3. **Completeness and uniqueness are both enforced.** Every ranked module must appear exactly
   once per document. A module appearing twice is an error even when both rows carry the right
   rank: a duplicated row means the document no longer has one statement per module.

4. **The diagram is parsed structurally, not by eye.** `subgraph <id>["ранг <n> · …"]` opens a
   block; a node `<NODE>["<module><br/>…"]` inside it belongs to that rank. `core` is a
   standalone node whose label carries its rank (`core · ранг 0`); `tools` is not a ranked
   module and is skipped. A module inside the wrong subgraph fails, and an unparsable diagram
   fails instead of passing silently.

5. **Identifiers stop shadowing the rank notation.** `subgraph R6["ранг 7 …"]` reads as rank 6
   to anyone skimming the source. The identifiers become `rank0`…`rank7`, and the gate reads
   the label, not the id.

6. **The documents keep their own voice.** Only the layer cell, the module set and the stale
   facts about `core` change; purpose text, ordering by rank and the Russian/English split stay
   as they are.

7. **One gate, three documents, one self-test.** `tests/quality/architecture_docs_gate_test.py`
   builds fixture trees with a wrong rank, a missing module, a duplicate row, an `L<n>` cell, a
   misplaced diagram node and an unparsable diagram. The CTest entry mirrors `nexigen_layering_gate`
   and `nexigen_layering_gate_selftest`.

8. **Rule 1.5 becomes `[now]` with the gate name, and ADR 0015 records the amendment.** The rule
   text stays the same; only its mechanism and its scope (three documents, not one) change.

## Risks

- **Table reformatting breaks the parser.** Mitigation: the gate fails with the line and the
  expected shape instead of skipping, which is the correct direction for a parity gate.
- **A future fourth document repeats the drift.** Mitigation: the document list is a constant
  in the script; adding a document is a one-line edit, and the gate's failure message says so.
- **The diagram changes shape.** Mitigation: an unparsable diagram is a failure; the task list
  keeps the diagram edit minimal (rename ids, move nothing else).

## Verification

- `python3 cmake/check_architecture_docs.py` passes on the fixed tree and reports 18 modules ×
  3 documents + the diagram placement.
- Fixtures in `tests/quality/architecture_docs_gate_test.py` fail on: a wrong rank, a missing
  module, a duplicate row, an `L<n>` cell, a node in the wrong subgraph, an unparsable diagram.
- `scripts/run-quality-gates.sh` runs the new gate and stays green.
- `openspec validate architecture-docs-parity --strict` passes.
