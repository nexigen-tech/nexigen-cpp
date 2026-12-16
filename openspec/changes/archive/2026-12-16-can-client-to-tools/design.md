# Design

## Context

See `proposal.md` — Why. Facts measured at the start of this change:

- `hw` has rank 6 with direct include edges `{app, chrono, com, core, wire}` (69 direct
  module edges total). The only `hw -> app` include is
  `include/nexigen/hw/can/com/can_client.hpp:13` (`<nexigen/app/application.hpp>`);
  `nexigen_hw_can_com` links `nexigen_app` only for that header.
- The three helpers and their unit placements:
  - `include/nexigen/hw/can/com/can_client.hpp` (367 lines, template `CanClient<Policy>`,
    owned by `nexigen_hw_can_com`), used by `tools/nexigen-canmon/main.cpp` and
    `tests/hw/can/can_client_test.cpp`;
  - `include/nexigen/hw/can/can_tool_options.hpp` + `src/hw/can/can_tool_options.cpp`
    (321 lines, includes `<nlohmann/json.hpp>` in the `.cpp`, uses `CanChannelConfig`,
    `EdsBinding`), owned by `nexigen_hw_can`, used by six CAN tool mains, two test sender
    helpers and `tests/hw/can/can_tool_options_test.cpp`;
  - `include/nexigen/hw/can/eds_binding.hpp` + `src/hw/can/eds_binding.cpp` (11 lines),
    used by `can_tool_options` and tests.
- Current module header counts: `hw` 21, total 613 (570 public + 43 detail), `src/` `.cpp`
  244, `src/hw/can` `.cpp` includes the two moved units. `hw` base dependency set after the
  move is `core` (rank 0), `wire` (rank 1), `chrono` (rank 2), `com` (rank 2), so rank 3 is
  the lowest legal rank.
- `cmake/header-closure-budget.tsv` has a formal row `hw/can/com/can_client.hpp 80`;
  `openspec/specs/app/compile-surface/spec.md` mentions the header in a budget scenario and
  an adapter-cost scenario. `cmake/tidy-baseline.tsv` has a row for
  `tests/hw/can/can_client_test.cpp`; `tests/quality/link_graph_gate_test.py` names
  `include/nexigen/hw/can/com/can_client.hpp` as an owned adapter header; configure baseline
  fixtures record target sources/links; `quality/traceability.tsv` lists
  `nexigen_hw_can_client_tests` in the hw/can rows.
- `tools/viewer-common` is the precedent for a tool-shared static library with its own
  `include/` and tests; `tools/detail/can_tool_common.hpp` already uses namespace
  `nexigen::tools::can`.
- No concurrent/atomic component is introduced: no `alignas(64)` layout, shard sizing or
  `std::memory_order` decision applies; the moved code is existing synchronous tool utility
  code and template glue.

## Goals / Non-Goals

**Goals:**

- Move the three headers, two compiled units and their tests into a single tool-only
  `tools/can-support` target (`nexigen_can_tool_support`) with namespace
  `nexigen::tools::can`, keeping the tool APIs/behavior and wire paths
  (`nexigen::wire::can`) intact.
- Remove `hw -> app` from includes and links, lower `hw` from rank 6 to rank 3, and keep
  every layering/link-graph/architecture-facts gate green with zero baseline rows.
- Keep the support layer usable by COM-free unit tests even when `NEXIGEN_BUILD_TOOLS=OFF`,
  and update installed surface, budgets, traceability, baselines and docs.

**Non-Goals:**

- No new library module, rank row or installed public headers; the tool-support target is
  build-tree/tool-only and is not installed.
- No change to `CanClient`/`CanToolOptions`/`EdsBinding` semantics, signatures, diagnostics,
  CLI output, `nexigen::wire::can` types or payload/JSON formats; no compatibility shim
  (no release tag; ADR 0021/0040/0043 follow this rule).
