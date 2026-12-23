# Spec Delta

## MODIFIED Requirements

### Requirement: EM action sink

`LsmRuntime` SHALL execute `RequestFunctionGroupState` by sending a
`StateCommand` to the EM with the originating requester id and a monotonically
increasing request id, retrying `InProgress` up to the group's transition
timeout. `PublishState` SHALL update the group's entry in the single run-scoped
`SmStatusSnapshot` Field on `Nexigen/<run_id>/SM/Status`, including its change
timestamp. A com failure SHALL fail the action.

#### Scenario: Request action reaches the EM

- **WHEN** an LSM transition contains `RequestFunctionGroupState`
- **THEN** the EM receives the command with the group, target, and requester

#### Scenario: Publish action updates the field

- **WHEN** an LSM transition contains `PublishState`
- **THEN** readers of `Nexigen/<run_id>/SM/Status` observe the group's new state in the snapshot
