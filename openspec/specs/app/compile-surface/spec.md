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

A policy that is not built in SHALL be usable by including the installed definitions header
`nexigen/app/detail/application_impl_definitions.hpp` in the one translation unit that
instantiates `Application<Policy>`. No installed header SHALL include a source file (`.cpp`,
`.cc` or `.c`). The implementation header `nexigen/app/detail/application_impl.hpp` and the
definitions header SHALL be installed as definitions support, not as public API.

#### Scenario: A custom policy instantiates in the user's TU

- **WHEN** an example defines its own policy, includes `nexigen/app/application.hpp` and the definitions header, and links `nexigen::app`
- **THEN** it compiles and runs with the same behavior as before the change

#### Scenario: Omitting the definitions unit is a diagnosable error

- **WHEN** a translation unit names `Application<CustomPolicy>` and does not include the definitions header
- **THEN** the build fails — at compile time under the project's `-Werror`, otherwise at link with undefined references — and the package documentation names the header to include

#### Scenario: No header includes a source file

- **WHEN** every header under `include/` is scanned for an `#include` naming a `.cpp`, `.cc` or `.c` file
- **THEN** no match is found

#### Scenario: The definitions are included once per instantiation

- **WHEN** a consumer translation unit instantiates `Application<CustomPolicy>`
- **THEN** it includes the definitions header once, and no separate compiled definitions unit is required

#### Scenario: The implementation header is not public API

- **WHEN** the installed header set is listed
- **THEN** `nexigen/app/detail/application_impl.hpp` and `nexigen/app/detail/application_impl_definitions.hpp` are present only as definitions support and are not part of the public header file set, and `nexigen/app/application_impl_definitions.hpp` does not exist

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
