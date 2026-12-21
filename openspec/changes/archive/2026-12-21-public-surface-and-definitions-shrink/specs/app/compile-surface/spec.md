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
file. The installed `app/detail/` definitions-support tree SHALL contain only the six
documented files: `application_impl_definitions.hpp`,
`application_impl_state.hpp`, `application_instruments_definitions.hpp`,
`telemetry_core_impl.hpp`, `policies_impl.hpp` and `iceoryx2_policy_impl.hpp`
(with `telemetry_core_impl.hpp` and `policies_impl.hpp` in both COM modes and
the other four COM-only), and none SHALL be public API or public `FILE_SET
HEADERS`. The former separate `application_impl.hpp` and
`application_supervision.hpp` declarations live in `application_impl_state.hpp`.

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
- **THEN** the six documented `app/detail/` headers are present only as definitions support
  and are not part of any public header file set; `nexigen/app/application_impl_definitions.hpp`
  does not exist and `telemetry_core_impl.hpp`/`policies_impl.hpp` are installed in both COM
  modes while the application and Iceoryx2 support headers remain COM-only

#### Scenario: Optional feature definitions are included on demand

- **WHEN** a custom policy calls `counter`, `gauge`, `histogram` or `subscribe`/`publish`
- **THEN** it includes `application_instruments_definitions.hpp` or `application_events.hpp`
  respectively, while a lifecycle-only policy omits them and still compiles and links

### Requirement: The application runtime body separates supervision from lifecycle

`nexigen/app/detail/application_impl_state.hpp` SHALL delegate optional PHM/EM/SM supervision
handle ownership, construction, reporting and release to `detail::ApplicationSupervision`
declared in the same header, so the lifecycle body does not own those handles directly. The
public `nexigen/app/application.hpp` API, 25-header closure and ≤ 50 budget SHALL stay
unchanged, with identical supervision and runtime behavior.

#### Scenario: Supervision lives in the detail helper

- **WHEN** `application_impl_state.hpp` is inspected
- **THEN** supervision handle state, service-name resolution, construction, reporting methods
  and shutdown release live in `ApplicationSupervision`, and `ApplicationImpl` and
  `ApplicationImplState` delegate to it

#### Scenario: Supervision behavior is unchanged

- **WHEN** the supervision and runtime tests run with supervision disabled, enabled, on partial
  failure and on shutdown
- **THEN** handles are constructed once, failures return the same `ApplicationCreateError`
  with rollback, reporting/query methods return the same statuses/payloads and shutdown releases
  handles in the same order

#### Scenario: The public application closure is unchanged

- **WHEN** the transitive project-include closure of `nexigen/app/application.hpp` is computed
  and the public header set is listed
- **THEN** it remains at most 50 headers (measured 38), no public header is added by this
  consolidation, and the six `app/detail/` definitions-support headers remain outside the
  public `FILE_SET HEADERS`

### Requirement: The application runtime body separates declaration and optional definitions

`application_impl_state.hpp` SHALL declare `ApplicationImpl<Policy>` and
`ApplicationImplState<Policy>` (with `ApplicationSupervision`) over an opaque state pointer
with closure ≤ 55. Core lifecycle definitions live in `application_impl_definitions.hpp`
(≤ 180), instrument definitions in `application_instruments_definitions.hpp` (≤ 110), events in
`app/application_events.hpp`; custom policies include core plus the optional headers they use.
Public API, 25-header facade closure and behavior stay unchanged.

#### Scenario: The runtime declaration surface stays lightweight

- **WHEN** the transitive closures of `application_impl_state.hpp`,
  `application_impl_definitions.hpp` and `application_instruments_definitions.hpp` are computed
- **THEN** they are at most 55, 180 and 110 headers respectively (measured 53, 99 and 76), and
  the sampled standalone include medians remain recorded in `quality/header-cost.tsv`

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
- **THEN** all link and run as before, with the public header count lowered to 556 and no new
  module edges/targets
