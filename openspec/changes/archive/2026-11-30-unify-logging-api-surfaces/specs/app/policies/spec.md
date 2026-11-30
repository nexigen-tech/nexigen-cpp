# Spec Delta

## ADDED Requirements

### Requirement: Logger policies check compile-time capacities

`ConsolePolicy`, `FilePolicy` and `Iceoryx2Policy` SHALL run the logger's
compile-time capacity check with `Logger::capacity()`, `Logger::max_threads()`
and `Logger::message_capacity()` before constructing or initializing the logger.
Explicit settings that exceed any limit SHALL make the policy return
`InvalidArgument` before a worker thread, transport subscriber or node is
created. Policies SHALL NOT hard-code a message capacity.

#### Scenario: Console policy rejects excess capacities

- **WHEN** console settings explicitly request a ring, thread or message
  capacity above `ConsolePolicy::Logger`'s limits
- **THEN** initialization returns `InvalidArgument` before the logger worker
  starts

#### Scenario: File policy uses the logger's message capacity

- **WHEN** file settings explicitly request a message capacity above the
  `FilePolicy::Logger` limit
- **THEN** initialization returns `InvalidArgument` with the actual compile-time
  limit rather than a hard-coded value

#### Scenario: Iceoryx2 policy rejects excess capacities

- **WHEN** iceoryx2 settings explicitly request a capacity above
  `Iceoryx2Policy::Logger`'s limits
- **THEN** initialization returns `InvalidArgument` before creating a node,
  subscriber or worker
