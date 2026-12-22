# Design

## Context

Baseline on 2026-12-22 after `docs-truth-and-adr-index` archived (clean tree):

- Facts: 19 modules, 608 headers (556 public + 52 detail), 249 `src/` `.cpp`,
  20 CLI tools, 198 capabilities, 1 532 requirements, 4 374 scenarios, 80 ADRs,
  364 archived changes.
- Scenario map: 1 060 / 4 374 = 24.23 % bound (floor 23.92 unchanged,
  residual 3 314); 64 ratchet gates; all static gates green.
- Public/install surface state:
  - `cmake/public-surface.tsv`: 13 rows for 556 public headers; six rows use
    the generic reason `documented public-surface exception`; all deadlines
    are `2027-03-31`.
  - `cmake/definitions-support.tsv`: 10 rows (3 `both`, 7 `com_only`).
  - `cmake/module-namespace-exceptions.tsv`: 11 rows.
  - `header_closure_over_50`: 2/2 (`app/application_events.hpp` 70,
    `logging/iceoryx2_logger.hpp` 63).
  - `cmake/json-free-headers.txt`: 242 entries.
  - `quality/build-budget.tsv`: `public_headers` 556, `header_ratio` 1.394
    (measured 1.393 = 556/399), `json_reach_share` 1.8 % (10/556),
    `json_direct_carriers` 8, `header_closure_over_50` 2.
  - `tests/packaging/smoke_test.sh` checks archives, installed public/header
    sets, definitions support, no source under include, standalone header
    compilation and consumers, but not `bin/nexigen-exec`/`bin/nexigen-hub`
    install/skip nor incompatible-version rejection; it has no scenario
    annotations. `tests/quality/install_surface_test.py` is COM-only and skips
    COM-free (the smoke script covers COM-free package checks).
- Two accidental exceptions:
  - `include/nexigen/exec/process/sys_helpers.hpp` is a cold-path POSIX/JSON
    helper used by `src/exec/**`, exec tests/benchmarks and — only through
    `monotonic_now_ns()` — by `hub` (`src/hub/http_server.cpp`,
    `src/hub/http_sse_hub.cpp`, `tests/hub/http_sse_hub_test.cpp`). Its own
    comment records that it was promoted for `install-public-surface`.
  - `include/nexigen/recorder/video_drain.hpp` is a public-namespace header
    with `VideoDrain` API; it is listed only because it declares a nested
    `namespace detail { void warn_video_drain(const char*) noexcept; }` hook
    used by its inline `warn_once` and tested directly.
- `quality/public-surface` scenario `The reviewed ratio target is met` still
  says `1.4 target with its 2027-03-31 date stays as recorded`, while
  `quality/header-cost` requires no dated target for `header_ratio` and
  `quality/build-budget.tsv` has target/date `-`/`-`.

## Goals / Non-Goals

**Goals:**

- Remove the two accidental public-surface rows:
  - decouple `hub` from `exec` internals and move `sys_helpers.hpp` to
    `exec/detail/` (private, non-installed); public headers 556 → 555, detail
    52 → 53, total 608 unchanged; lower `public_headers` to 555 and
    `header_ratio` ceiling to 1.391; JSON-free list 242 → 241.
  - remove the `video_drain.hpp` row by moving the internal warning hook out of
    the nested `detail` namespace without changing the `VideoDrain` public
    class; public-surface rows 13 → 11.
- Verify all `packaging` spec scenarios mechanically: tools installed/skipped
  and incompatible version rejection in packaging tests; annotate the ten
  packaging scenarios at real checks and regenerate the scenario map
  (1 070 / 4 374 = 24.46 %, floor 23.92 unchanged, residual 3 304).
- Give the remaining 11 public-surface rows precise structural reasons and
  record accepted floors (11 public-surface, 10 definitions-support, 11
  namespace exceptions, 2 closure > 50) in ADR 0082 and the Accepted residual
  floors section.
