# Spec Delta

## Purpose

Defines the two halves of `nexigen::com`: vocabulary types that must stay cheap to include,
and transport templates that must see the transport by necessity. It states which half a
header belongs to, what each may depend on, what is compiled rather than left inline, and how
the transport cost is budgeted.

## ADDED Requirements

### Requirement: A com vocabulary header carries neither the transport nor the JSON parser

A header in the `com` vocabulary group (error and status types, identifiers, timestamps,
transport header, sample views, outcomes, loss and service-naming types) SHALL NOT include
`iox2/iceoryx2.hpp` or `nlohmann/json.hpp`. Its serialization surface SHALL be declared with
`<nlohmann/json_fwd.hpp>` and defined in a compiled unit under `src/com/`.

#### Scenario: Error remains cheap

- **WHEN** `com/pubsub/error.hpp` is included standalone
- **THEN** its preprocessed output contains neither an `iox2` nor an `nlohmann/json.hpp` include, and its standalone time is at most 0.15 s

#### Scenario: EventId does not drag the transport

- **WHEN** `com/event/event_id.hpp` is included standalone
- **THEN** no `iox2` header is present and the standalone time is at most 0.10 s

#### Scenario: Serialization still works

- **WHEN** a consumer serializes and parses a vocabulary type with `to_json`/`from_json`
- **THEN** the output is byte-identical to before the change and the program links `nexigen::com`

### Requirement: A com transport header may depend on the transport and stays a template

A header in the transport group (`publisher`, `subscriber`, `event`, `event_channel`,
`event_producer`, `event_consumer`, `event_consumer_set`, `field`, `client`, `server`, `node`,
`waitset`, `e2e`, `video` transport, `variable_*`, `raw_subscriber`) MAY include the transport
and MAY keep its template bodies inline. Its include closure SHALL be recorded and budgeted.

#### Scenario: Transport headers keep their dependency

- **WHEN** `com/pubsub/publisher.hpp` is inspected
- **THEN** it may include `iox2/iceoryx2.hpp` and its template bodies stay inline

#### Scenario: The transport closure is budgeted

- **WHEN** the closure of a transport header grows above its recorded ceiling
- **THEN** the closure-budget check fails and names the header

### Requirement: Non-template com bodies are compiled

A non-template function, static or serialization definition declared in a `com` header SHALL
be defined in a compiled unit under `src/com/`, not inline in the header.

#### Scenario: The plain headers have no inline bodies

- **WHEN** a header from the nine plain headers (for example `error_mapping.hpp`) is inspected
- **THEN** its non-template operations are declared, and the definitions are in `src/com/`

#### Scenario: The library archive provides them

- **WHEN** a program includes the vocabulary header and uses the declared operation
- **THEN** it links against `nexigen::com` and resolves the definition from the archive

### Requirement: The group of every com header is declared and checked

The repository SHALL list each `com` header's group (vocabulary or transport) in one tracked
file, and the check SHALL fail when a vocabulary header includes the transport or the JSON
parser, and when a header is missing from the list.

#### Scenario: A vocabulary header that includes the transport fails

- **WHEN** `com/pubsub/safe_id.hpp` adds `#include <iox2/iceoryx2.hpp>`
- **THEN** the check fails and prints the include chain to the offending include

#### Scenario: An unlisted header fails

- **WHEN** a new header appears under `include/nexigen/com/` without a group row
- **THEN** the check fails and names the header

#### Scenario: A transport header is not reported

- **WHEN** `com/pubsub/subscriber.hpp` includes `iox2/iceoryx2.hpp`
- **THEN** the check reports nothing for it
