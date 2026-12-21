# Spec Delta

## ADDED Requirements

### Requirement: Reviewed layering rules have mechanical gates

Selected reviewed rules in `docs/agents/architecture-rules.md` SHALL be enforced by a static gate: library code SHALL contain no `int main` entry point, no module SHALL name a sibling daemon (`tools/nexigen-*` mapped to another module), and shared utilities SHALL NOT open a top-level bare `detail` namespace outside the module namespace. Violations SHALL fail naming file, line and rule.

#### Scenario: Library entry point fails

- **WHEN** a header or source under `include/nexigen/` or `src/` defines `int main` or a `main.cpp` entry file exists there
- **THEN** the gate exits non-zero naming the file, line and rule 2.5

#### Scenario: Sibling daemon name fails

- **WHEN** library code of one module names a daemon from `tools/nexigen-*` mapped to another module
- **THEN** the gate exits non-zero naming the file, line, module and foreign daemon

#### Scenario: Bare top-level detail namespace fails

- **WHEN** a header or source opens `namespace detail` outside `nexigen::<module>`
- **THEN** the gate exits non-zero naming the file, line and rule 3.4

#### Scenario: Clean tree passes the reviewed-rules gate

- **WHEN** library code has no entry point, no foreign sibling daemon name and no bare top-level detail namespace
- **THEN** the gate exits zero and reports the checked rules
