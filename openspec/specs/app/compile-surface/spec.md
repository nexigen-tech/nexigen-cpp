# app/compile-surface Specification

## Purpose

Defines what compiling against the application facade costs: the header declares the
runtime and does not define it, the library instantiates the built-in policies, a
user-defined policy has a documented way in, library headers do not print, and the
header's include closure is budgeted.

## Requirements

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

### Requirement: The library instantiates the built-in policies

The library SHALL define, in compiled units under `src/app/`, exactly one explicit
instantiation of `Application<Policy>` per built-in policy (`policies::ConsolePolicy`,
`policies::FilePolicy`, the canonical Iceoryx2 tag, `policies::NullPolicy`), so a consumer
that names a built-in policy links against the library's instantiation. Another
`Iceoryx2Policy` tag is a user-defined policy. The public header SHALL declare the same
instantiations as `extern template`.

#### Scenario: Built-in policies link without consumer instantiation

- **WHEN** a program uses `Application<policies::ConsolePolicy>` and links `nexigen::app`
- **THEN** it links, and its own object file contains no definition of the facade's member functions

#### Scenario: All four built-in policies are covered

- **WHEN** the library's compiled units are inspected
- **THEN** each of the four built-in policies has exactly one explicit instantiation,
  with `Iceoryx2Policy<'I','C','E','X'>` as the canonical Iceoryx2 type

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

### Requirement: Library headers do not write to stderr

Headers under `include/nexigen/` SHALL NOT call `fprintf`, `printf`, `puts` or
`std::cerr`. Cold-path failures SHALL be returned in `ApplicationCreateError`,
`core::SettingsDiagnostic` or `core::Status`, and printed by the CLI layer.

#### Scenario: No library header prints

- **WHEN** `include/nexigen/` is scanned for `fprintf`, `printf`, `puts` and `std::cerr`
- **THEN** no match is found, or every match is a recorded exception with a reason

#### Scenario: A failed bootstrap still reports its cause

- **WHEN** `Application::create` fails because the settings are malformed or the time base is unavailable
- **THEN** the returned `ApplicationCreateError` carries the cause and the tool's CLI prints it

### Requirement: Runtime behavior is unchanged

Every requirement and scenario of `app/runtime` SHALL keep holding after the split: the
bootstrap sequence, identity validation, time-base mode, signal handling, supervision,
input/output wiring and the run cycle behave exactly as before, including exit codes.

#### Scenario: The application runtime suite passes unchanged

- **WHEN** the `app` test suite and the application examples run after the split
- **THEN** they pass with the same results as before, without test edits that relax behavior

#### Scenario: Supervision still starts before the run cycle

- **WHEN** an application with supervision starts
- **THEN** the supervised entity and readiness reporter are established before `run` enters its loop, exactly as the `app/runtime` scenarios require

### Requirement: The TelemetryCore header is a budgeted declaration surface

`nexigen/app/telemetry_core.hpp` SHALL declare `TelemetryCorePolicy`, `TelemetryCore` and
`make_telemetry_core` without defining the runtime body, which SHALL live behind an opaque
`detail::TelemetryCoreImpl` pointer. Its project-include closure SHALL stay at or below the
recorded budget (≤ 15 headers), while the stop atomic and lock-free run loop remain direct.

#### Scenario: The TelemetryCore closure stays within budget

- **WHEN** the transitive project-include closure of `nexigen/app/telemetry_core.hpp` is
  computed
- **THEN** it is at most the recorded closure budget (≤ 15 headers), down from 125 before the
  split, and the header reaches neither `nlohmann/json.hpp` nor the telemetry implementation
  headers through its own includes

#### Scenario: The TelemetryCore header carries no runtime body

- **WHEN** `nexigen/app/telemetry_core.hpp` is inspected
- **THEN** it declares the class, factories and pure concept over the opaque implementation
  pointer and has no `SignalWatcher`, `TelemetryCoreImpl` state definition, initialization,
  rollback, shutdown body or `make_telemetry_core` definition

