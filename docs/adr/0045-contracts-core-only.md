# ADR 0045 — Core-only rank-1 `contracts` and COM-gated readiness reporter

- **Status:** Accepted
- **Date:** 2026-12-16
- **Scope:** `include/nexigen/contracts/` (18 headers; removed
  `application_state.hpp`), `include/nexigen/sm/application_state_reporter.hpp`
  (new), `include/nexigen/sm/root_lifecycle.{hpp,cpp}`,
  `include/nexigen/app/detail/application_impl.hpp`,
  `include/nexigen/exec/state/state_client.hpp`, `src/contracts/CMakeLists.txt`,
  `src/sm/CMakeLists.txt`, `src/app/CMakeLists.txt`, `src/exec/state/state_client.cpp`,
  `src/sm/root_lifecycle.cpp`, tools/examples/tests consumers, `cmake/layering.tsv`,
  configure baselines, quality metadata, docs and specs
- **Change:** `openspec/changes/contracts-com-split`
- **Specs:** `contracts/shared-contracts`, `exec/application-state`
- **Gates:** `cmake/check_layering.py`, `cmake/check_link_graph.py`,
  `cmake/check_module_namespace.py`, `cmake/check_public_surface.py`,
  `cmake/check_json_free.py`, `cmake/check_header_closure.py`,
  `cmake/check_build_budget.py`, `cmake/check_architecture_docs.py`,
  `cmake/check_traceability.py`, `cmake/check_vocabulary.py`,
  `tests/packaging/smoke_test.sh`
- **Follows:** ADR 0015, ADR 0017, ADR 0021, ADR 0040, ADR 0044

## Context

`contracts` is the shared vocabulary of plain lifecycle and recovery payloads,
but it still depended on `com` in two ways:

1. `include/nexigen/contracts/application_state.hpp` included `com` pubsub/event
   headers and defined the behavioral `ApplicationStateReporter`, alongside the
   pure `application_state_service(std::string_view)` name helper. This forced
   `nexigen_contracts` to link `nexigen_com` under COM and gated five headers
   (`application_state.hpp`, `group_state_payload.hpp`,
   `recovery_notification.hpp`, `trigger_request.hpp`, `trigger_response.hpp`)
   so a COM-free package did not install them.
2. Four payload headers included `<nexigen/com/concepts/message_concept.hpp>`
   only for `com::concepts::Message<T>`, which is already an alias of
   `core::concepts::Message<T>`.

Measured before the change: `contracts` was rank 3 with 19 headers, direct
edges `{core, com}`, and no module below rank 4 consumed it. The module could
not be lower than rank 3 while depending on `com` (rank 2); `sm` already linked
`nexigen_contracts`, `nexigen_com`, `nexigen_runtime` and used the reporter.

## Decision

### D1. Make `contracts` core-only, unconditional and rank 1

The four payload headers include `<nexigen/core/concepts/message_concept.hpp>`
and assert `core::concepts::Message<T>`; every payload layout, `to_string`,
formatter and JSON definition is unchanged. `src/contracts/CMakeLists.txt`
links only `nexigen_core` and lists all 18 remaining headers unconditionally in
its public `FILE_SET HEADERS`. `application_state_service` moves into
`include/nexigen/contracts/app_state.hpp` in namespace `nexigen::contracts`,
keeping its `Nexigen/EM/State/<app_name>` output.
`include/nexigen/contracts/application_state.hpp` is deleted; `cmake/layering.tsv`
ranks `contracts` at 1 (core-only vocabulary). The module now compiles and
installs all 18 headers with `NEXIGEN_ENABLE_COM` both ON and OFF, and the
`contracts -> com` include/link edge is gone. No shim is added for the removed
path (no release exists; ADR 0021/0040/0043/0044 policy).

### D2. Move COM behavior to `nexigen::sm::ApplicationStateReporter`

`include/nexigen/sm/application_state_reporter.hpp` contains the
`ApplicationStateReporter` class moved verbatim (static `create`, move
operations, `report`, `last_state`, `to_string`, free helper and
`std::formatter`) into namespace `nexigen::sm`, including the `com` headers and
`contracts/app_state.hpp`. `src/sm/CMakeLists.txt` adds the header to
`nexigen_sm`'s public `FILE_SET HEADERS` (14 -> 15 headers); `sm` remains
COM-gated as a whole.

