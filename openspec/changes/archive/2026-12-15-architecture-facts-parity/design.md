# Design

## Context

See `proposal.md` for the measured drift. The current gate
`cmake/check_architecture_docs.py` (426 lines) already:

- parses module rank rows (`| R<n> | \`module\` | ...`) in `docs/architecture.md`,
  `docs/project-brief.md` and `docs/project-overview-rus.md` against `cmake/layering.tsv`;
- checks rank placement of nodes in the first mermaid block containing `subgraph` and `ранг`;
- has an embedded `--self-test` and scenario tests in
  `tests/quality/architecture_docs_gate_test.py`;
- runs from `scripts/run-quality-gates.sh`, hooks, `tests/CMakeLists.txt` entries
  `nexigen_architecture_docs_gate` and `nexigen_architecture_docs_gate_selftest`, and
  `scripts/validate.sh`.

It does not check counts, target names/types, per-module header counts, diagram edges,
`docs/project-overview.md`, or `README.md`.

The repositories facts are deterministic and cheap to compute from tracked files: 19 modules,
613 headers (570 public + 43 detail), 244 `.cpp` under `src/`, 20 `tools/nexigen-*` dirs,
192 capabilities, 1465 requirements, 4172 scenarios, 39 ADRs at baseline (40 after this change
adds ADR 0042), 303 archived-change directories. The mermaid map currently draws 57 module
edges (14 missing, 1 extra: `recorder -> contracts`) against 70 direct include edges.

There is no concurrent/atomic component in this change: it is Python host tooling. No
`alignas(64)` layout, shard sizing or `std::memory_order` applies; the only performance
constraint is that the gate remains sub-second and the 120 s CTest timeout stays ample.

## Goals / Non-Goals

**Goals:**

- One deterministic, tracked source of truth for each documented fact, computed without
  configure/build, network or git history.
- A canonical generated facts region in the three architecture docs, the older overview and
  README, checked by the existing gate and regenerable through an explicit `--write`.
- Module table metadata parity: target name, CMake library type, per-module header count
  (rank parity stays as already specified in `quality/module-layering`).
- Exact module-edge parity between `docs/architecture.md`'s mermaid map and the include graph.
- Keep the gate entrypoint, CTest names, hooks and runner wiring unchanged; extend scenario
  tests rather than adding a parallel checker script.

**Non-Goals:**

- No C++ header, source, target, API, ABI or dependency changes; no hot-path/allocation impact.
- No cloc/LOC, coverage, git-history, commit-count or build-output facts; no external tools.
- No attempt to fact-check arbitrary prose, dates, historical snapshot narratives or ADR
  bodies; covered docs are cleaned manually and point to the facts region for volatile counts.
- No relaxation of existing rank checks and no change to `cmake/layering.tsv` ranks.
- No new workflow/YAML file; the gate rides existing static-gate and CTest paths.

## Decisions

### D1. Extend `cmake/check_architecture_docs.py` instead of adding a new gate

The existing script gains a fact extractor, a facts-region renderer/writer and metadata/edge
checks. Keeping one gate means one command, one CTest pair and no duplicate module-table
parsers. *Rejected:* a separate `check_architecture_facts.py` gate — it would duplicate rank
config, runner/CI/hook wiring and doc parsers, and could disagree with the rank gate.

The extractor is a pure function of a root directory returning an ordered mapping of fact
keys to integers:

| fact key | source and counting rule |
|---|---|
| `modules` | non-comment rows of `cmake/layering.tsv` |
| `headers_total` | files with `.hpp` or `.h` suffix recursively under `include/nexigen/` |
| `headers_public` | same set where no path segment is `detail` |
| `headers_detail` | same set where a path segment is `detail` (`total = public + detail`) |
| `source_cpp` | files with `.cpp` suffix recursively under `src/` |
| `cli_tools` | directories directly under `tools/` whose name starts `nexigen-` |
| `capabilities` | `openspec/specs/**/spec.md` files |
| `requirements` | lines starting with `### Requirement` in those spec files |
| `scenarios` | lines starting with `#### Scenario` in those spec files |
| `adrs` | `docs/adr/*.md` files |
| `archived_changes` | directories directly under `openspec/changes/archive/` |

Paths are resolved under the `--root` argument; missing source directories are an error,
not silently zero, so a moved tree fails loudly.

### D2. Canonical generated facts region and `--write`

Every covered document contains exactly one block:

```markdown
<!-- architecture-facts:begin -->
| Fact | Value |
|---|---:|
| `modules` | 19 |
| `headers_total` | 613 |
| `headers_public` | 570 |
| `headers_detail` | 43 |
| `source_cpp` | 244 |
| `cli_tools` | 20 |
| `capabilities` | 193 |
| `requirements` | 1470 |
| `scenarios` | 4190 |
| `adrs` | 40 |
| `archived_changes` | 303 |
<!-- architecture-facts:end -->
```

Keys are emitted in the fixed table order above, UTF-8/LF, no timestamps or absolute paths, so
the block is identical in all five documents and a rerun is byte-stable. In check mode the
gate compares the exact text between the markers and reports the first differing fact with
document path, line, documented value and computed value; missing, duplicated, nested or
unbalanced markers fail separately. `--write` is explicit, rewrites only text inside existing
regions, and fails when a document has no region rather than guessing where to insert one
(inserting the marker shell and nearby prose is a reviewed doc edit). The checker never writes
in default mode and exposes no auto-write on failure.

### D3. Authority parsing for module-table metadata

The existing table parser is extended to read the markdown table header row and map column
roles by header text aliases: `Цель`/`Target` -> target; `Тип`/`Type` -> type;
`Заголовки`/`Headers` -> per-module header count. It validates only columns the document
declares, so the layer-grouped `project-overview-rus.md` table stays rank-only while
`architecture.md` and `project-brief.md` get target/type (and architecture gets header count).

Authorities:

- **rank** remains `cmake/layering.tsv` (existing rule, unchanged);
- **primary target** is the unique row of `cmake/link-targets.tsv` with `role=primary` for
  the module; zero or multiple rows fail;
- **library type** is parsed from `add_library(<target> <TYPE> ...)` across `CMakeLists.txt`
  and `src/**/CMakeLists.txt` (exact target token, `STATIC|INTERFACE|SHARED|OBJECT|MODULE`;
  `ALIAS` declarations are ignored). A target must resolve to exactly one type; absent or
  ambiguous fails. *Rejected:* CMake File API — it needs a configure step and a build tree;
  *Rejected:* a hand-maintained `target-types.tsv` — a second place to drift;
- **header count** is the module's total under `include/nexigen/<module>/` using the same
  counting rule as `headers_total` (includes the module's `detail/` headers, matching the
  existing `architecture.md` column).

`docs/project-overview.md` is added to the ranked documents list: its stale `| Модуль | Роль |`
table is rewritten into the standard `R<n>` module table (module, target, type, headers, role)
so all four architecture overviews are rank-checked as well as fact-checked.

### D4. Diagram edge parity

The mermaid parser already maps node ids to module names and ignores the `tools/*` label.
Extend it to collect every arrow (`-->` and `-.->`) between mapped module nodes and compare
the resulting set to a direct include edge set computed by scanning `include/nexigen/**/*.hpp`
and `*.h` for `#include <nexigen/<module>/...>` or quoted includes; owner is the path segment
after `include/nexigen/`, target is the included module, self-edges are skipped. All headers
count, including guarded/optional COM headers, consistent with rule 1.4 in
`docs/agents/architecture-rules.md`. Edges touching the `tools/*` node are ignored.

Equality is exact: every missing edge is reported as
`docs/architecture.md: missing edge <from> -> <to>` and every extra edge as
`docs/architecture.md: extra edge <from> -> <to>`, with line numbers where available on the
mermaid side. The current diagram must be corrected by removing `recorder -> contracts` and
adding all missing real edges (including `app -> com`, `app -> phm`, `exec -> chrono/com/logging/metrics`,
`logging/metrics/recorder/tracing -> com`, `hub -> contracts`, `hw -> com`, `chrono -> core`,
`synchro -> recorder`). Diagram edge edits stay manual and ranked; `--write` does not rewrite
mermaid. The trade-off is deliberate: a new cross-module include now requires a one-line
diagram update in the same change, which keeps the published architecture model honest.
*Rejected:* subset/missing-only checking — an invented edge is as misleading as a missing one.

### D5. Document cleanup scope

Apply the following reviewed edits when inserting blocks and fixing the model:

- `docs/architecture.md`: replace the intro hardcoded header/OpenSpec counts (and the second
  copy in the summary) with the facts region; set `core` and `contracts` types to `STATIC`;
  update the mermaid edges to the computed graph; keep existing prose descriptions.
- `docs/project-brief.md`: replace "Модули (18)" and any stale module/spec/archive/binary
  counts with references to the facts region; set `core` and `contracts` to `STATIC`; keep the
  dated snapshot label on truly historical notes.
- `docs/project-overview-rus.md`: replace the structure block's header/`.cpp`/tool counts and
  stale snapshot rows with the facts region/references; keep the Russian layer table (ranks
  checked); mark remaining historical snapshot metrics as dated rather than current.
