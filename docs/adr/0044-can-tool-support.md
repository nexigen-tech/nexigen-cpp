# ADR 0044 — Tool-only CAN support in `tools/can-support`

- **Status:** Accepted
- **Date:** 2026-12-15
- **Scope:** `tools/can-support/` (new), `include/nexigen/hw/can/can_tool_options.hpp`
  and `include/nexigen/hw/can/eds_binding.hpp` (removed),
  `include/nexigen/hw/can/com/can_client.hpp` (removed),
  `src/hw/can/can_tool_options.cpp` and `src/hw/can/eds_binding.cpp` (moved),
  `src/hw/can/CMakeLists.txt`, `src/hw/can/com/CMakeLists.txt`, `CMakeLists.txt`,
  `tools/CMakeLists.txt`, CAN tool mains, `tests/CMakeLists.txt`,
  `tests/hw/can/can_test_sender.cpp`, `tests/hw/can/can_decode_sender.cpp`,
  `tests/tools/can_tool_options_test.cpp`, `tests/tools/can_client_test.cpp`,
  `cmake/layering.tsv`, `cmake/header-closure-budget.tsv`, `cmake/tidy-baseline.tsv`,
  `tests/quality/link_graph_gate_test.py`, `include/nexigen/metrics/sharded_scalar.hpp`,
  configure/coverage metadata, docs and specs
- **Change:** `openspec/changes/can-client-to-tools`
- **Spec:** `tools/can-support`
- **Gates:** `cmake/check_layering.py`, `cmake/check_link_graph.py`,
  `cmake/check_module_namespace.py`, `cmake/check_public_surface.py`,
  `cmake/check_header_closure.py`, `cmake/check_json_free.py`,
  `cmake/check_build_budget.py`, `cmake/check_architecture_docs.py`,
  `cmake/check_traceability.py`, `cmake/check_vocabulary.py`,
  `tests/packaging/smoke_test.sh`
- **Follows:** ADR 0015, ADR 0021, ADR 0040, ADR 0043

## Context

Three CAN tool helpers lived in the library module `hw`:

- `include/nexigen/hw/can/com/can_client.hpp` — the template
  `hw::can::CanClient<Policy>` combining an `app::Application<Policy>` with CAN
  transport; owned by `nexigen_hw_can_com`;
- `include/nexigen/hw/can/can_tool_options.hpp` + `src/hw/can/can_tool_options.cpp`
  — `CanToolOptions`, `parse_tool_options` and `can_tool_usage`, used by the six
  CAN tool binaries and two test senders;
- `include/nexigen/hw/can/eds_binding.hpp` + `src/hw/can/eds_binding.cpp` —
  the `EdsBinding` diagnostic value.

They are CLI/application glue, not hardware drivers. Their placement had two
architectural costs:

1. `can_client.hpp` was the only header under `include/nexigen/hw/` that
   included `<nexigen/app/application.hpp>`. That created the `hw -> app` include
   edge and forced `nexigen_hw_can_com` to link `nexigen_app`, keeping `hw` at
   rank 6 even after ADR 0040 moved wire vocabulary out.
2. All three headers were installed public headers of the library although only
   CAN tools and their tests used them; `can_client.hpp` also carried a header
   closure budget row.

Measured before the change: 19 modules, 69 direct module include edges, `hw` at
rank 6 with edges `{app, chrono, com, core, wire}`, `hw` = 21 headers, total 613
headers (570 public + 43 detail), `src/` `.cpp` = 244. No release tag exists
(`git tag` is empty), so no shim is kept (ADR 0021/0040).

## Decision

### D1. `tools/can-support` STATIC target and `nexigen::tools::can` namespace

Create `tools/can-support/`:

```text
tools/can-support/CMakeLists.txt
tools/can-support/include/nexigen/tools/can/can_client.hpp
tools/can-support/include/nexigen/tools/can/can_tool_options.hpp
tools/can-support/include/nexigen/tools/can/eds_binding.hpp
tools/can-support/src/can_tool_options.cpp
tools/can-support/src/eds_binding.cpp
```

`CMakeLists.txt` defines the STATIC target `nexigen_can_tool_support` (alias
`nexigen::tools::can`) from the two `.cpp` units, exposes
`tools/can-support/include` as `PUBLIC`, and links `PUBLIC nexigen_core
nexigen_hw_can nexigen_wire`; under `NEXIGEN_ENABLE_COM` it also links `PUBLIC
nexigen_app nexigen_com nexigen_hw_can_com` so the `CanClient` template's
dependencies propagate to tools and tests. The target is not exported or
installed and has no layering/link-target row (tool libraries stay outside the
module graph); `check_layering` still enforces the foreign-`detail` rule under
`tools/`.

