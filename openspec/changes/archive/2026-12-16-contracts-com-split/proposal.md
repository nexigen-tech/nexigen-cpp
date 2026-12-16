# Proposal

## Why

`contracts` is meant to be the lowest shared vocabulary of plain lifecycle and recovery
payloads, but it still depends on `com` in two ways:

- `include/nexigen/contracts/application_state.hpp` includes `com/pubsub/*` and
  `com/event/event.hpp` and defines `ApplicationStateReporter` (behavior wrapping
  `com::EventNotifier`), plus `application_state_service` (a pure name helper).
- `group_state_payload.hpp`, `recovery_notification.hpp`, `trigger_request.hpp` and
  `trigger_response.hpp` include `com/concepts/message_concept.hpp` only to assert
  `com::concepts::Message`, which is already an alias of `core::concepts::Message`.

As a result `nexigen_contracts` links `nexigen_com` under COM, five headers are installed
only when COM is enabled, the include graph carries `contracts -> com`, and the module sits
at rank 3 despite depending only on `core` once the COM behavior is separated. The TODO
follow-up `contracts-com-split` asks for the COM-dependent part to be separated from the
remaining `contracts` vocabulary so `contracts` no longer depends on `com`.

The split also removes the last semantic leak in the shared vocabulary: payloads stay
transport-neutral (`core::concepts::Message` and `nlohmann` JSON declarations only), while
COM behavior lives in the COM-gated `sm` module where `RootLifecycleClient` already uses it.

## What Changes

- **Make `contracts` core-only and rank 1.** Replace the four
  `<nexigen/com/concepts/message_concept.hpp>` includes and `com::concepts::Message`
  assertions in the payload headers with `<nexigen/core/concepts/message_concept.hpp>` and
  `core::concepts::Message` (same true constraint, no representation change).
  `src/contracts/CMakeLists.txt` drops `if(NEXIGEN_ENABLE_COM) target_link_libraries(
  nexigen_contracts PUBLIC nexigen_com)` and the COM-gated header list; all 18 remaining
  contracts headers are listed unconditionally and installed in COM-free packages too.
  `cmake/layering.tsv` ranks `contracts` at 1 (only `core` below; every consumer is >= 4).
- **Relocate the COM behavior.** Delete `include/nexigen/contracts/application_state.hpp`.
  Move `ApplicationStateReporter` (with its `to_string`/`std::formatter`, `create`,
  `report`, `last_state`) to `include/nexigen/sm/application_state_reporter.hpp` in
  namespace `nexigen::sm`; move the pure `application_state_service(std::string_view)` name
  helper to `include/nexigen/contracts/app_state.hpp` in `nexigen::contracts`.
  `src/sm/CMakeLists.txt` adds the new header to `nexigen_sm`'s `PUBLIC FILE_SET HEADERS`.
- **Update consumers and links.** `app/detail/application_impl.hpp` includes the `sm` header
  and `nexigen_app` links `nexigen_sm` under COM; `sm/root_lifecycle.{hpp,cpp}` use
  `nexigen::sm::ApplicationStateReporter`; `src/exec/state/state_client.cpp` uses
  `nexigen_contracts::application_state_service` from `app_state.hpp` (and the unused
  `contracts/application_state.hpp` include leaves `state_client.hpp`);
  `tools/nexigen-phmd`, `tools/nexigen-traced`, `examples/integration/simulation_suite` and
  the COM-gated tests update include/namespace and target links. `contracts -> com` leaves
  the include graph and `app -> sm` is added (direct module edges stay 68).
- **Update tests, packaging, coverage and docs.** Update
  `tests/contracts/payload_golden_test.cpp` (remove the COM-guarded application_state
  include; test `application_state_service` unconditionally; keep layout/JSON/identity
  goldens unchanged), traceability rows, packaging smoke expectations, configure
  baselines, coverage ratchet measurements, ADR 0045, architecture docs/tables/mermaid/facts
  (contracts R1 with 18 headers, sm R4 with 15; diagram 68 edges, no `CON --> COM`, add
  `APP --> SM`), architecture rules and `TODO.md`/`CHANGELOG.md`.

**Performance, latency, time and memory-allocation impact:** none on runtime/hot paths.
No wire layout, payload size/alignment, JSON/`to_string`/formatter, identity, allocation
or 0 ns hot-path latency changes. COM-free `nexigen_contracts` no longer links the
`nexigen_com` archive (lighter COM-free consumers); moving the header-only reporter to `sm`
does not add runtime code or allocation. Header-count totals stay 610/567; no C++ ABI
change for payloads.

## Capabilities

### New Capabilities

None. The change is a split of existing contracts behavior and location; behavior
requirements stay in their existing capabilities.

### Modified Capabilities

- `contracts/shared-contracts`: the dependency requirement becomes core-only (no `com`
  headers/link), the module is ranked 1, and all contracts headers compile and install with
  COM both ON and OFF while payload representation and wire compatibility stay unchanged.
- `exec/application-state`: the readiness reporting client API is now provided by
  `nexigen::sm::ApplicationStateReporter` in `<nexigen/sm/application_state_reporter.hpp>`
  (behavior and diagnostics unchanged).

## Impact

Files: `include/nexigen/contracts/{application_state.hpp (removed), app_state.hpp,
group_state_payload.hpp, recovery_notification.hpp, trigger_request.hpp, trigger_response.hpp}`,
`include/nexigen/sm/application_state_reporter.hpp` (new), `include/nexigen/sm/root_lifecycle.{hpp,cpp}`,
`include/nexigen/app/detail/application_impl.hpp`, `src/contracts/CMakeLists.txt`,
`src/sm/CMakeLists.txt`, `src/exec/state/state_client.cpp`, `include/nexigen/exec/state/state_client.hpp`,
`src/app/CMakeLists.txt`, `tools/nexigen-phmd/main.cpp`,
`tools/nexigen-traced/trace_daemon_session.hpp`, `tools/CMakeLists.txt`,
`examples/integration/simulation_suite/sim_common.hpp`, `tests/contracts/payload_golden_test.cpp`,
COM-gated exec/tracing/contracts tests and `tests/CMakeLists.txt`, `cmake/layering.tsv`,
`tests/quality/fixtures/configure-baseline-*.tsv`, `quality/ratchet.tsv`, `quality/traceability.tsv`,
`openspec/specs/contracts/shared-contracts/spec.md`, `openspec/specs/exec/application-state/spec.md`,
`docs/architecture.md`, `docs/project-overview*.md`, `docs/project-brief.md`,
`docs/agents/architecture-rules.md`, `docs/adr/0045-*.md`, `TODO.md`, `CHANGELOG.md`.
No new module, wire format, allocation or runtime dependency is added.
