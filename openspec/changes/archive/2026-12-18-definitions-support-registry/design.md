# Design

## Context

See `proposal.md` — Why. Checked facts at the start of this change (2026-12-18, clean tree
at `10e89c0`):

- Current facts: 19 modules, 617 headers (`567` public + `50` detail), 247 `src/` `.cpp`,
  capabilities `196`, requirements `1504`, scenarios `4289`, ADRs `49`, archived_changes `317`.
- Root `CMakeLists.txt` is **399 lines** (`check_build_budget.py` root ceiling 400); lines
  340–348 hold comments plus two unconditional `install(FILES ... app/detail)`/`install(FILES ...
  metrics/detail)` calls and a COM-gated `install(FILES ...)` for six app detail headers.
- The same nine headers are hardcoded in:
  - `cmake/check_layering.py` `DEFINITIONS_SUPPORT = frozenset({...})` (lines 99–108), used at
    line 464 (`target in DEFINITIONS_SUPPORT`) for the cross-module `detail/` allow rule;
  - `tests/quality/install_surface_test.py` `DEFINITIONS_SUPPORT = {...}` (lines 33–43),
    compared to the installed tree;
  - `tests/packaging/smoke_test.sh` lines 100–132 (`find ! -path` chain plus two loops:
    `telemetry_core_impl.hpp`/`policies_impl.hpp` both modes, six COM-only app headers); its
    comment at line 93 still says "two build-support headers";
  - `tests/packaging/public_headers/CMakeLists.txt` line 21 comment says "eight app/detail/";
  - `cmake/check_detail_privacy.py` docstring lines 7–8 still says "two documented `app/detail/`
    definitions-support headers" (stale from ADR 0022; gate logic itself reads ownership and
    forbids same-module detail includes, so no list is enforced there);
  - docs `docs/agents/architecture-rules.md` rule 3.6/7.2, `docs/agents/quality-gates.md`,
    `docs/architecture.md`, `docs/project-brief.md` (R5 row says "восемь definitions-support
    заголовков" for app; now nine total across app+metrics) and `openspec/specs/packaging/spec.md`
    describes the nine specifics. `check_definitions_support` docs/spec will direct readers to
    the registry rather than repeating the list.
- The nine manifests rows/current mode split:
  - `both` (installed in COM-free and COM): `nexigen/app/detail/telemetry_core_impl.hpp`,
    `nexigen/app/detail/policies_impl.hpp`, `nexigen/metrics/detail/meter_impl.hpp`;
  - `com_only` (installed only when `NEXIGEN_ENABLE_COM=ON`):
    `nexigen/app/detail/application_impl.hpp`, `application_impl_definitions.hpp`,
    `application_impl_state.hpp`, `application_instruments_definitions.hpp`,
    `application_supervision.hpp`, `iceoryx2_policy_impl.hpp`.
- `src/app/CMakeLists.txt` lines 66–68/94–100 and `src/metrics/CMakeLists.txt` line 70 list
  the same headers as PRIVATE sources for ownership; the ownership gate
  (`check_link_graph.py`) already fails an unowned header, so CMake source ownership remains
  explicit while the install list and allowlists switch to the registry. If a future
  implementation also wants to generate per-module private-source lists from the TSV, it must
  keep configure baseline fixtures unchanged (the target `SOURCES` rows list paths, not the
  provenance); this change keeps the explicit source lists to minimize risk.
- `check_layering` currently imports no local helper; `install_surface_test.py` is standalone
  and runs only in COM builds (`if(NEXIGEN_ENABLE_COM)` else skipped). `tests/quality/
  layering_gate_test.py` creates synthetic roots with only `cmake/layering.tsv` and baseline;
  it will need a fixture manifest (or explicit `--definitions-support` support) to pass the
  new fail-closed manifest loader.
- No concurrent/atomic or runtime behavior is touched.

## Goals / Non-Goals

**Goals:**

- Create one strict, validated definitions-support registry (`cmake/definitions-support.tsv`)
  and a single Python parser/gate (`cmake/check_definitions_support.py`) shared by
  `check_layering.py`/`install_surface_test.py`, plus a CMake loader/install helper
  (`cmake/DefinitionsSupport.cmake`) consumed by root `CMakeLists.txt`; Bash smoke parses the
  same TSV without requiring Python.
- Make all install/allowlist/packaging checks fail closed on missing/malformed registry rows,
  enforce `both` vs `com_only` mode selection, and ensure installed detail headers exactly
  equal the selected registry rows.
- Shrink root `CMakeLists.txt` to ≤ 395 lines (from 399) while keeping the 400-line budget
  unchanged; preserve the nine installed paths/destinations/modes and configure fixtures.
- Add fast tests, CI/hook/CTest wiring, ADR 0051, docs/spec sync and refresh facts after
  archive (`requirements 1504 -> 1505`, `scenarios 4289 -> 4292`, `adrs 49 -> 50`,
  `archived_changes 317 -> 318`; headers/modules/edges/targets/source_cpp unchanged).

**Non-Goals:**

- No runtime/library/public API or installed-header behavior change; no new support headers,
  no change to the nine header paths/destinations/COM modes, no new module/rank/edge/target.
- Do not modify `include/`/`src/` C++ sources, tests of compiled code, `quality/header-cost.tsv`,
  `quality/build-budget.tsv` thresholds or `cmake/header-closure-budget.tsv`; do not change
  `tests/CMakeLists.txt` target ownership semantics beyond adding the two registry test
  entries.
- Do not add a Python dependency to `tests/packaging/smoke_test.sh` (CI packaging contexts may
  not install Python); parse the TSV with Bash/awk or equivalent POSIX tooling.
- Do not attempt P3-30 hub decomposition or GUI/exec changes in this governance change.

## Decisions

### D1. Registry schema and validation contract

- `cmake/definitions-support.tsv`:
  ```
  # header	com_mode	owner	adr	reason
  nexigen/app/detail/application_impl.hpp	com_only	app	0022/0046	custom-policy ApplicationImpl declaration support
  ...
  ```
  Header paths are relative to `include/` (`nexigen/...`), matching `#include` spellings and
  install paths. Strict validation:
  - first non-empty line exactly `# header\tcom_mode\towner\tadr\treason`; blank lines ignored;
    comments allowed only as full-line `#` lines (no inline comments/extra/missing cells;
    exact 5 tab-separated fields, trimmed but no surrounding whitespace errors);
  - `header`: non-empty, starts `nexigen/`, contains `/detail/`, suffix `.hpp`, no `..`/absolute
    path, and `root/include/<header>` exists; duplicate header rows fail;
  - `com_mode`: exactly `both` or `com_only`;
  - `owner`: equals module segment `<header>` after `nexigen/` (`app`/`metrics`);
  - `adr`: slash-separated `NNNN` tokens (e.g. `0022/0046`), each matching an existing
    `docs/adr/NNNN-*.md` file;
  - `reason`: non-empty.
  Parser returns rows and errors; root gate prints `definitions-support: ok (N headers: B
  both, C com_only)` or `definitions-support: ...` errors and exits 1 for violations, 2 for
  missing/unreadable file/usage errors.
- `cmake/check_definitions_support.py` (stdlib only) exposes `load_manifest(root, path=None)`
  -> `(rows, errors)`, `allowed_for_com(rows, com_enabled)` -> set of `nexigen/...` paths, and
  CLI `[--root DIR] [--manifest PATH] [--self-test]`; `--manifest` default
  `<root>/cmake/definitions-support.tsv`. `--self-test` exercises valid parsing, every
  rejection case, duplicate row, bad ADR (missing number/file), mode selection (`ON`/`OFF`),
  and fail-closed missing manifest.
- `tests/quality/definitions_support_test.py` scenario tests cover the same plus:
  - committed manifest has exactly the current nine headers (three `both`, six `com_only`)
    in existing paths and every row's file/ADR exists;
  - `allowed_for_com(rows, False)` returns only `both`, `True` returns all;
  - modifying a synthetic manifest (some external path/mode) changes the set without touching
    Python/CMake sources; invalid synthetic manifests fail with row/reason diagnostics;
  - consistency with `check_layering.py` (imports shared loader) and install-surface logic if
    feasible via temp fixture; `--self-test` passes.
  Register `nexigen_definitions_support_gate` (runs `check_definitions_support.py --root .`)
  and `nexigen_definitions_support_gate_selftest` (`tests/quality/definitions_support_test.py`)
  in `tests/CMakeLists.txt` inside `if(NEXIGEN_COMPLEXITY_PYTHON)` with `LABELS "quality"`,
  `TIMEOUT 300`, and Python-absent `SKIP_RETURN_CODE 77` even in the else block; add
  `check_definitions_support` to `scripts/run-quality-gates.sh` loop and
  `python3 cmake/check_definitions_support.py --root .` to the CI static-gate steps in
  `.github/workflows/ci.yml` (no parallelism changes); update `quality/traceability.tsv`
  test list/note (for `quality/definition-of-done` and/or `packaging` row as appropriate).

### D2. CMake helper and root slimming

- `cmake/DefinitionsSupport.cmake`:
  - at configure time read `${CMAKE_CURRENT_SOURCE_DIR}/cmake/definitions-support.tsv` with
    `file(STRINGS ...)` (UTF-8), skip empty/comments, split each line on tab and validate five
    fields/header prefix/mode/owner/existing file at `include/<header>`; on any malformed row
    `message(FATAL_ERROR "definitions-support: ...")` (fail closed, no silent empty list);
  - expose variables or function `nexigen_definitions_support_headers(<out_var> [COM|NOCOM])`
    returning `include/<header>` or absolute paths for selected mode;
  - `nexigen_install_definitions_support()` loops manifest rows, selects `both` always and
    `com_only` when `NEXIGEN_ENABLE_COM` is ON, computes destination `${CMAKE_INSTALL_INCLUDEDIR}/
    <header directory>` (e.g. `nexigen/app/detail` or `nexigen/metrics/detail`) and calls
    `install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/include/${header}" DESTINATION ...)`. Mark
    `cmake/definitions-support.tsv` as configure dependency (`CMAKE_CONFIGURE_DEPENDS`) so
    editing the manifest re-configures; guard duplicate inclusion if included twice.
- Root `CMakeLists.txt`: add `include(DefinitionsSupport)` next to the other module includes
  near line 18 (after `list(APPEND CMAKE_MODULE_PATH ...)`), replace lines 340–348 (comment +
  three install statements) with a short comment + `nexigen_install_definitions_support()`
  call. Target root file length ≤ 395 lines (currently 399; expected ~393); verify
  `check_build_budget.py` reports `root CMakeLists.txt` ≤ 400 and no budget ceiling changes.
  Keep `GNUInstallDirs` include before helper call (line 74; helper uses
  `CMAKE_INSTALL_INCLUDEDIR`).
- `src/app/CMakeLists.txt`/`src/metrics/CMakeLists.txt` private-source lists stay explicit
  (ownership gate still ensures every header is owned); no target property changes, so
  `tests/quality/fixtures/configure-baseline-{com,nocom}.tsv` should remain unchanged; verify
  `nexigen_configure_equivalence` in both modes (update fixtures only if an actual property
  delta appears, with explanation).
- Test CMake helper failure path: synthetic scratch configure or lightweight CMake script test
  with malformed manifest must fail configure; at minimum verify a temporary copy/manifest
  via `cmake -P`/configure in tasks/verification (do not add slow configure to CTest).

### D3. Consumers: layering gate, install-surface test, packaging smoke, docs

- `cmake/check_layering.py`: remove hardcoded `DEFINITIONS_SUPPORT`; import
  `check_definitions_support` (same `cmake/` directory; ensure script-dir import works when
  invoked from repo root), load manifest from `root/cmake/definitions-support.tsv` in `run`
  (or `scan` receives allowed set); if manifest missing/invalid, emit its errors and fail the
  layering gate (fail closed). Pass allowed set to `scan(root, ranks, definitions_support=...)`;
  preserve existing same-module/detail/tool-wrap logic and baseline zero rows. Update
  CLI docstring (`--manifest`/`--definitions-support` optional path if useful for tests).
  Update `tests/quality/layering_gate_test.py`: create a fixture manifest in `setUp` with at
  least the test modules' support headers (or a dedicated valid manifest row) so all existing
  scenarios still pass; add cases: a documented support include across modules passes, a
  non-listed foreign detail include fails, malformed/missing manifest fails closed, duplicate
  row fails, `com_only`/`both` parsing works (layering doesn't care mode; all rows allowed).
- `tests/quality/install_surface_test.py`: load `source_dir/cmake/check_definitions_support.py`
  via `importlib.util.spec_from_file_location` (or add source_dir/cmake to sys.path and
  import); `rows, errors = load_manifest(source_dir)`; fail on errors; expected support set =
  all rows for COM build (test runs in COM only; if adding a `--com` option later, use
  `allowed_for_com(rows, True)` equivalently). Missing support/extra/detail checks use that
  set; update comment to reference registry instead of enumerating nine.
- `tests/packaging/smoke_test.sh`: parse `${SOURCE_DIR}/cmake/definitions-support.tsv` with a
  Bash `while IFS=$'\t' read -r header mode owner adr reason` loop (skip blank/`#` rows);
  validate 5 fields/mode and build expected/forbidden sets: for each row, if `mode=both` or
  (`mode=com_only` and `COM_BUILD=ON`) require `$PREFIX/include/$header`; if `com_only` and
  `COM_BUILD=OFF` require it absent and fail with clear message if present. Collect all
  installed `*/detail/*` files and fail if any is not in the manifest/allowed set for the
  mode. Keep existing public-header count/no-source/self-compilation/consumer checks; update
  comments that say two/eight/nine to refer to registry + current count. No Python dependency.
- Docstring/comments: update `cmake/check_detail_privacy.py` header to mention registry and
  current nine installed support headers (do not add a manifest dependency to that gate);
  update `tests/packaging/public_headers/CMakeLists.txt` comment to point to registry/nine.
- Docs/specs: write ADR 0051 with context (duplicated lists, root 399/400) and decision
  (manifest schema, shared parser, CMake helper, fail-closed consumers, root headroom,
  rejection of codegen/per-gate copies); update `docs/agents/architecture-rules.md` 3.6/7.2
  to point to `cmake/definitions-support.tsv` as authority (avoid repeating the full list
  where possible) + 2026-12-18 refinement log; update `docs/agents/quality-gates.md` detail
  privacy/packaging smoke/gate table (add registry gate row) and `docs/architecture.md`/
  `docs/project-brief.md` mentions of support headers to reference the registry (fix
  `project-brief` "восемь definitions-support заголовков" to nine/noun wording or registry);
  `openspec/specs/packaging/spec.md` via delta (MODIFIED requirement: installed detail
  exceptions exactly manifest rows allowed for COM mode; currently three `both` in COM-free,
  all nine in COM; no source/other detail); `openspec/specs/quality/definition-of-done/spec.md`
  via delta (ADDED requirement: single registry drives CMake/layering/install/smoke, fail-fast
  validation, installed set follows COM mode). Update `CHANGELOG.md` Unreleased; no consumer
  behavior/compile changes.

### D4. Verification, facts and archive

- Because no C++/compiled source or target properties change, no full eight-cell product
  matrix rebuild is required; run `cmake --install` smoke in COM and COM-free existing trees
  (`build-matrix/release-com`, `build-matrix/release-nocom` or fresh configure), Python gate
  and self-tests, layering/install-surface/packaging tests, configure equivalence in both
  modes, `check_build_budget`, `scripts/run-quality-gates.sh`, architecture-docs/traceability/
  vocabulary/ratchet, and strict OpenSpec validation. If any `include/`, `src/`, C++ test or
  CMake target property changes unexpectedly, stop and run the full ordered `-j 64` matrix.
- After archive refresh facts with `check_architecture_docs.py --root . --write`: expected
  `requirements 1504 -> 1505` (+1 new requirement), `scenarios 4289 -> 4292` (+3 scenarios),
  `adrs 49 -> 50` (+1 ADR), `archived_changes 317 -> 318`; headers remain `617` (567 public
  + 50 detail), modules `19`, source_cpp `247`, capabilities `196`, targets/edges unchanged.
  Verify only facts cells change, second `--write` clean, check mode green, and
  `openspec validate --archived` marks `definitions-support-registry` valid (older frozen
  incomplete archives remain untouched). Run `graphify update .`.

## Risks / Trade-offs

- **Fail-closed manifest could break existing layering tests/integration copies** if synthetic
  roots lack `cmake/definitions-support.tsv`; tests must create a valid fixture manifest and
  tests copying the repo include the real manifest. `check_layering.py` should report a clear
  missing-manifest error, not silently use an empty allowlist.
- **Manifest path/format mismatch between Python, CMake and Bash consumers:** single header
  paths are relative to `include/` and strictly five tab-separated fields; test both valid and
  malformed rows in Python self-test/scenario test, verify CMake configure failure on a temp
  malformed manifest, and keep Bash parsing simple/POSIX-safe (comments/blank lines, no
  Python). Avoid duplicating parser logic where possible; Bash only needs header+mode.
- **Root CMake line budget:** replacing 9 lines with `include` + helper call should drop to
  ~393 lines; verify `check_build_budget.py` reports ≤400 and no threshold change. If helper
  adds >6 lines to root accidentally, move include/call into existing CMake module list or
  trim comment rather than raising the 400 ceiling.
- **Install behavior drift:** switching from hardcoded install calls to a loop must produce the
  same nine installed paths/modes and destinations; verify `tests/packaging/smoke_test.sh` in
  COM and COM-free and `tests/quality/install_surface_test.py`; `ConfigureBaseline` fixtures
  should remain unchanged (if changed, inspect cause before accepting).
- **Docs/spec drift continues if prose repeats the list:** make `packaging`/architecture rules
  point to `cmake/definitions-support.tsv` as authority and keep only the current-mode counts
  where useful; update stale "two/eight" comments found in `check_detail_privacy.py` and
  `public_headers/CMakeLists.txt`.

## Verification

- `python3 cmake/check_definitions_support.py --root .` passes with `(9 headers: 3 both, 6
  com_only)`; `--self-test` and `tests/quality/definitions_support_test.py` pass; CTest
  `nexigen_definitions_support_gate`/`_selftest` registered with Python-absent skip; malformed
  temporary manifest fails Python gate and CMake configure/install helper.
- `cmake/check_layering.py --root .` loads registry (missing/malformed fails), baseline zero;
  `tests/quality/layering_gate_test.py` passes including new registry allow/deny/malformed
  cases; `tests/quality/install_surface_test.py` uses registry and passes in COM;
  `tests/packaging/smoke_test.sh` passes in COM-free (3 support files) and COM (9 support
  files) with no hardcoded support path lists remaining in active tooling.
- `CMakeLists.txt` ≤ 395 lines; `check_build_budget.py` passes with root ≤ 400 and no budget
  changes; `nexigen_configure_equivalence` passes in both COM modes without fixture changes
  (or only documented changes if any); `scripts/run-quality-gates.sh`, architecture docs,
  traceability, vocabulary, ratchet green; `openspec validate definitions-support-registry
  --strict`; archive facts show only expected deltas
  (`requirements 1504 -> 1505`, `scenarios 4289 -> 4292`, `adrs 49 -> 50`,
  `archived_changes 317 -> 318`; headers 617/567/50, modules 19, source_cpp 247 unchanged).
