# Proposal

## Why

The architecture-docs parity gate checks only module ranks and diagram node placement. Every
other fact in the architecture documents and README is maintained by hand and has already
drifted from the tree:

- `docs/architecture.md` states 601 headers (613 total: 570 public + 43 `detail/`),
  129 capabilities / 929 requirements / 2409 scenarios (192 / 1465 / 4172), lists `core` and
  `contracts` as `INTERFACE` (both are `STATIC`), and draws 57 module edges where the include
  graph has 70: 14 edges are missing and `recorder -> contracts` does not exist.
- `docs/project-overview-rus.md` states 496 public headers (570), 177 `.cpp` units (244), and a
  dated snapshot that still names 15/16 modules and old spec counts.
- `docs/project-brief.md` states 18 modules (19), lists `core` and `contracts` as `INTERFACE`,
  says 160 specs / 185 archived changes, and says 19 tool binaries where `tools/nexigen-*`
  has 20 directories.
- `README.md` states 68 capabilities and 1 344 scenarios (192 and 4172).
- `docs/project-overview.md` still describes 15 modules and an obsolete dependency diagram.

These are not cosmetic errors: the documents are the entry point for reviewers and AI agents,
so a stale module count, target type or dependency edge makes the documented model wrong.
The drift grows on every change that adds a module, header, dependency, ADR or capability.
The existing gate already runs in the hooks, `scripts/run-quality-gates.sh` and CTest, so
extending it is cheaper and safer than creating a new process.

## What Changes

- Extend `cmake/check_architecture_docs.py` to compute deterministic repository facts from
  tracked sources and validate them against the covered documents:
  - one canonical generated facts region per document (`docs/architecture.md`,
    `docs/project-brief.md`, `docs/project-overview-rus.md`, `docs/project-overview.md`,
    `README.md`) with a `--write` regeneration mode;
  - module-table metadata parity: rank, primary target name, CMake library type and
    per-module header count;
  - exact parity between the mermaid module edges in `docs/architecture.md` and the direct
    module-to-module include graph under `include/nexigen/` (optional/guarded headers count;
    `tools/*` arrows are ignored).
- Update the five documents: insert generated facts regions, fix stale counts and target
  types, convert the `docs/project-overview.md` module inventory to the ranked table shape,
  and redraw the mermaid edges from the actual include graph.
- Extend the existing scenario tests for the gate (stale/missing/duplicate facts regions,
  writer idempotence, target/type/header-count mismatches, missing/extra diagram edges, with
  the existing rank behaviour preserved), keep the gate in the hooks, shared runner and
  CTest, and record the decision in ADR 0042 plus updated rules/gate documentation and the
  capability traceability row.

**Performance, latency and allocation impact:** none on runtime or hot paths. No C++ header,
source, library target or API changes; no binary size or latency impact (0 ns) and no
runtime memory allocation. The gate is Python filesystem inspection only, runs in the
existing quality-gate/CTest slot (target under one second on this tree, within the 120 s
CTest timeout), and adds one small generated table per covered document.

## Capabilities

### New Capabilities

- `quality/architecture-facts`: deterministic repository fact extraction, canonical
  generated facts regions, module metadata parity, architecture-diagram edge parity, and
  their gate/self-test integration.

### Modified Capabilities

- None. The existing `quality/module-layering` rank requirements remain unchanged; the new
  checks extend the same gate and are specified under the new capability.

## Impact

Affected files: `cmake/check_architecture_docs.py`, `tests/quality/architecture_docs_gate_test.py`,
`docs/architecture.md`, `docs/project-brief.md`, `docs/project-overview-rus.md`,
`docs/project-overview.md`, `README.md`, `docs/adr/0042-architecture-facts-parity.md`,
`docs/agents/architecture-rules.md`, `docs/agents/quality-gates.md`,
`quality/traceability.tsv`, `CHANGELOG.md` (and possibly `tests/CMakeLists.txt` only if test
registration names change). No C++ API, ABI, dependency or build-target changes; gate
entrypoints (`scripts/run-quality-gates.sh`, hooks, CTest, `scripts/validate.sh`) keep
working unchanged.
