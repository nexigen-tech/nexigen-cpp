# Spec Delta

## MODIFIED Requirements

### Requirement: Identifier is attribution, not authentication

The identifier SHALL be an observability label value type only. Consumers SHALL NOT use it to authorize a process, grant capabilities, or accept a health claim; identity verification SHALL remain the responsibility of the platform health claim and its supervisor (`phm/identity` checkpoint claims verified by process name, pid and uid credentials, not by the telemetry identifier). The `AppId` type SHALL carry no authorization, capability or health API or state.

#### Scenario: A spoofed identifier grants nothing

- **WHEN** a process publishes frames carrying another application's identifier
- **THEN** the frames are attributed to that identifier value for diagnostics only; `AppId` exposes no authorization, capability or health-claim API or state, and no privilege follows from the value

#### Scenario: Health identity remains separately verified

- **WHEN** a supervised application publishes its identity claim
- **THEN** the health supervisor validates the name, pid and uid claim against its manifest and process credentials (`/proc`), not against the telemetry identifier
