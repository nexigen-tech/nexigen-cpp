# Tasks

Run heavy builds/tests/coverage/matrix sequentially with `-j 64`; never run two
heavy jobs concurrently (AGENTS.md). Headers, packaging tests, specs and docs
only: no production runtime behavior change, no new public type/API, no CMake
target type/rank/link/install-set semantics change, no threshold/ratchet/
coverage/closure-budget/definitions-support/namespace-exception relaxation,
no test removal, and no shim for the demoted helper header.

## 0. Baseline

- [x] 0.1 Confirm clean baseline after `docs-truth-and-adr-index`: 19 modules,
  608 headers (556 public + 52 detail), 249 `src/` `.cpp`, 20 CLI tools, 198
  capabilities, 1 532 requirements, 4 374 scenarios, 80 ADRs, 364 archived
  changes; scenario map 1 060 / 4 374 = 24.23 % (floor 23.92, residual
  3 314); 64 ratchet gates; `openspec list` empty; `git status` clean. Confirm
  `openspec validate --specs --strict` is 198/0.
- [x] 0.2 Record current public/install state:
  - `cmake/public-surface.tsv`: 13 rows / 556 public headers; generic reasons
    on `com/event_sequence_tracker.hpp`, `com/event_time_source.hpp`,
    `core/int128.hpp`, `core/json_field.hpp`, `exec/process/sys_helpers.hpp`,
    `recorder/video_drain.hpp`;
  - `cmake/definitions-support.tsv`: 10 rows (3 `both`, 7 `com_only`);
    `cmake/module-namespace-exceptions.tsv`: 11 rows;
    `header_closure_over_50` 2 (`app/application_events.hpp` 70,
    `logging/iceoryx2_logger.hpp` 63);
  - `cmake/json-free-headers.txt`: 242 entries; `quality/build-budget.tsv`:
    `public_headers` 556, `header_ratio` 1.394 (measured 1.393 = 556/399),
    `json_reach_share` 1.8 % (10/556), `json_direct_carriers` 8,
    `header_closure_over_50` 2;
  - `tests/packaging/smoke_test.sh` lacks tools install/skip and incompatible
    version checks and has no scenario annotations;
  - `quality/public-surface` scenario `The reviewed ratio target is met`
    still claims a `1.4` target with `2027-03-31` date.

## 1. Decouple `hub` and demote `sys_helpers.hpp`

- [x] 1.1 Add a private hub monotonic-time helper using
  `nexigen::chrono::Timestamp::now()` (small inline helper in an existing
  private `src/hub` header or local helper in the two TUs) and use it in
  `src/hub/http_server.cpp` and `src/hub/http_sse_hub.cpp`; remove
  `#include <nexigen/exec/process/sys_helpers.hpp>` and
  `using nexigen::exec::monotonic_now_ns`. Update
  `tests/hub/http_sse_hub_test.cpp` to use `chrono::Timestamp::now()` (or the
  same private test helper) instead of `nexigen::exec::monotonic_now_ns`.
  Ensure `nexigen_hub` links `nexigen_chrono` directly if
  `check_link_graph.py` requires the explicit edge.
- [x] 1.2 Move `include/nexigen/exec/process/sys_helpers.hpp` to
  `include/nexigen/exec/detail/sys_helpers.hpp` and update every in-repo
  include:
  - `src/exec/**/*.cpp` (all users under `src/exec`);
  - `tests/exec/sys_helpers_test.cpp`,
    `tests/exec/instance_stop_test.cpp`;
  - `benchmarks/latency/suite_tick_benchmark.cpp`.
  Do not keep a shim; no public header may include `exec/detail/`.
- [x] 1.3 Update `src/exec/CMakeLists.txt`: remove
  `../../include/nexigen/exec/process/sys_helpers.hpp` from
  `nexigen_exec_manifest`'s public `FILE_SET HEADERS`; add
  `../../include/nexigen/exec/detail/sys_helpers.hpp` to its `PRIVATE` file
  set. Keep target name, ownership and links unchanged. Regenerate
  `tests/quality/fixtures/configure-baseline-com.tsv` and
  `configure-baseline-nocom.tsv` with the canonical
  `NEXIGEN_CONFIGURE_BASELINE=...` configure mechanism (do not hand-edit);
  verify `nexigen_configure_equivalence` in both modes.
- [x] 1.4 Remove `exec/process/sys_helpers.hpp` from
  `cmake/json-free-headers.txt` (242 → 241 entries) and remove the
  `nexigen/exec/process/sys_helpers.hpp` row from `cmake/public-surface.tsv`.
  Lower `quality/build-budget.tsv`: `public_headers` 556 → **555**,
  `header_ratio` 1.394 → **1.391** (555/399; target/date stay `-`/`-`); keep
  `json_reach_share` 1.8 % (10/555), `json_direct_carriers` 8 and
  `header_closure_over_50` 2. Run `check_public_surface`, `check_json_free`,
  `check_build_budget`, `check_link_graph`, `check_layering`,
  `check_detail_privacy`, `check_install_surface` and `check_header_closure`.

## 2. Remove the `recorder/video_drain.hpp` public-surface row

