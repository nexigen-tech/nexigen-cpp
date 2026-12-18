# Tasks

This change is build-tooling/governance only: no `include/`, `src/`, compiled tests or runtime
behavior change. Build with `-j 64` only if a compiled input accidentally changes (then stop
and run the ordered full matrix); normally verify via configure/install smoke and quality
gates. Never run heavy builds/tests in parallel (AGENTS.md). No Doxygen changes are required
(no headers touched); do not change module ranks/edges/targets or Mermaid module graph; facts
only refresh requirements/scenarios/adrs/archive counts after archive.

## 1. Registry manifest and shared parser

- [x] 1.1 Add `cmake/definitions-support.tsv` with strict header
  `# header\tcom_mode\towner\tadr\treason` and exactly nine rows in a stable order:
  - `com_only` (`app`): `nexigen/app/detail/application_impl.hpp` (0022/0046),
    `nexigen/app/detail/application_impl_definitions.hpp` (0022/0046),
    `nexigen/app/detail/application_impl_state.hpp` (0047),
    `nexigen/app/detail/application_instruments_definitions.hpp` (0047),
    `nexigen/app/detail/application_supervision.hpp` (0046),
    `nexigen/app/detail/iceoryx2_policy_impl.hpp` (0047);
  - `both`: `nexigen/app/detail/telemetry_core_impl.hpp` (`app`, 0046),
    `nexigen/app/detail/policies_impl.hpp` (`app`, 0047),
    `nexigen/metrics/detail/meter_impl.hpp` (`metrics`, 0050).
  Give every row a non-empty concise reason; paths are relative to `include/`; owner matches
  the module segment; each ADR token corresponds to an existing `docs/adr/NNNN-*.md`.
- [x] 1.2 Add `cmake/check_definitions_support.py` (stdlib only) exposing
  `load_manifest(root, path=None) -> (rows, errors)` and
  `allowed_for_com(rows, com_enabled) -> set[str]`, CLI
  `[--root DIR] [--manifest PATH] [--self-test]`. Validate exact five tab-separated fields
  (no inline comments; blank/comment lines allowed), header path under
  `include/nexigen/<owner>/detail/...hpp` with no `..`/absolute path and existing file,
  duplicate header rejection, `com_mode` in `{both, com_only}`, owner equals module segment,
  non-empty reason, slash-separated `NNNN` ADR tokens matching existing ADR files; fail
  closed on missing/unreadable manifest (exit 2) and on validation errors (exit 1), print
  `definitions-support: ok (N headers: B both, C com_only)` on success. `--self-test` covers
  valid parse/mode selection and all malformed/duplicate/unknown-mode/missing-file/owner/
  ADR/reason failure cases.
- [x] 1.3 Add `tests/quality/definitions_support_test.py` (unittest, no compiler/build tree)
  with temporary roots covering: committed manifest has exactly the nine expected rows/modes/
  owners and existing files/ADRs; `allowed_for_com(False)` returns only the three `both` rows
  and `True` returns all nine; missing/malformed/duplicate/unknown-mode/missing-file/wrong-
  owner/bad-ADR/missing-reason manifests fail with row/reason diagnostics; adding a synthetic
  row changes only manifest/consumer results without Python/CMake edits; `--self-test` passes.
  Register CTest `nexigen_definitions_support_gate` (`check_definitions_support.py --root
  ${PROJECT_SOURCE_DIR}`) and `nexigen_definitions_support_gate_selftest`
  (`tests/quality/definitions_support_test.py`) in `tests/CMakeLists.txt` inside the
  `if(NEXIGEN_COMPLEXITY_PYTHON)` quality block (`LABELS "quality"`, `TIMEOUT 300`) with the
  Python-absent skipped fallback entries (`SKIP_RETURN_CODE 77`). Add
  `check_definitions_support` to `scripts/run-quality-gates.sh` gate loop and
  `python3 cmake/check_definitions_support.py --root .` to the CI static checks in
  `.github/workflows/ci.yml` (no parallelism changes); update `quality/traceability.tsv`
  test list/note for the relevant capability rows (`quality/definition-of-done`, and
  `packaging` if present) naming the registry gate without breaking existing bindings.

## 2. CMake install helper and root CMake slimming

- [x] 2.1 Add `cmake/DefinitionsSupport.cmake` that reads
  `${CMAKE_CURRENT_SOURCE_DIR}/cmake/definitions-support.tsv` at configure time with
  `file(STRINGS ...)`, validates rows (5 tab fields, `both`/`com_only`, header prefix/existing
  file, owner/ADR/reason) and on malformed data raises `message(FATAL_ERROR "definitions-support: ...")`
  (fail closed). Provide a helper to select headers for `COM`/`NOCOM` and
  `nexigen_install_definitions_support()` that loops rows (`both` always; `com_only` only
  when `NEXIGEN_ENABLE_COM`) and calls `install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/include/${header}"
  DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/<header directory>")`; mark the TSV as
  `CMAKE_CONFIGURE_DEPENDS`; guard against duplicate include/call.
- [x] 2.2 Modify root `CMakeLists.txt`: add `include(DefinitionsSupport)` near the module
  includes after `CMAKE_MODULE_PATH` setup, and replace the hardcoded support install block
  (currently lines 340–348) with a short comment plus `nexigen_install_definitions_support()`.
  Result must be ≤ 395 lines (currently 399; 400 ceiling unchanged), and no target properties/
  source lists change. Update the root install comment to reference the registry/helper.
  Verify configure with `NEXIGEN_ENABLE_COM=ON/OFF`, `cmake --install` produces the same nine
  paths/destinations/modes, and `tests/quality/fixtures/configure-baseline-{com,nocom}.tsv`
  remain unchanged (update only if a real property delta is proven and documented; verify
  `nexigen_configure_equivalence` in both modes). Verify a synthetic malformed manifest makes
  CMake configure fail with a clear `definitions-support:` error.

