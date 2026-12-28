# contracts/shared-contracts Specification

## Purpose

Defines the `contracts` module: the lowest-level home of the plain message
payloads and enums that more than one of `exec`, `sm`, `phm`, `app` and
`tracing` must speak, so that those modules depend on a shared vocabulary and
not on each other.

## Requirements

### Requirement: Shared lifecycle and recovery payloads live in a contracts module

The `contracts` module SHALL own every payload type and enum that is sent between
two or more of `exec`, `sm`, `phm`, `app` and `tracing` for application state,
state commands and acknowledgements, root-state queries, recovery requests,
responses, acknowledgements and notifications, group state, and state triggers.
Each public type SHALL live in its own header under `nexigen/contracts/` and in
namespace `nexigen::contracts`.

#### Scenario: A state payload resolves from contracts

- **WHEN** a translation unit includes the contracts header for the state acknowledgement payload and names `nexigen::contracts::StateAck`
- **THEN** it compiles without including any `exec`, `sm`, `phm` or `app` header

#### Scenario: Each payload has its own header

- **WHEN** the contracts include directory is listed
- **THEN** the 23 public headers comprise one payload header per type or enum plus the frozen vocabulary helpers `recovery_name_length.hpp` and `root_function_group.hpp` (which declare constants/helpers, not payload types)

### Requirement: Contracts depend only on core and payload concepts

`contracts` headers SHALL include only the C++ standard library, `nexigen/core/`
headers (including `core::concepts::Message`), and sibling `nexigen/contracts/` headers;
they SHALL NOT include or link `com`, `exec`, `sm`, `phm`, `app`, `tracing`, `logging`,
`metrics`, `hub` or `recorder`; `nexigen_contracts` SHALL link only `nexigen_core`.
The module SHALL be ranked 1, compiled core-only, compile with `NEXIGEN_ENABLE_COM`
ON and OFF, and install every header in both modes.

#### Scenario: Contracts compile without COM

- **WHEN** the tree is configured with `NEXIGEN_ENABLE_COM=OFF` and every contracts header is compiled standalone
- **THEN** every header compiles without including any `com` header

#### Scenario: A forbidden dependency fails the layering gate

- **WHEN** a contracts header includes a header of `exec` (or `com`)
- **THEN** the layering check exits non-zero

#### Scenario: Contracts target links only core

- **WHEN** the `nexigen_contracts` target's link libraries and installed headers are inspected with COM on and off
- **THEN** its only nexigen link is `nexigen_core`, all 23 contracts headers are installed, and no `application_state.hpp` remains in the module

#### Scenario: Lower rank permits every existing consumer

- **WHEN** `cmake/layering.tsv` is read for `contracts` and the modules that include contracts headers
- **THEN** `contracts` is at rank 1 and every consumer (`sm`, `phm`, `app`, `exec`, `hub`) is at a strictly higher rank with the layering and link-graph gates green

### Requirement: Moving a payload does not change its representation

A payload or enum moved into `contracts` SHALL keep its size, alignment, member
offsets, `to_string()` output, `std::formatter` output, and its `nlohmann::json`
form (`to_json` / `from_json` under `-fno-exceptions`). Every moved type SHALL
remain trivially copyable where it was before and SHALL satisfy the core
`Message` concept where it satisfied it before.

#### Scenario: Layout is unchanged

- **WHEN** the layout golden test compares `sizeof`, `alignof` and member offsets of every moved payload with the recorded pre-move values
- **THEN** every value matches

#### Scenario: Textual and JSON forms are unchanged

- **WHEN** a moved enum or struct is rendered with `to_string()`, `std::format` and `to_json`
- **THEN** the output equals the pre-move golden string, and `from_json` of that JSON round-trips to the original value

#### Scenario: Message concept still holds

- **WHEN** a moved payload is checked against the core `Message` concept
- **THEN** the check is satisfied

### Requirement: Old include paths and names keep compiling through shims

Legacy forwarding shims for contracts headers were retired by the public-surface
compression (ADR 0122). Repository and packaging-consumer code SHALL include the
`nexigen/contracts/` headers and use `nexigen::contracts` types directly; no old
`exec`, `sm` or `phm` alias header SHALL remain.

#### Scenario: An external consumer compiles unchanged

- **WHEN** the packaging consumer includes `<nexigen/contracts/app_state.hpp>` and names `nexigen::contracts::AppState`
- **THEN** it compiles against the installed package using the contracts paths

#### Scenario: Aliases are the same type

- **WHEN** the contracts surface is audited after shim retirement
- **THEN** no legacy `exec`/`sm`/`phm` alias header remains and repository code uses the `nexigen::contracts` types directly

#### Scenario: Repository code uses the new paths

- **WHEN** the layering check scans `include/`, `src/`, `tools/`, `tests/` and `examples/`
- **THEN** no file includes a retired shim

### Requirement: Exchanged payloads stay wire-compatible between modules of one build

After the move, a producer and a consumer built from the same tree SHALL exchange
every moved payload with identical content over their existing channels
(state client commands and acknowledgements, recovery requests and responses,
group state publication, trigger requests and responses).

#### Scenario: State command round trip

- **WHEN** a state client sends a `SetState` command and the execution manager acknowledges it after the move
- **THEN** the acknowledgement carries the same `accepted` and `result` values the pre-move end-to-end test expects

#### Scenario: Recovery round trip

- **WHEN** `phm` publishes a recovery request and the execution manager answers with a recovery response, while `sm` receives the recovery notification
- **THEN** each end decodes the same action, outcome and reason values as before the move
