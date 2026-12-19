# Spec Delta

## MODIFIED Requirements

### Requirement: Message capacity explicit presence is tracked

The system SHALL record whether `message_capacity` was explicitly provided by
any source **and successfully validated**, using a `message_capacity_set` flag,
so that only accepted explicit values participate in the compile-time capacity
check.

#### Scenario: Explicit message capacity is flagged

- **WHEN** a source sets `message_capacity` to a valid positive value
- **THEN** `message_capacity_set` is `true` in the merged `Settings`

#### Scenario: Rejected message capacity is not flagged

- **WHEN** a source sets `message_capacity` to a wrong-typed, zero or
  out-of-range value
- **THEN** `message_capacity_set` remains `false` and the default value does not
  participate in the capacity check

#### Scenario: Default message capacity is not flagged

- **WHEN** no source sets `message_capacity`
- **THEN** `message_capacity_set` is `false` and the default value does not
  participate in the capacity check
