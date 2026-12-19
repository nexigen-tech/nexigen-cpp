# Proposal

## Why

`coverage-viewer-tiers` (ADR 0057) made the canonical COM coverage tier
(`scripts/validate.sh --tier coverage-com`, CI `coverage-com`) build and score
all three headless viewers. That closed the viewer-tier coverage gap and left
one coherent set of dated coverage targets: the hardware tool glue, the `hw`
module in both COM modes, the COM line/branch modules, and the viewer-enabled
aggregate.

Baseline on clean `HEAD` `ea36ff4` (2026-12-19), verified against the current
tree and the latest `build-coverage` / `build-coverage-com` coverage reports:

- Facts: 19 modules, 620 headers (567 public + 53 detail), 249 `src/` `.cpp`,
  20 CLI tools, 198 capabilities, 1 522 requirements, 4 339 scenarios, 56 ADRs,
  335 archived changes; build budget `public_headers` 567, `header_ratio`
  1.421 measured/1.422 ceiling, `json_reach_share` 7.9 % (45/567),
  `json_direct_carriers` 16, `header_closure_over_50` 3.
- Canonical coverage trees, measured 2026-12-19 with `-j 64` sequentially:

| Scope | Measured | Floor | Target (2027-03-31) | Lines/decisions to target |
|---|---:|---:|---:|---:|
| `coverage.module tools-hw` (COM) | 39 / 101 = **38.6 %** (branch 23/74) | 38.6 | **88.0** | +50 lines |
| `coverage.module hw` (non-COM) | 152 / 189 = **80.4 %** (branch 111/162) | 73.5 | **88.0** | +15 lines |
| `coverage.module.com hw` (COM) | 611 / 724 = **84.4 %** (branch 331/461) | 82.7 | **88.0** | +27 lines |
| `coverage.module com` (COM line) | 2 586 / 2 726 = **94.9 %** | 94.9 | **97.0** | +59 lines |
| `coverage.branch com` | 1 011 / 1 245 = **81.2 %** | 81.2 | **85.0** | +48 branches |
| `coverage.total com-viewers` | 53 481 / 56 466 = **94.7 %** (branch 27 145/33 703) | 94.7 | **95.0** | +162 lines |

`tools` is already on its 94.0 floor in both trees (96.6 % non-COM, 94.1 % COM);
`canview` (89.8 %), `logview` (93.2 %) and `videoview` (94.7 %) are above their
module floors. No floor/target may be lowered and no executable logic may be
excluded to finish the table.

Largest uncovered files in the fresh COM viewer-enabled report:

- `tools-hw` (101 lines): `tools/nexigen-canrx-hw/main.cpp` 0/30,
  `tools/nexigen-cantx-hw/main.cpp` 0/30, `tools/detail/can_tool_common.hpp`
  39/41. Both hardware entry points are compiled but have no executable test
  path in the coverage target (the `_hw_help` tests are explicitly filtered out).
- `hw` (COM 724 lines / non-COM 189): `virtual_can_driver.cpp` 80/115,
  `can_channel_config.cpp` 21/40 (both modes), `vendor_can_driver.hpp` 0/17
  (COM), `can_publisher.hpp` 61/73, `can_transmitter.cpp` 148/157,
  `can_receiver.cpp` 82/91, `can_driver.hpp` 1/8, `can_service_names.cpp`
  13/19 (non-COM).
- `com` (2 726 lines): `event_consumer_set.hpp` 147/181,
  `raw_subscriber.cpp` 142/158, `event_producer.hpp` 123/136, `field.hpp`
  90/98, `waitset.hpp` 63/70, `event_consumer.hpp` 93/100,
  `variable_publisher.hpp` 105/111, `publisher.hpp` 122/128,
  `client.hpp` 44/49, `event.hpp` 79/84, `schema_announcer.hpp` 23/27,
  `server.hpp` 42/46, `subscriber.hpp` 93/96, plus small outcomes/enums/e2e.
- Aggregate residual: after the required buckets reach target, `com-viewers`
  still needs coverage (viewer/tool production files include
  `canview/model/session_export.cpp` 150/221, `canview/model/can_view.cpp`
  189/236, `canview/backend/capture_thread.cpp` 255/330,
  `canview/model/canview_config.cpp` 141/175, `logview/model/importer.cpp`
  180/207, `logview/model/export_writer.cpp` 177/203,
  `videoview/backend/viewer_controller.cpp` 191/230 and the existing daemon
  entry-point batteries).

## What Changes

