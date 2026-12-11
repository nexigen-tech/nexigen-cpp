# Spec Delta

## Purpose

Defines what a translation unit that includes the application facade compiles, which policies
the library instantiates, how a user-defined policy is supported, the rule that library
headers do not print, and the closure budget.

## MODIFIED Requirements

### Requirement: A user-defined policy is supported through a documented definitions unit

A policy that is not built in SHALL be usable by linking the exported target
`nexigen::app::definitions` in the target that instantiates it. That target SHALL compile the
definitions unit (`nexigen/app/application_impl.cpp`) as part of the consumer's target with
the consumer's usage requirements. No installed header SHALL include a source file, and the
implementation header that the definitions unit includes SHALL be installed as definitions
support, not as public API.

#### Scenario: A custom policy instantiates in the user's TU

- **WHEN** an example defines its own policy, includes only `nexigen/app/application.hpp`, and links the definitions target
- **THEN** it compiles and runs with the same behavior as before the change

#### Scenario: Omitting the definitions unit is a diagnosable error

- **WHEN** a translation unit names `Application<CustomPolicy>` and its target does not link the definitions target
- **THEN** the link fails with undefined references to the facade's member functions, and the package documentation names the target to add

#### Scenario: No header includes a source file

- **WHEN** every header under `include/` is scanned for an `#include` naming a `.cpp`, `.cc` or `.c` file
- **THEN** no match is found

#### Scenario: The definitions unit is compiled once per consumer target

- **WHEN** a consumer target links the definitions target
- **THEN** the definitions unit is compiled as part of that target, and the consumer's own translation units do not include it

#### Scenario: The implementation header is not public API

- **WHEN** the installed header set is listed
- **THEN** `nexigen/app/detail/application_impl.hpp` is present only as definitions support and is not part of the public header file set, and `nexigen/app/application_impl_definitions.hpp` does not exist