- `docs/project-overview.md`: rewrite the 15-module prose/table into the standard rank table
  with current targets/types/header counts; replace the obsolete ASCII dependency diagram with
  a pointer to the mermaid map in `docs/architecture.md` (or update it to 19 modules); add the
  facts region; keep its dated status sections dated.
- `README.md`: insert the facts region near the Spec-Driven bullet and replace the hardcoded
  "68 capabilities and 1 344 executable scenarios" sentence with a pointer to the region.
- Sweep all five docs for duplicate stale numeric claims of the tracked facts; prose that is
  not a tracked fact (historical dates, LOC snapshots, qualitative text) stays but is dated.

### D6. Tests and wiring

Extend `tests/quality/architecture_docs_gate_test.py` with a synthetic repository tree
containing `cmake/layering.tsv`, `cmake/link-targets.tsv`, `src/<module>/CMakeLists.txt`,
`include/nexigen/<module>/*.hpp` and `detail/`, `src/<module>/*.cpp`, `tools/nexigen-*`,
`openspec/specs/**/spec.md`, `openspec/changes/archive/*/`, `docs/adr/*.md` and the five
covered docs with matching regions. New cases: stale fact in one doc, missing/duplicated/
unbalanced markers, README stale/missing region, `--write` idempotence and check-mode read
only, wrong target, wrong type (`STATIC` vs `INTERFACE`), wrong header count, unresolvable
target/type, missing diagram edge, extra diagram edge, tools arrows ignored, and regression
cases for existing rank/placement behavior. Keep the embedded `--self-test` passing for text
parsers. CTest entries keep their names; assignees only adjust fixture/docs and runner wiring
if the command changes (it should not). A separate integration test
(`tests/quality/architecture_facts_integration_test.py`) copies the working tree into a
temporary directory, makes a fact stale, and proves that both the shared
`scripts/run-quality-gates.sh` runner and a CTest invocation of the registered gate command
exit non-zero on the same document; its second scenario initialises a temporary git repo,
stages the stale document and requires `.githooks/pre-commit` to fail. `scripts/validate.sh`
invokes `cmake/check_architecture_docs.py --root .` in its static-gate block so all named
entrypoints run the checker.

### D7. Documentation and decision record

Add `docs/adr/0042-architecture-facts-parity.md` (context with measured drift, decision,
alternatives rejected, fact definitions, write workflow), extend rule 1.5 or add a new rule
1.9 for fact/metadata/edge parity as `[now]` in `docs/agents/architecture-rules.md`, add a
refinement-log entry, update the `Architecture documentation parity` section in
`docs/agents/quality-gates.md` with `--write` usage and fact definitions, add a
`quality/architecture-facts` row to `quality/traceability.tsv` bound to
`nexigen_architecture_docs_gate,nexigen_architecture_docs_gate_selftest,nexigen_architecture_facts_integration_test`,
and add a CHANGELOG entry.

## Risks / Trade-offs

- **Edge parity adds friction to every cross-module include** → the error names the exact
  edge to add/remove and the diagram is the single reviewed dependency map; optional/guarded
  edges are included by rule, never hidden.
- **Regex parsing of `add_library` could miss a future CMake form** → the check fails loudly
  when a target/type cannot be resolved, and fixture tests cover multiple declaration forms;
  switch to CMake File API later only if needed (not worth a configure step now).
- **Generated block in Russian docs and README uses canonical English keys** → keys are
  stable machine identifiers; docs wrap the region with local prose and may keep explanatory
  labels outside it.
- **The extractor counts files, not lines/code** → definitions are explicit in spec/design
  and localised in D1; LOC/LOC tools remain outside the contract.
- **Prose outside the checks can still drift** → the change sweeps all five docs and makes
  volatile counts live only in the checked region; dates/historical notes are marked as such.
- **Writer touching docs is convenient but risky** → `--write` is explicit, refuses to create
  regions, changes only region bodies, and default check mode is read-only; idempotence is
  tested.

## Migration Plan

1. Extend the gate with fact extraction, facts-region check/writer, metadata parsing and edge
   comparison; run the embedded self-test and add fixture scenarios before touching docs.
2. Insert marker regions and run `--write` to generate the canonical block; clean stale prose
   in the five docs; fix target types, module tables and the mermaid edges.
3. Update ADR/rules/quality-gates/traceability/CHANGELOG and run the full static gates plus
   the existing Debug/Release/TSan/ASan test matrix. Rollback is a single revert: the change
   touches docs, Python gate code and tests only; no runtime artifact or schema migrates.
