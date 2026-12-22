# Design

## Context

See `proposal.md` — Why for the defect inventory. The baseline is clean
`HEAD 78fa19f0` (after `public-surface-wave2`, ADR 0086): 19 modules, 603
headers (549 public + 54 detail), 249 `src/` `.cpp`, 20 CLI tools, 198
capabilities, 1 532 requirements, 4 374 scenarios, 85 ADRs, 369 archived
changes; `quality/scenario-map.tsv` holds 1 465 / 4 374 = 33.49 % bound
(floor 33.49, residual 2 909), 67 ratchet gates, 111 annotated source files
and 1 465 unique annotations. Baseline verification on 2026-12-22 measured:
110/111 annotated sources resolve uniquely to a registered CTest, 0 ambiguous,
1 non-CTest source (`tests/packaging/smoke_test.sh`, 9 annotations); 647 of
1 465 `test` cells change; 607 rows across 17 capability rows resolve to 44
owner identifiers absent from `quality/traceability.tsv`; 190 existing rows
name non-existent tests (`nexigen_hw_tests` 167, `nexigen_quality_tests` 23)
and 491 disagree with the capability row.

The fast quality-gate hooks must stay build-free and deterministic: they
cannot query `ctest --show-only=json-v1` or rely on a configured build tree.
The scenario map schema (five tab-separated columns) and scanner roots
(`tests/` and `tools/*/tests/`) stay unchanged; this change makes the existing
bindings truthful rather than widening the scan or increasing the bound count.

## Goals / Non-Goals

**Goals:**

- Resolve every `@scenario` annotation source statically to exactly one
  registered CTest owner or one validated `ci:` evidence identifier.
- Make `quality/scenario-map.tsv` name the real owner for all 1 465 existing
  bindings, fail closed on unresolved/ambiguous/duplicate/unlisted/stale
  states, and make `--check` read-only.
- Add a narrow, validated `ci:` evidence class for the 9 packaging annotations
  in `tests/packaging/smoke_test.sh`, anchored to `.github/workflows/ci.yml`
  job steps (`clang` and `com`).
- Reconcile `quality/traceability.tsv` with every resolved owner so both
  traceability gates enforce the same evidence set.
- Add one requirement with 7 scenarios under `quality/definition-of-done`;
  bind those scenarios truthfully to the new soundness test and raise only the
  global scenario floor to the truncated measured share (33.59) after archive;
  keep the 67 gates and all 12 existing module floors byte-identical.

**Non-Goals:**

- No scanner-root expansion (tool sources outside `tests/` and
  `tools/*/tests/`, including `recorder/export`, remain out of scope).
- No new compiled CMake target, production/header/API/runtime edit, test
  removal, threshold/floor lowering, coverage exclusion or budget change.
- No general-purpose CMake or YAML interpreter: the parser covers the
  command forms used in this repository and fails closed on missing
  resolution, not on arbitrary CMake syntax.
- No owner-override registry: the current tree resolves all shared headers to
  one compiling test target (prototype: 110/111 sources resolve to one CTest;
  `tests/packaging/smoke_test.sh` is the only non-CTest source), so an
  ambiguous source fails with its candidate list and must be fixed at the
  source/CMake definition rather than hidden by an override. An override
  mechanism can be added later if a real ambiguous owner appears.

## Decisions

### D1. Static CMake ownership index in `cmake/gen_scenario_map.py`

Build an in-memory index from `tests/CMakeLists.txt`,
`tools/CMakeLists.txt`, `tools/*/CMakeLists.txt` and
`benchmarks/**/CMakeLists.txt` on every gate run:

- Parse command invocations with a balanced-parenthesis scanner that skips
  comments and handles quoted/bracket arguments, instead of a single regex
  that breaks on nested command arguments.
- Expand `${CMAKE_CURRENT_SOURCE_DIR}`, `${CMAKE_CURRENT_LIST_DIR}`,
  `${PROJECT_SOURCE_DIR}` and `${CMAKE_SOURCE_DIR}` relative to the CMake file
  being scanned; convert every resolved source path to a repository-relative
  POSIX path. Match paths repository-relative, never by basename (many tools
  have their own `cli_test.sh`).
