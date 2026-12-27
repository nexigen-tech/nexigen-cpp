# Spec Delta

## MODIFIED Requirements

### Requirement: The group of every com header is declared and checked

The repository SHALL list each `com` header's group (vocabulary or transport) in one tracked
file, and the check SHALL fail when a vocabulary header includes the transport or the JSON
parser, and when a header is missing from the list.

#### Scenario: A vocabulary header that includes the transport fails

- **WHEN** `com/pubsub/service_naming.hpp` adds `#include <iox2/iceoryx2.hpp>`
- **THEN** the check fails and prints the include chain to the offending include

#### Scenario: An unlisted header fails

- **WHEN** a new header appears under `include/nexigen/com/` without a group row
- **THEN** the check fails and names the header

#### Scenario: A transport header is not reported

- **WHEN** `com/pubsub/subscriber.hpp` includes `iox2/iceoryx2.hpp`
- **THEN** the check reports nothing for it
