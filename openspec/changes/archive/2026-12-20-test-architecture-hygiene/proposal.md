# Proposal

## Why

The quality gates currently pass, but the test architecture itself still carries
three coupled debts:

1. **Two monolithic COM test sources.** `tests/com/com_test.cpp` is 3 481 lines
   and `tests/com/event_system_test.cpp` is 2 537 lines. They mix unrelated
   domains (vocabulary/schema, pub/sub, e2e, failure/mutation paths, event
   transport and waitsets) in single translation units, making ownership,
   review and selective maintenance harder even though the CCN gate passes.
2. **Tool-colocated tests are scored as product code.** `cmake/coverage_report.py`
   maps every built source under `tools/` into a product module bucket, so
   test-only TUs such as `tools/nexigen-canview/tests/*.cpp`,
   `tools/nexigen-logview/tests/logview_model_test.cpp`,
   `tools/nexigen-videoview/tests/model_test.cpp`,
   `tools/nexigen-export/export_cli_test.cpp`,
   `tools/nexigen-em/smoke_test.cpp` and `tools/viewer-common/tests/*.cpp`
   currently inflate both numerator and denominator of the viewer/tool
   coverage ratios. Measured in the current viewer-enabled COM tree:

   | Bucket | Reported (tests scored) | Product-only (tests excluded) | Floor |
   |---|---:|---:|---:|
   | `canview` | 6 241 / 6 856 = 91.0 % | 3 591 / 4 069 = **88.25 %** | 89.2 |
   | `logview` | 4 747 / 5 092 = 93.2 % | 2 892 / 3 166 = **91.35 %** | 88.0 |
   | `videoview` | 2 274 / 2 401 = 94.7 % | 1 357 / 1 461 = **92.88 %** | 88.0 |
   | `tools` (COM) | 6 445 / 6 852 = 94.1 % | 4 748 / 5 075 = **93.56 %** | 94.0 |
   | `coverage.total com-viewers` | 54 057 / 56 761 = 95.2 % | 46 938 / 49 331 = **95.15 %** | 95.2 |

   The harness is not test code and must stay in the product score; only
   test-only paths are the problem. Switching the classification without adding
   product coverage would drop `canview`, `tools` and the aggregate below their
   existing floors, so the hygiene change must pair classification with honest
   product tests and must not lower a floor or add an exclusion-table row.
3. **Known timing-sensitive suites remain.** ADR 0058 records intermittent
   failures of `nexigen_logging_tests` (release-com) and
   `nexigen_synchro_tests` (asan-com) under load; ADR 0054/0056 record
   analogous flakes in `nexigen_logd_smoke`/`nexigen_tracing_tests` and
   `nexigen_synchro_tests`. They pass on clean serial runs but there is no
   demonstrated root-cause fix or repeated stress evidence; the current table
   is clean but a clean table must not rely on luck or retries.