- Record `add_executable(target [EXCLUDE_FROM_ALL] sources...)` and every
  `add_test(NAME <id> COMMAND ...)` definition. Keep a list of commands per
  test name and take their union, so the `if/else` branches that define the
  same test (`nexigen_packaging_tests`, `nexigen_spec_consistency_test`,
  `nexigen_quality_gate_runner_test`, etc.) contribute all their path tokens
  instead of last-definition-wins. Associate an executable target with a test
  only when the test's `COMMAND` starts with that target name; do not treat
  every `$<TARGET_FILE:...>` argument as target ownership (CLI tests consume
  binaries but do not own their sources).
- Owner resolution order for an annotation source:
  1. A path that is a source of an `add_executable` target resolves through
     the test(s) whose `COMMAND` starts with that target.
  2. A path that appears as a command argument in any `add_test` definition
     resolves to those test ids. This covers shell/Python test scripts, nested
     `bash -c` invocations, and negative-compile path arguments such as
     `tests/com/neg/message_non_pod_negative.cpp` passed to
     `core/negative_compile.sh` (all path tokens are considered, not only
     `.sh`/`.py`).
  3. A header (`.hpp`) resolves through the quoted-include closure of each
     registered test executable's sources. If exactly one test target includes
     it, that target's CTest id is the owner; if none or several, it is an
     error.
  4. A source path covered by `quality/ci-evidence.tsv` (D2) resolves to the
     unique `ci:<id>` covering that path. A path covered by both a CTest and
     `ci:` evidence is ambiguous (fail, no silent precedence).
- If the candidate set is empty, emit an error naming the annotation source
  and line; if it has more than one owner, emit an error naming the source,
  line and all candidate owners. This applies to provisional annotations
  (active-change delta scenarios) as well as counted bindings, so a broken
  annotation cannot hide until archive.
- Do not add an override file. The prototype resolves the three shared
  test-support headers uniquely (`com_test_support.hpp` →
  `nexigen_com_tests`, `event_system_test_support.hpp` →
  `nexigen_event_system_tests`, `metrics_test_support.hpp` →
  `nexigen_metrics_tests`) and the negative-compile source uniquely
  (`nexigen_com_message_negative_compile`). Re-measure the exact owner counts
  during implementation and record them in ADR 0087.

### D2. Validated `ci:` evidence class

Add `quality/ci-evidence.tsv` with a tab-separated header and one row per
required proof:

```tsv
# id	workflow	job	path
packaging-smoke	ci.yml	clang	tests/packaging/smoke_test.sh
packaging-smoke	ci.yml	com	tests/packaging/smoke_test.sh
```

- Multiple rows may share an `id` to declare multiple workflow jobs. Each row
  names a workflow file under `.github/workflows/`, a top-level job key, and a
  repository-relative source path. Require every referenced workflow, job and
  path to exist; reject duplicate/malformed rows, empty ids/paths and a path
  under a non-annotation root.
- Implement registry loading and workflow-step validation in a small shared
  module `cmake/ci_evidence.py` used by both `gen_scenario_map.py` and
  `check_traceability.py`. Validate YAML with an indentation-aware scanner for
  the top level `jobs:` mapping, two-space job keys and their `steps:` entries
  (`run: |` blocks and inline `run: ...`), without adding PyYAML or running
  GitHub Actions. A row passes only when the named job has a step whose `run`
  text invokes the named path as a command token (accepting `./` prefix and
  surrounding quotes, not a comment or substring mention).
- The source path in the registry is the path-level mapping used by owner
  resolution: `tests/packaging/smoke_test.sh` has the unique owner
  `ci:packaging-smoke`. The packaging contract test
  `tests/packaging/packaging_contract_test.py` remains a normal CTest
  (`nexigen_packaging_tests`).
