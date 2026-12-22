# Proposal

## Why

Scenario traceability reports **1 465 / 4 374 scenarios = 33.49 %** with 67
ratchet gates, but the map's provenance is weaker than the share suggests:

- `quality/scenario-map.tsv` derives its `test` column synthetically from
  `capability.split('/')[0]` (`nexigen_<module>_tests`) instead of from the
  registered CTest owner; **190 rows** name a test that does not exist
  (`nexigen_hw_tests` 167, `nexigen_quality_tests` 23), and **491 rows**
  disagree with the capability rows in `quality/traceability.tsv`.
- A path-aware prototype resolving each annotation source through CMake
  `add_executable` / `add_test` rewrites **647 of 1 465** `test` cells:
  110 of 111 annotated sources resolve uniquely to a registered CTest; the
  remaining source `tests/packaging/smoke_test.sh` (9 annotations) is **not a
  CTest** at all — it is run only by explicit `.github/workflows/ci.yml`
  steps. The tenth `packaging` map row resolves to `nexigen_packaging_tests`
  through `tests/packaging/packaging_contract_test.py`.
- `gen_scenario_map.py --check` rewrites `quality/scenario-map.tsv` as a side
  effect instead of failing on drift; duplicate `(capability, scenario)`
  annotations are silently ignored (first wins); an annotation in a file that
  belongs to no registered test or in a file with multiple owners is not
  detected; and a scenario owner absent from the capability's traceability
  row is not detected.
- **607 existing map rows across 17 capabilities** resolve to an owner
  that is missing from their `quality/traceability.tsv` row (44 distinct
  owner identifiers, including `ci:packaging-smoke`).

The share and ratchet floors can stay truthful only if every counted binding
names a real, verified owner. This is a gate/tooling correctness change: no
production behavior, no API or header change, and no lowering of any
threshold or floor.

Baseline on clean `HEAD 78fa19f0` (after `public-surface-wave2`; ADR 0086):
19 modules, 603 headers (549 public + 54 detail), 249 `src/` `.cpp`, 20 CLI
tools, 198 capabilities, 1 532 requirements, 4 374 scenarios, 85 ADRs,
369 archived changes; `quality/traceability.tsv` 198 capabilities;
`quality/scenario-map.tsv` 1 465 / 4 374 = 33.49 % (floor 33.49, residual
2 909); 67 ratchet gates.

## What Changes

- **Derive the scenario owner from real test registration.** Extend
  `cmake/gen_scenario_map.py` with a static, build-free CMake index over
  `tests/CMakeLists.txt`, `tools/CMakeLists.txt`, `tools/*/CMakeLists.txt`
  and `benchmarks/**/CMakeLists.txt`:
  - resolve C++ annotation sources through `add_executable` +
    `add_test(COMMAND target)`;
  - resolve script/Python sources and path-argument sources (negative-compile
    probes) through the `add_test` command text, with
    `${CMAKE_CURRENT_SOURCE_DIR}` / `${PROJECT_SOURCE_DIR}` expansion and
    union of duplicate `add_test` definitions across `if/else` branches;
  - resolve shared test-support headers through the compiling test sources'
    include closure;
  - fail with source and line when an annotation source resolves to zero or
    more than one owner, naming the candidate owners on ambiguity.
- **Introduce validated `ci:` evidence for non-CTest workflow steps.** Add
  `quality/ci-evidence.tsv` mapping evidence ids to workflow, job and source
  path; map the 9 `packaging` annotations in `tests/packaging/smoke_test.sh`
  to `ci:packaging-smoke`, validated against the `clang` and `com` jobs in
  `.github/workflows/ci.yml`. `ci:` identifiers are accepted by
  `check_traceability.py` as evidence identifiers while the
  capability-to-test requirement remains unchanged.
- **Harden the map gate.**
  - fail on duplicate `(capability, scenario)` annotations naming both
    sources;
  - fail when the resolved owner is absent from the capability's
    `quality/traceability.tsv` row;
  - make `--check` read-only: compare regenerated rows with the committed
    `quality/scenario-map.tsv` and fail naming the changed row count instead
    of rewriting the file (writing remains the default non-`--check` mode and
    refuses to write while validation errors exist);
  - extend `cmake/gen_scenario_map.py --self-test` and
    `cmake/check_traceability.py --self-test`, and add
    `tests/quality/scenario_map_soundness_test.py` (registered as a Python
    CTest) covering the new failure modes and `ci:` validation.
