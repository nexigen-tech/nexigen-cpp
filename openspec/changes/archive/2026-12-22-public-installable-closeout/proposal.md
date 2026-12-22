# Proposal

## Why

The public and installable surface is mechanically gated (public-surface,
definitions-support, layering, link-graph, detail-privacy, install-surface and
packaging smoke are green), but the remaining 0.1 on this axis is a mix of
real accidental debt, uncovered packaging scenarios and vaguely documented
accepted floors:

- `cmake/public-surface.tsv` has **13 rows for 556 public headers**. Two rows
  are accidental rather than architectural:
  - `nexigen/exec/process/sys_helpers.hpp` is public only because `hub` used
    `nexigen::exec::monotonic_now_ns`; every other consumer is inside `exec`
    or its tests/benchmarks. The header comment still says it was promoted
    "public since install-public-surface". This is a real cross-module leak
    (`hub` pulls `exec`'s cold-path POSIX/JSON helpers) and a removable public
    header.
  - `nexigen/recorder/video_drain.hpp` is flagged only because it declares an
    internal `namespace detail { warn_video_drain(...) }` warning hook; the
    public `VideoDrain` class is otherwise API by construction.
- Six `public-surface.tsv` rows use the generic reason
  `documented public-surface exception` and all rows share `2027-03-31`; the
  accepted floors (13 public-surface rows, 10 definitions-support rows, 11
  namespace exceptions, 2 closure > 50 headers) are not collected in one
  decision record or in the Accepted residual floors section.
- Packaging spec scenarios are not mechanically verified by the packaging
  smoke test: tools installation/skip (`bin/nexigen-exec`, `bin/nexigen-hub`)
  and rejection of an incompatible `find_package(nexigen 0.2 CONFIG REQUIRED)`
  have no check. `tests/packaging/smoke_test.sh` also does not annotate the
  packaging scenarios it actually exercises.
- `quality/public-surface` still contains a stale scenario claiming a
  `1.4` ratio target with a `2027-03-31` date, contradicting
  `quality/header-cost` (the ratio is a reference ceiling with no dated target)
  and `quality/build-budget.tsv` (target `-`, date `-`).

Baseline after `docs-truth-and-adr-index` (2026-12-22, clean tree): 19 modules,
608 headers (556 public + 52 detail), 249 `src/` `.cpp`, 20 CLI tools, 198
capabilities, 1 532 requirements, 4 374 scenarios, 80 ADRs, 364 archived
changes; scenario map 1 060 / 4 374 = 24.23 % (floor 23.92); 64 ratchet gates;
`json-free-headers.txt` 242 entries; `public_headers` 556, `header_ratio`
ceiling 1.394 (measured 1.393 = 556/399).

## What Changes

- **Decouple `hub` from `exec`'s internal helpers and demote
  `sys_helpers.hpp`.** Replace `hub`'s use of
  `nexigen::exec::monotonic_now_ns()` with `chrono::Timestamp::now()` via a
  private hub helper; move `include/nexigen/exec/process/sys_helpers.hpp` to
  `include/nexigen/exec/detail/sys_helpers.hpp` (private `FILE_SET`/internal
  source of `nexigen_exec_manifest`), update exec/tests/benchmark includes and
  the hub test, remove the row from `cmake/public-surface.tsv`, remove the
  stale entry from `cmake/json-free-headers.txt`, and regenerate the COM and
  COM-free configure-baseline fixtures. Public headers 556 → **555**, detail
  52 → **53** (total 608 unchanged); `public_headers` 556 → 555 and
  `header_ratio` ceiling 1.394 → 1.391 (555/399); JSON-free list 242 → 241.
- **Remove the `recorder/video_drain.hpp` public-surface row without changing
  the public `VideoDrain` class.** Move the internal warning hook declaration
  out of the nested `namespace detail` (declare it in `nexigen::recorder` with
  an internal doc note, update the compiled definition and the test call); the
  header becomes public-namespace API by construction, so its row is deleted.
  `public-surface.tsv` shrinks 13 → **11 rows**.
- **Close packaging verification gaps.** Extend
  `tests/packaging/smoke_test.sh` to assert `bin/nexigen-exec` and
  `bin/nexigen-hub` are installed and executable when `NEXIGEN_BUILD_TOOLS=ON`
  (and absent when OFF), and add a negative `tests/packaging/version_check`
  fixture that requires `find_package(nexigen 0.2 CONFIG REQUIRED)` to fail
  with a version diagnostic. Add a compiler-free configure-only
  `tests/packaging/packaging_contract_test.py` (CTest `nexigen_packaging_tests`)
  that configures temporary trees with tools ON and OFF and proves generated
  install rules/targets include or omit both tools; update
  `quality/traceability.tsv` for the packaging row. Annotate the ten
  `packaging` spec scenarios at their real checks in the smoke script and the
  packaging contract test; regenerate `quality/scenario-map.tsv` to **1 070 /
  4 374 = 24.46 %** (floor 23.92 unchanged, residual 3 304, 64 ratchet gates
  unchanged).
- **Make accepted floors explicit and fix stale spec text.** Replace the four
  remaining generic `public-surface.tsv` reasons with precise structural
  reasons (no row removal for the hot-path/template/forward-declaration
  cases). Add `docs/adr/0082-public-installable-closeout.md` (Accepted,
  2026-12-22) recording the two retirements, the packaging contract tests and
  the accepted floors (11 public-surface rows, 10 definitions-support rows
  (3 `both`, 7 `com_only`), 11 namespace exceptions, 2 public headers closure
  > 50). Add the ADR index row, update `docs/agents/quality-gates.md` Public
  surface/Build budget/Accepted residual floors sections and
  `docs/agents/architecture-rules.md` rule 7.4 + Refinement log; update
  `quality/public-surface` scenario via one MODIFIED requirement delta (no new
  requirement/scenario; counts stay 1 532 / 4 374). Update current-state docs
  (555 public / 53 detail / 608 total, ratio 1.391, JSON-free 241, rows 11)
  and refresh generated facts/paired Russian `.doc`; add `CHANGELOG.md` entry.
- **No production behavior, API behavior, threshold or ratchet change:** no
  change to `include/` runtime logic beyond the internal header relocation and
  warning-hook namespace; no CMake target/type/rank/link/install-set
  semantics change; no definitions-support or namespace-exception rows
  removed; no closure budget/coverage/latency/ratchet change; no test removal.

## Capabilities

### Modified Capabilities

- **`quality/public-surface`** — MODIFIED `The installed surface is budgeted
  and shrink-only` to remove the stale dated 1.4 ratio target and align the
  scenario with the reference-ceiling semantics in `quality/header-cost` and
  `quality/build-budget.tsv`; no new requirement or scenario.

## Impact

- **Headers/CMake/tests:** move `exec/process/sys_helpers.hpp` →
  `exec/detail/sys_helpers.hpp`; update `src/hub/{http_server,http_sse_hub}.cpp`,
  `src/exec/**`, `tests/exec/**`, `tests/hub/http_sse_hub_test.cpp`,
  `benchmarks/latency/suite_tick_benchmark.cpp`, `src/exec/CMakeLists.txt`,
  configure-baseline fixtures; update `recorder/video_drain.hpp`,
  `src/recorder/video_drain_warning.cpp`, `tests/recorder/video_drain_test.cpp`;
  add `tests/packaging/version_check/CMakeLists.txt`,
  `tests/packaging/packaging_contract_test.py`, register CTest
  `nexigen_packaging_tests`, extend `tests/packaging/smoke_test.sh`.
- **Registries/budgets:** `cmake/public-surface.tsv` 13 → 11 (precise reasons),
  `cmake/json-free-headers.txt` 242 → 241, `quality/build-budget.tsv`
  `public_headers` 555 / `header_ratio` 1.391, `quality/traceability.tsv`,
  `quality/scenario-map.tsv` (+10 packaging bindings).
- **Specs/docs/records:** `quality/public-surface` MODIFIED delta;
  `docs/adr/0082-public-installable-closeout.md` + `docs/adr/README.md`;
  `docs/agents/{quality-gates,architecture-rules}.md`, active overview/brief/
  architecture/GLOSSARY current-state mentions where counts changed,
  `CHANGELOG.md`, generated facts regions, `docs/project-overview-rus.doc`.
- **Gates:** `openspec validate public-installable-closeout --strict`;
  `openspec validate --specs --strict` (198/0);
  `python3 cmake/check_public_surface.py --root .` (555 public, 11 listed);
  `python3 cmake/check_json_free.py --root .` (241);
  `python3 cmake/check_build_budget.py --root .`;
  `python3 cmake/check_layering.py --root .`;
  `python3 cmake/check_link_graph.py --root .`;
  `python3 cmake/check_detail_privacy.py --root .`;
  `python3 cmake/check_definitions_support.py --root .`;
  `python3 cmake/check_header_closure.py --root .`;
  `python3 tests/quality/install_surface_test.py`;
  `python3 tests/packaging/packaging_contract_test.py`;
  `tests/packaging/smoke_test.sh` in COM and COM-free builds;
  `python3 tests/quality/architecture_docs_gate_test.py`;
  `python3 cmake/check_architecture_docs.py --root .`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/gen_scenario_map.py --root . --check`;
  `scripts/run-quality-gates.sh`; targeted exec/hub/recorder/packaging tests;
  full sequential eight-cell `scripts/run-test-matrix.sh -j 64` and canonical
  coverage tiers (headers/CMake changed, so run them sequentially).
- **Expected facts after archive:** modules 19; headers 608 (555 public + 53
  detail); `source_cpp` 249; CLI tools 20; capabilities 198; requirements
  1 532 unchanged; scenarios 4 374 unchanged; ADRs **80 → 81**; archived
  changes **364 → 365**.
