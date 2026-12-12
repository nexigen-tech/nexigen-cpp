# Spec Delta

## Purpose

Defines what a translation unit that includes the application facade compiles, which policies
the library instantiates, how a user-defined policy is supported, the rule that library
headers do not print, and the closure budget.

## MODIFIED Requirements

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