- Fix the stale `quality/public-surface` scenario through one MODIFIED
  requirement delta; counts stay 1 532 requirements / 4 374 scenarios.
- Keep every gate/floor/ratchet threshold unchanged; no production behavior
  change, no definitions-support or namespace-exception removal, no
  closure-budget change.

**Non-Goals:**

- No attempt to eliminate the 10 definitions-support headers, 11 namespace
  exceptions or 2 closure > 50 headers; those are accepted architectural
  floors (template definitions support, forward declarations that keep closure
  low, and template/class bodies). Do not add definitions-support rows or
  raise closure budgets.
- No new public header, type, runtime behavior, OBS scenario, Doxygen/Mermaid
  change, CMake target type/rank/link change or test removal.
- No weakening/removal of any gate; no shim for the demoted
  `sys_helpers.hpp` (it was a documented public-surface exception, not
  supported API; update all in-repo includers and document the demotion in
  ADR 0082).
- No change to `quality/ratchet.tsv`, coverage exclusions, latency budget or
  header-cost sample.

## Decisions

### D1. Decouple `hub` and demote `sys_helpers.hpp` to `exec/detail/`

- Add a private monotonic helper in `src/hub` using
  `nexigen::chrono::Timestamp::now()` (for example a small inline helper in an
  existing private hub header or local function in the two translation units):
  ```
  [[nodiscard]] inline std::uint64_t monotonic_now_ns() noexcept {
      const auto now = nexigen::chrono::Timestamp::now();
      return now ? now->nanoseconds() : 0U;
  }
  ```
  Use it in `src/hub/http_server.cpp` and `src/hub/http_sse_hub.cpp`; remove
  the `nexigen/exec/process/sys_helpers.hpp` include and
  `using nexigen::exec::monotonic_now_ns`. Update
  `tests/hub/http_sse_hub_test.cpp` to use `chrono::Timestamp::now()` (or the
  same small test helper) rather than the exec header; ensure `nexigen_hub`
  links `nexigen_chrono` (it already reaches it through `nexigen_exec`; add a
  direct public link only if the link-graph gate requires it).
- Move `include/nexigen/exec/process/sys_helpers.hpp` to
  `include/nexigen/exec/detail/sys_helpers.hpp`:
  - update every in-repo include (`src/exec/**`, `src/hub` no longer,
    `tests/exec/{sys_helpers_test,instance_stop_test}.cpp`,
    `benchmarks/latency/suite_tick_benchmark.cpp`);
  - in `src/exec/CMakeLists.txt`, remove the header from
    `nexigen_exec_manifest`'s public `FILE_SET HEADERS` and add it to the
    target's `PRIVATE` file set (same ownership, not installed);
  - remove `exec/process/sys_helpers.hpp` from `cmake/json-free-headers.txt`
    (detail headers are not in that public list; 242 → 241 entries);
  - remove the row from `cmake/public-surface.tsv`;
  - regenerate `tests/quality/fixtures/configure-baseline-{com,nocom}.tsv`
    through the canonical `NEXIGEN_CONFIGURE_BASELINE=...` mechanism, not by
    hand-editing.
- Lower `quality/build-budget.tsv`:
  - `public_headers` 556 → **555**;
  - `header_ratio` ceiling 1.394 → **1.391** (555/399 = 1.39098, rounded up
    at 3 decimals like the previous row); keep `target`/`target_date` `-`/`-`;
  - `json_reach_share` remains 1.8 % (10/555 rounds to 1.8, target 1.8);
    `json_direct_carriers` 8 and `header_closure_over_50` 2 unchanged.
- Update `docs/agents/quality-gates.md` current values: public headers 555
  (detail 53, total 608), `header_ratio` ceiling 1.391/measured 1.391,
  JSON reach `1.8 % (10/555)`, JSON-free 241 entries, public-surface registry
  11 rows. Update active overview/brief/architecture current-state mentions of
  556/242/13 rows and regenerate generated facts regions after archive.

