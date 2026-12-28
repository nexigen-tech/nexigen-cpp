# Spec Delta

## MODIFIED Requirements

### Requirement: Prepare-for-transition handshake

Before commanding the EM to stop processes for a transition, the SM SHALL publish a
`TransitionPreparation(TargetState)` pre-notification on
`Nexigen/<run_id>/SM/Preparation` and start a `preparation_timeout`; it SHALL send
the final EM command when `preparation_timeout` elapses (v1 exposes no
acknowledgement channel on the preparation service).

#### Scenario: Services acknowledge before the switch

- **WHEN** a transition is prepared on `Nexigen/<run_id>/SM/Preparation`
- **THEN** the pre-notification carries the target state on the run-scoped preparation service and the final EM command is held until the preparation deadline

#### Scenario: Timeout forces the switch

- **WHEN** the preparation deadline elapses without a service acknowledgement
- **THEN** the SM proceeds with the final command anyway

#### Scenario: Legacy preparation service is removed

- **WHEN** the SM prepares a transition for `run-42`
- **THEN** it publishes only on `Nexigen/run-42/SM/Preparation` and opens no `Nexigen/SM/Preparation`