- **Reconcile the two traceability artifacts.** Regenerate
  `quality/scenario-map.tsv` (existing 1 465 bindings re-owned: 647 `test`
  cells change, 9 of them to `ci:packaging-smoke`; 7 new rows added for the
  new requirement scenarios -> **1 472 rows**). Update 44 owner
  identifiers in 17 capability rows of `quality/traceability.tsv` (including
  `nexigen_app_tests`, suite `exec` tests, `recd_*`, `can_virtual_e2e`,
  `nexigen_canopen_decode_tests`), plus `ci:packaging-smoke` for `packaging`
  and `nexigen_scenario_map_soundness_test` for `quality/definition-of-done`.
- **Spec delta and record.** Add one ADDED requirement
  `Scenario annotations resolve to verified evidence` with 7 scenarios under
  the modified capability `quality/definition-of-done` (the existing
  `Capabilities are bound to tests and scenario binding ratchets`
  requirement stays unchanged); raise the global traceability floor
  33.49 → **33.59** (map **1 472 / 4 381 = 33.60 %** measured, residual
  2 909) with 67 gates unchanged; add ADR **0087**, update
  `docs/agents/quality-gates.md`, `CHANGELOG.md` and generated facts, plus
  append-only archive fact amendments.
- **No production behavior, API, header, target, threshold or floor
  lowering:** no `include/`, `src/` or tool runtime edits; no new compiled
  CMake target; no ratchet row lowered; no test removed; no new requirement
  in any capability other than `quality/definition-of-done`; existing
  module floors stay byte-identical.

## Capabilities

### Modified Capabilities

- `quality/definition-of-done`: ADDED requirement
  `Scenario annotations resolve to verified evidence` covering owner
  resolution, duplicate/unresolved/ambiguous annotations, stale-map drift,
  capability-row membership and validated `ci:` evidence (7 scenarios).
  Existing requirements and scenarios stay unchanged.

## Impact

- **Performance, latency, memory:** tooling-only change. Zero effect on
  runtime latency (0 ns), heap allocation (0 bytes) or production binary
  layout; the generator and gates run on the cold path in Python during
  static quality checks. A new Python CTest adds cold check time only.
- **Tooling/tests:** `cmake/gen_scenario_map.py`, `cmake/check_traceability.py`,
  `cmake/ci_evidence.py` (shared registry/workflow validator), new
  `quality/ci-evidence.tsv`, new `tests/quality/scenario_map_soundness_test.py`,
  one Python `add_test` in `tests/CMakeLists.txt` (no compiled target),
  `quality/traceability.tsv`, `quality/scenario-map.tsv`,
  `quality/ratchet.tsv` (global floor only).
- **Specs/docs/records:** `quality/definition-of-done` delta;
  `docs/adr/0087-scenario-traceability-soundness.md` +
  `docs/adr/README.md`; `docs/agents/quality-gates.md`; `CHANGELOG.md`;
  generated facts regions and Russian overview `.doc`; append-only
  `amendment.md` entries for changed facts.
- **Gates:** `openspec validate scenario-traceability-soundness --strict`;
  `openspec validate --specs --strict` (198/0);
  `python3 cmake/gen_scenario_map.py --self-test` and `--root . --check`
  (1 472 / 4 381 = 33.60 %, 67 gates);
  `python3 cmake/check_traceability.py --root .` and `--self-test`;
  `python3 tests/quality/scenario_map_soundness_test.py`;
  `python3 cmake/check_ratchet.py --root .`; `scripts/run-quality-gates.sh`;
  targeted quality tests; canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64` and both coverage tiers with `-j 64`
  (never parallel) because `tests/CMakeLists.txt` and test flow change.
- **Expected facts after archive:** modules 19; headers 603 (549 public + 54
  detail); `source_cpp` 249; CLI tools 20; capabilities 198; requirements
  **1 532 → 1 533**; scenarios **4 374 → 4 381**; ADRs **85 → 86**; archived
  changes **369 → 370**.
