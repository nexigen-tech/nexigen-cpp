# exec/subareas Specification

## Purpose

Defines the sub-area decomposition of the rank-6 `exec` module: ordered
sub-area static targets under an INTERFACE umbrella, ownership of every exec
header, the out-of-line state tracker, the split large translation units and
the preserved exec public surface and behavior.

## Requirements

### Requirement: `exec` splits into ordered sub-area targets inside one module

The `exec` module SHALL stay one rank-6 module with namespace `nexigen::exec` and unchanged
include paths. Each of its 63 headers SHALL be owned once by `nexigen_exec_manifest`,
`nexigen_exec_state_control` or `nexigen_exec_supervision`; the primary `nexigen_exec` SHALL
be an INTERFACE umbrella linking all three and keeping the `nexigen::exec` alias. All targets
SHALL be listed in `cmake/link-targets.tsv`, exported and installed from their public file sets.

#### Scenario: The module graph, rank and public paths stay unchanged

- **WHEN** `cmake/layering.tsv`, `cmake/check_link_graph.py` and the header tree are inspected
  after the split
- **THEN** `exec` is still rank 6, the 68 direct module include edges are unchanged, the 63
  exec headers (48 public, 15 detail) keep their paths and namespace, and every header is owned
  by exactly one target

#### Scenario: Sub-area targets are exported and installed

- **WHEN** the tree is configured and installed with COM ON and COM OFF
- **THEN** `nexigen::exec` links `nexigen::exec_manifest`, `nexigen::exec_supervision` and
  `nexigen::exec_state_control` transitively, every public exec header is installed from its
  sub-area target's file set, and the packaging smoke test passes in both modes

#### Scenario: The primary target is an INTERFACE umbrella in the facts

- **WHEN** `cmake/check_architecture_docs.py --root .` validates the module tables
- **THEN** the `exec` row states primary target `nexigen_exec`, type `INTERFACE` and 63 headers,
  and the generated facts and diagram stay in parity

### Requirement: Sub-area target links are acyclic and mechanically checked

The sub-area target graph SHALL be acyclic: `nexigen_exec_state_control` links
`nexigen_exec_manifest`, `nexigen_exec_supervision` links both, the umbrella links all three,
and the COM targets link `nexigen_exec` and their COM dependencies. Includes SHALL resolve against
the owning target; no `cmake/link-graph-baseline.tsv` row may be added.

#### Scenario: A downward sub-area include passes

- **WHEN** a `nexigen_exec_supervision` header includes a `nexigen_exec_manifest` or
  `nexigen_exec_state_control` header
- **THEN** `check_link_graph.py` reports no violation because the supervision target links those
  targets

#### Scenario: An upward sub-area include fails

- **WHEN** a header owned by `nexigen_exec_manifest` includes a header owned by
  `nexigen_exec_supervision` (or `nexigen_exec_state_control` includes `nexigen_exec_supervision`)
- **THEN** `check_link_graph.py` reports `include without link` naming the owning target and
  exits non-zero, because the lower target does not link the higher target

#### Scenario: The same-module link graph is acyclic

- **WHEN** the targets are configured and linked
- **THEN** the sub-area graph is acyclic and both COM configurations configure, build and pass
  the configure-equivalence check with the regenerated fixtures

### Requirement: `ExecutionStateTracker` definitions are compiled out of line

`include/nexigen/exec/state/execution_state_tracker.hpp` SHALL declare the same
`ExecutionStateTracker` class, public methods, Doxygen contract and class layout, while its
member bodies and free `to_string` definition live in
`src/exec/state/execution_state_tracker.cpp`, owned by `nexigen_exec_state_control`. The class
SHALL remain COM-free, single-threaded cold path, with unchanged state transitions, readiness
confirmation, exit classification and diagnostic output.

#### Scenario: The header carries declarations only

- **WHEN** `include/nexigen/exec/state/execution_state_tracker.hpp` is inspected
- **THEN** the public methods are declarations, no method body remains inline, and the header
  still compiles without COM

#### Scenario: Existing tracker behavior is unchanged

- **WHEN** the process-types, state-client and app-suite tests run through the `nexigen_exec`
  umbrella
- **THEN** readiness, oneshot completion, failure classification and `to_string()` output match
  the pre-change results

### Requirement: Large exec units are split along their phase seams

`src/exec/suite/suite_manifest.cpp` SHALL be split into manifest serialization/parsing and
manifest validation units owned by `nexigen_exec_manifest`, and
`src/exec/control/execution_manager.cpp` SHALL be split into orchestration and child-launch
units owned by `nexigen_exec_supervision`. Each resulting source file SHALL be smaller than the
pre-split file, every function SHALL stay at CCN ≤ 15, and JSON, CLI, process supervision,
diagnostic text and exit behavior SHALL be unchanged.

#### Scenario: The split units preserve behavior and complexity

- **WHEN** the exec, suite, state-client and CLI/e2e tests run after the split
- **THEN** all results and user-visible output are unchanged and `check_complexity.py --threshold 15`
  reports no violation in the new units

#### Scenario: Every split unit belongs to its sub-area target

- **WHEN** the new source files are inspected in the build graph
- **THEN** the manifest validation unit is compiled into `nexigen_exec_manifest`, the launch
  unit into `nexigen_exec_supervision`, and the link-graph/configure gates remain green

### Requirement: `exec` public surface and behavior are preserved

The change SHALL NOT add or remove an `exec` public header, rename a type or symbol, change a
payload layout/JSON form, or alter any externally observable behavior of the existing `exec/*`
capabilities. Doxygen comments in touched headers SHALL be updated, and no forwarding shim
SHALL be added because no path moves.

#### Scenario: The public surface is unchanged

- **WHEN** the installed exec headers and exported symbols are compared before and after
- **THEN** the 48 public headers are the same set and the documented public types, functions
  and signatures are unchanged (the tracker's out-of-line definitions keep those symbols in the
  module archives)

#### Scenario: Existing exec tests pass without relaxation

- **WHEN** the full exec, state-client, suite-control, EM orchestration and CLI/e2e suites run
  in Debug, Release, TSan and ASan COM and COM-free configurations
- **THEN** they pass without weakening assertions, and all static gates report zero baseline
  rows
