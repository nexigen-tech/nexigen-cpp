# Proposal

## Why

After `viewer-ui-convergence` (ADR 0056) the remaining coverage debt is concentrated in the
tools and viewer buckets, and the canonical coverage tiers still do not exercise the viewer
buckets at all:

| Tree | `canview` | `logview` | `videoview` | `tools` | Total |
|---|---:|---:|---:|---:|---:|
| stock `coverage` (COM-free, `validate.sh --tier coverage`) | — | — | — | 2 505 / 2 789 = **89.8 %** | 27 711 / 28 953 = 95.7 % |
| stock `coverage-com` (COM, `validate.sh --tier coverage-com`, CI `coverage-com`) | — | — | — | 5 814 / 6 400 = **90.8 %** (`.com` floor 90.8) | 39 827 / 41 863 = 95.1 % |
| viewer-enabled COM auxiliary tree (manual, `build-coverage-viewers`) | 5 985 / 6 665 = 89.8 % | 4 070 / 4 733 = **86.0 %** | 1 869 / 2 167 = **86.2 %** | 6 077 / 6 670 = **91.1 %** | **52 018 / 55 701 = 93.4 %** |

The stock `coverage-com` tier (local and CI) configures no viewer options, so its `coverage`
target never compiles or scores `canview`, `logview` or `videoview`. The only tree that does
is an ad hoc auxiliary configuration whose aggregate is **93.4 %**, below the stock
`coverage.total com = 95.0` floor; ADR 0056 recorded that as an unresolved integration gap.
`docs/agents/quality-gates.md` and the `quality/coverage` specification already describe the
viewer buckets as scored by the coverage run, but the canonical tier does not do that.

At the same time the dated coverage targets remain open for exactly the buckets in this
change's name:

- `coverage.module logview`: floor **85.5 %**, target **88.0 %** by 2027-03-31;
- `coverage.module videoview`: floor **85.3 %**, target **88.0 %** by 2027-03-31;
- `coverage.module tools`: non-COM floor **89.8 %**, COM floor **90.8 %**, target **94.0 %**
  by 2027-03-31 (`coverage.module.com tools`);
- `canview` floor 89.2 % / target 89.2 % (already met, measured 89.8 %; unchanged here);
- `tools-hw` (38.6 %) and `hw` (73.5 %/82.7 %) are separate, larger debts explicitly outside
  this change.

Baseline on 2026-12-19 (clean tree at `8fad7fe`): 19 modules, 32 targets, 68 edges, 620
headers (567 public + 53 detail), 249 `src/` `.cpp`, 196 capabilities, 1 510 requirements,
4 304 scenarios, 55 ADRs, 323 archived changes, 20 CLI tools; `quality/build-budget.tsv`
`header_ratio` measured 1.421 (567 / 399) with ceiling 1.422.

Measured uncovered lines in the viewer-enabled COM tree (gcov, exclusions from
`cmake/coverage-exclusions.tsv`):

- `logview`: 663 missing lines; largest: `model/log_view_model.cpp` 132, `model/log_view.cpp`
  78, `headless.cpp` 65, `tests/logview_model_test.cpp` 47, `cli.cpp` 38,
  `backend/capture_thread.cpp` 34, `main.cpp` 33, `model/filter.cpp` 30,
  `model/importer.cpp` 29, `model/export_writer.cpp` 29, `model/record_ring.cpp` 27,
  `model/logview_config.cpp` 18, `model/app_registry.cpp` 12, `model/minimap.cpp` 14,
  plus small model files with 100 % misses.
- `videoview`: 298 missing lines; largest: `backend/viewer_controller.cpp` 74,
  `main.cpp` 49, `model/videoview_config.cpp` 45, `model/viewer_telemetry.cpp` 26,
  `backend/live_discovery.cpp` 17, `tests/model_test.cpp` 13, `backend/capture_thread.cpp`
  13, `model/offline_frame_source.cpp` 12, `model/frame_handoff.cpp` 10,
  `backend/replay_thread.cpp` 7.
- `tools`: 593 missing lines in the viewer-enabled COM tree and 586 in COM stock; largest:
  `nexigen-export/main.cpp` 68, `nexigen-export/export_cli_test.cpp` 60,
  `nexigen-logd/main.cpp` 54, `nexigen-phmd/main.cpp` 52, `nexigen-recd/main.cpp` 51,
  `nexigen-sm/main.cpp` 45, `can-support/src/can_tool_options.cpp` 43 (113 in non-COM),
  `nexigen-traced/trace_daemon_session.hpp` 29, `can-support/include/.../can_client.hpp`
  25, `nexigen-canvbus/main.cpp` 19, `nexigen-em/smoke_test.cpp` 19, `nexigen-canrx/main.cpp`
  16, `nexigen-cantx/main.cpp` 16, `nexigen-export/mcap_output.cpp` 15, and remaining
  daemon/main entry points.

