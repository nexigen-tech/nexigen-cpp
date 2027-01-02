# Spec Delta

## MODIFIED Requirements

### Requirement: Cold-path serialization of compiled modules is built once

A non-template, non-`constexpr` public definition that needs no inlining — in particular cold-path `to_string`, `to_json` and `from_json` bodies of configuration and manifest types — SHALL be defined in the module's `src/<module>/` directory rather than inline in its public header. Templates, `constexpr` code, hot-path inline functions, `std::formatter` specializations and documented vocabulary descriptors remain exempt.

#### Scenario: Audit finds no eligible header definition

- **WHEN** the maintainability audit is run over the public headers of the compiled modules
- **THEN** it reports no cold-path serialization definition eligible to be compiled out of line and still residing in a header

#### Scenario: Header-only core stays header-only

- **WHEN** `nexigen::core` is inspected
- **THEN** its core library stays compiled as documented by ADR 0031, with the JSON vocabulary definitions out of line in `src/core/`, while template and hot-path helpers stay header-inline and no public cold-path body is added

#### Scenario: Consumers still link and round-trip

- **WHEN** a consumer translation unit includes a header whose definitions moved to `src/<module>/` and links the module
- **THEN** it compiles, links, and the affected types still round-trip through JSON with `to_string()` and `std::format` output unchanged
