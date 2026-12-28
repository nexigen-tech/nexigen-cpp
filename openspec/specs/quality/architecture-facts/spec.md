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

### Requirement: Expected change facts are checked against computed facts

`cmake/check_architecture_docs.py --check-change-facts <dir>` SHALL read the
change's `expected-facts.tsv` (`# fact<TAB>before<TAB>after`, one non-negative
integer row per canonical fact) and compare it with computed facts. Active
changes (`openspec/changes/<slug>`) SHALL match `before`; archived changes
(`openspec/changes/archive/<date>-<slug>`) SHALL match `after`. Missing or
malformed data SHALL exit 2 naming the path/row; mismatches SHALL exit 1 naming
the fact, expected and actual values.

#### Scenario: Active change baseline matches

- **WHEN** the helper runs on an active change whose `before` values equal the computed facts
- **THEN** it exits 0, reports the expected `after` values and modifies no file

#### Scenario: Active baseline mismatch fails

- **WHEN** an active change's `before` value differs from the computed fact
- **THEN** it exits 1 naming the fact, expected `before` value and actual value

#### Scenario: Archived change after values match

- **WHEN** the helper runs on an archived change whose `after` values equal the computed facts
- **THEN** it exits 0 with an archived match summary

#### Scenario: Missing or malformed expected-facts fails closed

- **WHEN** `expected-facts.tsv` is absent, has a wrong header, misses or duplicates a fact, or contains a non-integer value
- **THEN** it exits 2 naming the path and row or missing key without modifying tracked files

### Requirement: Active changes require expected-facts.tsv in static gates

The normal architecture-docs check (`scripts/run-quality-gates.sh`, git hooks,
CTest and `scripts/validate.sh`) SHALL require every active change under
`openspec/changes/<slug>` to have a valid `expected-facts.tsv` whose `before`
values equal the computed facts. Missing, malformed or mismatched records SHALL
fail naming the full path and, for mismatch, the fact, expected before and
actual values; archived legacy changes without the file remain accepted.

#### Scenario: Active change without expected-facts fails the static gate

- **WHEN** an active change directory exists under `openspec/changes/<slug>` without `expected-facts.tsv` and the architecture-docs gate runs via the shared static runner, hook or CTest
- **THEN** the gate exits non-zero naming `openspec/changes/<slug>/expected-facts.tsv`

#### Scenario: Valid active change and legacy archive pass

- **WHEN** every active change has a valid `expected-facts.tsv` with `before` equal to computed facts and an archived change has none
- **THEN** the gate passes and reports no active-change error

#### Scenario: Malformed active expected-facts fails with path and error

- **WHEN** an active change's `expected-facts.tsv` has a wrong header, a missing, duplicate or unknown fact, or a non-integer value
- **THEN** the gate fails naming the full change-relative path and row or missing key without writing files

#### Scenario: Active before facts must match computed values

- **WHEN** an active change's `expected-facts.tsv` `before` value differs from the computed fact and the normal architecture-docs gate runs
- **THEN** the gate exits non-zero naming the change path, fact, expected before value and actual value

### Requirement: Archived changes with expected-facts are verified in static gates

The normal architecture-docs check (`scripts/run-quality-gates.sh`, hooks,
CTest and `scripts/validate.sh`) SHALL validate every archived change carrying
`expected-facts.tsv` against computed facts, accepting matching `after`
values, a valid `amendment.md`, or a valid matching latest row in
`quality/archive-fact-corrections.tsv`; malformed data, invalid corrections
and drift without either SHALL fail, legacy archives without the file SHALL
pass, and `--write` SHALL refuse while errors exist.

#### Scenario: Stale archived change without amendment fails the static gate

- **WHEN** an archived change's `expected-facts.tsv` `after` value differs from the computed fact and the architecture-docs gate runs via the shared static runner, hook, CTest or `scripts/validate.sh` without a valid `amendment.md` or matching latest ledger row
- **THEN** the gate exits non-zero naming the archived change path, the fact expected/actual values and the amendment/ledger problem

#### Scenario: Valid amendment passes the static gate

