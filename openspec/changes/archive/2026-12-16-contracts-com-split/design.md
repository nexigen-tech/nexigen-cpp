# Design

## Context

See `proposal.md` — Why. Facts measured at the start of this change:

- `contracts` is a STATIC target (`nexigen_contracts`, rank 3) with 19 headers under
  `include/nexigen/contracts/`. `src/contracts/CMakeLists.txt` links `nexigen_core` and,
  under `NEXIGEN_ENABLE_COM`, links `nexigen_com` and installs five extra headers:
  `application_state.hpp`, `group_state_payload.hpp`, `recovery_notification.hpp`,
  `trigger_request.hpp`, `trigger_response.hpp`.
- Only `application_state.hpp` includes `com` behavioral headers
  (`com/pubsub/error.hpp`, `com/event/event.hpp`, `com/pubsub/node.hpp`,
  `com/pubsub/service_name.hpp`); the other four include only
  `com/concepts/message_concept.hpp`, whose `com::concepts::Message` is already an alias of
  `core::concepts::Message`. `application_state.hpp` defines the pure
  `application_state_service()` name helper plus the COM behavior `ApplicationStateReporter`
  (used by `app/detail/application_impl.hpp`, `sm/root_lifecycle.hpp`, `tools/nexigen-phmd`,
  `tools/nexigen-traced`, `examples/integration/simulation_suite/sim_common.hpp` and
  COM-gated tests; `src/exec/state/state_client.cpp` uses only the service-name helper).
- `contracts` direct edges are `core` and `com`; total direct module edges are 68.
  `sm` (rank 4, COM-gated target) already links `nexigen_contracts`, `nexigen_com` and
  `nexigen_runtime`; `app` (rank 5) already links `nexigen_com` and `nexigen_phm` under COM;
  no module below rank 4 depends on `contracts`.
- No concurrent/atomic component is touched: there is no `alignas(64)`, shard sizing or
  `std::memory_order` decision in this change; the reporter is cold-path event behavior,
  moved without changing its implementation.
- `openspec/specs/contracts/shared-contracts/spec.md` currently allows `com` payload concept
  headers and notes `application_state.hpp`; `exec/application-state` owns the reporting API
  requirements; `docs/architecture.md` lists `contracts` at R3 with 19 headers and
  `ApplicationStateReporter` among its key types, with diagram edges `CON --> COM` and
  `CON --> CORE`.

## Goals / Non-Goals

**Goals:**

- Make `contracts` a rank-1, core-only vocabulary: no `com` include/link, all 18 contracts
  headers pure and installed in both COM and COM-free builds, `nexigen_contracts` links
  only `nexigen_core`.
- Move `ApplicationStateReporter` to the COM-gated `sm` module
  (`include/nexigen/sm/application_state_reporter.hpp`, namespace `nexigen::sm`) while
  keeping its API/diagnostics/behavior identical, and keep the pure service-name helper in
  `contracts/app_state.hpp`.
- Keep the module include graph at 68 edges (`contracts -> com` removed; `app -> sm` added),
  update ranks to legal truthful values, and keep all gates/tests/packaging/docs coherent.

**Non-Goals:**

- No payload layout, JSON, `to_string`, formatter, wire identity or behavior changes for any
  `contracts` type; no new serialization/transport abstraction.
- No new module, no relocation of other contracts payloads, no change to `com` concept alias.
- No compatibility shims (no release tag; ADR 0021/0040/0043 policy) for the removed
  `contracts/application_state.hpp` path or the moved reporter namespace.
- No unrelated rank changes (`sm` stays 4, `app` stays 5, `exec` 6, `contracts` lowers 3 -> 1).

## Decisions

### D1. Pure contracts: core concept, unconditional install, rank 1

In `group_state_payload.hpp`, `recovery_notification.hpp`, `trigger_request.hpp` and
`trigger_response.hpp`, replace `<nexigen/com/concepts/message_concept.hpp>` with
`<nexigen/core/concepts/message_concept.hpp>` and use `static_assert(core::concepts::Message<T>)`
(the same constraint; `com::concepts::Message` remains an alias for com users). Keep all
payloads/enums byte-for-byte and their JSON declarations/definitions unchanged.

