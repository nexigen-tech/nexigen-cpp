# Spec Delta

## ADDED Requirements

### Requirement: COM builds use one documented RTTI mode and production code stays RTTI-free

RTTI mode SHALL follow the build mode: COM-free uses `-fno-exceptions -fno-rtti`; COM-enabled uses `-fno-exceptions -frtti` for every project TU via shared options, with no local target/source override. Production sources in `include/`, `src/`, `tools/`, `examples/` and `benchmarks/` SHALL not use `dynamic_cast`, `typeid`, `<typeinfo>` or `std::type_info`; the gate SHALL name violations, and tests may opt in only for ABI pins. Docs and `openspec/config.yaml` SHALL describe this exception.

#### Scenario: COM-free build enforces no RTTI

- **WHEN** a COM-free tree (`NEXIGEN_ENABLE_COM=OFF`) is configured
- **THEN** every project compile command carries `-fno-rtti` and none carries `-frtti`

#### Scenario: COM build uses one RTTI mode

- **WHEN** a COM-enabled tree (`NEXIGEN_ENABLE_COM=ON`) is configured
- **THEN** every project compile command carries `-frtti` and none carries `-fno-rtti`, while `-fno-exceptions` remains applied in both modes
- **AND** no target- or source-local RTTI override remains

#### Scenario: Production code cannot use RTTI constructs

- **WHEN** a production source under `include/`, `src/`, `tools/`, `examples/` or `benchmarks/` contains `typeid`, `dynamic_cast`, `<typeinfo>` or `std::type_info` without an explicit opt-out
- **THEN** the RTTI policy gate exits non-zero and names the path and line

#### Scenario: Tests may opt in only for ABI pins

- **WHEN** a test source requires `typeid` for an iceoryx2 ABI pin or negative compile probe
- **THEN** the production-source gate does not scan tests and the test inherits the build-mode flag without a local target/source RTTI override

#### Scenario: Documentation and OpenSpec agree with the build

- **WHEN** `docs/architecture.md`, `docs/project-brief.md`, `docs/project-overview*.md`, `docs/agents/architecture-rules.md`, `README.md`, `docs/agents/quality-gates.md`, ADR 0048 and `openspec/config.yaml` are inspected
- **THEN** they consistently state COM-free `-fno-rtti`, COM-enabled `-frtti` for every TU with the iceoryx2/ABI reason, and the production-code prohibition
