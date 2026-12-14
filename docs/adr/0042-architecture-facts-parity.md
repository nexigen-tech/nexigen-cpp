# ADR 0042 — Architecture facts parity in docs and README

- **Status:** Accepted
- **Date:** 2026-12-14
- **Scope:** `cmake/check_architecture_docs.py`, `tests/quality/architecture_docs_gate_test.py`,
  `tests/quality/architecture_facts_integration_test.py`, `scripts/validate.sh`,
  `docs/architecture.md`, `docs/project-brief.md`, `docs/project-overview-rus.md`,
  `docs/project-overview.md`, `README.md`, `docs/agents/architecture-rules.md`,
  `docs/agents/quality-gates.md`, `quality/traceability.tsv`, `CHANGELOG.md`
- **Change:** `openspec/changes/architecture-facts-parity`
- **Spec:** `quality/architecture-facts`
- **Gates:** `cmake/check_architecture_docs.py`, `nexigen_architecture_docs_gate`,
  `nexigen_architecture_docs_gate_selftest`,
  `nexigen_architecture_facts_integration_test`, `scripts/run-quality-gates.sh`,
  `scripts/validate.sh`
- **Amends:** ADR 0015 rule 1.5 (extended coverage, same rank authority)

## Context

`cmake/check_architecture_docs.py` (ADR 0015, `architecture-docs-parity`) checked only
module ranks and diagram node placement. The other facts in the architecture docs and README
were maintained by hand and drifted:

- `docs/architecture.md` said 601 headers (tree: 613 = 570 public + 43 detail), 129
  capabilities / 929 requirements / 2409 scenarios (192 / 1465 / 4172), `core` and `contracts`
  as `INTERFACE` (both `STATIC` by CMake), `exec` 62 headers (63), and drew 57 module edges
  against 70 direct include edges: 14 edges missing and one invented (`recorder -> contracts`).
- `docs/project-overview-rus.md` said 496 public headers (570), 177 `.cpp` (244), 16 modules
  (19), 171 specs / 13 ADRs / 269 archived changes (192 / 39 / 303).
- `docs/project-brief.md` said 18 modules (19), `INTERFACE` for `core`/`contracts`, 160 specs,
  185 archived changes, 19 tool binaries (`tools/nexigen-*`: 20).
- `docs/project-overview.md` still described 15 modules and an obsolete dependency sketch.
- `README.md` said 68 capabilities and 1 344 scenarios.

The facts are cheap and deterministic to compute from tracked files (no configure/build,
network or git history), and the gate already runs in the hooks, shared static-gate runner
and CTest. Manual refreshes recreated the drift after every module or dependency change.

## Decision

### D1. Extend the existing checker; compute one canonical fact set

`cmake/check_architecture_docs.py` gains a pure fact extractor:

| key | authority and counting rule |
|---|---|
| `modules` | non-comment rows of `cmake/layering.tsv` |
| `headers_total` / `headers_public` / `headers_detail` | `.hpp` + `.h` files under `include/nexigen/`, split by a `detail` path segment |
| `source_cpp` | `.cpp` files recursively under `src/` |
| `cli_tools` | directories directly under `tools/` whose name starts `nexigen-` |
| `capabilities` / `requirements` / `scenarios` | `openspec/specs/**/spec.md` files and `### Requirement` / `#### Scenario` lines |
| `adrs` | `docs/adr/*.md` files |
| `archived_changes` | directories directly under `openspec/changes/archive/` |

Missing source trees are errors, not zeroes. *Rejected:* a second `check_architecture_facts.py`
gate — it would duplicate module-table parsing, runner/hook wiring and rank configuration.
*Rejected:* CMake File API for target types — it needs a configure step and a build tree.

### D2. Generated facts region with explicit `--write`

The four architecture documents and `README.md` each carry exactly one region between
`<!-- architecture-facts:begin -->` and `<!-- architecture-facts:end -->` holding a canonical
Markdown table rendered in fixed fact order (UTF-8/LF, no timestamps). Check mode compares
the region exactly and reports document, line, key, documented value and computed value;
missing, duplicated, nested or unbalanced markers fail separately. `--write` rewrites only
the body of existing regions, refuses documents without a region, and is never implicit.

### D3. Module-table metadata parity

The markdown parser reads header aliases (`Цель`/`Target`, `Тип`/`Type`,
`Заголовки`/`Headers`) and checks only columns a document declares. Authorities: primary
target from `cmake/link-targets.tsv` (`role=primary`), library type from
`add_library(<target> <TYPE>)` in `CMakeLists.txt`/`src/**/CMakeLists.txt` (ignoring `ALIAS`),
header count from `include/nexigen/<module>/` (including `detail/`). Absent or ambiguous
target/type fails; a rank-only layer table remains rank-checked. `docs/project-overview.md`
joins the ranked documents and its module table is rewritten to the standard `R<n>` shape.

### D4. Diagram edges equal the direct module include graph

The mermaid parser maps node ids to modules and compares `-->`/`-.->` arrows between mapped
modules with the direct module-to-module include edges of all headers under
`include/nexigen/` (guarded optional headers included, self-edges excluded, the `tools/*`
pseudo-node and its arrows ignored). Equality is exact; missing and extra edges fail naming
both modules. Diagram edits remain manual; `--write` does not rewrite mermaid.

### D5. Documentation, tests and process

Stale hardcoded counts are replaced by references to the facts region; historical snapshots
in the overview documents are dated rather than presented as current. `docs/architecture.md`,
`docs/project-brief.md` and `docs/project-overview.md` state real target types and header
counts; the mermaid map draws all 70 direct edges. The synthetic-tree scenario tests in
`tests/quality/architecture_docs_gate_test.py` cover stale/missing/duplicate/unbalanced
regions, writer idempotence/refusal, target/type/header-count failures, missing/extra/tools
diagram edges and the existing rank cases. `tests/quality/architecture_facts_integration_test.py`
drives the shared runner, a CTest invocation of the gate and the pre-commit hook against a
temporary copy with a stale fact and requires non-zero exits; `scripts/validate.sh` runs the
gate in the static-gate block. Rule 1.5 is extended and rule 1.9 marks the fact and edge
contract `[now]`; `quality/architecture-facts` is bound to the gate tests in
`quality/traceability.tsv`.

## Consequences

- Every new module, header, dependency, ADR or capability requires a one-line update to the
  facts region (`--write`) and, for a cross-module include, the mermaid diagram. The failure
  names the exact file/fact/edge.
- Prose outside the checked region, LOC/coverage snapshots and git-history metrics remain
  outside the contract; historical sections are explicitly dated.
- No runtime, layout, shard, atomic, hot-path or allocation surface changes; this is Python
  tooling and documentation only.
