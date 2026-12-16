# Proposal

## Why

Three CAN tool helpers still live in the library module `hw`: `include/nexigen/hw/can/com/can_client.hpp`,
`include/nexigen/hw/can/can_tool_options.hpp` and `include/nexigen/hw/can/eds_binding.hpp`
with their `src/hw/can/` implementations and tests. They are CLI/application tool glue:
`CanClient<Policy>` bundles `Application<Policy>` with CAN transport, `CanToolOptions`
parses command-line options/EDS bindings for the CAN binaries, and `EdsBinding` is a
tool-only diagnostic value.

That placement has two architectural costs:

- `can_client.hpp` is the only header under `include/nexigen/hw/` that includes
  `nexigen/app/application.hpp`, creating the `hw -> app` include edge and forcing
  `nexigen_hw_can_com` to link `nexigen_app`. After `wire-schema`, the remaining `hw`
  dependencies are only `core` (rank 0), `wire` (rank 1), `chrono` (rank 2) and `com`
  (rank 2), so removing `hw -> app` lets `hw` drop from rank 6 to rank 3.
- `can_tool_options.hpp`/`eds_binding.hpp` are installed public headers in `hw` even though
  only the CAN tools and their tests use them; `can_client.hpp` also carries a public
  header-closure budget. Moving them to a tool-support layer removes three headers from the
  installed library surface, avoids library consumers depending on CLI parsing, and matches
  ADR 0015 rule 2.5 and the existing `tools/viewer-common` pattern for tool-shared code.

ADR 0040 and ADR 0043 recorded this as the `can-client-to-tools` follow-up. No runtime
behavior or wire type changes; the move is source-breaking for include path/namespace and is
recorded in a new ADR with no shim (no release tag exists, per ADR 0021/0040).

## What Changes

- **New tool-support layer `tools/can-support/`** with a STATIC target
  `nexigen_can_tool_support`:
  - headers `tools/can-support/include/nexigen/tools/can/can_client.hpp`,
    `can_tool_options.hpp`, `eds_binding.hpp`;
  - implementations `tools/can-support/src/can_tool_options.cpp`, `eds_binding.cpp`;
  - namespace `nexigen::tools::can`; wire types remain `nexigen::wire::can`.
  The target links `PUBLIC nexigen_core nexigen_hw_can nexigen_wire`, and under
  `NEXIGEN_ENABLE_COM=ON` also `PUBLIC nexigen_app nexigen_com nexigen_hw_can_com` so the
  `CanClient` header's dependencies propagate. The top-level CMake adds
  `tools/can-support` before `tests`, independent of `NEXIGEN_BUILD_TOOLS`, so the COM-free
  parser tests remain buildable when tools are disabled; executable tools stay gated.
- **Remove the three headers and two `.cpp` units from `hw`.** Delete the old paths, drop
  their entries from `src/hw/can/CMakeLists.txt` and `src/hw/can/com/CMakeLists.txt`, and
  remove `nexigen_app` from `nexigen_hw_can_com`'s links. The include graph loses
  `hw -> app` (69 -> 68 direct edges); `cmake/layering.tsv` sets `hw` rank 3.
- **Update consumers and tests.** `nexigen-canmon`, `nexigen-canrx`, `nexigen-cantx`,
  `nexigen-canvbus`, `nexigen-canrx-hw`, `nexigen-cantx-hw` include the tool-support headers
  and link `nexigen_can_tool_support`. Move
  `tests/hw/can/can_tool_options_test.cpp` -> `tests/tools/can_tool_options_test.cpp`
  (keep `nexigen_can_tool_options_tests`) and
  `tests/hw/can/can_client_test.cpp` -> `tests/tools/can_client_test.cpp` (rename CTest to
  `nexigen_can_client_tests`), updating labels to `tools;can`; update test senders' includes
  and links. Update `quality/traceability.tsv` (rename every old client test reference, add
  `tools/can-support`), `cmake/tidy-baseline.tsv` path, `tests/quality/link_graph_gate_test.py`
  ownership fixture, configure-baseline fixtures and coverage ratchet after measuring both
  coverage tiers.
- **Update architectural contract and docs.** Add the new `tools/can-support` capability
  spec; modify `app/compile-surface` to stop budgeting the old `hw/can/com/can_client.hpp`
  header and update its adapter-cost scenario to the tool-support include path; remove the
  `hw/can/com/can_client.hpp` row from
  `cmake/header-closure-budget.tsv`; update `docs/agents/quality-gates.md`,
  `docs/agents/architecture-rules.md` (current ranks, tool-support rule, rule 7.2/7.5,
  refinement log), `docs/architecture.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md`, `docs/project-brief.md`, `docs/articles/hw/can.md`,
  `TODO.md`, the follow-up issue, `CHANGELOG.md`, ADR 0044 and the regenerated facts blocks.
  Public headers drop 570 -> 567, total headers 613 -> 610, `src/` `.cpp` 244 -> 242, `hw`
  headers 21 -> 18; the mermaid map places `hw` under rank 3 and has 68 edges.

**Performance, latency, time and memory-allocation impact:** none on runtime/hot paths.
No wire format, payload layout, allocation behavior or 0 ns hot-path latency changes; the
work is a source/module/target move. Installed library consumers include three fewer public
headers; the tool-support library compiles two cold-path parser/formatting units and a
template header only for tools/tests. Compile time for the library does not increase; tool
targets gain a small static library link.

## Capabilities

### New Capabilities

- `tools/can-support`: location, namespace, target ownership and public-surface boundary of
  the shared CAN tool support layer (`CanClient`, `CanToolOptions`, `EdsBinding`) and its
  preserved API/behavior contract and rank-impact record.

### Modified Capabilities

- `app/compile-surface`: the facade closure budget stops referencing the old
  `hw/can/com/can_client.hpp` header pre-move path; the adapter-cost scenario checks the
  tool-support include path and that header leaves the installed public library surface.

## Impact

Files: `tools/can-support/**` (new), `include/nexigen/hw/can/can_tool_options.hpp`,
`include/nexigen/hw/can/eds_binding.hpp`, `include/nexigen/hw/can/com/can_client.hpp` (removed),
`src/hw/can/can_tool_options.cpp`, `src/hw/can/eds_binding.cpp` (moved),
`src/hw/can/CMakeLists.txt`, `src/hw/can/com/CMakeLists.txt`, `CMakeLists.txt`, `tools/CMakeLists.txt`,
CAN tool mains, `tests/CMakeLists.txt`, CAN tests/senders, `cmake/layering.tsv`,
`cmake/header-closure-budget.tsv`, `cmake/tidy-baseline.tsv`,
`tests/quality/link_graph_gate_test.py`, configure-baseline fixtures, `quality/traceability.tsv`,
`quality/ratchet.tsv` (if measured coverage requires), `openspec/specs/tools/can-support/spec.md`,
`openspec/specs/app/compile-surface/spec.md`, `docs/**`, `TODO.md`, `.scratch/**`,
`CHANGELOG.md`. No new library module/rank, wire format, ABI or runtime dependency is added.
A verification-only ASan/UBSan cleanup in `include/nexigen/metrics/sharded_scalar.hpp` uses
modular unsigned aggregation for `std::int64_t` shards (`add_wrapped`), preserving the
documented two's-complement wrap without changing defined behavior or API (ADR 0044 D7).
