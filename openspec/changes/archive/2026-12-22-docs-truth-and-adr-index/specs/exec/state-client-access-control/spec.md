# Spec Delta

## MODIFIED Requirements

### Requirement: Function-Group-port authorization

A manifest MAY declare `FunctionGroupPortMapping` entries pairing `requester_id` with
`function_group`. Mapping SHALL provide `to_string()`, ADL JSON and `std::formatter`.
Validation SHALL reject unsafe ids and undeclared groups. With mappings, `StateClient`
SHALL accept `SetState` only when a mapping matches command `requester_id` and Function
Group; otherwise it SHALL reject with `StateResult::AccessDenied`, leaving the group
unchanged. An empty list keeps accept-all.

#### Scenario: Authorized requester switches a group

- **WHEN** the mapping lists `(sm, ADAS)` and the command carries `requester_id=sm` for `ADAS`
- **THEN** the EM executes the transition

#### Scenario: Unknown requester is rejected

- **WHEN** the mapping is non-empty and the command carries an unlisted requester
- **THEN** the EM acknowledges `AccessDenied` and the group state does not change

#### Scenario: Empty mapping keeps compatibility

- **WHEN** the manifest declares no port mapping
- **THEN** a command without a requester id is processed as before