- No movement of `tools/detail/can_tool_common.hpp`, `CanPublisher`/`CanReceiver`/
  `CanTransmitter`/`CanTransport`/drivers (they stay `hw`), or canview's local
  `SessionEdsBinding` model (it is a separate JSON model).
- No other `hw` rank/edge refactors beyond replacing the removed `nexigen_app` link.

## Decisions

### D1. `tools/can-support` static target and `nexigen::tools::can` namespace

Create:

```
tools/can-support/CMakeLists.txt
tools/can-support/include/nexigen/tools/can/can_client.hpp
tools/can-support/include/nexigen/tools/can/can_tool_options.hpp
tools/can-support/include/nexigen/tools/can/eds_binding.hpp
tools/can-support/src/can_tool_options.cpp
tools/can-support/src/eds_binding.cpp
```

`CMakeLists.txt` defines `nexigen_can_tool_support` (`STATIC`) from the two `.cpp` files,
with `PUBLIC` include directory `tools/can-support/include` and `PUBLIC` links
`nexigen_core nexigen_hw_can nexigen_wire`. Under `NEXIGEN_ENABLE_COM=ON` it additionally
links `PUBLIC nexigen_app nexigen_com nexigen_hw_can_com` so `can_client.hpp`'s public
template dependencies propagate to tools and tests. The target stays COM-free-buildable
(the parser and `EdsBinding` need no COM).

Add `add_subdirectory(tools/can-support)` in top-level `CMakeLists.txt` immediately before
the `if(NEXIGEN_BUILD_TESTS) add_subdirectory(tests)` block, unconditionally; do not add it
from `tools/CMakeLists.txt` (which is included only under `NEXIGEN_BUILD_TOOLS`). This keeps
`nexigen_can_tool_options_tests` buildable in a `NEXIGEN_BUILD_TOOLS=OFF` tree while all
executables remain under the existing tools gate.

Namespace becomes `nexigen::tools::can` (consistent with
`tools/detail/can_tool_common.hpp`); hardware types stay in `nexigen::hw::can` and wire
types stay in `nexigen::wire::can`. The include path/namespace change is source-breaking
for library consumers, has no shim, and is recorded in ADR 0044/CHANGELOG. *Rejected:*
leaving the helpers in `hw` behind a detail/include gate — `hw` would still own CLI parser
code and `can_client` would still create `hw -> app`; *rejected:* keeping `hw::can`
namespace in tool-only headers — it lies about the module boundary and conflicts with the
existing `nexigen::tools::can` helpers.

### D2. Rank and dependency changes

Remove the three headers/units from `src/hw/can/CMakeLists.txt` and
`src/hw/can/com/CMakeLists.txt`, and remove `nexigen_app` from `nexigen_hw_can_com`'s
`target_link_libraries`. `nexigen_hw_can` continues to link `PUBLIC nexigen_core nexigen_wire`;
`nexigen_hw_can_com` keeps `PUBLIC nexigen_hw_can nexigen_com nexigen_chrono` and
`PRIVATE Threads::Threads`. Set `cmake/layering.tsv` `hw` rank to `3` (strictly above
`chrono`/`com` rank 2, `wire` 1, `core` 0; no edges to same-rank modules). `hw` header count
drops 21 -> 18; total headers 613 -> 610, public 570 -> 567, `src/` `.cpp` 244 -> 242;
direct module include edges 69 -> 68 with `hw -> app` absent. Tool targets stay outside the
layering table; `check_link_graph` already ignores tool libraries not in
`cmake/link-targets.tsv`, and `check_layering` only enforces the foreign-`detail` rule on
`tools/`.

### D3. Preserve the tool API/behavior contract

