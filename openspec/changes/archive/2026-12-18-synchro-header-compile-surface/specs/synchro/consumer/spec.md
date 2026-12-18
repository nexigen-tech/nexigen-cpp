# Spec Delta

## ADDED Requirements

### Requirement: Consumer and runner headers are declaration surfaces with installed definitions support

`nexigen/synchro/sync_consumer.hpp` and `sync_runner.hpp` SHALL declare `SyncConsumer<Logger>` and `SyncRunner<Logger>` with project-include closures ≤ 50 each, moving template bodies to installed COM-only `synchro/detail/sync_consumer_impl.hpp` and `sync_runner_impl.hpp` (not public headers). Using them SHALL require those support headers and omission SHALL fail diagnosably; behavior and diagnostics SHALL stay unchanged.

#### Scenario: Consumer and runner declarations stay lightweight

- **WHEN** the transitive project-include closures of `nexigen/synchro/sync_consumer.hpp` and `sync_runner.hpp` are computed
- **THEN** each is at most 50 headers and neither includes event channel/consumer-set implementation, concrete metric instrument or runtime implementation headers

#### Scenario: Consumer and runner use installed support

- **WHEN** a translation unit instantiates `SyncConsumer`/`SyncRunner` and includes the corresponding support header
- **THEN** it compiles, links and runs with unchanged handlers, continuity, loss reconciliation, late/watchdog, wait-set and diagnostics behavior; declaration-only TUs compile without support and omitting it fails diagnosably

#### Scenario: Support is COM-only and behaviour is preserved

- **WHEN** COM/COM-free packaging and the consumer, runner, integration, allocation and latency suites run
- **THEN** both support headers are installed only in COM mode as registry-declared definitions-support headers, all existing synchro/COM behavior and latency tests pass, and no public header count/module graph changes