- [x] 2.1 Remove the nested `namespace detail { void warn_video_drain(...) }`
  block from `include/nexigen/recorder/video_drain.hpp`; declare
  `[[maybe_unused]] void warn_video_drain(const char* text) noexcept;`
  (documented `@internal`, cold-path warning sink) in `namespace
  nexigen::recorder`, update `VideoDrain::warn_once` to call
  `warn_video_drain(text)`, update the definition in
  `src/recorder/video_drain_warning.cpp` to `namespace nexigen::recorder`, and
  update the direct test call in `tests/recorder/video_drain_test.cpp`.
- [x] 2.2 Delete the `nexigen/recorder/video_drain.hpp` row from
  `cmake/public-surface.tsv` (12 → 11 rows after task 1.4). Verify
  `check_public_surface.py --root .` reports 555 public headers / 11 listed
  and `check_header_prints.py` remains green. Keep the `VideoDrain` class
  API/behavior and `video_drain.hpp` path unchanged.

## 3. Packaging contract tests and scenario annotations

- [x] 3.1 Extend `tests/packaging/smoke_test.sh`:
  - read `NEXIGEN_BUILD_TOOLS:BOOL` from `$BUILD_DIR/CMakeCache.txt`; when ON
    assert `$PREFIX/bin/nexigen-exec` and `$PREFIX/bin/nexigen-hub` exist and
    are executable; when OFF assert neither exists;
  - add `tests/packaging/version_check/CMakeLists.txt` with
    `find_package(nexigen 0.2 CONFIG REQUIRED)`; run it against the installed
    prefix in the smoke script and assert non-zero exit with a diagnostic
    naming `nexigen`/`0.2`; keep the successful `find_package(nexigen 0.1
    CONFIG REQUIRED)` coverage in consumer/public_headers;
  - annotate the nine scenarios actually checked by the smoke script using
    the exact headings from `openspec/specs/packaging/spec.md`:
    `Headers are installed`, `Detail headers are not installed`,
    `No source file is installed under include`, `Every installed header
    compiles on its own`, `Archives are installed`, `External discovery
    succeeds`, `Incompatible version is rejected`, `Consumer links without
    manual dependency setup`, `Tools are installed`.
- [x] 3.2 Add `tests/packaging/packaging_contract_test.py` (stdlib,
  configure-only): accepts `--source-dir`, `--build-dir`, `--cmake`; reuses
  `$BUILD_DIR/_deps/nlohmann_json-src` via
  `-DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=...` when present; configures
  temporary trees with `-DNEXIGEN_BUILD_TESTS=OFF
  -DNEXIGEN_BUILD_EXAMPLES=OFF -DNEXIGEN_ENABLE_COM=OFF` and tools ON/OFF;
  asserts tools ON generates `tools/cmake_install.cmake` with install rules
  for `nexigen-exec`/`nexigen-hub` and target help lists both, tools OFF
  omits the tools install file/targets; annotates only
  `Tools are skipped when disabled` (no duplicate `Tools are installed`
  annotation). Register CTest `nexigen_packaging_tests` in
  `tests/CMakeLists.txt` inside `if(NEXIGEN_COMPLEXITY_PYTHON)` with the
  Python-absent exit-77 `Skipped` fallback.
- [x] 3.3 Add `nexigen_packaging_tests` to the `packaging` row in
  `quality/traceability.tsv` (keep existing test names) and verify
  `check_traceability.py --root .` reports 198 capabilities bound. Run the
  packaging contract test and smoke test in both COM and COM-free configured
  trees.

## 4. Spec correction, accepted floors, ADR and docs

- [x] 4.1 Keep the `quality/public-surface` MODIFIED delta in this change
  (`specs/quality/public-surface/spec.md`): requirement `The installed
  surface is budgeted and shrink-only` unchanged; scenario `The reviewed
  ratio target is met` THEN text states ratio below 1.70, installed count at
  most 555 (at least 10 demotions), shrink-only ceilings lowered on decrease,
  and `header_ratio` has no dated target. Preserve all four scenario headings;
  no new requirements/scenarios. Verify `openspec validate
  public-installable-closeout --strict`.
- [x] 4.2 Replace the four remaining generic reasons in
  `cmake/public-surface.tsv` (`com/event_sequence_tracker.hpp`,
  `com/event_time_source.hpp`, `core/int128.hpp`, `core/json_field.hpp`)
  with the precise structural reasons from design D4; keep existing reasons
  and `2027-03-31` deadlines on the other rows. Do not add rows.
- [x] 4.3 Add `docs/adr/0082-public-installable-closeout.md` (Accepted,
  2026-12-22, Change `public-installable-closeout`) recording D1–D5, the two
  retirements, packaging contract tests/scenario bindings, accepted floors
  (11 public-surface rows, 10 definitions-support rows = 3 `both` + 7
  `com_only`, 11 namespace exceptions, 2 closure > 50), rejected alternatives
  (chasing zero definitions-support/closure/namespace exceptions, adding
  support rows or shims, weakening gates) and gates. Add its row to
  `docs/adr/README.md` under Public and install surface + ADR index. Note the
  active-change timing: if added before archive closeout, update
  `expected-facts.tsv` `before` `adrs` from 80 to 81 (after stays 81);
  otherwise add it in the closeout step after pre-archive static gates.
