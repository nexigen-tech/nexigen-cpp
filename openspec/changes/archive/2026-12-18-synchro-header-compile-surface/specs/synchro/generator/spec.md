# Spec Delta

## ADDED Requirements

### Requirement: The generator header is a declaration surface with installed definitions support

`nexigen/synchro/sync_generator.hpp` SHALL declare `SyncGenerator<Logger>` with project-include closure ≤ 50, moving template bodies to installed COM-only `synchro/detail/sync_generator_impl.hpp` (not a public header). Using a generator SHALL require that support header and omission SHALL fail diagnosably; behavior, diagnostics and formatter SHALL stay unchanged.

#### Scenario: Generator declaration stays lightweight

- **WHEN** the transitive project-include closure of `nexigen/synchro/sync_generator.hpp` is computed
- **THEN** it is at most 50 headers and does not include event transport, concrete metrics instrument or worker implementation headers

#### Scenario: Generator creation uses installed support

- **WHEN** a translation unit creates or starts `SyncGenerator` and includes `nexigen/synchro/detail/sync_generator_impl.hpp`
- **THEN** it compiles, links and runs with unchanged behavior, diagnostics and event timing, while a declaration-only translation unit compiles without the support header and omitting it for creation fails diagnosably

#### Scenario: Generator support is COM-only and observable

- **WHEN** the package is installed/checked in COM or COM-free mode and the generator test/probe suites run
- **THEN** the support header is installed only in COM mode as a registry-declared definitions-support header, all generator behaviour/allocation/latency tests pass, and no public header count or module graph changes