Baseline on the current working tree (2026-12-20, after `measurement-hardening`):
19 modules, 620 headers (567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI
tools, 198 capabilities, 1 524 requirements, 4 345 scenarios, 59 ADRs,
338 archived changes; ratchet floors and build budget unchanged; `cmake/quarantine.tsv`
has zero test rows.

## What Changes

- **Split the COM test monoliths without changing any behavioral test.**
  - Split `tests/com/com_test.cpp` (3 481 lines) by domain into focused
    translation units under `tests/com/`: shared support header/source
    (harness, `NX_CHECK`, `run_suite`, allocation trap, shared fixture),
    vocabulary/schema tests, pub/sub/variable/field/waitset tests, e2e tests,
    and failure/mutation tests; a thin `com_test_main.cpp` keeps the existing
    suite registration order and total output.
  - Split `tests/com/event_system_test.cpp` (2 537 lines) by domain into
    shared support, value/sequence formatting, transport/channel/producer
    tests, and consumer-set/waitset/failure tests plus a thin main.
  - Keep the existing test binaries and CTest names (`nexigen_com_tests`,
    `nexigen_event_system_tests`) and their compile definitions/timeout/labels;
    only source lists grow in `tests/CMakeLists.txt`. No assertions are removed,
    no internal suite name is renamed, and every file is target ≤ 1 000 lines
    (rough target 500–900 lines). New helper files live under `tests/` and are
    not product coverage inputs.
- **Separate test-only tool sources from product coverage.**
  - Add an explicit `is_test_source` classification to
    `cmake/coverage_report.py`: compiled sources and headers under `tools/`
    whose path contains a `tests/` segment or whose filename has a
    `_test`/`_tests` suffix are reported as a separate `test-only` count and
    excluded from scored module/aggregate line and branch ratios. Product
    headers exercised by those tests still count; only test-only source lines
    leave the product denominator. `cmake/coverage-exclusions.tsv` receives no
    test-source entries and keeps its current 7 COM / 2 non-COM rows.
  - Extend `coverage_report.py --self-test` and register a compiler-free CTest
    self-test if absent; print the test-only file/line share alongside the
    existing exclusion summary.
  - Preserve every existing coverage floor without lowering or masking it.
    Add focused product tests in existing suites for the measured gaps:
    mainly `tools/nexigen-canview/model/session_export.cpp`,
    `model/can_view.cpp`, `model/canview_config.cpp`, `model/can_view_model.cpp`,
    `model/can_record_ring.cpp`, `model/time_presenter.cpp`,
    `model/status_snapshot.cpp` (≥ 39 covered product lines) and
    `tools/nexigen-export/main.cpp`/`mcap_output.cpp`,
    `tools/nexigen-phmd/main.cpp`, `tools/nexigen-logd/main.cpp`, daemon/CLI
    batteries and `can-support/src/can_tool_options.cpp` (≥ 22 covered product
    lines) so product-only `canview ≥ 89.2 %`, `logview ≥ 88.0 %`,
    `videoview ≥ 88.0 %`, `tools ≥ 94.0 %` in both trees and
    `com-viewers ≥ 95.2 %` after classification. Re-run both canonical coverage
    tiers; record exact product-only before/after numbers in ADR 0061 and leave
    all ratchet rows unchanged.
  - Add a `quality/coverage` spec delta modifying the denominator requirement
    to make test-only tool source classification and the separate report
    contract normative.
- **Root-cause and stabilize the known timing-sensitive suites.**
  - Reproduce `nexigen_logging_tests` (Release COM) and
    `nexigen_synchro_tests` (ASan COM) under repeated/parallel load, inspect
    fixed sleeps, short timeouts, eventfd/atomic ordering and shared test
    fixtures, and fix the actual race/synchronization or test seam. Preserve
    production behavior; if the fix touches production synchronization, keep
    the hot-path allocation/latency contracts and document the root cause.
  - Remove brittle sleeps/timeouts from affected tests in favor of event-driven
    waits/condition variables/bounded generous deadlines; no retries, no
    quarantine rows, no blanket timeout inflation without cause. Verify with
    repeated stress loops (at least 100 clean runs of each affected suite in the
    configurations where flakes were observed) plus a serial full matrix.
- **Record the decision and sync documentation.** Add ADR 0061 with baseline,
  split map, coverage classification and before/after product-only tables,
  flake root causes/fixes/evidence, and floor-preservation proof. Update
  `docs/agents/quality-gates.md`, `docs/agents/architecture-rules.md`
  refinement log, `docs/architecture.md`, project overview docs if their quality
  facts change, `quality/traceability.tsv`, `CHANGELOG.md`, and paired Russian
  `.doc` exports if the Russian article is edited.

## Capabilities

### Modified Capabilities

- `quality/coverage`: the product coverage denominator now explicitly excludes
  test-only tool sources (paths with a `tests/` segment or `*_test.cpp`/
  `*_tests.cpp` names) and reports them separately; product files executed by
  tests still count, genuine product exclusions stay in the versioned exclusion
  table, and all module/aggregate floors are evaluated on product lines only.
  Existing floor/target values remain unchanged.

## Impact

- **Files:** `tests/com/*` (split/new test files and support; remove the two
  monolith sources), `tests/CMakeLists.txt` (existing-target source lists and
  optional coverage-report self-test CTest entry), `tools/nexigen-*/tests/*` /
  `tools/nexigen-export/*test*` / existing tool test files for product coverage
  additions (no relocation unless a task proves it necessary), `tools/.../tests`
  sources remain colocated and classified test-only, `cmake/coverage_report.py`,
  `tests/quality/` coverage tests if needed, affected `tests/logging/*` and
  `tests/synchro/*` files and any minimal production synchronization fix they
  prove necessary, `docs/adr/0061-test-architecture-hygiene.md`,
  `docs/agents/quality-gates.md`, `docs/agents/architecture-rules.md`,
  `docs/architecture.md`, `docs/project-overview*.md`, `quality/traceability.tsv`,
  `CHANGELOG.md`, and
  `openspec/changes/test-architecture-hygiene/specs/quality/coverage/spec.md`.
- **No public surface, module, target or runtime-feature change:** no files
  under `include/` or `src/` except a proven minimal flake synchronization fix
  in the owning module (which must retain public API and hot-path contracts);
  no new modules, ranks, edges, CLI tools, headers, installed support headers
  or production targets.
- **Expected facts after archive:** capabilities 198, headers 620 (567 public
  + 53 detail), `source_cpp` 249, modules 19, CLI tools 20 unchanged;
  requirements 1 524 unchanged, scenarios 4 345 → 4 347 (modified denominator
  requirement plus two added scenarios), ADRs 59 → 60, archived changes
  338 → 339.
