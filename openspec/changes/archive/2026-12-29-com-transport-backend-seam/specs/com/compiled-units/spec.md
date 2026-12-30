# Spec Delta

## REMOVED Requirements

### Requirement: A com transport header may depend on the transport and keeps its bodies inline

**Reason**: The public COM facade is now transport-free; transport headers/bodies move into a private compiled backend selected by `NEXIGEN_COM_BACKEND`, so no installed header may include or depend on iceoryx2.
**Migration**: Implement transport mechanics in `src/com/backend/<backend>/` behind the transport-neutral facade ABI; installed `nexigen::com` headers keep the public API over opaque handles and raw byte views. Default `iceoryx2` backend preserves behavior; `stub` proves compile/link replacement.

## MODIFIED Requirements

### Requirement: A com vocabulary header carries neither the transport nor the JSON parser

Every installed `com` header is vocabulary: it SHALL NOT include or reach `iox2/iceoryx2.hpp` or `nlohmann/json.hpp`. Its serialization surface SHALL be declared with `<nlohmann/json_fwd.hpp>` and defined in a compiled unit under `src/com/`; transport mechanics SHALL be reached only through the private compiled backend seam.

#### Scenario: Error remains cheap

- **WHEN** `com/pubsub/error.hpp` is included standalone
- **THEN** its preprocessed output contains neither an `iox2` nor an `nlohmann/json.hpp` include, and its standalone time is at most 0.45 s (the `<format>` standard header alone costs 0.37 s with GCC 15.2; the vocabulary keeps its mandated `std::formatter`)

#### Scenario: EventId does not drag the transport

- **WHEN** `com/event/event_id.hpp` is included standalone
- **THEN** no `iox2` header or token is present and the standalone time is at most 0.45 s (the `<format>` floor; the transport value is built in the compiled backend)

#### Scenario: Serialization still works

- **WHEN** a consumer serializes and parses a vocabulary type with `to_json`/`from_json`
- **THEN** the output is byte-identical to before the change and the program links `nexigen::com`

### Requirement: Non-template com bodies are compiled

Non-template, non-`constexpr`, non-trivial functions and serialization definitions declared in installed `com` headers SHALL be defined in compiled units under `src/com/`, not inline. `constexpr` enum helpers (`to_string`/`from_string`, the `EnumTraits` table) and trivial accessors stay visible (mandate 9); transport-dependent definitions SHALL live only in backend units.

#### Scenario: The plain headers have no inline bodies

- **WHEN** a plain `com` header and the private error-mapping declarations are inspected
- **THEN** their non-template operations are declared transport-neutrally and defined under `src/com/` or `src/com/backend/`, not inline in installed headers

#### Scenario: The constexpr enum helpers stay inline

- **WHEN** `com/pubsub/loss_reason.hpp` is inspected
- **THEN** `to_string`/`from_string` and the `EnumTraits` table are inline so `core::enum_name` stays `constexpr`, while `to_json`/`from_json` are declared and defined in `src/com/pubsub/loss_reason.cpp`

#### Scenario: The COM-optional helpers stay inline

- **WHEN** `com/pubsub/service_naming.hpp` is inspected
- **THEN** `run_id_from_env` and `run_scoped_service` stay inline (the COM-optional telemetry daemon configs call them in header default member initializers), while the com-only `video_stream_service*` helpers are defined in `src/com/pubsub/service_naming.cpp`

#### Scenario: The library archive provides them

- **WHEN** a program includes a vocabulary or facade header and uses the declared operation
- **THEN** it links against `nexigen::com` and resolves the definition from the archive or the selected compiled backend

### Requirement: The group of every com header is declared and checked

The repository SHALL list every installed `com` header in one tracked group table with group `vocabulary`; no installed `com` header may be classified transport or reach iceoryx2/`nlohmann/json.hpp`. The check SHALL fail when a header is unlisted, when any public header reaches a heavy dependency, or when a row is stale.

#### Scenario: A vocabulary header that includes the transport fails

- **WHEN** `com/pubsub/service_naming.hpp` adds `#include <iox2/iceoryx2.hpp>`
- **THEN** the check fails and prints the include chain to the offending include

#### Scenario: An unlisted header fails

- **WHEN** a new header appears under `include/nexigen/com/` without a group row
- **THEN** the check fails and names the header

#### Scenario: A transport header is not reported

- **WHEN** `com/pubsub/subscriber.hpp` is inspected after the facade migration
- **THEN** it is vocabulary, reaches neither iceoryx2 nor `nlohmann/json.hpp`, and the gate reports 64 rows all vocabulary with zero transport rows

## ADDED Requirements

### Requirement: The com transport backend is a private compiled implementation

Transport-facing bodies SHALL live only in private compiled backend units under `src/com/backend/`, selected at configure time by `NEXIGEN_COM_BACKEND` (`iceoryx2` default; explicit `stub` for seam smoke). Installed public headers SHALL contain no transport types or inline transport bodies; public templates SHALL use opaque handles and raw byte views over the backend ABI.

#### Scenario: Public transport headers stay transport-free

- **WHEN** installed `com` headers and the logging service-shape helper are inspected
- **THEN** they contain no `<iox2/...>` include, `iox2::` type, `namespace iox2` block or inline transport call, and all transport work goes through the private compiled seam

#### Scenario: Private backend closure is bounded

- **WHEN** backend sources and the public header graph are checked
- **THEN** only `src/com/backend/` units and backend-specific tests include iceoryx2, no public header reaches it, and header closure budgets do not grow