- `check_traceability.py` adds every validated registry id as a known
  identifier alongside CMake/CTest test ids, so `quality/traceability.tsv` may
  list `ci:packaging-smoke` for `packaging`. A dangling `ci:<id>` (absent or
  invalid registry row) fails with the identifier/workflow/job diagnostic,
  not as an unknown CTest.

### D3. Fail-closed scenario-map gate and read-only `--check`

`cmake/gen_scenario_map.py` keeps the five-column output and existing
capability/scenario validation, and adds:

- **Duplicate annotations:** replace first-wins `seen`-skip with an error
  naming the capability, scenario and both `source:line` locations. Check all
  recognized annotations, including provisional active-delta annotations.
- **Owner membership:** after resolving the owner of each counted binding,
  require that owner id to appear in the capability's
  `quality/traceability.tsv` tests cell. Otherwise fail naming capability and
  owner. Provisional annotations are not yet written/counted and are exempt
  from the row-membership check until archive, but still need a valid owner.
- **Stale map / `--check`:** serialize the expected header and rows and compare
  with the committed output path. In `--check` mode, never write: report the
  number of differing rows (missing/invalid file also fails) and instruct
  running the generator without `--check`. In default write mode, write only
  when there are zero validation errors; if errors exist, print them and leave
  the committed map untouched. The fast quality-gate runner calls `--check`,
  so a pre-commit run can never mutate the map.

### D4. Artifact reconciliation and ratchet

- `quality/traceability.tsv`: keep all 198 capability rows and existing note
  text; append every missing resolved owner id to the relevant capability's
  comma-separated tests list (measured prototype: 44 ids across 17
  capability rows, including `ci:packaging-smoke`), and add
  `nexigen_scenario_map_soundness_test` to `quality/definition-of-done`.
  Preserve existing identifier order and do not remove existing tests; update
  the `quality/definition-of-done` note only to describe the new owner if
  needed.
- `quality/scenario-map.tsv`: regenerate in write mode. All 1 465 existing
  `(capability, scenario)` pairs stay; 647 `test` cells change (9 to
  `ci:packaging-smoke`). The new requirement adds 7 scenario annotations in
  `tests/quality/scenario_map_soundness_test.py`, so after the spec delta
  merges at archive the map grows to **1 472 rows**; 1 472 / 4 381 = 33.5996 %,
  reported 33.60 %, floor **33.59** truncated to two decimals, residual 2 909.
- `quality/ratchet.tsv`: only the global `traceability.scenario` scope `-`
  floor moves 33.49 → **33.59** after archive, with ADR reference
  `0087-scenario-traceability-soundness.md`. The other 66 gate rows and all 12
  existing module floors stay byte-identical. Before archive the map is still
  1 465 / 4 374 = 33.49 %, so the floor change is applied in the archive
  closeout together with map regeneration (never pre-archive).
- Add `tests/quality/scenario_map_soundness_test.py`, registered as
  `nexigen_scenario_map_soundness_test` in both the Python-present and
  Python-absent `tests/CMakeLists.txt` branches (the static index unions both
  definitions). It invokes the gates against temporary fixture trees, never
  mutates the repository, and carries one `# @scenario
  quality/definition-of-done#<heading>` annotation beside each of the 7 new
  scenario assertions. The annotations are provisional until archive and
  counted after the delta merges.
- Extend `gen_scenario_map.py --self-test` for: static CMake target/script/
  negative-compile/path-token resolution, union of duplicate `if/else`
  `add_test` definitions, shared-header include ownership, unresolved source,
  ambiguous source, duplicate annotation, unlisted owner, read-only stale-map
  failure and no-write on error, and valid/invalid `ci:` evidence. Extend
  `check_traceability.py --self-test` for accepted `ci:` ids, missing ids and
  invalid workflow rows; keep existing fixtures passing by supplying only the
  registry/workflow files those cases need.

### D5. Spec delta, ADR and archive ordering

