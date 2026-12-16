# Spec Delta

## MODIFIED Requirements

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
