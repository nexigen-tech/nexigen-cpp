# Spec Delta

## MODIFIED Requirements

### Requirement: The application header declares the facade and does not define the runtime

`nexigen/app/application.hpp` SHALL declare `Application<Policy>` and its member
functions without defining the runtime body or its state. Types used only through
pointers/references in facade signatures SHALL be forward-declared (`metrics::Counter`,
`metrics::Gauge`, `metrics::Histogram`, `com::Node`, `com::EventProducer<T>`); by-value
types SHALL be included. `hw/can/com/can_client.hpp` SHALL leave the installed library
surface and live in the tool-only `tools/can-support` layer.

#### Scenario: The header carries no runtime body

- **WHEN** the header is inspected for member function bodies, member state (beyond the opaque implementation pointer) and `fprintf`
- **THEN** none is present

#### Scenario: The facade's transitive closure stays within budget

- **WHEN** the transitive project-include closure of `nexigen/app/application.hpp` is computed
- **THEN** it is at most 50 headers

#### Scenario: Standalone inclusion cost drops

- **WHEN** `#include <nexigen/app/application.hpp>` is compiled standalone with the project flags before and after the change
- **THEN** the after time is at most 50 % of the before time (prototype: 4.27 s → 1.32 s)

#### Scenario: The adapter's standalone include cost drops

- **WHEN** `#include <nexigen/tools/can/can_client.hpp>` is compiled standalone through the tool-support include path before and after the move
- **THEN** the after time does not regress against the pre-move `hw/can/com/can_client.hpp` baseline (the header left the installed `app` compile surface)

### Requirement: A user-defined policy is supported through a documented definitions unit

Custom `Application<Policy>` SHALL include `app/detail/application_impl_definitions.hpp`
plus the instruments/events headers it uses; custom `TelemetryCore` includes
`detail/telemetry_core_impl.hpp`; custom Iceoryx2 policy/consumer its support header. No
installed header SHALL include a source file. `app/detail/` SHALL hold only the six
documented definitions-support files (`telemetry_core_impl.hpp`/`policies_impl.hpp` in
both COM modes, the rest COM-only), none public API or `FILE_SET HEADERS`.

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

### Requirement: The application runtime body separates declaration and optional definitions

`application_impl_state.hpp` SHALL declare `ApplicationImpl<Policy>` and
`ApplicationImplState<Policy>` (with `ApplicationSupervision`) over an opaque state
pointer with closure ≤ 55. Core lifecycle definitions live in
`application_impl_definitions.hpp` (≤ 180), instruments in
`application_instruments_definitions.hpp` (≤ 110), events in
`app/application_events.hpp`; custom policies include core plus optional headers used.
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
