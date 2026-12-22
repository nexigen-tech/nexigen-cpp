# Spec Delta

## MODIFIED Requirements

### Requirement: Local process recovery

When a non-critical process status becomes `Expired`, the daemon SHALL send a restart
request with a PHM-generated `request_id`, process identity (`pid`/name) and Function
Group to the Execution Manager over a request-response channel without serialization.
The answer SHALL mean "admitted for restart", not "restarted": absent, timed-out or
`Rejected` SHALL count as failed recovery and escalate, while `Accepted` ends the
daemon's participation in that attempt.

#### Scenario: Expired process is restarted

- **WHEN** a non-critical process expires and the daemon sends a restart request
- **THEN** the Execution Manager receives the request identifying that process, and the daemon stops waiting once it answers `Accepted`

#### Scenario: Rejected restart escalates

- **WHEN** the Execution Manager answers `Rejected` with a reason
- **THEN** the daemon treats local recovery as failed, records the reason, and applies the escalation path

#### Scenario: Missing Execution Manager escalates

- **WHEN** no Execution Manager answers within the response timeout
- **THEN** the daemon treats local recovery as failed and applies the escalation path

#### Scenario: Accepted restart is not treated as completed

- **WHEN** the Execution Manager answers `Accepted` and the process is restarted later
- **THEN** the daemon reports no recovery failure and takes no further action for that attempt