The top-level `CMakeLists.txt` adds `tools/can-support` unconditionally,
immediately before the `NEXIGEN_BUILD_TESTS`/`tests` block, not from
`tools/CMakeLists.txt`. That keeps `nexigen_can_tool_options_tests` buildable in
a COM-free, `NEXIGEN_BUILD_TOOLS=OFF` tree while the executable tools remain
behind the existing gate.

The namespace is `nexigen::tools::can` (matching
`tools/detail/can_tool_common.hpp`); types from hardware remain in
`nexigen::hw::can`, wire types remain in `nexigen::wire::can`. The move is
source-breaking (include path + namespace) and has no compatibility alias.
*Rejected:* keeping the helpers in `hw` behind a `detail/` or include gate —
`hw` would still own CLI glue and `can_client` would still create `hw -> app`;
*rejected:* keeping the `nexigen::hw::can` namespace in a tool-only header — it
would misstate the module boundary and collide with the existing
`nexigen::tools::can` helpers.

### D2. Remove `hw -> app`; lower `hw` to rank 3

The three headers leave `src/hw/can/CMakeLists.txt` and
`src/hw/can/com/CMakeLists.txt`; `nexigen_hw_can_com` drops `nexigen_app` and
keeps `PUBLIC nexigen_hw_can nexigen_com nexigen_chrono` plus
`PRIVATE Threads::Threads`. `cmake/layering.tsv` ranks `hw` at 3, the lowest
legal rank above its remaining dependencies `core` (0), `wire` (1), `chrono` (2)
and `com` (2), with no same-rank edges.

Measured after the change: `hw -> app` is absent, direct module include edges
drop 69 -> 68 (`hw` edges remain `{chrono, com, core, wire}`); `hw` headers drop
21 -> 18; total headers 613 -> 610 (public 570 -> 567, detail 43); `src/` `.cpp`
244 -> 242; `check_layering.py` and `check_link_graph.py` pass with zero
baseline rows.

### D3. Preserve the tool API and behavior contract

`CanClient<Policy>` keeps template parameters, `create`, callbacks, publishers,
status/loss counters, shutdown and exit behavior; `CanToolOptions` keeps every
field, type and default; `parse_tool_options`/`can_tool_usage` keep signatures,
option grammar (`--channel`, `--app-id`, `--config`, `--embedded`, `--json`,
`--decode`, `--eds`, filters, virtual-bus fault flags), diagnostics and return
codes; `EdsBinding` keeps `channel`/`node`/`path` and `to_string`; wire types and
payload/JSON formats are unchanged. Only include paths, namespaces, comments and
target links change in the six CAN tool mains (`nexigen-canmon`, `nexigen-canrx`,
`nexigen-cantx`, `nexigen-canvbus`, `nexigen-canrx-hw`, `nexigen-cantx-hw`) and
the two test senders; all CAN tool targets gain `nexigen_can_tool_support`.
*Rejected:* a shim or namespace alias — no release exists and ADR 0021 forbids
speculative shims.

### D4. Tests, budgets and quality metadata

- `tests/hw/can/can_tool_options_test.cpp` -> `tests/tools/can_tool_options_test.cpp`
  (CTest name `nexigen_can_tool_options_tests` kept, links
  `nexigen_can_tool_support`, labels `tools;can`).
- `tests/hw/can/can_client_test.cpp` -> `tests/tools/can_client_test.cpp`,
  CTest target/test renamed `nexigen_can_client_tests`, links
  `nexigen_can_tool_support` + `Threads::Threads`, labels `tools;can`, keeps the
  `nexigen-heavy-com` resource lock and serial setting.
- `cmake/header-closure-budget.tsv` removes the `hw/can/com/can_client.hpp` row;
  `app/application.hpp` is the only closure-budgeted public facade.
  `cmake/tidy-baseline.tsv` points at the moved client test.
  `tests/quality/link_graph_gate_test.py` uses a remaining `hw/can/com` adapter
  (`can_publisher.hpp`) for the ownership assertion.
- `quality/traceability.tsv` replaces `nexigen_hw_can_client_tests` with
  `nexigen_can_client_tests` and binds the new `tools/can-support` capability to
  the parser, client, CLI, common and virtual-bus e2e tests.
- Configure baselines are regenerated from the configured COM and COM-free
  trees; packaging smoke verifies the three paths are not installed and the
  installed public count is 567.
- The two moved `.cpp` units change the scored `hw`/`tools` source sets; both
  coverage tiers are re-run and any ratchet adjustment is recorded below under
  the ADR 0010 rule.

### D5. Documentation, specs and generated facts