- **WHEN** an archived change's `after` values differ from computed facts and either `amendment.md` has `Date:`/`Status:`, structured fact entries with the actual values and an exact `amendment.md` reference, or the latest ledger row matches every mismatched fact
- **THEN** the normal architecture-docs gate accepts the archive as corrected and reports the corrected facts

#### Scenario: Legacy archive without expected-facts remains accepted

- **WHEN** an archived change directory has no `expected-facts.tsv` and the normal architecture-docs gate runs
- **THEN** the gate accepts the legacy archive and reports no error for it

#### Scenario: Malformed archived expected-facts fails closed

- **WHEN** an archived change's `expected-facts.tsv` has a wrong header, misses or duplicates a fact, or contains a non-integer value, or the corrections ledger is malformed
- **THEN** the normal architecture-docs gate exits non-zero naming the archive-relative path and row, missing key or ledger path/line without writing files

#### Scenario: Write mode refuses while archived facts drift

- **WHEN** `--write` runs while an archived change has stale `after` values without a valid amendment or matching ledger correction
- **THEN** the gate exits non-zero before rewriting any facts region and names the archived-change error

### Requirement: Documentation and specification hygiene are checked

The architecture-docs gate SHALL reject a specification requirement body longer than 500 characters, a missing, empty or placeholder `## Purpose` section, and a `docs/adr/README.md` index that omits, duplicates or links to a missing ADR; each failure SHALL name the offending file and requirement or ADR.

#### Scenario: Long requirement fails the specification hygiene gate

- **WHEN** a specification requirement body exceeds 500 characters
- **THEN** the architecture-docs gate exits non-zero naming the specification file, line and requirement, and passes after the body is shortened to at most 500 characters

#### Scenario: Placeholder Purpose fails the specification hygiene gate

- **WHEN** a specification `## Purpose` section is missing, empty or starts with `TBD`/`TODO` or the archive placeholder sentence
- **THEN** the gate exits non-zero naming the specification file and purpose line, and passes after an authored Purpose replaces it

#### Scenario: ADR index mismatch fails the architecture-docs gate

- **WHEN** `docs/adr/README.md` omits an ADR file, duplicates an index entry, or links to a missing or stale ADR path
- **THEN** the gate exits non-zero naming the missing, duplicate or stale ADR, and passes when every ADR appears exactly once and all links resolve

### Requirement: Archived fact mismatches require a valid amendment or ledger correction

When an archived change's computed facts differ from `after`, the helper SHALL
pass if either `amendment.md` meets its Date/Status/structured-fact/reference
rules or the latest matching row in `quality/archive-fact-corrections.tsv`
matches every mismatched fact's actual value; otherwise it SHALL exit 1 naming
every failed condition.

#### Scenario: Valid amendment accepts archived mismatch

- **WHEN** an archived change mismatches and `amendment.md` has `Date:`/`Status:`, a structured fact entry with the actual value for every mismatched fact, and an exact `amendment.md` reference
- **THEN** the helper exits 0 reporting the mismatched facts as amended

#### Scenario: Missing or incomplete amendment fails

- **WHEN** an archived change mismatches and neither `amendment.md` nor a matching latest ledger row supplies `Date:`/`Status:`-equivalent metadata and every actual mismatched fact value
- **THEN** the helper exits 1 naming every amendment problem and ledger-correction reason instead of accepting the drift

#### Scenario: Unreferenced amendment fails

- **WHEN** an archived change mismatches and a complete `amendment.md` is not referenced by any of `proposal.md`, `design.md` or `tasks.md` and no matching ledger row resolves it
- **THEN** the helper exits 1 requiring an exact `amendment.md` reference or a valid ledger correction

#### Scenario: Substring reference does not count

- **WHEN** an archived change mismatches and the only amendment reference is a longer name such as `old-amendment.md` or `amendment.md.bak`, with no matching ledger row
- **THEN** the helper exits 1 requiring an exact `amendment.md` filename or path reference or a valid ledger correction

#### Scenario: Prose-only fact mention is not a structured line

- **WHEN** an archived change mismatches and `amendment.md` mentions a fact and actual value only inside prose and no latest ledger row matches every mismatched fact
- **THEN** the helper exits 1 naming the missing structured fact/ledger correction instead of accepting the drift