`CanToolOptions` keeps every field/type/default; `parse_tool_options` and `can_tool_usage`
keep their signatures, option grammar (`--channel`, `--app-id`, `--config`, `--embedded`,
`--json`, `--decode`, `--eds`, filters, virtual-bus fault flags), diagnostics and return
codes; `EdsBinding` keeps `channel`/`node`/`path` and `to_string`; `CanClient<Policy>`
keeps template parameters, static `create`, callbacks, publishers, status/loss counters,
shutdown and exit behavior. Include/namespace qualifiers inside the moved headers are
updated (`hw::can` / `wire::can` references remain fully qualified as needed); no wire or
descriptor type changes.

Update consumers:
`tools/nexigen-canmon/main.cpp` (`CanClient`, options/usage/EdsBinding),
`tools/nexigen-canrx/main.cpp`, `tools/nexigen-cantx/main.cpp`,
`tools/nexigen-canvbus/main.cpp`, `tools/nexigen-canrx-hw/main.cpp`,
`tools/nexigen-cantx-hw/main.cpp`; all CAN tool targets link `nexigen_can_tool_support`
(keeping existing `nexigen_hw_can_com`/`nexigen_app`/`nexigen_canopen_decode` links where
used). Test senders (`tests/hw/can/can_test_sender.cpp`,
`tests/hw/can/can_decode_sender.cpp`) update includes/namespace and link the support
target; their e2e/CLI scripts remain unchanged.

### D4. Tests, budgets and quality metadata

- Move `tests/hw/can/can_tool_options_test.cpp` -> `tests/tools/can_tool_options_test.cpp`
  (keep CTest name `nexigen_can_tool_options_tests`, link
  `nexigen_can_tool_support`, labels `tools;can`).
- Move `tests/hw/can/can_client_test.cpp` -> `tests/tools/can_client_test.cpp`, rename the
  CTest target/test to `nexigen_can_client_tests`, link `nexigen_can_tool_support` +
  `Threads::Threads`, labels `tools;can`; update every `quality/traceability.tsv` row that
  names the old test plus add the `tools/can-support` row bound to existing wire/hw/tool
  tests. Update `cmake/tidy-baseline.tsv` path row for the moved client test.
- Remove the `hw/can/com/can_client.hpp` row from `cmake/header-closure-budget.tsv` (stale
  row would fail `check_header_closure.py`); update `docs/agents/quality-gates.md` and
  `docs/agents/architecture-rules.md` 7.2/7.5 accordingly. Update
  `tests/quality/link_graph_gate_test.py` expected ownership map (drop the moved header or
  substitute another `hw/com` adapter) and add `tools/can-support` to the tool-support
  docs/rules.
- Configure baselines (`tests/quality/fixtures/configure-baseline-{com,nocom}.tsv`) must be
  regenerated from the configured trees; verify `nexigen_configure_equivalence`.
- Because moving two `.cpp` units changes the scored source sets of `hw` and `tools`,
  re-run both coverage tiers (`scripts/validate.sh --tier coverage` and
  `--tier coverage-com`, or the configured build trees) and update `quality/ratchet.tsv`
  rows only by measurement under the ADR 0010 rules; document any floor change in ADR 0044.
  Run `scripts/validate.sh --tier tidy` (pinned analyzer) to confirm the moved tidy baseline
  row still matches.
- Packaging: run `tests/packaging/smoke_test.sh` on a COM build; installed library headers
  no longer include the three paths, installed public count is 567 (source non-detail
  count), and `nexigen_can_tool_support` is not installed.

### D5. Documentation, specs and generated facts

- Add `openspec/specs/tools/can-support/spec.md` (synced from the delta before the
  traceability row is added) and modify `app/compile-surface` per the delta; leave the
  behavioral `hw/can/*` specs' requirements intact (they describe `CanClient` behavior, now
  implemented by the tool-support layer; update only references where prose says the
  header lives in `hw`). Write `docs/adr/0044-can-tool-support.md` with measured before/after
  edges/ranks/header counts and rejected alternatives.
