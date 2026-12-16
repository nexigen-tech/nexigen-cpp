# app/compile-surface Specification

## Purpose

Defines what compiling against the application facade costs: the header declares the
runtime and does not define it, the library instantiates the built-in policies, a
user-defined policy has a documented way in, library headers do not print, and the
header's include closure is budgeted.

## Requirements

### Requirement: The application header declares the facade and does not define the runtime

`nexigen/app/application.hpp` SHALL declare `Application<Policy>` and its member
functions without defining the runtime body or the state it owns. Types used only
through pointers or references in the facade's signatures SHALL be forward-declared
(`metrics::Counter`, `metrics::Gauge`, `metrics::Histogram`, `com::Node`,
`com::EventProducer<T>`), and types returned by value SHALL be included. The former
`hw/can/com/can_client.hpp` adapter SHALL leave the installed library surface and live in
the tool-only `tools/can-support` layer.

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

A policy that is not built in SHALL be usable for `Application<Policy>` by including the
installed definitions header `nexigen/app/detail/application_impl_definitions.hpp` in the one
translation unit that instantiates `Application<Policy>`, and for
`TelemetryCore<Policy, TracerCapacity, TracerThreads>`/`make_telemetry_core<Policy, ...>` by
including the installed definitions header `nexigen/app/detail/telemetry_core_impl.hpp` in the
one translation unit that instantiates the infrastructure. No installed header SHALL include a
source file (`.cpp`, `.cc` or `.c`). The definitions-support headers
`nexigen/app/detail/application_impl.hpp`, `nexigen/app/detail/application_impl_definitions.hpp`,
`nexigen/app/detail/application_supervision.hpp` (COM builds) and
`nexigen/app/detail/telemetry_core_impl.hpp` (both COM modes) SHALL be installed as definitions
support, not as public API or public `FILE_SET HEADERS`; the installed `detail/` tree SHALL
contain only these four documented files.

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
- **THEN** `nexigen/app/detail/application_impl.hpp`, `nexigen/app/detail/application_impl_definitions.hpp`,
  `nexigen/app/detail/application_supervision.hpp` and `nexigen/app/detail/telemetry_core_impl.hpp`
  are present only as definitions support and are not part of any public header file set;
  `nexigen/app/application_impl_definitions.hpp` does not exist and `nexigen/app/detail/telemetry_core_impl.hpp`
  is installed in both COM modes while the application support headers remain COM-only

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

#### Scenario: The header carries no runtime body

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

#### Scenario: Built-in policies link without consumer instantiation

- **WHEN** a program calls `make_telemetry_core<policies::ConsolePolicy>()` (and likewise for
  File, Null and the canonical Iceoryx2 policy) and links `nexigen::app`
- **THEN** it links and its object file contains no definition of the instantiated
  `TelemetryCore` members or factory

#### Scenario: All four built-in policies are covered

- **WHEN** the compiled instantiation units and probe executables are inspected
- **THEN** each of the four built-in policies has exactly one explicit instantiation and its
  link probe passes in the corresponding COM configuration

#### Scenario: Custom policy definitions are installed and usable

- **WHEN** an out-of-tree consumer defines a custom policy, includes
  `nexigen/app/detail/telemetry_core_impl.hpp` and links `nexigen::app` in a COM-free package
- **THEN** the consumer compiles, links and initializes with the installed definitions support

### Requirement: The application runtime body separates supervision from lifecycle

`nexigen/app/detail/application_impl.hpp` SHALL delegate optional PHM/EM/SM supervision handle
ownership, construction, reporting and release to `detail::ApplicationSupervision` in
`nexigen/app/detail/application_supervision.hpp`, so the lifecycle body does not own those
handles directly. The public `nexigen/app/application.hpp` API, 25-header closure and ≤ 50
budget SHALL stay unchanged, with identical supervision and runtime behavior.

#### Scenario: Supervision lives in the detail helper

- **WHEN** `application_impl.hpp` and `application_supervision.hpp` are inspected
- **THEN** supervision handle state, service-name resolution, construction, reporting methods
  and shutdown release live in `ApplicationSupervision`, and `ApplicationImpl` delegates to it

#### Scenario: Supervision behavior is unchanged

- **WHEN** the supervision and runtime tests run with supervision disabled, enabled, on partial
  failure and on shutdown
- **THEN** handles are constructed once, failures return the same `ApplicationCreateError`
  with rollback, reporting/query methods return the same statuses/payloads and shutdown releases
  handles in the same order

#### Scenario: The public application closure is unchanged

- **WHEN** the transitive project-include closure of `nexigen/app/application.hpp` is computed
  and the public header set is listed
- **THEN** it remains at most 50 headers (measured 25), the public header count is unchanged and
  the only new header is an installed definitions-support header under `app/detail/`