### D2. Remove the `recorder/video_drain.hpp` public-surface row

- Keep the `VideoDrain` class API and behavior unchanged. Remove the nested
  `namespace detail { ... }` block from `include/nexigen/recorder/video_drain.hpp`;
  declare `[[maybe_unused]] void warn_video_drain(const char* text) noexcept;`
  (documented `@internal`, cold-path warning sink) in `namespace
  nexigen::recorder`, update `warn_once` to call `warn_video_drain(text)`,
  update the compiled definition in `src/recorder/video_drain_warning.cpp` to
  the same namespace and update the direct test call in
  `tests/recorder/video_drain_test.cpp`.
- `check_public_surface.py` then classifies `video_drain.hpp` as public
  namespace API by construction; delete its row from
  `cmake/public-surface.tsv` (13 → 12 after D1, then 12 → 11). No header count
  or build-budget change from this step.
- Do not add a shim; the header path stays the same and only an internal
  warning-hook namespace changes. The symbol is not advertised public API; ADR
  0082 records the rationale.

### D3. Packaging contract verification and scenario annotations

- Extend `tests/packaging/smoke_test.sh`:
  - read `NEXIGEN_BUILD_TOOLS:BOOL` from `$BUILD_DIR/CMakeCache.txt`; when ON
    assert `$PREFIX/bin/nexigen-exec` and `$PREFIX/bin/nexigen-hub` exist and
    are executable; when OFF assert both are absent;
  - add `tests/packaging/version_check/CMakeLists.txt` containing
    `find_package(nexigen 0.2 CONFIG REQUIRED)` and run it against the
    installed prefix; assert configuration exits non-zero with a diagnostic
    naming `nexigen`/requested version `0.2`; keep the existing successful
    `find_package(nexigen 0.1 CONFIG REQUIRED)` via consumer/public_headers;
  - annotate each packaging scenario at the assertion that actually verifies
    it (exact headings from `openspec/specs/packaging/spec.md`):
    `Headers are installed`, `Detail headers are not installed`,
    `No source file is installed under include`, `Every installed header
    compiles on its own`, `Archives are installed`, `External discovery
    succeeds`, `Incompatible version is rejected`, `Consumer links without
    manual dependency setup`, `Tools are installed` (9 annotations in the
    smoke script).
- Add `tests/packaging/packaging_contract_test.py` (stdlib, configure-only):
  - arguments `--source-dir`, `--build-dir`, `--cmake`; reuse
    `$BUILD_DIR/_deps/nlohmann_json-src` as
    `-DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=...` when present (same pattern
    as `tests/quality/latency_isolation_test.py`); configure temporary trees
    with `-DNEXIGEN_BUILD_TESTS=OFF -DNEXIGEN_BUILD_EXAMPLES=OFF
    -DNEXIGEN_ENABLE_COM=OFF` and tools ON/OFF;
  - assert tools ON generates `tools/cmake_install.cmake` with install rules
    for `nexigen-exec` and `nexigen-hub` and target help lists both; tools OFF
    omits the tools install file/targets; no compiler/build of libraries;
  - annotate `Tools are skipped when disabled` (one annotation; do not
    duplicate `Tools are installed` which is annotated in the smoke script).
  - register CTest `nexigen_packaging_tests` in `tests/CMakeLists.txt` inside
    `if(NEXIGEN_COMPLEXITY_PYTHON)` with the Python-absent exit-77 `Skipped`
    fallback; add `nexigen_packaging_tests` to the `packaging` row in
    `quality/traceability.tsv`.
- Regenerate `quality/scenario-map.tsv` after archive: 1 060 → 1 070 bound
  rows; 1 070 / 4 374 = 24.46 % (floor 23.92 unchanged, residual 3 304;
  module floors and 64 ratchet gates unchanged). Annotations must be truthful
  to the assertions in the same files; do not annotate scenarios not checked.

