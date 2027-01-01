# Spec Delta

## MODIFIED Requirements

### Requirement: `exec` splits into ordered sub-area targets inside one module

The `exec` module SHALL stay rank 6 (`nexigen::exec`, unchanged include paths). Each of its 61 headers SHALL be owned once by one exec target: `nexigen_exec_manifest`, `nexigen_exec_state_control` and `nexigen_exec_supervision` own non-COM headers; COM-gated `nexigen_state_client` and `nexigen_exec_control` keep theirs. `nexigen_exec` SHALL be the INTERFACE umbrella with the `nexigen::exec` alias; all targets SHALL be in `cmake/link-targets.tsv`, exported and installed from public file sets.

#### Scenario: The module graph, rank and public paths stay unchanged

- **WHEN** `cmake/layering.tsv`, `cmake/check_link_graph.py` and the header tree are inspected
- **THEN** `exec` is still rank 6, the 67 current direct module include edges are unchanged, the 61 exec headers (41 public, 20 detail) keep their paths and namespace, and every header is owned by exactly one target

#### Scenario: Sub-area targets are exported and installed

- **WHEN** the tree is configured and installed with COM ON and COM OFF
- **THEN** `nexigen::exec` links `nexigen::exec_manifest`, `nexigen::exec_supervision` and `nexigen::exec_state_control` transitively, every public exec header is installed from its owning target's file set, and both COM and COM-free configure fixtures record the umbrella links

#### Scenario: The primary target is an INTERFACE umbrella in the facts

- **WHEN** `cmake/check_architecture_docs.py --root .` validates the module tables
- **THEN** the `exec` row states primary target `nexigen_exec`, type `INTERFACE` and 61 headers, and the generated facts and diagram stay in parity

### Requirement: Large exec units are split along their phase seams

`src/exec/suite/suite_manifest.cpp` SHALL be split into manifest serialization/parsing and manifest validation units owned by `nexigen_exec_manifest`, and `src/exec/control/execution_manager.cpp` SHALL be split into orchestration and child-launch units owned by `nexigen_exec_supervision`. Each resulting source file SHALL be smaller than the pre-split file, every function SHALL stay at CCN ≤ 15, and JSON, CLI, process supervision, diagnostic text and exit behavior SHALL be unchanged.

#### Scenario: The split units preserve behavior and complexity

- **WHEN** the split source units and test registration are inspected
- **THEN** the manifest validation and launch units remain present and owned by their sub-area targets, the exec, state-client, suite and CLI/e2e test targets stay registered, and `check_complexity.py --threshold 15` reports no violation

#### Scenario: Every split unit belongs to its sub-area target

- **WHEN** the new source files are inspected in the build graph
- **THEN** the manifest validation unit is compiled into `nexigen_exec_manifest`, the launch unit into `nexigen_exec_supervision`, and the link-graph/configure gates remain green

### Requirement: `exec` public surface and behavior are preserved

The change SHALL NOT add or remove an `exec` public header, rename a type or symbol, change a payload layout/JSON form, or alter any externally observable behavior of the existing `exec/*` capabilities. Doxygen comments in touched headers SHALL be updated, and no forwarding shim SHALL be added because no path moves.

#### Scenario: The public surface is unchanged

- **WHEN** the installed exec headers and exported symbols are compared before and after
- **THEN** the 41 public headers are the same installed set, every public exec header is owned once by one exec target, and no forwarding shim is added

#### Scenario: Existing exec tests pass without relaxation

- **WHEN** the exec, state-client, suite-control, EM orchestration and CLI/e2e test sources are inspected
- **THEN** the test targets stay registered without weakened assertions or added skips, and the static gates report zero baseline rows
