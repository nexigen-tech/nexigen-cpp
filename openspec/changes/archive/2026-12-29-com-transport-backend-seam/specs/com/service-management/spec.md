# Spec Delta

## MODIFIED Requirements

### Requirement: Protocol-independent boundary

The public surface SHALL expose only `nexigen::com` types: no installed header or public signature shall include or name `iox2`, expose native transport handles, or require iceoryx2 include paths. Business code SHALL create `Publisher`/`Subscriber`/`Client`/`Server`/`Field` through the com interface and never name a transport type; transport implementations SHALL be replaceable behind the private backend seam without component source changes.

#### Scenario: Business code is transport-agnostic

- **WHEN** an application or component builds against installed public headers without iceoryx2 include paths and uses only `nexigen::com` names
- **THEN** no `iox2` include or symbol appears in its translation unit or compile command, and changing `NEXIGEN_COM_BACKEND` does not change its source
