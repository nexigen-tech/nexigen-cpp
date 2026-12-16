# tools/can-support Specification

## Purpose

Defines the tool-only CAN support layer: where `CanClient`, `CanToolOptions` and `EdsBinding`
live, their preserved contract, and how moving them removes the library `hw -> app`
dependency and lowers `hw` to rank 3.

## Requirements

### Requirement: CAN tool support lives in tools/can-support

The CAN tool helpers SHALL live in `tools/can-support/include/nexigen/tools/can/` in namespace
`nexigen::tools::can` (`can_client.hpp`, `can_tool_options.hpp`, `eds_binding.hpp`), with
implementations under `tools/can-support/src/`, owned by the tool-only STATIC target
`nexigen_can_tool_support`. The old `include/nexigen/hw/can/` paths SHALL be removed without
a shim and these headers SHALL NOT be installed as library public headers.

#### Scenario: New headers and namespace resolve

- **WHEN** a tool/test translation unit includes `<nexigen/tools/can/can_tool_options.hpp>`, `<nexigen/tools/can/can_client.hpp>` or `<nexigen/tools/can/eds_binding.hpp>`
- **THEN** it compiles in `nexigen::tools::can`, while `include/nexigen/hw/can/can_tool_options.hpp`, `eds_binding.hpp` and `include/nexigen/hw/can/com/can_client.hpp` are absent from source and installed trees

#### Scenario: Support target owns the tool-only sources

- **WHEN** the `nexigen_can_tool_support` target is inspected
- **THEN** it compiles `tools/can-support/src/can_tool_options.cpp` and `eds_binding.cpp`, exposes `tools/can-support/include`, and links `nexigen_core`, `nexigen_hw_can` and `nexigen_wire` (plus `nexigen_app`, `nexigen_com` and `nexigen_hw_can_com` when COM is enabled)

#### Scenario: Tool support is not installed public surface

- **WHEN** a COM build is installed in a scratch prefix and the packaging smoke test runs
- **THEN** no `nexigen/tools/can/*` header is installed, the public header count is 567 (total 610, `hw` 18), and the packaging checks pass

### Requirement: Tool-support API contract is preserved

The move SHALL preserve `CanClient<Policy>` template API/callback semantics, every
`CanToolOptions` field and `parse_tool_options`/`can_tool_usage` behavior and diagnostics,
`EdsBinding` fields and `to_string`, and all uses of `nexigen::wire::can` wire types. The
include-path and namespace change is source-breaking, documented in the ADR/CHANGELOG, and
leaves no compatibility alias.

#### Scenario: Options parser contract stays unchanged

- **WHEN** `nexigen_can_tool_options_tests` runs after the move
- **THEN** `--decode`/`--eds` gating, `EdsBinding` parsing and usage text match the pre-move behavior

#### Scenario: Client behavior and diagnostics stay unchanged

- **WHEN** `nexigen_can_client_tests` runs against the moved `CanClient<Policy>`
- **THEN** multi-channel mixed rx/tx/status callbacks, publisher bounds, counters, shutdown idempotence and graceful exits pass unchanged

#### Scenario: Tool CLIs and wire paths stay compatible

- **WHEN** the CAN tool CLI/e2e tests run (`nexigen_can_tool_cli`, `can_virtual_e2e`, `can_fault_seed_smoke`, `can_heartbeat_smoke`, `can_decode_smoke`)
- **THEN** command-line acceptance, diagnostics, exit codes and `nexigen::wire::can` payloads/formats are unchanged

### Requirement: HW no longer depends on app and ranks 3

`include/nexigen/hw/` SHALL contain no include of `nexigen/app/`, `nexigen_hw_can_com` SHALL
not link `nexigen_app`, and `cmake/layering.tsv` SHALL rank `hw` at 3. The direct module
include graph SHALL contain no `hw -> app` edge, direct module edges SHALL be 68, and all
layering/link-graph checks SHALL pass with zero baseline rows.

#### Scenario: Include graph drops hw to app

- **WHEN** direct module include edges are computed from headers under `include/nexigen/`
- **THEN** `hw -> app` is absent, `hw` depends only on `core`, `wire`, `chrono` and `com`, and the total direct module edges equal 68

#### Scenario: Link graph and layering accept rank 3

- **WHEN** `cmake/check_layering.py` and `cmake/check_link_graph.py` run
- **THEN** both pass with zero baseline rows, `hw` has rank 3, and `nexigen_hw_can_com` links only hardware/COM dependencies without `nexigen_app`

#### Scenario: Architecture diagram places hw by rank 3

- **WHEN** `cmake/check_architecture_docs.py --root .` runs
- **THEN** each docs module table lists `hw` as R3, the mermaid map places `hw` under the rank-3 subgraph with 68 edges and no `HW --> APP` arrow, and the facts blocks pass

### Requirement: Build, tests and quality metadata follow the move

The top-level CMake SHALL add `tools/can-support` before `tests` regardless of
`NEXIGEN_BUILD_TOOLS`; moved tests SHALL live under `tests/tools/` with updated CTest names
and links; header-closure/tidy/configure-baseline/traceability/coverage metadata SHALL be
updated consistently with the measured tree.

#### Scenario: COM-free and COM configurations build the support layer

- **WHEN** CMake configures with COM off and with COM on (tools on/off as configured)
- **THEN** the support target is defined before tests, the COM-free options parser test builds, and the COM client test and CAN tools link `nexigen_can_tool_support`

#### Scenario: Moved tests and traceability stay green

- **WHEN** CTest runs `nexigen_can_tool_options_tests`, `nexigen_can_client_tests`, the CAN CLI/e2e tests and `cmake/check_traceability.py`
- **THEN** all pass, `tests/tools/can_tool_options_test.cpp` and `tests/tools/can_client_test.cpp` are the sources, `quality/traceability.tsv` has no stale test name, and the `tools/can-support` row names existing tests

#### Scenario: Quality metadata matches the reduced surface

- **WHEN** `check_header_closure.py`, `check_public_surface.py`, `check_build_budget.py`, `check_tidy.py`, configure equivalence and both coverage tiers run
- **THEN** the stale `hw/can/com/can_client.hpp` closure row is gone, `app/compile-surface` no longer references it, baselines/ratchets are updated by measurement, and the gates pass

### Requirement: Docs and decision records record the move

ADR 0044, the NEW/MODIFIED capability specs, TODO/follow-up issue, CHANGELOG, architecture
rules/quality-gates, architecture docs, diagrams, articles and generated facts regions
SHALL describe the tool-support layer, the removed `hw -> app` edge and the rank-3 `hw` model.

#### Scenario: Generated docs and traceability agree

- **WHEN** `check_architecture_docs.py`, `check_traceability.py`, `check_vocabulary.py` and `openspec validate can-client-to-tools --strict` run
- **THEN** facts blocks report the new capability/ADR counts and module counts, the diagram matches the computed graph, and all checks pass

#### Scenario: Backlog and changelog close the follow-up

- **WHEN** `TODO.md`, `.scratch/wire-module-followups/issues/02-can-client-options-eds-to-tools.md`, `CHANGELOG.md` and ADR 0044 are inspected
- **THEN** `can-client-to-tools` is marked done, the source-breaking namespace/path move and preserved contract are documented, and `app/compile-surface` no longer budgets/references the old `hw/can/com/can_client.hpp` header
