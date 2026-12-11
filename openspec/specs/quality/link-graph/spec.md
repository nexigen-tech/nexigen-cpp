# quality/link-graph Specification

## Purpose

Defines the enforceable consistency between the include graph and the declared
CMake link graph: which module links which, how the link graph is checked against
the includes of each module and against the rank table, and how pre-existing
mismatches are recorded and driven to zero.

## Requirements

### Requirement: Every nexigen target maps to exactly one module

The repository SHALL map every `nexigen_*` library target declared in the root
`CMakeLists.txt` to exactly one module of the layering rank table, and SHALL name the
primary target of each module, in one tracked table. The check SHALL fail and name the
target when a `nexigen_*` library target appears in CMake and has no row, and when a
row names a target or module that does not exist.

#### Scenario: An unmapped target fails

- **WHEN** a `nexigen_*` library target is added to CMake without a row in the target table
- **THEN** the link-graph check exits non-zero and names the target

#### Scenario: A stale row fails

- **WHEN** the target table names a target that CMake no longer declares
- **THEN** the check exits non-zero and names the row

#### Scenario: Secondary targets belong to their module

- **WHEN** a target such as a COM adapter or a state-client library is mapped to a module in the table
- **THEN** its links count as links of that module

### Requirement: Included modules must be linked

For every module M, each module N that a file of M includes SHALL be reachable from
the targets of M by declared links. An include from a public header under `include/`
SHALL need a propagating link (`PUBLIC` or `INTERFACE`); an include from a source file
under `src/` SHALL accept any link. The check SHALL report each violation as
`<module> -> <module>: include without link (<kind>, <count> line(s))`.

#### Scenario: A header include without a link fails

- **WHEN** a header of module M includes a header of module N and no target of M links N through a propagating link
- **THEN** the check exits non-zero and reports the pair with kind `hdr`

#### Scenario: A private link is enough for a source include

- **WHEN** only a `src/` file of M includes a header of N and a target of M links N with `PRIVATE`
- **THEN** the check reports no violation for that pair

#### Scenario: A private link is not enough for a header include

- **WHEN** a public header of M includes a header of N and the only link to N is `PRIVATE`
- **THEN** the check reports a violation of kind `hdr`

### Requirement: Reachability starts from all of a module's targets and continues through primary targets

Reachability for module M SHALL start from the links of every target of M, secondary
targets included, and SHALL continue only through the primary target of each other
module. A link that exists only on another module's secondary target SHALL NOT make a
module reachable for M.

#### Scenario: A link reached through another module's adapter does not count

- **WHEN** M links module L through L's primary target and only L's COM adapter target links N
- **THEN** an include of N from M is a violation

#### Scenario: A module's own COM adapter counts for that module

- **WHEN** a module's COM adapter target links `com` and a file of that module includes a `com` header
- **THEN** the check reports no violation for that pair

#### Scenario: A primary-to-primary chain counts

- **WHEN** M links the primary target of L and the primary target of L links N with a propagating link
- **THEN** an include of N from a header of M is satisfied

### Requirement: Links respect the rank table

A declared link from a target of module M to a target of module N SHALL NOT exist
when the rank of N is greater than or equal to the rank of M. The check SHALL name
the link as `<target> -> <target>: link against rank` and exit non-zero.

#### Scenario: An upward link fails

- **WHEN** a target of a lower-ranked module links a target of a higher-ranked module
- **THEN** the check exits non-zero and names both targets

#### Scenario: A same-rank link fails

- **WHEN** a target of module M links a target of a different module with the same rank
- **THEN** the check exits non-zero

#### Scenario: Third-party links are ignored

- **WHEN** a target links `Threads::Threads` or an iceoryx2 library
- **THEN** the check does not treat it as a nexigen link

### Requirement: Unused module links are reported

A declared direct link from module M to module N such that no file of M includes a
header of N SHALL be reported as `link without include`. Each such report SHALL be
fixed or recorded in the baseline.

#### Scenario: An unused link is reported

- **WHEN** a target of M links N and no file of M includes a header of N
- **THEN** the check reports `link without include` for the pair and fails unless baselined