Consumers update include paths and the reporter namespace:
`include/nexigen/app/detail/application_impl.hpp` (+ `nexigen_sm` in
`nexigen_app`'s COM link list), `sm/root_lifecycle.{hpp,cpp}`,
`tools/nexigen-phmd`, `tools/nexigen-traced`, the simulation-suite example and
COM-gated tests. `src/exec/state/state_client.cpp` includes
`contracts/app_state.hpp` for the pure service-name helper and the unused
`contracts/application_state.hpp` include leaves `state_client.hpp`.
`app -> sm` is added to the module graph (legal rank 5 > 4), while
`contracts -> com` is removed; total direct module edges stay 68. Header totals
remain 610 (567 public + 43 detail); `contracts` owns 18 headers and `sm` 15.

### D3. Tests, packaging, configure baselines and traceability

`tests/contracts/payload_golden_test.cpp` no longer needs the COM-guarded
application_state include and tests `application_state_service` in both COM
modes; the COM build pins the same transport type identity with a source-level
`-frtti` option (the test no longer links `nexigen_com` transitively). All
payload layout/text/JSON/identity goldens and the reporter behavior/diagnostics
tests pass unchanged. `quality/traceability.tsv` binds the modified
capabilities to the existing contracts, layering/link-graph/install-surface and
reporter tests. `tests/quality/fixtures/configure-baseline-{com,nocom}.tsv` are
regenerated from the configured trees; packaging smoke passes on both a COM
build (18 contracts headers, 15 `sm` headers, no old path) and a COM-free build
(18 contracts headers, no `sm` headers), including installed-header
self-compilation.

### D4. Coverage ratchet adjustment

Both coverage tiers were re-run after the move because the reporter header
lines leave the `contracts` source bucket and enter `sm`; all tests pass in both
trees. Measured after the change:
 
| module | without COM | with COM |
|---|---:|---:|
| `contracts` | 100.0 % (222/222) | 100.0 % (222/222) |
| `sm` | — | 97.0 % (1040/1072) |
| `hw` | 73.5 % (139/189) | 82.7 % (598/723) |
| TOTAL | 95.7 % (27481/28717) | 95.1 % (39400/41451) |

`quality/ratchet.tsv` is updated by measurement under ADR 0010: the
`coverage.module sm` floor and target lower from 97.1 to 97.0 because the
moved header adds its failure-path lines to `sm`; `coverage.module.com hw`
lowers from 82.8 to 82.7 on measurement (target 88.0 on 2027-03-31 stays);
`coverage.module.com contracts` rises from 99.2 to 100.0 now that the reporter
formatter leaves the bucket. The two decreases are accepted because this ADR
names both gates; `coverage.total`, `coverage.module contracts` and all other
branch/file ceilings are unchanged. `cmake/check_build_budget.py` remains green
with 567 public headers and unchanged shrink-only ceilings; the pinned
clang-tidy run has no stale baseline rows from the move.

### D5. Documentation, specs and generated facts

The modified requirements in `contracts/shared-contracts` and
`exec/application-state` are synced to `openspec/specs/`. `docs/architecture.md`
(module table, prose, mermaid map: `CON` under rank 1, no `CON --> COM`, new
`APP --> SM`, 68 edges), `docs/project-overview.md`,
`docs/project-overview-rus.md`, `docs/project-brief.md` and
`docs/agents/architecture-rules.md` (ranks, rule 2.2, refinement log) are
updated; the generated facts blocks record 43 ADRs while header totals stay
610/567. `TODO.md` marks `contracts-com-split` done and `CHANGELOG.md` records
the source-breaking move/no-shim decision.

## Consequences

- `contracts` is a true rank-1 leaf above `core`: it cannot grow a `com`
  dependency without failing the layering/link-graph gates, and COM-free
  packages receive the complete 18-header vocabulary.
- `ApplicationStateReporter` is reachable only through the COM-gated `sm`
  target; existing COM consumers link `nexigen_sm` (directly or transitively)
  and the pure service-name helper stays available to `exec` without adding an
  `exec -> sm` edge.
- The source-breaking header/namespace move has no compatibility shim; a
  future release that wants compatibility would need a recorded shim budget row
  and an ADR.
