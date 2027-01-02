# quality/target-ownership Specification

## Purpose

Defines header ownership: every header under `include/nexigen/` belongs to exactly one
CMake target and file set, the link-graph check uses that ownership instead of guessing at
module granularity, the install surface is the union of public file sets, and a module may
be reorganized into subdirectories without changing its rank.

## Requirements

### Requirement: Every header is owned by exactly one target

Each header under `include/nexigen/` SHALL appear in exactly one `FILE_SET HEADERS` of
exactly one `nexigen_*` target, or be explicitly marked internal in the same target's
private sources. The check SHALL fail and name the header when one is unowned, owned twice,
or owned by a target of another module.

#### Scenario: An unowned header fails

- **WHEN** a header exists under `include/nexigen/` and no target lists it
- **THEN** the ownership check exits non-zero and names the header

#### Scenario: A doubly owned header fails

- **WHEN** a header appears in two targets' file sets
- **THEN** the check exits non-zero and names both targets

#### Scenario: A header owned by the wrong module fails

- **WHEN** a header under `include/nexigen/exec/` is owned by a `metrics` target
- **THEN** the ownership check exits non-zero and names the header and the target

#### Scenario: Adapter headers are owned by their adapter target

- **WHEN** the ownership table is read
- **THEN** `logging/com_logger.hpp`, `metrics/com_metric_sink.hpp`,
  `tracing/com_trace_sink.hpp` and `hw/can/com/*` are owned by the corresponding
  `*_com` target, not by the module's primary target
### Requirement: The link check uses the owning target

An include found in a header owned by target T SHALL be satisfied by a link of T itself,
with a propagating visibility when the header is in T's public file set. A link of a
sibling target of the same module SHALL NOT satisfy it. An include found in a source file
under `src/` SHALL be satisfied by any link of the module's targets, as before.

#### Scenario: A sibling adapter no longer satisfies a primary header

- **WHEN** a primary header of module M includes a header of N and only a `*_com` adapter of M links N
- **THEN** the check reports a violation naming the owning target and the include

#### Scenario: An adapter header is satisfied by its own links

- **WHEN** `logging/com_logger.hpp`, owned by `nexigen_logging_com`, includes `com`
- **THEN** the check reports no violation, because the owning target links `com`

#### Scenario: A source include still uses the module's links

- **WHEN** `src/exec/suite/suite_supervisor.cpp` includes a header of `app` and `nexigen_exec` links `app`
- **THEN** the check reports no violation

### Requirement: The install surface is the public file sets

The project SHALL install the public header file sets of its targets plus exactly the `both`/`com_only` definitions-support rows from `cmake/definitions-support.tsv` (ADR 0051). A private-file-set or internal header SHALL NOT be installed, and the installed tree SHALL pass `tests/packaging/smoke_test.sh`.

#### Scenario: Detail headers are not installed

- **WHEN** `cmake --install` runs
- **THEN** only the registry rows allowed for the COM mode appear under `<prefix>/include/nexigen/*/detail/`, and no private or internal header is installed

#### Scenario: Public headers are installed from the file sets

- **WHEN** a target's public file set gains a header
- **THEN** that header appears in the installed tree without editing the install rules

### Requirement: A module may be reorganized inside its rank

A module's headers and sources MAY move into subdirectories of the module without changing its rank or its module name. A moved public header SHALL leave a marked forwarding shim at its old path, and repository code SHALL use the new path.

#### Scenario: A subdivision keeps the rank

- **WHEN** a public header moves into a subdirectory of its module and its old path holds a marked forwarding shim
- **THEN** `cmake/layering.tsv` is unchanged, the layering gate passes with the shim within budget, and only `tests/contracts/shim_compat_test.cpp` may include it

#### Scenario: Internal code follows the new path

- **WHEN** the layering gate scans repository code that includes the moved header and a non-compatibility file that includes the shim
- **THEN** the new-path include passes while the shim include exits non-zero naming the shim path and offending file

### Requirement: The build system is defined per module

Each module SHALL define its targets, sources, header file sets, links, compile
definitions and precompiled header in `src/<module>/CMakeLists.txt`, and the root file
SHALL only configure options, the shared options target, the package export and
`add_subdirectory` calls.

#### Scenario: A module's target is defined in its own file

- **WHEN** `nexigen_exec`'s definition is searched for
- **THEN** it is found in `src/exec/CMakeLists.txt`, and the root file only calls `add_subdirectory`

#### Scenario: The root file stays small

- **WHEN** the root `CMakeLists.txt` is measured
- **THEN** it is at most 400 lines, and the recorded size in the ADR reflects the split

#### Scenario: The configure result is unchanged

- **WHEN** the tree is configured before and after the split
- **THEN** the set of targets, their sources and their link sets are identical, and the full suite passes

### Requirement: A module may expose ordered sub-area targets inside its rank

A module MAY expose secondary library targets for its sub-areas inside one rank and namespace,
with an INTERFACE primary umbrella linking them. Every header SHALL stay owned by one target,
every sub-area target SHALL be exported and installed, and the same-module target graph SHALL be
acyclic. The link-graph gate SHALL resolve same-module includes against the owning target's
links, so a sibling does not satisfy an include unless linked.

#### Scenario: A same-module downward include passes

- **WHEN** a header owned by a higher sub-area target of module M includes a header owned by a
  lower sub-area target of M and the higher target links the lower target
- **THEN** `check_link_graph.py` reports no violation

#### Scenario: A same-module upward include fails

- **WHEN** a header owned by a lower sub-area target includes a header owned by a higher
  sub-area target of the same module and no link exists in that direction
- **THEN** `check_link_graph.py` reports `include without link` with the owning target and
  exits non-zero

#### Scenario: Sub-area targets are in the ownership, export and install graphs

- **WHEN** the module's header ownership map, `cmake/link-targets.tsv`, `NEXIGEN_EXPORT_TARGETS`
  and the installed package are inspected
- **THEN** every sub-area target has a row with role `secondary`, every public header is
  installed from its owner's file set, and the primary umbrella is an INTERFACE target whose
  export name remains the module's alias

#### Scenario: Configure baseline records the new targets

- **WHEN** the configure-equivalence fixtures are regenerated and compared
- **THEN** the new sub-area targets' sources, include directories, definitions, links and PCH
  are recorded, and the fixture matches in both COM configurations