#### Scenario: The run loop keeps its hot-path contract

- **WHEN** the allocation-trap and lifecycle tests run a `TelemetryCore` loop with a ticking
  callback and stop requests
- **THEN** the loop allocates no memory, takes no locks, observes the same stop reasons and
  first-wins rule, and the latency suite reports no regression beyond its recorded budget

#### Scenario: Invalid policy is still rejected at compile time

- **WHEN** the negative compile probe supplies a policy without all component types/hooks
- **THEN** compilation fails through `TelemetryCorePolicy`, and a policy whose logger lacks
  `bind_meter` fails the concept static assertion as before

### Requirement: Built-in TelemetryCore policies are instantiated by the library

The library SHALL explicitly instantiate `TelemetryCore<Policy>` and
`make_telemetry_core<Policy, 256, 8>` for the COM-free built-in policies in
`src/app/telemetry_core.cpp` and the canonical Iceoryx2 policy in the COM-gated
`src/app/telemetry_core_iceoryx2.cpp`, with matching `extern template` declarations in
`nexigen/app/telemetry_core.hpp`. A built-in consumer SHALL link the library instantiation;
another `Iceoryx2Policy` tag is a custom policy and uses the definitions support header.

#### Scenario: Built-in TelemetryCore policies link without consumer instantiation

- **WHEN** a program calls `make_telemetry_core<policies::ConsolePolicy>()` (and likewise for
  File, Null and the canonical Iceoryx2 policy) and links `nexigen::app`
- **THEN** it links and its object file contains no definition of the instantiated
  `TelemetryCore` members or factory

#### Scenario: All four TelemetryCore built-in policies are covered

- **WHEN** the compiled instantiation units and probe executables are inspected
- **THEN** each of the four built-in policies has exactly one explicit instantiation and its
  link probe passes in the corresponding COM configuration

#### Scenario: Custom policy definitions are installed and usable

- **WHEN** an out-of-tree consumer defines a custom policy, includes
  `nexigen/app/detail/telemetry_core_impl.hpp` and links `nexigen::app` in a COM-free package
- **THEN** the consumer compiles, links and initializes with the installed definitions support

### Requirement: The application runtime body separates supervision from lifecycle

`nexigen/app/detail/application_impl_state.hpp` SHALL delegate optional PHM/EM/SM supervision
handle ownership, construction, reporting and release to `detail::ApplicationSupervision`
declared in the same header, so the lifecycle body does not own those handles directly. The
public `nexigen/app/application.hpp` API, recorded closure budget (≤ 50 headers; measured 38)
and behavior SHALL stay unchanged.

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
- **THEN** each is within its recorded 30-header budget, `json_direct_carriers` is at most 8
  and `header_closure_over_50` is at most 2 (the recorded `quality/build-budget.tsv` ceilings)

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

`application_impl_state.hpp` SHALL declare `ApplicationImpl<Policy>` and
`ApplicationImplState<Policy>` (with `ApplicationSupervision`) over an opaque state pointer
within recorded closure budgets (60 headers). Core definitions live in
`application_impl_definitions.hpp` (112), instruments in
`application_instruments_definitions.hpp` (85), events in `app/application_events.hpp`;
custom policies include core plus optional headers used. Public API and recorded facade
budget (≤ 50) stay unchanged.

#### Scenario: The runtime declaration surface stays lightweight

- **WHEN** the transitive closures of `application_impl_state.hpp`,
  `application_impl_definitions.hpp` and `application_instruments_definitions.hpp` are computed
- **THEN** they are at most the recorded closure budgets (60, 112 and 85 headers), and the
  sampled standalone include medians remain recorded in `quality/header-cost.tsv`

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
- **THEN** all link and run as before, with the public header count at the recorded shrink-only
  ceiling (579) and no new module edges/targets
