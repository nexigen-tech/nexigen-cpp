# ADR 0057: Canonical viewer-enabled COM coverage tier and coverage tiers

- **Status:** Accepted
- **Date:** 2026-12-19
- **Change:** `coverage-viewer-tiers`

## Context

After `viewer-ui-convergence` (ADR 0056) the canonical coverage tiers still did
not exercise the three realtime viewer buckets. `scripts/validate.sh --tier
coverage-com` and the CI `coverage-com` job configured COM, MCAP and coverage
but left `NEXIGEN_BUILD_CANVIEW`, `NEXIGEN_BUILD_LOGVIEW` and
`NEXIGEN_BUILD_VIDEOVIEW` at their default `OFF`, so `canview`, `logview` and
`videoview` never entered the coverage denominator. Only an ad hoc
viewer-enabled tree (`build-coverage-viewers`) scored them, and its aggregate
line coverage was 93.4 %, below the stock `coverage.total com` 95.0 % floor.
At the same time the dated targets for `coverage.module logview`,
`coverage.module videoview`, `coverage.module tools` and
`coverage.module.com tools` remained open.

Baseline facts on clean `HEAD` `8fad7fe` (2026-12-19): 19 modules, 32 targets,
68 edges, 620 headers (567 public + 53 detail), 249 `src/` `.cpp`, 196
capabilities, 1 510 requirements, 4 304 scenarios, 55 ADRs, 323 archived
changes, 20 CLI tools. Build budget: `public_headers` 567, `header_ratio`
measured 1.421 (567 / 399) with ceiling 1.422, `json_reach_share` 7.9 %,
`json_direct_carriers` 16, `header_closure_over_50` 3.

Baseline coverage (gcov via `cmake/coverage_report.py`, exclusions from
`cmake/coverage-exclusions.tsv`):

| Tree | `logview` | `videoview` | `tools` | Total |
|---|---:|---:|---:|---:|
| non-COM `build-coverage` | — | — | 2 505 / 2 789 = 89.8 % (branch 1 423 / 2 090 = 68.1 %) | 27 711 / 28 953 = 95.7 % |
| stock COM `build-coverage-com` | — | — | 5 814 / 6 400 = 90.8 % | 39 827 / 41 863 = 95.1 % |
| viewer-enabled COM `build-coverage-viewers` | 4 070 / 4 733 = 86.0 % | 1 869 / 2 167 = 86.2 % | 6 077 / 6 670 = 91.1 % | 52 018 / 55 701 = 93.4 % |

`canview` was 5 985 / 6 665 = 89.8 % in the viewer-enabled tree; `tools-hw`
(39 / 101 = 38.6 %) and `hw` (139 / 189 = 73.5 % non-COM, 599 / 724 = 82.7 %
COM) are separate deferred debts.

## Decision

### Canonical COM coverage tier includes the three headless viewers

`scripts/validate.sh --tier coverage-com` and the CI `coverage-com` job
configure coverage, COM, MCAP, fault injection and all three viewer builds
with `NEXIGEN_CANVIEW_GUI=OFF`, `NEXIGEN_LOGVIEW_GUI=OFF` and
`NEXIGEN_VIDEOVIEW_GUI=OFF`. The fast `--tier viewers` tier and CI `viewers`
job stay the cheap headless contract run. GUI window code remains declared in
`cmake/coverage-exclusions.tsv` with the window requirement as its reason.

### Aggregate scope selection and validation

`cmake/Coverage.cmake` selects the `coverage.total` scope from the configured
build:

- `com-viewers` when COM and all three viewers are enabled;
- `com` when COM is enabled and no viewer is enabled;
- `-` for non-COM coverage, with or without viewers.

A coverage configuration with one or two viewers enabled fails configure and
names `NEXIGEN_BUILD_CANVIEW`, `NEXIGEN_BUILD_LOGVIEW` and
`NEXIGEN_BUILD_VIDEOVIEW`. If the selected scope has no matching
`coverage.total` row in `quality/ratchet.tsv`, configure fails with a named
error instead of leaving `NEXIGEN_COVERAGE_FAIL_UNDER` at 0. Existing
`coverage.module` and `coverage.module.com` floors and the viewer module
bucket floors are preserved.

### Ratchet rows

`quality/ratchet.tsv` adds row `coverage.total com-viewers 94.7 95.0
2027-03-31 0057-viewer-coverage-tiers.md` (set from the measured
viewer-enabled total) and keeps the stock `coverage.total -` and
`coverage.total com` rows unchanged. Once measured met, the `coverage.module
logview`, `coverage.module videoview`, `coverage.module tools` and
`coverage.module.com tools` rows are raised to `88.0`/`94.0` with `-` target
date, referencing this ADR (this ADR sanctions the target-date removals).
All other rows stay unchanged.

## Coverage debt closure

The final measurements raised every targeted row to its declared target; no
floor was lowered and no exclusion was added.

