# Spec Delta

## MODIFIED Requirements

### Requirement: A user-defined policy is supported through a documented definitions unit

A custom `Application<Policy>` SHALL include the installed core header
`nexigen/app/detail/application_impl_definitions.hpp`; it SHALL also include
`nexigen/app/detail/application_instruments_definitions.hpp` when it uses
`counter`/`gauge`/`histogram` and `nexigen/app/application_events.hpp` when it uses
`subscribe`/`publish`. A custom `TelemetryCore<Policy, ...>` SHALL include
`nexigen/app/detail/telemetry_core_impl.hpp`; a custom Iceoryx2 policy/consumer SHALL include
the appropriate policy definitions support header. No installed header SHALL include a source
file. The installed `app/detail/` definitions-support tree SHALL contain only the eight
documented files: `application_impl.hpp`, `application_impl_definitions.hpp`,
`application_impl_state.hpp`, `application_instruments_definitions.hpp`,
`application_supervision.hpp`, `telemetry_core_impl.hpp`, `policies_impl.hpp` and
`iceoryx2_policy_impl.hpp` (with `telemetry_core_impl.hpp` and `policies_impl.hpp` in both
COM modes and the other six COM-only), and none SHALL be public API or public `FILE_SET
HEADERS`.

#### Scenario: A custom policy instantiates in the user's TU

- **WHEN** an example defines its own policy, includes `nexigen/app/application.hpp` and the
  application definitions header (or `nexigen/app/telemetry_core.hpp` and the telemetry core
  definitions header), and links `nexigen::app`
- **THEN** it compiles and runs with the same behavior as before the change

#### Scenario: Omitting the definitions unit is a diagnosable error

- **WHEN** a translation unit names `Application<CustomPolicy>` or `TelemetryCore<CustomPolicy, ...>`
  and does not include its definitions header
- **THEN** the build fails — at compile time under the project's `-Werror`, otherwise at link
  with undefined references — and the package documentation names the header to include

#### Scenario: No header includes a source file

- **WHEN** every header under `include/` is scanned for an `#include` naming a `.cpp`, `.cc` or
  `.c` file
- **THEN** no match is found

#### Scenario: The definitions are included once per instantiation

- **WHEN** a consumer translation unit instantiates `Application<CustomPolicy>` or
  `TelemetryCore<CustomPolicy, ...>`
- **THEN** it includes the definitions header once, and no separate compiled definitions unit
  is required

#### Scenario: The implementation header is not public API

- **WHEN** the installed header set is listed in COM and COM-free packages
- **THEN** the eight documented `app/detail/` headers are present only as definitions support
  and are not part of any public header file set; `nexigen/app/application_impl_definitions.hpp`
  does not exist and `telemetry_core_impl.hpp`/`policies_impl.hpp` are installed in both COM
  modes while the application and Iceoryx2 support headers remain COM-only

#### Scenario: Optional feature definitions are included on demand

- **WHEN** a custom policy calls `counter`, `gauge`, `histogram` or `subscribe`/`publish`
- **THEN** it includes `application_instruments_definitions.hpp` or `application_events.hpp`
  respectively, while a lifecycle-only policy omits them and still compiles and links

## ADDED Requirements

### Requirement: Policy headers are declaration surfaces with definitions support

The public policy headers and `policies.hpp` SHALL declare policy structs, aliases, hook
signatures and diagnostics without concrete logger/sink/settings or `nlohmann/json.hpp`
includes, with project-include closure ≤ 30 each. Concrete hook/JSON definitions SHALL live in
installed `app/detail/policies_impl.hpp` (COM-free) and `iceoryx2_policy_impl.hpp` (COM);
built-in units and consumers calling hooks or serializing SHALL include them, with identical
behavior and output.

#### Scenario: Policy headers stay lightweight

- **WHEN** the transitive project-include closures of the policy headers and `policies.hpp`
  are computed
- **THEN** each is at most 30 headers, `json_direct_carriers` is at most 16 and
  `header_closure_over_50` is at most 6

#### Scenario: Policy behavior and diagnostics are unchanged

- **WHEN** the policy tests, Iceoryx2 frame tests, format/JSON checks and examples run in COM
  and COM-free builds
- **THEN** hooks create the same components with the same diagnostics, and `to_string`,
  `std::format` and `to_json`/`from_json` output is byte-identical to before the split

#### Scenario: Policy definitions support is installed and documented

- **WHEN** the package is installed in COM and COM-free modes
- **THEN** `policies_impl.hpp` is installed in both modes, `iceoryx2_policy_impl.hpp` only in
  COM mode, the packaging smoke/allowlist checks pass, and a consumer that omits the support
  header when calling hooks fails with a diagnosable compile/link error

### Requirement: The application runtime body separates declaration and optional definitions

`application_impl.hpp` SHALL declare `ApplicationImpl<Policy>` over an opaque state pointer
with closure ≤ 50. Core lifecycle definitions live in `application_impl_definitions.hpp`
(≤ 180), instrument definitions in `application_instruments_definitions.hpp` (≤ 110), state in
`application_impl_state.hpp`, and events in `app/application_events.hpp`; custom policies
include core plus the optional headers they use. Public API, 25-header facade closure and
behavior stay unchanged.

#### Scenario: The runtime declaration surface stays lightweight

- **WHEN** the transitive closures of `application_impl.hpp`,
  `application_impl_definitions.hpp` and `application_instruments_definitions.hpp` are computed
- **THEN** they are at most 50, 180 and 110 headers respectively, and the sampled standalone
  include median of the first two headers drops as recorded in ADR 0047

#### Scenario: Custom core and optional definitions preserve behavior

- **WHEN** custom-policy tests/examples/consumers include the core definitions and the
  optional instruments/events headers they use
- **THEN** `Application<CustomPolicy>` compiles, links and runs identically to before,
  including instruments, event subscribe/publish, supervision and shutdown

#### Scenario: Optional definitions are necessary only when used

- **WHEN** a lifecycle-only custom policy omits the instruments/events headers, or a TU uses
  an instrument/event method without its optional definitions header
- **THEN** the lifecycle-only TU compiles and links without those headers, while the missing
  optional header produces a diagnosable compile/link error

#### Scenario: Built-in policies and library units stay linked

- **WHEN** all built-in policy link probes, `nexigen_telemetry_core_*` probes, compile-surface
  fixtures and packaging consumers are built in COM and COM-free configurations
- **THEN** all link and run as before, with no public header count growth (567) and no new
  module edges/targets