- The `quality/definition-of-done` delta is ADD-based: one new requirement
  `Scenario annotations resolve to verified evidence` with the 7 scenarios in
  the change spec (requirement body 483 characters, under the 500-character
  hygiene limit; no existing requirement/scenario changes). Main spec counts
  rise 1 532 → 1 533 requirements and 4 374 → 4 381 scenarios only when the
  change is archived.
- Record ADR **0087** (Accepted, 2026-12-22, after ADR 0086) with the baseline,
  owner-resolution decisions, `ci:` evidence model, rejected alternatives
  (synthetic module test id, silent duplicates, writing under `--check`,
  override table without a current ambiguity, unvalidated CI paths, scanner
  root expansion) and final measured counts/floors. Add its row to
  `docs/adr/README.md`.
- Update `docs/agents/quality-gates.md` Scenario binding section for read-only
  `--check`, owner resolution, `ci:` evidence and new diagnostics/current
  state; sync active `CHANGELOG.md`/overview/current-state docs and regenerate
  `docs/project-overview-rus.doc`.
- Archive closeout order: pre-archive static gates and tests pass with 1 465
  rows and floor 33.49; add ADR 0087, archive the change (merging the spec
  delta), regenerate the map in write mode to 1 472 rows, raise the global
  floor to 33.59, refresh generated facts regions with
  `check_architecture_docs.py --root . --write` twice (second clean), verify
  facts: 19 modules, 603 headers (549 + 54), `source_cpp` 249, CLI tools 20,
  capabilities 198, requirements 1 532 → 1 533, scenarios 4 374 → 4 381, ADRs
  85 → 86, archived changes 369 → 370. Append same-commit `amendment.md`
  entries to all predecessor archives with `expected-facts.tsv` for changed
  actual facts (`requirements: 1533`, `scenarios: 4381`, `adrs: 86`,
  `archived_changes: 370`), with exact `amendment.md` references where
  missing, and verify `--check-change-facts`.
- Active-change facts: while the change is active, `expected-facts.tsv`
  `before` must equal computed facts. If ADR 0087 is added before archive,
  rebase `before` `adrs` 85 → 86 (after stays 86); the tasks sequence adding
  the ADR in closeout to avoid drift.

## Risks / Trade-offs

- **Static CMake/YAML parsing drift** → The parser is limited to explicit
  commands/step forms in this repository; self-tests pin union-of-branches,
  nested `bash -c`, negative-compile paths and workflow job-step matching.
  Any parse/resolution gap fails closed naming source/line or registry row,
  never silently falls back to a synthetic module test.
- **Large generated-map diff** → Expected: 647 `test` cells change plus 7 new
  rows at archive; the scenario set and share before archive do not change,
  and the change is reviewed by generator output plus self-tests rather than
  hand edits.
- **Traceability reconciliation edits 17 existing rows** → Add only missing
  owner ids; keep row order, notes and existing ids. Both gates validate the
  same owner set after the edit, and `check_traceability.py` keeps rejecting
  dangling tests.
- **Archive ordering can red the global floor** → Do not raise the floor
  before new scenarios merge; map write and floor bump happen in the archive
  closeout. If the change stays active longer, expected-facts `before`
  remains matching and the old floor 33.49 stays valid for 1 465 rows.
- **No override table** → Current tree has no ambiguous owner; if a future
  change introduces a genuinely shared owner, its gate fails with candidates
  and the next change can add an explicit mechanism. This avoids a new
  bypass surface now.

## Migration / Rollout

No runtime or API migration. Sequence: implement tooling + `ci-evidence.tsv`,
regenerate existing map and reconcile traceability rows, add the soundness
CTest and its 7 annotations, run pre-archive static gates/tests (map 1 465 /
4 374, floor 33.49), then in archive closeout add ADR 0087, archive the spec
delta, regenerate map to 1 472 / 4 381, raise only the global floor to 33.59,
refresh facts/amendments/docs, and run final gates. Rollback is reverting the
single tooling/docs/spec commit; no production binary or build target changes.