This change closes that gap in two coupled pieces: the canonical COM coverage tier grows a
viewer-enabled configuration with an honest, separately scoped aggregate floor, and targeted
tests raise `logview`, `videoview` and `tools` to their declared targets.

## What Changes

- **Canonical COM coverage tier includes the three viewers.**
  - `scripts/validate.sh --tier coverage-com` and the CI `coverage-com` job configure
    `NEXIGEN_ENABLE_COVERAGE=ON`, `NEXIGEN_ENABLE_COM=ON`, all three
    `NEXIGEN_BUILD_{CANVIEW,LOGVIEW,VIDEOVIEW}=ON` and all three `*_GUI=OFF`; the existing
    `coverage` target then builds/scores the viewer buckets alongside the COM modules. The
    fast `--tier viewers` tier and CI `viewers` job stay as the short headless contract run.
  - `cmake/Coverage.cmake` selects total scope `com-viewers` when COM and all three viewers
    are enabled (keeping `com` for COM coverage without viewers and `-` for non-COM), rejects
    a partial viewer coverage configuration with a named error, and fails configure when the
    selected `coverage.total` row is missing instead of silently passing with no aggregate
    floor. Stock `coverage.total -` and `coverage.total com` rows remain unchanged and are
    still enforced in their respective configurations.
  - Extend the `nexigen_coverage`/`coverage_report` flow only by reading the selected row;
    no coverage-report math or exclusion changes.
- **Ratchet scopes and targets.**
  - Add `quality/ratchet.tsv` row `coverage.total com-viewers <measured floor> 95.0 2027-03-31
    0057-viewer-coverage-tiers.md` (floor set from the final measured viewer-enabled aggregate
    with the one-decimal tolerance; target 95.0 by 2027-03-31). This is a new scope, not a
    lowering of the stock `com` floor.
  - Raise `coverage.module logview` and `coverage.module videoview` from their current floors
    to the met target **88.0 %** (floor 88.0, target 88.0, no date, ADR 0057) once the
    measured values reach it.
  - Raise `coverage.module tools` (non-COM) and `coverage.module.com tools` (COM) to the met
    target **94.0 %** (floor 94.0, target 94.0, no date, ADR 0057) once both trees measure it.
  - Leave `canview`, `tools-hw`, `hw`, `com` branch and all other ratchet rows unchanged.
- **Coverage debt tests (test/script additions only; no production behavior change).**
  - `logview` → ≥88.0 %: extend `tools/nexigen-logview/tests/logview_model_test.cpp` and
    `logview_transport_test.cpp` for uncovered model/backend/CLI paths (filter/find/time,
    log view/controller transitions, import/export/error paths, ring/clone/minimap/config,
    small vocabulary/context/color helpers that currently score 0 %), and extend the existing
    headless/CLI script coverage for `headless.cpp`/`cli.cpp`/`main.cpp` branches.
  - `videoview` → ≥88.0 %: extend `tools/nexigen-videoview/tests/model_test.cpp`,
    `transport_test.cpp`, `cli_test.cpp` and the existing CLI contract script for
    `VideoViewConfig` JSON/load/save errors, `ViewerController` open/select/replay/seek/error
    transitions, `ViewerTelemetry`, `live_discovery`, capture/replay error branches and CLI
    options/missing arguments.
  - `tools` → ≥94.0 % in both non-COM and COM trees: add branch-complete tests to existing
    `nexigen_can_tool_options_tests`/`nexigen_can_client_tests`/`nexigen_can_tool_common_tests`
    and `tests/tools` helpers; extend `tools/nexigen-export/export_cli_test.cpp`,
    `tests/export_cli_errors`, MCAP tests, and existing daemon/CLI/hostile-config/usage shell
    scripts to cover unexecuted option, config-validation, missing-value, error and exit
    branches in `tools/nexigen-*/main.cpp`, `can_tool_options.cpp`, `can_client.hpp`,
    `trace_daemon_session.hpp` and MCAP output. Prefer extending existing test binaries and
    shell scripts; do not add new production targets or test `.cpp` files under `tools/`
    (which would add denominator lines) unless unavoidable, and record any needed configure
    fixture update.
  - Keep every test function within the complexity hard limit 15 (production target 12),
    preserve existing test names unless a clearly named new shell/CTest case is needed, and do
    not weaken or delete assertions. No exclusions are added for coverable logic; if a branch
    is proven non-executable, document it in `cmake/coverage-exclusions.tsv` with a reason and
    ADR 0057 rather than silently lowering a floor.
