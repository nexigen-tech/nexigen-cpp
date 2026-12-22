# exec/state-client-access-control Specification

## Purpose

Defines requester identity on StateCommand and the Function-Group-port authorization that restricts which requesters may change each Function Group.

## Requirements

### Requirement: Requester identity in StateCommand

`StateCommand` SHALL carry a fixed-size `requester_id` alongside the Function
Group and target state. Existing senders MAY leave it empty. The command SHALL
remain a trivially copyable `com::concepts::Message`, and its conversion set
SHALL render the requester.

#### Scenario: Command round-trips the requester

- **WHEN** a command with a requester id, group, and state is rendered and sent
- **THEN** the receiver reads the same requester id without serialization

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

### Requirement: State Manager propagates the requester

The SM SHALL copy the `TriggerRequest::requester_id` into the pending
transition and then into the `StateCommand` sent to the EM. The SM's internal
RootFG lifecycle client SHALL use its configured application name, or `sm`
when no name is configured, as the requester.

#### Scenario: Trigger requester reaches the EM

- **WHEN** a TriggerIn request with `requester_id=phm` is accepted
- **THEN** the eventual `StateCommand` carries `phm`

#### Scenario: Internal RootFG request names the SM

- **WHEN** the SM commands `RootFG:Verify` during startup
- **THEN** the command carries the SM application name or `sm`
