# quality/architecture-facts Specification

## Purpose

Keeps the architecture documents and README truthful by deriving their volatile repository
facts from tracked sources and mechanically checking generated facts, module metadata and
dependency-diagram edges.

## Requirements

### Requirement: Architecture facts come from tracked repository sources

The fact extractor SHALL derive values only from tracked repository files, without a
configure/build step, network, git history or external counters. Modules come from
`cmake/layering.tsv`; header counts from `include/nexigen/`; source units from `src/`;
CLI tools from `tools/nexigen-*`; OpenSpec counts from `openspec/specs/**/spec.md`; ADRs
from `docs/adr/`; archived changes from `openspec/changes/archive/`.

#### Scenario: Current tree yields exact deterministic counts

- **WHEN** the extractor runs on a clean tree
- **THEN** module count equals the non-header rows of `cmake/layering.tsv`, total header count equals files with `.hpp` or `.h` suffix under `include/nexigen/`, public and detail counts partition that total by a `detail` directory, `.cpp` count covers `src/` recursively, CLI tool count covers `tools/nexigen-*` directories, capability count covers `openspec/specs/**/spec.md`, requirement lines start with `### Requirement`, scenario lines start with `#### Scenario`, ADR count covers `docs/adr/*.md`, and archived count covers directories directly under `openspec/changes/archive/`

#### Scenario: Counts ignore non-authority trees and files

- **WHEN** a file is added to `build-*`, `graphify-out/`, `openspec/changes/` (outside archive) or a non-spec markdown file
- **THEN** none of the extracted facts changes

#### Scenario: Repeated extraction is stable

- **WHEN** extraction runs twice on the same tree
- **THEN** both runs return identical sorted fact keys and values with no timestamps or paths

### Requirement: Covered documents embed a generated facts region

Each covered document SHALL contain exactly one region between `<!-- architecture-facts:begin -->`
and `<!-- architecture-facts:end -->` holding the canonical rendered facts table. The checker
SHALL fail on a missing, duplicated, nested or stale region; `--write` SHALL rewrite only the
region content deterministically and never run implicitly in check mode.

#### Scenario: Stale value fails with document and line

- **WHEN** a covered document's facts region states a header, module or spec count that differs from the tree
- **THEN** the check exits non-zero naming the document, line, fact key, documented value and computed value

#### Scenario: Missing, duplicated or unbalanced markers fail

- **WHEN** a covered document lacks the begin marker, has two regions, or has a begin marker without an end marker
- **THEN** the check exits non-zero naming the document and the marker problem

#### Scenario: Write mode regenerates only the region

- **WHEN** `--write` runs on a tree with a stale facts region
- **THEN** only the text between the markers changes, the result matches check mode, a second run makes no change, and a normal check run leaves the files untouched

#### Scenario: README is covered too

- **WHEN** `README.md` is missing its facts region or carries a stale capability count
- **THEN** the check fails naming `README.md`

### Requirement: Module tables agree with repository metadata

Every module table row in the covered architecture documents SHALL match the authorities for
each metadata column it declares: rank from `cmake/layering.tsv`, primary target from
`cmake/link-targets.tsv`, library type from the target's `add_library` declaration, and header
count from `include/nexigen/<module>/`. Missing, duplicated or unresolvable target or type
metadata SHALL fail rather than pass silently.

#### Scenario: Wrong library type fails

- **WHEN** a document lists `core` or `contracts` as `INTERFACE` while CMake declares the target `STATIC`
- **THEN** the check exits non-zero naming the document, line, module, documented type and real type

#### Scenario: Wrong target or header count fails

- **WHEN** a document lists the wrong primary target or a per-module header count different from the module tree
- **THEN** the check exits non-zero naming the document, line, module, documented value and authority

#### Scenario: Unresolvable target metadata fails

- **WHEN** a module row names a target with no unique `add_library` declaration
- **THEN** the check exits non-zero naming the module and target

#### Scenario: Documents without metadata columns still get rank checks

- **WHEN** a covered module table declares only rank and module columns
- **THEN** the check validates ranks and does not require absent metadata columns

### Requirement: Diagram edges match the direct module include graph

The module dependency diagram in `docs/architecture.md` SHALL draw exactly the direct
module-to-module include edges of headers under `include/nexigen/`, counting all headers
including guarded optional ones, excluding self-includes and the `tools/*` pseudo-node. A
missing edge or an extra edge SHALL fail naming both modules.

#### Scenario: Missing edge fails

- **WHEN** a header of module A includes a header of module B and the diagram has no A -> B arrow
- **THEN** the check exits non-zero naming `docs/architecture.md`, the missing edge and both modules

#### Scenario: Extra edge fails

- **WHEN** the diagram draws A -> B and no header of A includes a header of B
- **THEN** the check exits non-zero naming the document and the extra edge

#### Scenario: Tools arrows are ignored

- **WHEN** the diagram contains arrows from the `tools/*` pseudo-node
- **THEN** those arrows do not participate in the module edge comparison

#### Scenario: Diagram stays in sync with a new include

- **WHEN** a header adds a cross-module include without updating the diagram
- **THEN** the gate fails until the diagram edge is added and remains rank-valid

### Requirement: Facts parity runs in the existing gate entrypoints

The extended checker SHALL keep the existing `nexigen_architecture_docs_gate` command and
SHALL run from `scripts/run-quality-gates.sh`, the git hooks, CTest and
`scripts/validate.sh`. Scenario tests SHALL cover every new failure and the writer while the
existing rank and diagram-placement tests continue to pass.

#### Scenario: Shared runner and CTest fail together

- **WHEN** a covered document drifts from a computed fact
- **THEN** the shared quality-gate runner and the CTest entry both exit non-zero for the same document

#### Scenario: Scenario tests cover facts, metadata, edges and writer

- **WHEN** the scenario test file runs on its synthetic tree
- **THEN** it proves stale/missing/duplicate facts regions, target/type/header-count mismatches, missing/extra diagram edges and `--write` idempotence, and the existing rank cases still pass

#### Scenario: A drifting document blocks a commit

- **WHEN** a commit is prepared with the repository hooks installed and a covered fact is stale
- **THEN** the architecture documentation gate runs and fails the hook