- **Coverage debt tests only; no behavior/API change.**
  - Make the hardware tool entry points executable in the coverage run
    deterministically: stop excluding the two `_hw_help` tests from coverage
    and exercise the hardware binaries' help/invalid/valid fail-fast paths
    through the existing CAN tool CLI test/script. If the genuine VendorCanDriver
    `NotInitialized` path still leaves `tools-hw` below 88.0 %, extract the
    shared hardware-tool orchestration into a driver-templated helper under
    `tools/detail/` and drive it with the existing fake CAN driver, preserving
    every runtime behavior, message and exit code.
  - Extend existing `tests/hw/can/*` and related existing test binaries for
    `CanChannelConfig` validation/JSON/bounds, service names, dialog/interface
    defaults, `VendorCanDriver` return contracts, `VirtualCanDriver` error and
    lost-sequence paths, `CanReceiver`/`CanTransmitter` start/rollback/drop/
    retry/status paths and `CanPublisher`.
  - Extend existing `tests/com/*` tests for branch-complete coverage of the
    event transport, pub/sub, field, schema, e2e, waitset and outcome/serializer
    headers, and `src/com/pubsub/raw_subscriber.cpp`.
  - If the canonical viewer-enabled COM total is still below 95.0 % after the
    required module targets are met, extend existing viewer/tool tests for the
    highest-uncovered production files until `coverage.total com-viewers`
    reaches at least 95.0 %.
  - Do not add new executable targets or production `.cpp` files unless a
    deterministic testable seam for hardware-tool glue is proven necessary;
    extend existing test binaries/scripts first. Keep all test functions within
    the project complexity target (≤ 12, hard ≤ 15).
- **Ratchet closure with the final measured values.** Raise/close the six
  remaining dated rows once their targets are measured met: `tools-hw`, `hw`
  (non-COM), `coverage.module.com hw`, `coverage.module com`,
  `coverage.branch com`, and `coverage.total com-viewers`. Floors are set to
  the final measured minimum of the tree(s) that enforce the row, targets are
  collapsed to the floor, dates become `-`, and the rows cite ADR 0058. No
  other row is lowered; no exclusion is added.
- **ADR 0058 and documentation.** Record baseline, exact before/after tables,
  test/file mapping, ratchet changes (including sanctioned removal of dated
  targets), and verification evidence. Update `docs/agents/quality-gates.md`,
  `docs/architecture.md`, `docs/project-brief.md`, both project-overview
  articles, `quality/traceability.tsv` and `CHANGELOG.md`; regenerate paired
  Russian `.doc` exports when `docs/project-overview-rus.md` changes.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None. The `quality/coverage` contract (per-module floors come from the single
ratchet, target-date closure and canonical viewer aggregate scope) already
specifies this behavior. This change sets `skip_specs: true`; it adds tests and
closes existing ratchet rows without changing a capability contract.

## Impact

- **Files:** `quality/ratchet.tsv`, `tools/detail/` (only if the hardware-tool
  extraction fallback is needed), existing tests under `tests/hw/can/`,
  `tests/tools/`, `tests/com/`, `tools/nexigen-canview/tests/`,
  `tools/nexigen-logview/tests/`, `tools/nexigen-videoview/tests/`,
  `tools/nexigen-export/`, existing `tools/nexigen-*/main.cpp` tests/scripts,
  `tests/CMakeLists.txt`, `tests/quality/validate_script_test.py`,
  `cmake/Coverage.cmake` (help-test filter only) and
  `cmake/coverage_report.py` (only if a new `tools/detail/` helper file joins
  the `tools-hw` bucket), `docs/adr/0058-coverage-debt-wave2.md`,
  `docs/agents/quality-gates.md`, `docs/architecture.md`,
  `docs/project-brief.md`, `docs/project-overview*.md`, optional paired
  `docs/project-overview-rus.doc`, `quality/traceability.tsv`, `CHANGELOG.md`.
- **No runtime/UI/format change:** no production library headers, no public
  API, no `src/` behavior change, no exclusions weakened.
- **Gates:** `nexigen_validate_script_test`, `nexigen_header_closure_gate`,
  `check_ratchet.py`, `check_architecture_docs.py`, `check_traceability.py`,
  `check_complexity.py`, `check_com_dependencies.py`, `check_docs_links.py`,
  `scripts/run-quality-gates.sh`, targeted CTest suites, canonical coverage
  tiers `--tier coverage` and `--tier coverage-com` (sequential `-j 64`), and
  full eight-cell `scripts/run-test-matrix.sh -j 64`.
- **Expected facts after archive:** capabilities 198, requirements 1 522,
  scenarios 4 339, headers 620 (567 public + 53 detail), `source_cpp` 249,
  modules 19, CLI tools 20, ADRs 56 → 57, archived changes 335 → 336.
