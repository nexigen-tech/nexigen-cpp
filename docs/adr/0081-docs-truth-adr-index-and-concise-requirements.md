# ADR 0081: Docs truth, ADR index and concise requirement text

- **Status:** Accepted
- **Date:** 2026-12-22
- **Change:** `docs-truth-and-adr-index`
- **Decision:** Make active narrative docs truthful about current state,
  separate historical transitions into ADRs and dated history sections, add a
  checked `docs/adr/README.md` navigation index, normalize OpenSpec specs to
  pass `openspec validate --specs --strict`, and gate requirement length,
  Purpose quality and ADR index completeness in
  `cmake/check_architecture_docs.py`. No production code, CMake target,
  threshold, ratchet, coverage or budget changes.
- **Gates:** `openspec validate docs-truth-and-adr-index --strict`,
  `openspec validate --specs --strict`,
  `openspec validate --archived --strict`,
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`,
  `python3 tests/quality/architecture_docs_gate_test.py`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/gen_scenario_map.py --root . --check`,
  `scripts/run-quality-gates.sh`.

## Context

The mechanical architecture/docs gates were green, but human-readable active
docs had drifted from the tree: stale traceability/compile-surface values and
duplicated wave-by-wave history in the project overviews, brief and
architecture/gate docs; 79 ADRs with no navigation index despite later ADRs
amending earlier ones; and 59 specs failing strict OpenSpec validation due to
93 requirement bodies over 500 characters and 12 placeholder `## Purpose`
sections, hidden because CI ran `openspec validate --specs` without
`--strict`.

## Decisions

### D1. Documentation truth and history boundary

1. Repository counts (modules, headers, source units, CLI tools,
   capabilities, requirements, scenarios, ADRs, archived changes) come only
   from the generated `architecture-facts` regions in the covered docs.
2. Current gate values come from `quality/*.tsv`, `cmake/*.tsv`,
   `cmake/header-closure-budget.tsv`, `cmake/header-cost-sample.txt` or the
   commands that print them, named beside the stated value.
3. Historical transitions (wave ladders, before/after values) stay only in
   ADRs, dated historical sections or append-only refinement logs; active
   prose links to the ADR index instead of repeating them.

Active docs (`project-overview-rus.md`, `project-brief.md`,
`project-overview.md`, `architecture.md`, `agents/quality-gates.md`,
`agents/domain.md`, `agents/architecture-rules.md`, `CHANGELOG.md`) were
updated to current-state values and concise ADR links, keeping every current
contract, command, threshold and accepted floor.

### D2. Checked ADR index

`docs/adr/README.md` carries a status/convention note, a curated "Current
decisions by area" map and an `## ADR index` table with one row per
`NNNN-slug.md` file. `cmake/check_architecture_docs.py` counts only
`docs/adr/NNNN-*.md` (excluding README), requires every actual ADR exactly
once in the index, rejects missing, duplicate, stale and unknown entries, and
requires every relative markdown link in the README to resolve.
`--write` stays facts-region-only.

### D3. Specification normalization and strict validation

All 93 requirement bodies over 500 characters were shortened in place to
≤500 characters while preserving requirement/scenario headings, counts and
normative obligations; all 12 placeholder `## Purpose` sections were replaced
with authored purposes. Identical `## MODIFIED Requirements` blocks were
recorded under this change for the 49 affected capabilities (early sync).
CI runs `openspec validate --specs --strict`; `check_spec_hygiene(root)`
mirrors OpenSpec 1.14.3 fence-aware Purpose and requirement-body parsing
locally. A new `quality/architecture-facts` requirement with three scenarios
covers long-requirement, placeholder-Purpose and ADR-index failures, bound in
`tests/quality/architecture_docs_gate_test.py`.

### D4. Gate, tests and scenario binding

Three scenario annotations bind the new requirement's scenarios; after
archive the scenario map becomes 1 060 / 4 374 = 24.23 % (floor 23.92
unchanged, residual 3 314, 64 ratchet gates unchanged).

### D5. Closeout

ADR 0081 is indexed in `docs/adr/README.md`; generated facts regions are
refreshed (`adrs` 80, `requirements` 1 532, `scenarios` 4 374,
`archived_changes` 364); the paired `.doc` is regenerated; archived
predecessor `expected-facts.tsv` drifts receive amendment records through
same-commit `amendment.md` lines.

## Alternatives rejected

- Leaving the docs drift and strict OpenSpec warnings hidden.
- Rewriting historical ADRs or dated historical snapshots in place.
- Splitting long requirements or renaming/removing scenarios to pass the
  character limit; adding or dropping behavioral obligations.
- Relying only on CI strictness without a local hygiene gate.
- Lowering or relaxing any existing threshold, floor or ratchet.
- Auto-generating the curated area map instead of reviewing it.
- Changing production code, CMake targets, public surface, coverage or
  budgets for a documentation/specification/tooling change.

## Verification

Targeted static and scenario checks, strict spec/change/archive validation,
the scenario-map regeneration and the quality-gates runner are green; no
production, CMake, threshold, ratchet or coverage files changed, so heavy
builds/matrix/coverage tiers were not run.
