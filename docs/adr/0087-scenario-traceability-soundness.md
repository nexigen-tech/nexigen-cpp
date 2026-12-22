# ADR 0087: Scenario traceability soundness — static owner resolution, validated CI evidence and a read-only map gate

- **Status:** Accepted
- **Date:** 2026-12-22
- **Change:** `scenario-traceability-soundness`
- **Decision:** Make every `@scenario` binding name verified evidence without
  changing production code, headers, CMake targets, thresholds or scanner roots:
  resolve each annotation source through a build-free static CMake index to
  exactly one registered CTest owner, or through validated
  `quality/ci-evidence.tsv` to one GitHub Actions workflow job step; fail closed
  on unresolved, ambiguous, duplicate, unlisted and stale bindings; make
  `--check` read-only; and reconcile `quality/traceability.tsv` and
  `quality/scenario-map.tsv` with the resolved owners. Raise only the global
  scenario floor from 33.49 to **33.59** in archive closeout after the new
  requirement's 7 scenarios merge; the 67 gates and all 12 existing module
  floors stay unchanged.
- **Gates:** `openspec validate scenario-traceability-soundness --strict`,
  `openspec validate --specs --strict` (198/0),
  `openspec validate --archived --strict`,
  `python3 cmake/ci_evidence.py --self-test` and `--root .`,
  `python3 cmake/gen_scenario_map.py --self-test` and `--root . --check`
  (1 472 / 4 381 = 33.60 % after archive, 67 gates),
  `python3 cmake/check_traceability.py --root .` and `--self-test`,
  `python3 tests/quality/scenario_map_soundness_test.py`,
  `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_complexity.py --threshold 15`,
  `python3 cmake/report_test_cycle.py --self-test`,
  `scripts/run-quality-gates.sh`, targeted quality CTests,
  canonical `coverage`/`coverage-com` tiers sequentially with `-j 64`, the full
  sequential eight-cell `scripts/run-test-matrix.sh -j 64`, and
  `--check-change-facts` over the new archive and every predecessor archive
  carrying `expected-facts.tsv`.

## Context

### Baseline

Baseline on clean `HEAD 78fa19f0` (after `public-surface-wave2`, ADR 0086):
19 modules, 603 headers (549 public + 54 detail), 249 `src/` `.cpp`, 20 CLI
tools, 198 capabilities, 1 532 requirements, 4 374 scenarios, 85 ADRs and 369
archived changes. `quality/scenario-map.tsv` held **1 465 / 4 374 =
33.49 %** bindings (global floor 33.49, residual 2 909), `quality/ratchet.tsv`
held 67 gates, and the annotation scanner saw 111 annotated source files with
1 465 unique annotations.

The map's test column had been derived synthetically from the capability's
module (`nexigen_<module>_tests`) rather than from real test registration:

- **190 rows** named a nonexistent test (`nexigen_hw_tests` 167,
  `nexigen_quality_tests` 23) and **491 rows** disagreed with the capability
  rows in `quality/traceability.tsv`.
- **607 rows across 17 capabilities** (44 owner-capability pairs, 28 distinct
  missing identifiers, including `ci:packaging-smoke`) resolved to an owner
  absent from their traceability row.
- `--check` rewrote `quality/scenario-map.tsv` as a side effect, duplicate
  `(capability, scenario)` annotations were silently ignored (first wins), and
  annotations in a file owned by no test or by multiple tests were accepted.
- 9 `packaging` annotations live in `tests/packaging/smoke_test.sh`, which is
  not a CTest: it is invoked by explicit `.github/workflows/ci.yml` steps in
  the `clang` and `com` jobs. The tenth `packaging` binding resolves normally
  to `nexigen_packaging_tests` through
  `tests/packaging/packaging_contract_test.py`.

## Decision

### D1. Static CMake ownership index

`cmake/gen_scenario_map.py` builds a build-free index over
`tests/CMakeLists.txt`, `tools/CMakeLists.txt`, `tools/*/CMakeLists.txt` and
`benchmarks/**/CMakeLists.txt` on every gate run. A balanced-parenthesis CMake
scanner skips comments and handles quoted/bracket arguments, expands
`${CMAKE_CURRENT_SOURCE_DIR}`, `${CMAKE_CURRENT_LIST_DIR}`,
`${PROJECT_SOURCE_DIR}` and `${CMAKE_SOURCE_DIR}` relative to the scanned file,
and normalizes every path to repository-relative POSIX. It records
`add_executable(target [EXCLUDE_FROM_ALL] sources...)` and every
`add_test(NAME <id> COMMAND ...)` definition, keeping the union of commands for
duplicate `add_test` names across `if/else` branches.

Owner resolution order for an annotation source:

1. A source of an `add_executable` target resolves through the test(s) whose
   `COMMAND` starts with that target name. Arguments inside
   `$<TARGET_FILE:...>` are not ownership.
2. A path appearing as a command argument of an `add_test` definition resolves
   to those test ids. This covers shell/Python scripts, nested `bash -c` paths
   and negative-compile probe paths.
3. A `.hpp` header resolves through the quoted-include closure of registered
   test executable sources; exactly one test target must include it.
4. A path covered by `quality/ci-evidence.tsv` resolves to the unique
   `ci:<id>` covering it. A path covered by both CTest and `ci:` evidence is
   ambiguous.