`src/contracts/CMakeLists.txt` keeps `target_link_libraries(nexigen_contracts PUBLIC nexigen_core)`
and removes the COM-gated `nexigen_com` link and the conditional five-header file set;
list the remaining 18 headers unconditionally. `application_state.hpp` is deleted;
`application_state_service(std::string_view)` moves to `include/nexigen/contracts/app_state.hpp`
(free helper serving `AppState`), with no namespace change for the helper. Set
`cmake/layering.tsv` `contracts` rank `3 -> 1` (only `core` below; all consumers rank >= 4;
no rank-1 module includes contracts). Header totals remain 610 (567 public + 43 detail),
`contracts` headers 19 -> 18; `source_cpp` and tool counts unchanged.

### D2. COM behavior moves to `nexigen::sm::ApplicationStateReporter`

Create `include/nexigen/sm/application_state_reporter.hpp` with namespace `nexigen::sm`
and class `ApplicationStateReporter` moved verbatim from `application_state.hpp` (static
`create`, move operations, `report`, `last_state`, `to_string`, free `to_string`,
`std::formatter`), including `com` headers and `contracts/app_state.hpp`. Add the header to
`src/sm/CMakeLists.txt` `PUBLIC FILE_SET HEADERS`; `nexigen_sm` already links
`nexigen_contracts`, `nexigen_com`, `nexigen_runtime` and is COM-gated as a whole.

Consumers updated: `include/nexigen/app/detail/application_impl.hpp` (include `sm` header
and use `nexigen::sm::ApplicationStateReporter`; add `nexigen_sm` to `nexigen_app`'s COM
link list), `include/nexigen/sm/root_lifecycle.hpp` + `src/sm/root_lifecycle.cpp` (own
namespace), `src/exec/state/state_client.cpp` (include `contracts/app_state.hpp`, call
`nexigen::contracts::application_state_service`; remove unused application_state include
from `include/nexigen/exec/state/state_client.hpp`), `tools/nexigen-phmd/main.cpp` and
`tools/nexigen-traced/trace_daemon_session.hpp` (+ `nexigen_sm` link in `tools/CMakeLists.txt`),
`examples/integration/simulation_suite/sim_common.hpp` (+ link if the target does not get
`nexigen_sm` transitively via COM `nexigen_app`), and COM-gated tests
(`tests/exec/em_orchestration_test.cpp`, `state_client_test.cpp`, `suite_control_test.cpp`,
`tests/tracing/trace_daemon_test.cpp`, `tests/contracts/payload_golden_test.cpp`) with
explicit `nexigen_sm` links where they name the reporter. `payload_golden_test.cpp`
removes the `#if defined(NEXIGEN_CONTRACTS_COM)` guard around the now-pure
`application_state_service` check and keeps the COM typeid guard; `nexigen_contracts_tests`
links `nexigen_contracts` (plus `nexigen_sm` only if it references the reporter).

### D3. Include graph and privacy

After D1/D2: `contracts` out-edges = `core` only; `app` gains `sm` as an out-edge (rank 5
> rank 4 legal); `sm` keeps its existing `{core, runtime, com, contracts}` edges; `exec`
keeps `contracts` (no new `exec -> sm` edge because `state_client.cpp` uses the pure
`app_state.hpp` helper); total direct module edges stay 68 (one removed, one added).
`cmake/link-targets.tsv` does not change (no target added/removed);
`cmake/layering.tsv` only changes `contracts` rank and note; `check_layering.py` and
`check_link_graph.py` pass with zero baseline rows. `check_module_namespace.py` validates
the new `nexigen::sm` header. Update `tests/quality/link_graph_gate_test.py` only if its
fixtures mention the moved ownership (no `contracts/application_state.hpp` ownership
assertion exists currently).

### D4. Tests, packaging, coverage and docs metadata

- `tests/contracts/payload_golden_test.cpp` keeps every payload layout/JSON/identity golden;
  it now compiles the pure payloads without `com` includes and tests the service helper in
  both COM modes. Existing reporter behavior tests move namespace/include and keep all
  assertions; CAN/SM/PHM/tracing/canmon e2e/CLI behavior is unchanged.
- Packaging: `nexigen_contracts` installs all 18 headers in both COM builds (`contracts`
  count 18; `sm` gains one header, count 15); COM packaging smoke test still checks per-
  module installed-vs-source counts and installed-header self-compilation; verify a
  COM-free install includes every contracts header and still excludes `sm` (gated module).