## 3. Switch layering, install-surface and packaging consumers to the registry

- [x] 3.1 Update `cmake/check_layering.py`: delete the hardcoded `DEFINITIONS_SUPPORT`
  frozenset; import `check_definitions_support` from the same `cmake/` directory, load
  `root/cmake/definitions-support.tsv` per run (`--manifest`/optional path support if useful),
  propagate manifest errors and fail closed on missing/invalid manifest; pass the allowed
  set into `scan` for `target in definitions_support`. Preserve existing same-module/detail/
  tool-wrap/rank/core-runtime logic, zero baseline rows and CLI defaults. Update
  `tests/quality/layering_gate_test.py` so synthetic roots create a valid fixture manifest
  in `setUp`; add scenarios: documented support include across modules allowed, non-listed
  foreign detail include rejected, missing/malformed/duplicate manifest rejected, `both` and
  `com_only` rows both allowed by layering. Verify `check_layering.py --root .` reports ok
  (0 baseline rows) and layering gate tests pass.
- [x] 3.2 Update `tests/quality/install_surface_test.py`: remove hardcoded
  `DEFINITIONS_SUPPORT`; load shared parser from `source_dir/cmake/check_definitions_support.py`
  (importlib with spec, no external deps), validate manifest and use all rows for the COM
  install-surface expectation (or `allowed_for_com(..., True)`), reporting manifest errors
  before install checks; update comments to name the registry. Update
  `tests/packaging/smoke_test.sh`: replace the `find ! -path` chain and hardcoded header loops
  with a Bash parser of `${SOURCE_DIR}/cmake/definitions-support.tsv` (skip blank/`#` rows,
  require five fields, validate `both`/`com_only`), requiring `both` headers in both modes,
  `com_only` headers only when `COM_BUILD=ON` and failing if present in COM-free, and
  rejecting any installed `detail/` file not in the registry/allowed set; keep all existing
  public-header/no-source/self-compile/consumer checks and avoid any Python dependency.
  Update `cmake/check_detail_privacy.py` docstring and
  `tests/packaging/public_headers/CMakeLists.txt` comment to point to the registry/nine
  support headers.
- [x] 3.3 Write `docs/adr/0051-definitions-support-registry.md` (Accepted, 2026-12-18) with
  context (four duplicated hardcoded lists, root CMake 399/400, ninth support header edit
  cost), decision (five-column strict TSV manifest, shared Python gate/parser, CMake install
  helper, fail-closed layering/install/smoke consumers, root CMake headroom, explicit source
  ownership kept), rejected alternatives (per-gate copies, CMake-only list without Python/
  packaging validation, generated code), consequences and verification. Sync docs/specs:
  update `docs/agents/architecture-rules.md` rules 3.6/7.2 and refinement log to point to
  `cmake/definitions-support.tsv` as authority; `docs/agents/quality-gates.md` gate table
  (add Definitions-support registry row) and detail-privacy/packaging notes;
  `docs/architecture.md`/`docs/project-brief.md` support-set wording (fix R5 "восемь
  definitions-support заголовков" to refer to registry/nine total); packaging delta +
  definition-of-done delta already in change; update `CHANGELOG.md`. Ensure no active tool
  contains a second hardcoded nine-header list.

## 4. Verification, facts and archive

- [x] 4.1 Run verification: `python3 cmake/check_definitions_support.py --root .` and
  `--self-test`; `python3 -m unittest tests/quality/definitions_support_test.py`;
  `python3 cmake/check_layering.py --root .`; `python3 cmake/check_build_budget.py --root .`
  (root CMake ≤ 400, no budget changes); `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .`; `python3 cmake/check_vocabulary.py`;
  `python3 cmake/check_ratchet.py`; `scripts/run-quality-gates.sh`; CTest
  `nexigen_definitions_support_gate`/`_selftest` in an existing configured tree; packaging
  smoke `tests/packaging/smoke_test.sh build-matrix/release-nocom` (3 support headers) and
  `... build-matrix/release-com` (9 support headers) if those trees exist (or fresh configure/
  install smoke); `nexigen_configure_equivalence` in both existing modes. Confirm no hardcoded
  nine support-header lists remain in active tooling
  (`grep -R` for `meter_impl.hpp` outside fixture/manifest/docs/consumer source and for
  duplicate `DEFINITIONS_SUPPORT` sets) and root `CMakeLists.txt` ≤ 395 lines. If any compiled
  source/target property changed unexpectedly, stop and run the ordered full `-j 64` matrix.
- [x] 4.2 Inspect `git diff --name-status` for planned files only (no `include/`, `src/`,
  compiled test or target changes); run `openspec validate definitions-support-registry
  --strict`; run `graphify update .`; archive the change; run
  `python3 cmake/check_architecture_docs.py --root . --write` and verify only expected facts
  cells change (`requirements 1504 -> 1505`, `scenarios 4289 -> 4292`, `adrs 49 -> 50`,
  `archived_changes 317 -> 318`; headers 617/567/50, modules 19, source_cpp 247 unchanged);
  run `--write` again (no changes), check mode, and verify `openspec validate --archived
  --strict` marks `2026-12-18-definitions-support-registry` valid (frozen older incomplete
  archives untouched).

## Workflow follow-up

- After archive, adding or changing a definitions-support header should require editing only
  `cmake/definitions-support.tsv` plus the header/ownership source list and the ADR; install
  rules, layering allowlist, install-surface test and packaging smoke follow automatically.
  The next roadmap item remains `hub-http-server-decompose` (P3-30).
