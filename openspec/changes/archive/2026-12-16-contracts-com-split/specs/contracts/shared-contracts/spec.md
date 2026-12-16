# Spec Delta

## MODIFIED Requirements

### Requirement: Contracts depend only on core and payload concepts

Headers of the `contracts` module SHALL include only the C++ standard library and
`nexigen/core/` headers (including `core::concepts::Message`), SHALL NOT include or
link `com`, `exec`, `sm`, `phm`, `app`, `tracing`, `logging`, `metrics`, `hub` or
`recorder`, and `nexigen_contracts` SHALL link only `nexigen_core`. The module SHALL be
ranked 1, a compiled core-only vocabulary module (with its out-of-line JSON definitions
in the module archive), and SHALL compile with `NEXIGEN_ENABLE_COM` both ON and OFF;
every contracts header SHALL be installed in both configurations.

#### Scenario: Contracts compile without COM

- **WHEN** the tree is configured with `NEXIGEN_ENABLE_COM=OFF` and every contracts header is compiled standalone
- **THEN** every header compiles without including any `com` header

#### Scenario: A forbidden dependency fails the layering gate

- **WHEN** a contracts header includes a header of `exec` (or `com`)
- **THEN** the layering check exits non-zero

#### Scenario: Contracts target links only core

- **WHEN** the `nexigen_contracts` target's link libraries and installed headers are inspected with COM on and off
- **THEN** its only nexigen link is `nexigen_core`, all 18 contracts headers are installed, and no `application_state.hpp` remains in the module

#### Scenario: Lower rank permits every existing consumer

- **WHEN** `cmake/layering.tsv` is read for `contracts` and the modules that include contracts headers
- **THEN** `contracts` is at rank 1 and every consumer (`sm`, `phm`, `app`, `exec`, `hub`) is at a strictly higher rank with the layering and link-graph gates green
