# Spec Delta

## MODIFIED Requirements

### Requirement: Quiescence is terminal and idempotent

A quiesced logger SHALL NOT be restarted by the quiescence contract, a repeated
`quiesce()` SHALL report success without repeating the drain, and `flush()` after
quiescence SHALL return `NotInitialized`.

While the consumer is running, a repeated `initialize()` SHALL return
`ErrorCode::Conflict` before constructing or destroying a sink, reconfiguring
producer calibration, or creating a transport node. The already running logger
SHALL remain usable and its worker/sink SHALL be left intact.

#### Scenario: Repeated quiesce is harmless

- **WHEN** `quiesce()` is called twice
- **THEN** the second call returns success, the sink is not contacted again, and
  no sanitizer reports a problem

#### Scenario: Flush after quiescence reports NotInitialized

- **WHEN** `flush()` is called on a quiesced logger
- **THEN** it returns `ErrorCode::NotInitialized`

#### Scenario: Initialize while running is rejected

- **WHEN** `initialize()` is called a second time on a logger whose consumer is
  still running
- **THEN** the second call returns `ErrorCode::Conflict`, the original sink and
  worker remain alive, and a subsequent record is still flushed by the original
  worker