#### Scenario: A used link is not reported

- **WHEN** a target of M links N and a file of M includes a header of N
- **THEN** the check reports nothing for the pair

### Requirement: Existing mismatches are recorded in a dated, shrink-only baseline

Mismatches that existed when the gate was introduced SHALL be listed in a tracked
baseline with the module pair, the rule, the kind, the include-line count, a deadline
and a reason per row. A mismatch not in the baseline SHALL fail the check. A row whose
mismatch no longer exists, a row whose count is lower than recorded, and a row past
its deadline SHALL each fail the check. A row SHALL NOT be added or increased after
the gate lands.

#### Scenario: A new mismatch is not covered

- **WHEN** a mismatch appears that has no matching baseline row
- **THEN** the check exits non-zero

#### Scenario: A grown count fails

- **WHEN** the number of include lines for a baselined pair is higher than the recorded count
- **THEN** the check exits non-zero

#### Scenario: A fixed mismatch leaves a stale row

- **WHEN** a baseline row names a mismatch that no longer exists, or whose count dropped below the recorded value
- **THEN** the check exits non-zero and asks for the row to be deleted or lowered

#### Scenario: An expired row fails

- **WHEN** a row's deadline is earlier than the check date
- **THEN** the check exits non-zero and names the row

### Requirement: The declared graph is repaired, not deferred

After this change the baseline SHALL be empty. Every module whose files include
`contracts` SHALL link the contracts target with a propagating link; the primary
recorder target SHALL NOT link `com`; and the modules whose includes were reported
without a link SHALL each have the link declared, including `app` → `com` and
`app` → `phm`, which SHALL be declared inside the option block that creates those
targets.

#### Scenario: Contracts is linked by its consumers

- **WHEN** `exec`, `sm`, `phm` and `app` include contracts headers
- **THEN** each has a propagating link to the contracts target and the baseline has no `contracts` row

#### Scenario: The recorder stays COM-free

- **WHEN** the declared links of the primary recorder target are listed
- **THEN** none of them is `com`, and the recorder COM adapter target is the only recorder target that links `com`

#### Scenario: No baseline rows remain

- **WHEN** the link-graph check runs on the finished change
- **THEN** it reports zero violations with an empty baseline, and a baseline row added back fails the check

### Requirement: The check models the all-options-enabled configuration

The check SHALL evaluate the include and link graphs with every optional build option
enabled, treating a link declared inside an option block as present. A dependency that
exists only under an option SHALL be declared inside that option's block, so that the
check's model and the per-configuration builds agree.

#### Scenario: A link inside an option block is present

- **WHEN** a target links another target inside `if(NEXIGEN_ENABLE_COM)`
- **THEN** the check treats the link as present and an include satisfied by it is not reported

#### Scenario: An option-gated target linked outside its option fails the configure

- **WHEN** a target links `nexigen_phm` outside `if(NEXIGEN_ENABLE_COM)` and the tree is configured with `NEXIGEN_ENABLE_COM=OFF`
- **THEN** the configure fails naming the missing target, and the check is not what catches it

#### Scenario: The option-off build is the verification for option-off behavior

- **WHEN** the change is complete
- **THEN** a `NEXIGEN_ENABLE_COM=OFF` tree configures, builds and passes `ctest`

### Requirement: The link-graph check runs wherever the other static gates run

The check SHALL run in the shared quality-gate runner used by the pre-commit and
pre-push hooks, in `scripts/validate.sh`, in the CI job that runs the static gates,
and as a test-suite entry with the same inputs and a self-test covering each scenario
above, so every environment reaches the same verdict.

#### Scenario: Hooks run the check

- **WHEN** the pre-commit or pre-push hook runs the static gates
- **THEN** the link-graph check is among them and its failure fails the hook

#### Scenario: Test suite and runner agree

- **WHEN** the dedicated runner and the test-suite entry run on the same tree
- **THEN** both report the same pass or fail result

#### Scenario: Missing interpreter is reported as skipped

- **WHEN** Python is unavailable
- **THEN** the check reports that it was skipped and does not claim the tree passed