| Bucket | Baseline | Final | Target |
|---|---:|---:|---:|
| `coverage.module logview` | 4 070 / 4 733 = 86.0 % | 4 744 / 5 089 = 93.2 % (branch 1 887 / 2 549 = 74.0 %) | 88.0 % |
| `coverage.module videoview` | 1 869 / 2 167 = 86.2 % | 2 266 / 2 393 = 94.7 % (branch 1 152 / 1 715 = 67.2 %) | 88.0 % |
| `coverage.module tools` (non-COM) | 2 505 / 2 789 = 89.8 % | 2 744 / 2 840 = 96.6 % (branch 1 611 / 2 158 = 74.7 %) | 94.0 % |
| `coverage.module.com tools` | 5 814 / 6 400 = 90.8 % | 6 445 / 6 852 = 94.1 % (branch 3 635 / 4 842 = 75.1 %) | 94.0 % |
| `coverage.total com-viewers` | 52 018 / 55 701 = 93.4 % | 53 481 / 56 466 = 94.7 % | 95.0 % |

Final branch coverage (line/branch report): non-COM total 15 811 / 18 665 =
84.7 % (`tools` 1 611 / 2 158 = 74.7 %); COM `com-viewers` total 27 145 /
33 702 = 80.5 % (`logview` 74.0 %, `videoview` 67.2 %, `canview` 70.4 %,
`tools` 75.1 %). The `coverage.total com-viewers` floor is 94.7 with the
95.0 target dated 2027-03-31; the display tolerance admits the 94.713 %
fraction.

Test and tooling map (existing test targets and scripts only):

- **Tier/tooling:** `cmake/Coverage.cmake` (scope selection, partial-viewer
  rejection, missing-row failure), `scripts/validate.sh` and
  `.github/workflows/ci.yml` (`coverage-com` viewer/GUI-off flags),
  `tests/quality/validate_script_test.py` (`coverage-com` contract plus real
  CMake configure probes for `com-viewers`, stock `com`/`-`, partial-viewer
  rejection and missing-row failure); `cmake/coverage_report.py --self-test`
  asserts the failing aggregate and module-floor diagnostics name the gate.
- **Logview:** `logview_model_test.cpp` (CLI parser, model/views/filter/find,
  gaps, import/export, small model/tooling paths), `logview_transport_test.cpp`
  and `ui_scale_cli_test.sh` (headless/transport/CLI paths).
- **Videoview:** `model_test.cpp` (config/load/save/validate, controller,
  telemetry, live discovery, offline sources, frame handoff), `cli_test.cpp`
  and `cli_contract_test.sh` (CLI/contract branches).
- **Tools:** `tests/tools/{can_tool_options_test.cpp,can_client_test.cpp,
  can_tool_cli_test.sh,recd_cli_test.sh,recd_producer.cpp,recd_schema_producer.cpp}`,
  `tools/nexigen-export/{export_cli_test.cpp,mcap_output_test.cpp,
  cli_errors_test.sh}` (MCAP-only test code compile-gated by
  `NEXIGEN_HAS_MCAP` in `tools/CMakeLists.txt`), `tests/exec/cli_test.sh`,
  `tests/hw/can/can_virtual_e2e.sh`, `tests/logging/log_daemon_test.cpp`,
  `tests/hub/hub_cli_test.sh` and the existing
  `tools/nexigen-{chronod,em,logd,phmd,sm,traced}/...` CLI/helper scripts.
  `tools/CMakeLists.txt` gates MCAP-only export test code on
  `NEXIGEN_HAS_MCAP` and gives the exception-enabled MCAP adapter its
  build-mode RTTI flag (`-frtti` COM / `-fno-rtti` non-COM) so the RTTI gate
  also holds in MCAP-enabled trees; runtime behavior and coverage line sets are
  unchanged. The GUI-aware shell contract cases keep headless-only assertions
  out of GUI-enabled trees (detected via OpenGL linkage) without changing
  headless assertions.
- **Static/format fixes:** split the logd rotation/level tests and the export
  time-base fixture helper so every touched test function stays within CCN 15;
  no production source was changed.

Representative deferred debts were left outside this change: `tools-hw`
(38.6 %), `hw` (73.5 %/82.7 %), `canview` (89.8 % vs floor 89.2 %), the `com`
branch row (81.2 % vs 85.0) and other dated rows.

## Consequences

- No production source, public header, module graph, configure fixture or
  build budget row changes; only tests, shell scripts, coverage tooling and
  documentation change.
- The canonical coverage tiers and CI jobs now measure every configured
  viewer bucket under an honest aggregate scope.
- Deferred debts remain separate: `tools-hw` (38.6 %), `hw` (73.5 % / 82.7 %),
  `canview` (89.8 % vs floor 89.2 %), `com` branch (81.2 % vs target 85.0 %)
  and other dated rows.

## Recorded evidence

Commands run sequentially on 2026-12-19 with `-j 64` on the final working tree
(32 cores / 64 threads, 122 GiB RAM; GCC 15.2, Ninja, ccache; offline
`NEXIGEN_ICEORYX2_SOURCE_DIR` pointing at the existing checkout):