### D4. Accepted floors, precise reasons and spec correction

- Rewrite the four remaining generic `public-surface.tsv` reasons (after D1
  and D2 remove `sys_helpers.hpp` and `video_drain.hpp`) with concrete
  structural reasons:
  - `com/event_sequence_tracker.hpp` — detail-namespace sequence tracker
    included by the public event-consumer template; moving it to `detail/`
    would make a public header include its own module detail;
  - `com/event_time_source.hpp` — detail-namespace host clock/epoch helpers
    included by public event producer/consumer-set headers; keeping the
    declarations public-path avoids a public-header detail include;
  - `core/int128.hpp` — portable 128-bit arithmetic helpers used inline by
    `chrono/domain_map.hpp` and time-base math; a `core/detail/` move would
    make public chrono headers include foreign-module detail;
  - `core/json_field.hpp` — shared field-extraction vocabulary used by
    `logging/detail/config_json.hpp` and cold-path units; moving it to
    `core/detail/` would violate cross-module detail privacy.
  Keep the existing specific reasons for the other seven rows; all deadlines
  remain `2027-03-31`. No rows are removed beyond D1/D2.
- Add `docs/adr/0082-public-installable-closeout.md` (Accepted, 2026-12-22,
  Change `public-installable-closeout`): records D1–D4, the two row
  retirements, packaging contract tests/scenario bindings, accepted floors
  (11 public-surface rows, 10 definitions-support rows (3 `both`, 7
  `com_only`), 11 namespace exceptions, 2 public headers closure > 50),
  rejected alternatives (chasing definitions-support/closure/namespace zero,
  adding support rows or shims, weakening gates) and verification. Add its
  row to `docs/adr/README.md` under Public and install surface + ADR index.
- Update `docs/agents/quality-gates.md`:
  - Public surface section: 11 rows for 555 public headers, precise reasons,
    link ADR 0082; JSON-free 241 entries; Build budget values 555/1.391/
    1.8 % (10/555)/8/2; Accepted residual floors adds explicit bullets for
    the 11 public-surface rows, 10 definitions-support rows, 11 namespace
    exceptions, and keeps 2 closure > 50 with ADR 0082/README links.
  - Update `quality/public-surface` MODIFIED delta in this change:
    `The installed surface is budgeted and shrink-only` scenario
    `The reviewed ratio target is met` THEN text becomes: ratio below 1.70,
    installed count at most 555 (at least 10 demotions), shrink-only ceilings
    lowered on decrease, and `header_ratio` carries no dated target. Keep
    requirement body and all four scenario headings unchanged; counts stay
    1 532/4 374.
- Update `docs/agents/architecture-rules.md` rule 7.4 556 → 555 and append a
  dated Refinement-log entry; keep old entries unchanged. Update active
  current-state docs (`docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md`, `README.md`
  generated facts) for 555/53/608, ratio 1.391, JSON-free 241, rows 11,
  JSON reach 10/555; regenerate `docs/project-overview-rus.doc` manually via
  `scripts/regenerate-rus-docs.py` if the Russian source changes; add
  `CHANGELOG.md` entry.
- Closeout ordering: `expected-facts.tsv` is `before` 80 ADRs / 364 archived
  changes, `after` 81 / 365. Add ADR 0082 and its README row/active-doc links
  in the archive close-out step after pre-archive static gates; if ADR 0082
  is added earlier, immediately update `expected-facts.tsv` `before` `adrs`
  from 80 to 81 (after stays 81) and rerun the active-change check.

### D5. Verification