- Re-run both coverage tiers (`--tier coverage` and `--tier coverage-com`): moving
  `application_state_reporter.hpp` lines from the `contracts` bucket to `sm` changes their
  coverage percentages; update `quality/ratchet.tsv` only by measurement per ADR 0010 and
  record any floor decision in ADR 0045. Re-run `check_build_budget.py` (public headers
  567, header ratio unchanged; closure metrics may only shrink — if a ceiling drops, lower
  `quality/build-budget.tsv` in the same change) and check tidy/config baselines.
  Configure baseline fixtures regenerate because `nexigen_contracts` link list loses
  `nexigen_com` and `nexigen_app` gains `nexigen_sm` under COM.
- Docs/specs: sync the two modified capability delta files (`contracts/shared-contracts`,
  `exec/application-state`) at archive; update `docs/architecture.md` module rows (`contracts`
  R1 headers 18, `sm` R4 headers 15), prose/contracts section (core-only, no com, rank 1,
  reporter in sm), mermaid map (move `CON` from rank3 to rank1 subgraph, remove `CON --> COM`,
  add `APP --> SM`; 68 edges); `docs/project-overview.md` rows (`contracts` R1 18,
  `sm` R4 15); `docs/project-brief.md` rank/description; `docs/project-overview-rus.md`
  R1/R3/R4 lists; `docs/agents/architecture-rules.md` current ranks block and rule 2.2
  (contracts depends only core; COM behavior in gated module) + refinement log; new ADR 0045;
  `TODO.md` mark `contracts-com-split` done; `CHANGELOG.md`; `quality/traceability.tsv`
  update `exec/application-state` and `contracts/shared-contracts` rows if needed. Run
  `python3 cmake/check_architecture_docs.py --root . --write` to refresh facts blocks
  (new ADR count 43; contracts/sm header counts unchanged totals; capabilities/requirements
  counts only if specs are synced later — during apply keep main specs in sync before
  traceability/validate as needed).

## Risks / Trade-offs

- **Namespace/include break for `ApplicationStateReporter` and removal of
  `contracts/application_state.hpp`** → no release tag and no shims policy; every in-repo
  consumer, example, test, tool and doc is updated in one change; verify old path/namespace
  is absent from `include/`, `src/`, `tools/`, `examples/`, `tests/` (except historical
  ADR/CHANGELOG references).
- **COM-free package surface changes** → all 18 contracts headers are now pure and installed
  unconditionally; packaging gate expects installed-vs-source per-module equality in COM
  and a valid subset in COM-free; confirm both builds install/compile headers and `sm`
  remains COM-only.
- **`app -> sm` module edge added** → legal rank 5 > 4; `tree` stays acyclic; app's COM
  target links `nexigen_sm`; non-COM app target does not reference the reporter header;
  check link-graph gate with zero baseline.
- **Rank lowering 3 -> 1** → legal only while contracts has no dependencies beyond core;
  `check_layering` fails any future upward include; docs parity gate keeps tables/diagram
  consistent.
- **Coverage bucket movement** → run both coverage tiers and update ratchet by measurement;
  do not lower floors without ADR 0010-recorded justification.
- **COM-gated tests/tools need `nexigen_sm` link** → update tests/CMakeLists and
  tools/CMakeLists and verify Debug/Release/TSan/ASan; examples via transitive app link or
  explicit target link.

## Migration Plan

1. Replace com concept includes in four payload headers; move `application_state_service`
   into `app_state.hpp`; create `sm/application_state_reporter.hpp`; delete
   `contracts/application_state.hpp`; update contracts/sm CMake ownership, links and rank 1.
2. Update app/sm/exec/tools/examples/tests includes, namespaces and target links.
3. Update payload golden test, traceability, packaging checks, configure baselines and
   measure coverage/build-budget/tidy.
4. Update specs/docs/diagram/facts, ADR 0045, rules, TODO and CHANGELOG.
5. Run static gates, packaging smoke (COM and COM-free), both coverage tiers, tidy, full
   Debug/Release/TSan/ASan test matrices, `graphify update .`, `openspec validate`, then
   archive. Rollback is a single revert; no runtime or binary format migration.