- `scripts/validate.sh --tier coverage --j 64`: 50/50 tests passed; total
  27 970 / 29 003 = 96.4 % (branch 15 815 / 18 664 = 84.7 %); `tools`
  2 744 / 2 840 = 96.6 % (branch 1 611 / 2 158 = 74.7 %, floor 94.0);
  ctest 420.61 s / coverage step 440 s.
- `scripts/validate.sh --tier coverage-com --j 64`: 154/154 tests
  passed; total 53 481 / 56 466 = 94.7 % (`com-viewers` floor 94.7,
  ctest 578.76 s / coverage step 641 s); `logview` 4 744 / 5 089 = 93.2 %
  (branch 1 887 / 2 549 = 74.0 %), `videoview` 2 266 / 2 393 = 94.7 %
  (branch 1 152 / 1 715 = 67.2 %), `canview` 5 986 / 6 665 = 89.8 %
  (branch 2 251 / 3 193 = 70.5 %), `tools` 6 445 / 6 852 = 94.1 %
  (branch 3 635 / 4 842 = 75.1 %). Both canonical tiers were re-run on
  the archived tree and returned `VALIDATION GREEN` (non-COM ctest 420.61 s /
  coverage step 440 s; COM ctest 578.76 s / coverage step 641 s).
- `scripts/validate.sh --tier viewers --j 64`: 24/24 headless viewer tests
  passed (ctest 1.36 s, build 6 s).
- Fresh configure probes: all-three-viewer COM selects `com-viewers`,
  COM without viewers selects `com`, non-COM selects `-`; a partial viewer
  configuration fails naming `NEXIGEN_BUILD_CANVIEW`,
  `NEXIGEN_BUILD_LOGVIEW` and `NEXIGEN_BUILD_VIDEOVIEW`; removing the selected
  aggregate row fails configure naming the scope.
- Targeted GUI viewer regression on a COM Debug GUI-on build:
  47/47 viewer/viewer-common tests passed including 22 Xvfb UI scripts
  (ctest 7.30 s); output contracts unchanged.
- Static gates: `scripts/run-quality-gates.sh`, `check_ratchet.py --root .`
  (54 gates), `check_complexity.py --threshold 15`, `check_traceability.py`,
  `check_architecture_docs.py`, `check_build_budget.py`,
  `check_viewer_duplication.py`, `check_layering.py`, `check_link_graph.py`
  (32 targets / 19 modules / 68 edges), `clang-format --dry-run --Werror`,
  `nexigen_configure_equivalence` in COM and COM-free trees.
- Full sequential eight-cell matrix `scripts/run-test-matrix.sh -j 64`
  (32 cores / 64 threads, 122 GiB RAM, GCC 15.2, Ninja/ccache, offline
  `NEXIGEN_ICEORYX2_SOURCE_DIR`; canonical cells keep optional viewers off):

| Cell | Tests (total/pass/fail/skip) | configure / build / ctest / wall | Named skips |
|---|---:|---:|---|
| debug-nocom | 126 / 124 / 0 / 2 | 0.2 / 3.0 / 99.7 / 103 s | `can_vcan_smoke`, `nexigen_install_surface_test` |
| debug-com | 233 / 232 / 0 / 1 | 0.3 / 5.7 / 413.0 / 419 s | `can_vcan_smoke` |
| release-nocom | 126 / 124 / 0 / 2 | 0.3 / 3.2 / 95.0 / 98 s | `can_vcan_smoke`, `nexigen_install_surface_test` |
| release-com | 233 / 232 / 0 / 1 | 0.4 / 4.9 / 278.1 / 283 s | `can_vcan_smoke` |
| tsan-nocom | 126 / 124 / 0 / 2 | 0.3 / 4.4 / 240.4 / 245 s | `can_vcan_smoke`, `nexigen_install_surface_test` |
| tsan-com | 233 / 232 / 0 / 1 | 0.4 / 6.6 / 423.1 / 430 s | `can_vcan_smoke` |
| asan-nocom | 126 / 124 / 0 / 2 | 0.2 / 5.1 / 109.5 / 115 s | `can_vcan_smoke`, `nexigen_install_surface_test` |
| asan-com | 233 / 232 / 0 / 1 | 0.3 / 10.2 / 300.3 / 311 s | `can_vcan_smoke` |

  All eight cells PASS with zero failures; the named skips are expected.
- Post-archive facts: capabilities 196 unchanged; requirements 1 510 → 1 511;
  scenarios 4 304 → 4 307; ADRs 55 → 56; archived changes 323 → 324; headers
  620 (567 public + 53 detail), `source_cpp` 249, modules 19, CLI tools 20,
  targets 32 and edges 68 unchanged; build budget unchanged (`public_headers`
  567, `header_ratio` measured 1.421 / ceiling 1.422, `json_reach_share` 7.9 %,
  `json_direct_carriers` 16, `header_closure_over_50` 3).