Measured on the baseline tree: **111 annotated source files** resolve to
**110 unique CTest owners** and **1 `ci:` source** (`tests/packaging/smoke_test.sh`),
with **0 unresolved** and **0 ambiguous** sources; **54 distinct owners**
(53 CTest ids plus `ci:packaging-smoke`) own the 1 465 bindings, and **647
`test` cells change** (9 of them to `ci:packaging-smoke`). Ambiguity and
missing-owner errors name the annotation source and line; ambiguity lists all
candidate owners. No override registry is added: the current tree has no
ambiguous owner, so the rule fails closed and a future genuine shared owner
must be fixed at the definition or introduced with an explicit mechanism.

### D2. Validated `ci:` evidence

`quality/ci-evidence.tsv` maps evidence ids to workflow, job and source path:

```tsv
# id	workflow	job	path
packaging-smoke	ci.yml	clang	tests/packaging/smoke_test.sh
packaging-smoke	ci.yml	com	tests/packaging/smoke_test.sh
```

`cmake/ci_evidence.py` loads the registry without PyYAML, parses the top-level
`jobs:` mapping, two-space job keys and each job's `steps:` `run:` text
(inline and block scalar), and requires a step in the named job whose `run`
text invokes the source path in command position (accepting `./` and
surrounding quotes, rejecting comments and substring/argument mentions). It
rejects malformed/duplicate rows, empty fields, unknown workflows/jobs/paths,
paths outside annotation roots and mismatched job steps with diagnostics naming
the id, workflow and job. `check_traceability.py` accepts validated `ci:<id>`
identifiers alongside CTest names and rejects absent or invalid ones with the
identifier/workflow/job diagnostics while keeping dangling-test and
unmapped-capability failures unchanged. `tests/packaging/smoke_test.sh` stays
outside CTest; `tests/packaging/packaging_contract_test.py` remains
`nexigen_packaging_tests`.

### D3. Fail-closed gate and read-only `--check`

`gen_scenario_map.py` keeps the five-column schema and deterministic ordering
and adds:

- duplicate `(capability, scenario)` annotations fail naming both
  `source:line` locations, including active-change provisional annotations;
- every counted owner must appear in the capability's `quality/traceability.tsv`
  tests cell; provisional annotations resolve an owner but are exempt from row
  membership until archive;
- `--check` serializes the expected header/rows and compares with the committed
  map, failing naming the changed row count (or missing output) and never
  writing; default write mode refuses to write while validation errors exist.

### D4. Artifact reconciliation and ratchet

`quality/traceability.tsv` gains the 44 missing owner-capability entries across
17 rows (28 distinct owner ids, plus `ci:packaging-smoke` for `packaging`) and
`nexigen_scenario_map_soundness_test` for `quality/definition-of-done`, keeping
row order, notes and existing ids. `quality/scenario-map.tsv` regenerates to
1 465 rows before archive; after the delta's 7 new scenarios merge it becomes
**1 472 / 4 381 = 33.5996 %** (reported 33.60 %, residual 2 909). Only the
global `traceability.scenario` row in `quality/ratchet.tsv` moves 33.49 →
**33.59** with ADR reference `0087-scenario-traceability-soundness.md`; the 67
gates and all 12 module floors stay byte-identical. `quality/definition-of-done`
gets one ADDED requirement `Scenario annotations resolve to verified evidence`
with 7 scenarios; main spec counts go 1 532 → 1 533 requirements and
4 374 → 4 381 scenarios at archive.

### Rejected alternatives

- **Synthetic module test id** (`nexigen_<module>_tests`) — rejected: 190 rows
  named nonexistent tests and 491 disagreed with traceability.
- **Silent duplicate first-wins** — rejected: hides a lost binding; duplicates
  now fail naming both sources.
- **Writing under `--check`** — rejected: a pre-commit check could mutate the
  committed map; `--check` is read-only and write mode is fail-closed.
- **Override registry without a current ambiguity** — rejected: the tree
  resolves all 111 sources uniquely; a fail-closed candidate list is safer
  than a new bypass surface.
- **Unvalidated CI paths** — rejected: a path mention or stale workflow step
  would count as evidence; the registry validates the workflow job step token.
- **Scanner-root expansion** (for example `recorder/export`) — rejected: out of
  scope; binding count and scanner roots stay unchanged.

## Consequences

Tooling-only change: zero runtime/API/header/target impact, zero new compiled
targets, no test removed and no floor lowered. Cold static gates now parse one
CMake and workflow pass, and the new Python CTest
`nexigen_scenario_map_soundness_test` covers the 7 negative/positive fixture
scenarios without touching the repository. Verification ran the full
pre-archive static/quality suite, canonical coverage tiers and sequential
eight-cell test matrix with `-j 64`; archive closeout merged the spec delta,
regenerated the map to 1 472 rows, raised only the global floor to 33.59,
refreshed generated facts (19 modules, 603 headers, 249 `source_cpp`, 20 CLI
tools, 198 capabilities, 1 533 requirements, 4 381 scenarios, 86 ADRs, 370
archived changes), regenerated `docs/project-overview-rus.doc`, and appended
same-commit archive fact amendments.