- Update architecture docs across all four module tables plus mermaid: `hw` R6 -> R3,
  `hw` headers 21 -> 18, move `HW` node from rank6 to rank3 subgraph (rank6 keeps `exec`),
  remove `HW --> APP` (68 edges), update prose (`CanClient` now in `tools/can-support`,
  `nexigen_hw_can_com` adds only `CanPublisher`/`CanReceiver`/`CanTransmitter`), update
  `docs/agents/architecture-rules.md` current-ranks block and rule 3.7/refinement log,
  `docs/agents/quality-gates.md` header-closure text, `docs/articles/hw/can.md`, `TODO.md`,
  the follow-up issue, `CHANGELOG.md`, and run
  `python3 cmake/check_architecture_docs.py --root . --write` after syncing the new spec/ADR
  so all five facts blocks update (capabilities 195, requirements/scenarios + new delta,
  ADRs 42, headers 610/567/43, source_cpp 242, archived_changes unchanged until archive).

## Risks / Trade-offs

- **Source-breaking include path and namespace move** → no release exists and ADR 0021/0040
  forbid shims; all in-repo consumers/tests/docs are updated in one change and old paths are
  checked absent. External tool consumers must adapt; kept out of the installed library
  surface, so library ABI does not change.
- **`hw` rank drops below `app`/`exec`/`recorder`/`synchro`** → only legal because `hw` no
  longer includes them; `check_layering`/`check_link_graph` enforce the strict lower-rank
  rule and fail if a future `hw` header reintroduces `app`/`exec`/etc.
- **Support target availability with tools/tests options** → top-level CMake adds
  `tools/can-support` before tests and independently of `NEXIGEN_BUILD_TOOLS`; verify both
  COM-free and COM configurations. If `NEXIGEN_BUILD_TESTS=OFF` and tools ON, tools still
  link it.
- **Coverage/tidy/configure-baseline churn** → moving source files can change `hw`/`tools`
  coverage buckets and tidy path keys; tasks require re-running measured coverage tiers,
  tidy and configure equivalence and updating ratchets only with evidence. If lowering a
  ratchet floor is needed, record it in ADR 0044; otherwise raise/adjust to measured values.
- **`can_tool_options.cpp` uses `nlohmann/json.hpp`** → keep the JSON parser in the compiled
  support `.cpp`, not in tool headers; the support target links `nexigen_core` which
  supplies `JSON_NOEXCEPTION=1` and the pinned nlohmann target. No public JSON-free budget
  list changes are expected; confirm `check_json_free`.

## Migration Plan

1. Create `tools/can-support` files/target and top-level CMake wiring; move the three
   headers/two cpp units and update tool/test includes, namespace aliases and links.
2. Remove old `hw` ownership/sources and `nexigen_app` link; set `hw` rank 3; verify
   `check_layering`/`check_link_graph`.
3. Move/rename unit tests, update test senders, traceability, tidy baseline, link-graph test
   fixture and configure baselines; build and run COM-free and COM tests.
4. Update specs (`tools/can-support` new, `app/compile-surface` modified), ADR 0044,
   architecture docs/diagram/facts, rules, quality-gates, article, TODO/issue and CHANGELOG.
5. Run static gate ladder, packaging smoke, tidy, both coverage tiers, full
   Debug/Release/TSan/ASan test matrices and `graphify update .`; archive after review.
   Rollback is a single revert; no runtime/binary-format migration.

## Verification note

The required ASan/UBSan matrix also exposed a pre-existing signed-overflow UB in
`include/nexigen/metrics/sharded_scalar.hpp`: `ShardedScalar::observe()` and `take()`
aggregated `std::int64_t` shards with signed `+`. The implementation now uses an
`add_wrapped` helper with unsigned bit-cast arithmetic for `std::int64_t` (plain arithmetic
otherwise), matching the existing `metrics/counter-gauge` wrap contract; defined behavior,
API and hot-path call shape are unchanged (ADR 0044 D7).