- [x] 4.4 Update `docs/agents/quality-gates.md`: Public surface section (11
  rows / 555 public headers, precise reasons, ADR 0082 link); JSON-free 241
  entries; Build budget current values (555, ceiling 1.391 measured 1.391 =
  555/399, JSON reach 1.8 % (10/555), direct carriers 8, closure > 50 2);
  Accepted residual floors adds explicit bullets for 11 public-surface rows,
  10 definitions-support rows, 11 namespace exceptions and keeps 2 closure
  > 50 with ADR 0082/README links. Update `docs/agents/architecture-rules.md`
  rule 7.4 556 → 555 and append a dated Refinement-log entry; keep old entries
  intact.
- [x] 4.5 Update active current-state docs for 555 public / 53 detail / 608
  total, ratio 1.391, JSON-free 241, public-surface rows 11, JSON reach
  10/555: `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md` (regenerate
  `docs/project-overview-rus.doc` with `scripts/regenerate-rus-docs.py`;
  report missing LibreOffice as a blocker without modifying the target) and
  generated facts regions in `README.md`/architecture docs after archive. Add
  a `CHANGELOG.md` Unreleased entry. Update `docs/agents/domain.md`/ADR index
  references only if needed.

## 5. Verification, full matrix and archive

- [x] 5.1 Run targeted/static checks sequentially: `openspec validate
  public-installable-closeout --strict`; `openspec validate --specs --strict`
  (198/0); `openspec validate --archived --strict`;
  `python3 cmake/check_public_surface.py --root .` and `--self-test`;
  `python3 cmake/check_json_free.py --root .`;
  `python3 cmake/check_build_budget.py --root .`;
  `python3 cmake/check_layering.py --root .`;
  `python3 cmake/check_link_graph.py --root .`;
  `python3 cmake/check_detail_privacy.py --root .`;
  `python3 cmake/check_definitions_support.py --root .`;
  `python3 cmake/check_header_closure.py --root .`;
  `python3 cmake/check_module_namespace.py --root .`;
  `python3 cmake/check_header_prints.py --root .`;
  `python3 tests/quality/install_surface_test.py`;
  `python3 tests/packaging/packaging_contract_test.py`;
  `tests/packaging/smoke_test.sh` in COM and COM-free configured trees;
  `python3 cmake/check_architecture_docs.py --root . --self-test` and
  `--root .`; `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/check_ratchet.py --root .`;
  `python3 cmake/gen_scenario_map.py --self-test`;
  `scripts/run-quality-gates.sh`.
- [x] 5.2 Because headers/CMake ownership changed, run targeted exec/hub/
  recorder/packaging/quality tests, then the canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64` and both coverage tiers with `-j 64`
  (never parallel). Verify `nexigen_configure_equivalence`,
  `nexigen_install_surface_test`, packaging smoke COM/COM-free, unchanged
  test names/counts and no production behavior diff.
- [x] 5.3 Archive closeout:
  - If ADR 0082 was not added earlier, add it now with its
    `docs/adr/README.md` index row and active-doc links after pre-archive
    static gates (otherwise rebase `expected-facts.tsv` `before` `adrs` to 81
    as in task 4.3).
  - Run `graphify update .`; archive the change (merging the MODIFIED
    `quality/public-surface` requirement).
  - Regenerate `quality/scenario-map.tsv` with
    `python3 cmake/gen_scenario_map.py --root .` and verify `--check`:
    **1 070 bound / 4 374 scenarios = 24.46 %** (floor 23.92 unchanged,
    residual 3 304, 64 ratchet gates unchanged).
  - Refresh generated facts regions with
    `python3 cmake/check_architecture_docs.py --root . --write` twice (second
    clean). Verify facts: modules 19, headers 608 (555 public + 53 detail),
    `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 532,
    scenarios 4 374, ADRs 81, archived changes 365. Regenerate
    `docs/project-overview-rus.doc`.
  - Run `--check-change-facts` on the new archive and every predecessor
    archive carrying `expected-facts.tsv`; append same-commit `amendment.md`
    lines for the changed actual facts (`headers_public: 555`,
    `headers_detail: 53`, `adrs: 81`, `archived_changes: 365`;
    requirements/scenarios unchanged) with exact `amendment.md` references
    where missing, and re-verify.
  - Confirm `docs/adr/README.md` lists all 81 ADRs and all links resolve;
    confirm generated facts regions and `.doc` reflect final values.
- [x] 5.4 Final checks after archive: `openspec validate --specs --strict`
  (198 passed / 0 failed), `openspec validate --archived --strict`,
  `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/gen_scenario_map.py --root . --check`,
  `scripts/run-quality-gates.sh`; verify `openspec list` empty and
  `git status` clean after commit (or report uncommitted if no commit was
  requested). Confirm no threshold/ratchet/coverage/definitions-support/
  namespace-exception changes appear in `git diff --name-status`.