- Run targeted checks sequentially: `openspec validate
  public-installable-closeout --strict`; `openspec validate --specs --strict`
  (198 passed / 0 failed); `openspec validate --archived --strict`;
  `python3 cmake/check_public_surface.py --root .` (555 public, 11 listed) and
  `--self-test`; `python3 cmake/check_json_free.py --root .` (241);
  `python3 cmake/check_build_budget.py --root .`;
  `python3 cmake/check_layering.py --root .`;
  `python3 cmake/check_link_graph.py --root .`;
  `python3 cmake/check_detail_privacy.py --root .`;
  `python3 cmake/check_definitions_support.py --root .`;
  `python3 cmake/check_header_closure.py --root .`;
  `python3 tests/quality/install_surface_test.py`;
  `python3 tests/packaging/packaging_contract_test.py`;
  `tests/packaging/smoke_test.sh` in both COM and COM-free configured trees;
  `python3 cmake/check_architecture_docs.py --root . --self-test` and
  `--root .`; `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/check_ratchet.py --root .`;
  `python3 cmake/gen_scenario_map.py --self-test` and `--root . --check`;
  `scripts/run-quality-gates.sh`.
- Because headers and CMake ownership change, run the targeted exec/hub/
  recorder/quality/packaging tests, then the canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64` and both coverage tiers with `-j 64`
  (never parallel; follow AGENTS.md). Verify `nexigen_configure_equivalence`,
  `nexigen_install_surface_test`, packaging smoke in COM and COM-free, and
  unchanged test names/counts.
- Archive closeout: `graphify update .`; archive the change (merging the
  `quality/public-surface` MODIFIED requirement); regenerate
  `quality/scenario-map.tsv` (1 070 / 4 374 = 24.46 %); refresh generated
  facts regions twice with `check_architecture_docs.py --root . --write`;
  verify facts (19 modules, 608 headers = 555 public + 53 detail,
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 532,
  scenarios 4 374, ADRs 81, archived changes 365); regenerate
  `docs/project-overview-rus.doc`; append same-commit amendments to
  predecessor archives with `expected-facts.tsv` for the changed actual facts
  (`headers_public: 555`, `headers_detail: 53`, `adrs: 81`,
  `archived_changes: 365`; requirements/scenarios unchanged) with exact
  `amendment.md` references where missing; verify with `--check-change-facts`.
  Confirm `docs/adr/README.md` lists all 81 ADRs and `openspec list` is empty.

## Risks / Trade-offs

- **Moving `sys_helpers.hpp` into `exec/detail/`**: `hub` must not include
  another module's detail; D1 replaces its only use with `chrono`. Tests and
  benchmarks may include detail headers; check `check_layering.py`,
  `check_detail_privacy.py` and `check_link_graph.py` after the move. The
  public header is intentionally demoted without a shim; update all in-repo
  includers and document the demotion in ADR 0082.
- **VideoDrain warning hook namespace**: moving `warn_video_drain` out of
  nested `detail` changes an internal symbol namespace; no public class/API
  behavior changes. Keep `check_header_prints.py` green (no printing in
  headers) and update the direct test call.
- **Configure-baseline fixtures**: moving a header from public to private
  changes target `SOURCES`/file sets; regenerate both fixtures through CMake,
  never hand-edit; run `nexigen_configure_equivalence` in both modes.
- **Packaging tools test**: configure-only tests must not require network or
  a compiler; reuse the nlohmann source from the configured build tree like
  `latency_isolation_test.py`, and skip cleanly when Python is unavailable in
  CTest. Do not make the smoke script depend on tools being built in COM-free
  trees with tools off; branch on `NEXIGEN_BUILD_TOOLS` from the cache.
- **Scenario annotations**: only annotate scenarios actually asserted in the
  file; avoid duplicate annotations for the same `(capability, scenario)`;
  regenerate the map after archive and keep the global floor unchanged.
- **ADR timing**: adding ADR 0082 changes computed `adrs` immediately; follow
  the closeout ordering (or rebase `expected-facts.tsv` `before` to 81).

## No production concurrency/atomic component

No production concurrency, atomic layout, thread sharding, telemetry or OBS
change. The only executable changes are the header relocation, the hub
`chrono::Timestamp` clock call, the warning-hook namespace move, packaging
tests and docs/specs; no C++ runtime behavior changes.