- **Spec, ADR, docs and traceability.**
  - Add `docs/adr/0057-viewer-coverage-tiers.md` (Accepted, 2026-12-19) recording the
    baseline, canonical tier/config scope decision, measured before/after per-bucket numbers,
    uncovered-file test map, ratchet row updates (and why removing the target dates is
    sanctioned by this ADR), matrix/coverage evidence and deferred `tools-hw`/`hw`/`canview`
    items.
  - Add a delta to `quality/coverage`: modify the realtime-viewer-measurement requirement to
    name the canonical COM coverage tier, and add a requirement for the `com-viewers`
    aggregate scope, partial-configuration rejection and stock-scope preservation (three
    scenarios).
  - Update `docs/agents/quality-gates.md` (coverage-com now configures viewers headless; scope
    rules `-` / `com` / `com-viewers`; new aggregate row and target outcome), `docs/architecture.md`
    quality-gates paragraph, `docs/project-brief.md` coverage/CI summary as needed, the
    `quality/coverage` row in `quality/traceability.tsv` (add `nexigen_validate_script_test`
    and note the canonical tier/spec delta) and `CHANGELOG.md`. No glossary/Mermaid component
    change is expected; verify architecture docs.
  - Extend `tests/quality/validate_script_test.py` with a contract test that
    `--tier coverage-com` configures COM + coverage + all three viewers GUI-off and invokes
    `cmake --build ... --target coverage -j 64` sequentially (existing `nexigen_validate_script_test`
    test name unchanged).

## Capabilities

### Modified Capabilities

- `quality/coverage`: the canonical COM coverage tier now configures and scores the three
  headless viewer buckets through the `coverage-com` tier/job; viewer-enabled COM coverage
  uses its own `com-viewers` aggregate scope with an explicit ratchet row, rejects partial
  viewer coverage configurations, and keeps the stock `-`/`com` aggregate scopes. Viewer
  selection, output formats and runtime behavior are unchanged; this change only completes
  the measurement tier and raises the existing logview/videoview/tools floors to their
  declared targets.

## Impact

- **Files:** `scripts/validate.sh`, `.github/workflows/ci.yml`, `cmake/Coverage.cmake`,
  `quality/ratchet.tsv`, `quality/traceability.tsv`, `tests/quality/validate_script_test.py`,
  new `tests/`/existing tests and shell scripts under `tests/tools`, `tests/export`,
  `tools/nexigen-logview/tests`, `tools/nexigen-videoview/tests`,
  `tools/nexigen-export/export_cli_test.cpp` (and existing test files/scripts; no new
  production targets), `docs/adr/0057-viewer-coverage-tiers.md`, `docs/agents/quality-gates.md`,
  `docs/architecture.md`, `docs/project-brief.md`, `CHANGELOG.md`,
  `openspec/changes/coverage-viewer-tiers/specs/quality/coverage/spec.md`. No
  `include/nexigen/`, `src/`, public header, installed file, module/rank/edge, target or
  configure-fixture change (unless a test source list edit is unavoidable; then regenerate
  fixtures and record it).
- **Performance / latency / memory:** none; only test/tooling/CI/coverage metadata changes.
  The runtime binaries and hot paths are untouched.
- **Observability:** none; no telemetry, log format or runtime output changes.
- **Gates:** `scripts/validate.sh --tier coverage` (non-COM, total `-` 95.0), `--tier
  coverage-com --j 64` (now COM + viewers headless, total `com-viewers` floor and viewer
  module floors), `--tier viewers --j 64` (fast headless viewer tests),
  `nexigen_validate_script_test`, `nexigen_coverage_*`/`nexigen_<module>_tests`,
  `nexigen_configure_equivalence` both modes, all static quality gates including
  `check_ratchet.py`, `check_traceability.py`, `check_architecture_docs.py`,
  `clang-format --dry-run --Werror`, and the full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64` (canonical cell test counts may grow from added
  shell/test cases; record actual counts). Expected facts after archive: capabilities 196
  unchanged; requirements 1 510 → 1 511; scenarios 4 304 → 4 307; ADRs 55 → 56;
  archived changes 323 → 324; headers 620 (567 public + 53 detail), `source_cpp` 249,
  modules 19, CLI tools 20, targets 32 and edges 68 unchanged; build budget rows unchanged
  (`public_headers` 567, `header_ratio` 1.421 measured/1.422 ceiling, `json_reach_share`
  7.9 %, `json_direct_carriers` 16, `header_closure_over_50` 3).
