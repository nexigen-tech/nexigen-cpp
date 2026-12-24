# Spec Delta

## ADDED Requirements

### Requirement: Composite logger suspend and resume for fork safety

`CompositeLogger<Loggers...>` SHALL expose non-terminal `suspend() noexcept -> core::Status` and `resume() noexcept -> core::Status` when every member supports suspension. `suspend()` SHALL drain accepted records, stop/join every worker, and release transport handles; `resume()` SHALL recreate/start workers with original configuration. Suspension SHALL be distinct from terminal `quiesce()` and preserve diagnostics and drop accounting.

#### Scenario: Both mirror members are suspended and resumed

- **WHEN** `suspend()` then `resume()` is called on `CompositeLogger<FileLogger<>, Iceoryx2Logger<>>`
- **THEN** both member workers are stopped and joined and transport handles released during suspension, and both workers operate again with the original configuration after resume

#### Scenario: Accepted records are drained before workers stop

- **WHEN** records are accepted immediately before `suspend()`
- **THEN** `suspend()` finishes delivering accepted records to each member before its worker stops

#### Scenario: Suspend is not quiescence

- **WHEN** a composite is suspended and later resumed
- **THEN** record methods work again after resume, unlike a quiesced logger, and no worker thread exists between suspension and resume

#### Scenario: Suspended composite renders diagnostics

- **WHEN** `to_string()` is evaluated while suspended
- **THEN** the composite renders its level, member count, and each member's diagnostic state without error
