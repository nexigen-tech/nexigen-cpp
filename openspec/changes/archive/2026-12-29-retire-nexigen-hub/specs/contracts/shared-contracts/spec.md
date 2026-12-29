# Spec Delta

## MODIFIED Requirements

### Requirement: Contracts depend only on core and payload concepts

`contracts` headers SHALL include only the C++ standard library, `nexigen/core/`
headers (including `core::concepts::Message`), and sibling `nexigen/contracts/` headers;
they SHALL NOT include or link `com`, `exec`, `sm`, `phm`, `app`, `tracing`, `logging`,
`metrics` or `recorder`; `nexigen_contracts` SHALL link only `nexigen_core`.
The module SHALL be ranked 1, compiled core-only, compile with `NEXIGEN_ENABLE_COM`
ON and OFF, and install every header in both modes.

#### Scenario: Contracts compile without COM

- **WHEN** the tree is configured with `NEXIGEN_ENABLE_COM=OFF` and every contracts header is compiled standalone
- **THEN** every header compiles without including any `com` header

#### Scenario: A forbidden dependency fails the layering gate

- **WHEN** a contracts header includes a header of `exec` (or `com`)
- **THEN** the layering check exits non-zero

#### Scenario: Contracts target links only core

- **WHEN** the `nexigen_contracts` target's link libraries and installed headers are inspected with COM on and off
- **THEN** its only nexigen link is `nexigen_core`, all 23 contracts headers are installed, and no `application_state.hpp` remains in the module

#### Scenario: Lower rank permits every existing consumer

- **WHEN** `cmake/layering.tsv` is read for `contracts` and the modules that include contracts headers
- **THEN** `contracts` is at rank 1 and every consumer (`sm`, `phm`, `app`, `exec`) is at a strictly higher rank with the layering and link-graph gates green