The new `tools/can-support` capability spec and the modified
`app/compile-surface` requirement are synced to `openspec/specs/`; the
architecture docs, mermaid dependency map (`hw` under rank 3, 68 edges, no
`HW --> APP`), rules/quality-gates, CAN article, TODO/follow-up issue, CHANGELOG
and generated facts blocks (19 modules, 610/567/43 headers, 242 `src/` `.cpp`,
42 ADRs) describe the move.

### D6. Coverage ratchet adjustment

Moving two compiled units from `hw` to tool-only `tools/can-support` changes both
scored source sets; all tests pass in both coverage trees. Measured after the
move (`scripts/validate.sh --tier coverage` configuration and the configured COM
coverage tree):

| module | without COM | with COM |
|---|---:|---:|
| `hw` | 73.5 % (139/189) | 82.8 % (600/725) |
| `tools` | 89.8 % (2505/2789) | 90.8 % (5811/6397) |
| `tools-hw` | — | 38.6 % (39/101) |
| `recorder` | 96.8 % (2601/2686) | 96.7 % (2775/2871) |
| TOTAL | 95.7 % (27473/28709) | 95.0 % (39396/41448) |

`quality/ratchet.tsv` is updated by measurement under ADR 0010: the
`coverage.module hw` floor rises from 59.2 to 73.5 and `coverage.module.com hw`
from 82.2 to 82.8 (targets stay 88.0 on 2027-03-31); `coverage.module tools`
lowers from 91.4 to 89.8 and a new `coverage.module.com tools` row records the
COM measurement 90.8 (target 94.0 on 2027-03-31); `coverage.module recorder`
lowers its non-COM floor and target from 96.9 to 96.8 because the earlier
`wire-schema` move removed the covered `recorder/schema_layout.hpp` lines from
the recorder source set, and this change's measurement is the first since that
move. The `coverage.module` and `coverage.module.com` decreases are accepted
because this ADR names both gates; `coverage.total`, `tools-hw`, branch and file
floors are unchanged. The `tools-hw` bucket (hardware skeleton entry points)
stays at 38.6 as measured.

### D7. Incidental ASan verification fix

The required ASan/UBSan verification exposed a pre-existing signed-overflow
finding in `include/nexigen/metrics/sharded_scalar.hpp`: `ShardedScalar::observe()`
and `take()` aggregated `std::int64_t` shards with signed `+`, contradicting the
existing `metrics/counter-gauge` requirement that gauge aggregation wrap in two's
complement without invoking signed overflow. The aggregation now uses a small
`add_wrapped` helper that performs unsigned bit-cast arithmetic for
`std::int64_t` (mirroring the single-threaded `GaugeStorage::add`/`sub` path) and
plain arithmetic otherwise. This is a defined-behavior-preserving UB fix outside
the CAN move, recorded here because it was needed to make the COM-free
`-DNEXIGEN_ENABLE_ASAN=ON` suite pass 100 %.

### D8. Standalone `CanClient` header-cost check

The modified `app/compile-surface` scenario “The adapter's standalone include cost drops” is
covered by CTest `nexigen_can_client_header_cost`
(`cmake/check_can_client_header_cost.py`). In a COM build it compiles
`<nexigen/tools/can/can_client.hpp>` standalone with `-fsyntax-only` using the semantic
project flags from the configured build tree plus
`tools/can-support/include`, takes the median of three runs, and fails when the median
exceeds the pre-move baseline `1440 ms` from ADR 0018 by more than the 25 % runner-noise
tolerance (`1800 ms`). Measured on 2026-12-16: median **977.6 ms** (runs 977.6 / 984.7 /
972.3 ms), 32 % below the pre-move baseline. The test is registered only when
`NEXIGEN_ENABLE_COM=ON` because the header includes the COM transport headers, and the
`tools/can-support` traceability row names it.

## Consequences

- `hw` is now a rank-3 hardware-only module; a future `hw` header including
  `app`/`exec`/`recorder`/`synchro`/`hub` fails `check_layering.py`.
- Library consumers see 3 fewer installed public headers and no `CanClient` /
  `CanToolOptions` / `EdsBinding` in `nexigen::hw::can`; external tool code must
  include `<nexigen/tools/can/...>` and use `nexigen::tools::can`.
- Runtime behavior, wire formats, payload layouts, allocation behavior and
  hot-path latency are unchanged; the support library compiles two cold-path
  units only for tools and tests.
- No module/rank row or exported target is added; `nexigen_can_tool_support` is
  a build-tree/tool-only static library.
- Tool-support tests remain buildable in COM-free configurations with
  `NEXIGEN_BUILD_TOOLS=OFF`; the COM client test and CAN tools link the support
  target under COM.
