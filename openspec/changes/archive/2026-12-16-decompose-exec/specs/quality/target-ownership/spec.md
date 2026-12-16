# Spec Delta

## ADDED Requirements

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
