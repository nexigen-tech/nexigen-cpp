# quality/module-layering Specification

## Purpose

Defines the enforceable module-direction contract of the source tree: which
module may include which, how that is checked mechanically, how pre-existing
violations are recorded and driven to zero, and how a module's private
`detail/` headers stay private.

## Requirements

### Requirement: Modules have a declared rank and may include only lower ranks

The repository SHALL declare one integer rank per module under `include/nexigen/`
in a single tracked table. A source file in module M SHALL NOT include a header
of a module whose rank is greater than or equal to the rank of M, except for
headers of M itself. The check SHALL name each violation as
`file:line: <from> -> <to> (<include>)` and exit non-zero when any violation is
not recorded in the baseline.

#### Scenario: An upward include fails the check

- **WHEN** a header in a lower-ranked module includes a header of a higher-ranked module and the pair is not in the baseline
- **THEN** the layering check exits non-zero and prints the file, line, both module names and the included path

#### Scenario: A same-rank include fails the check

- **WHEN** a header in a module includes a header of a different module with the same rank
- **THEN** the check reports it as a violation exactly as for an upward include

#### Scenario: A downward include passes

- **WHEN** a module includes only headers of strictly lower-ranked modules and of itself
- **THEN** the check reports no violation for that module

#### Scenario: A module missing from the table is rejected

- **WHEN** a directory exists under `include/nexigen/` that has no row in the rank table
- **THEN** the check exits non-zero and names the unranked module

### Requirement: Another module's detail headers are not included

A source file SHALL NOT include `detail/` headers of a module other than its own.
Sources under `tools/` MAY include `detail/` headers of the module their daemon
wraps and SHALL NOT include `detail/` headers of any other module. `core/detail`
includes SHALL be counted against a per-module `core-detail-count` baseline row,
not forbidden outright. Each module SHALL have at most one such row, and a
duplicate row SHALL fail the check.

#### Scenario: A foreign detail include fails the check

- **WHEN** a file under `src/exec/` includes a header under `nexigen/metrics/detail/` and the pair is not in the baseline
- **THEN** the layering check exits non-zero and names the file, line and included header

#### Scenario: A daemon may use its own module's detail

- **WHEN** `tools/nexigen-metricsd` includes a header under `nexigen/metrics/detail/`
- **THEN** the check reports no violation

#### Scenario: core detail is baselined

- **WHEN** a file includes a header under `nexigen/core/detail/`
- **THEN** the check counts it against the per-module core-detail row and fails if the count exceeds that row

#### Scenario: A core-detail row with no remaining include fails as stale

- **WHEN** a `core-detail-count` row names a module that no longer includes any `nexigen/core/detail/` header
- **THEN** the check exits non-zero, reports the row as stale and asks for it to be deleted

#### Scenario: A duplicate core-detail row fails

- **WHEN** two `core-detail-count` rows name the same module
- **THEN** the check exits non-zero and names the duplicate row
### Requirement: Existing violations are recorded in a dated, shrink-only baseline

Pre-existing violations SHALL be listed in a tracked baseline with a deadline and
a reason per row. A new violation not in the baseline SHALL fail. A row whose
violation no longer exists SHALL fail as stale, and a row past its deadline SHALL
fail. A `core-detail-count` row is stale when its module no longer includes
`nexigen/core/detail/`, so the count rule is symmetric. Baseline rows SHALL NOT
be added after the gate lands, except to reduce the recorded count.

#### Scenario: A new violation is not covered by the baseline

- **WHEN** a violation appears that has no matching baseline row
- **THEN** the check exits non-zero

#### Scenario: A fixed violation leaves a stale row

- **WHEN** a baseline row names an include that no longer exists in the tree
- **THEN** the check exits non-zero and asks for the row to be deleted

#### Scenario: An expired row fails

- **WHEN** a baseline row's deadline is earlier than the check date
- **THEN** the check exits non-zero and names the row

#### Scenario: The baseline is empty at the end of this change

- **WHEN** the `layering-contracts` change is archived
- **THEN** no baseline row remains for the upward or same-rank rules, and only `core/detail` count rows remain

#### Scenario: The baseline holds no rows

- **WHEN** the `gate-stale-layering-rows` change is archived
- **THEN** `cmake/layering-baseline.tsv` contains only its header line

### Requirement: Forwarding shim headers are exempt from the rank rule

A header that contains only a forwarding include and namespace aliases and carries
the marker `// nexigen-shim: forwards to <new header>` SHALL be exempt from the
rank rule for the include it forwards. A shim SHALL NOT be included by any file in
`include/`, `src/` or `tools/` of this repository; only external consumers and
the compatibility test use it. The check SHALL fail when a marked shim contains
anything other than the forwarding include, aliases and comments.

#### Scenario: A shim forwards upward without failing

- **WHEN** a shim at the old path of a moved header includes the new header of a lower-ranked module
- **THEN** the check reports no violation for the shim

#### Scenario: Internal use of a shim fails

- **WHEN** a repository file other than the shim compatibility test includes a marked shim
- **THEN** the check exits non-zero and names the file, line and shim

#### Scenario: A shim with extra content fails

- **WHEN** a file with the shim marker declares a type or function of its own
- **THEN** the check exits non-zero and names the file

### Requirement: The layering check runs wherever the other static gates run

The layering check SHALL run in the shared quality-gate runner used by the
pre-commit and pre-push hooks, in `scripts/validate.sh`, in the CI job that runs
the static gates, and as a test-suite entry with the same inputs, so every
environment reaches the same verdict.

#### Scenario: Hooks run the check

- **WHEN** the pre-commit or pre-push hook runs the static gates
- **THEN** the layering check is among them and its failure fails the hook

#### Scenario: Test suite and runner agree

- **WHEN** the dedicated runner and the test-suite entry are run on the same tree
- **THEN** both report the same pass or fail result

#### Scenario: Missing interpreter is reported as skipped

- **WHEN** Python is unavailable on the machine
- **THEN** the check reports that it was skipped and does not claim that the tree passed

### Requirement: Documented ranks come from the rank table

The module tables of `docs/architecture.md`, `docs/project-brief.md` and
`docs/project-overview-rus.md` SHALL state every module's rank from `cmake/layering.tsv`, SHALL
list every ranked module exactly once, and SHALL use the `R<rank>` notation.

#### Scenario: A wrong documented rank fails

- **WHEN** a document states rank 3 for `exec`, whose rank is 6
- **THEN** the check exits non-zero and names the document, the line, the module, the documented rank and the real rank

#### Scenario: A missing module fails

- **WHEN** `runtime` is absent from a document's module table
- **THEN** the check exits non-zero and names the document and the missing module

#### Scenario: A duplicated module fails

- **WHEN** a document lists `recorder` in two rows, even with the same rank
- **THEN** the check exits non-zero and names both lines

#### Scenario: A second layer numbering fails

- **WHEN** a rank cell uses `L<n>` instead of `R<n>`
- **THEN** the check exits non-zero and states that the rank table is the only numbering

### Requirement: The diagram places each module by rank

The mermaid map in `docs/architecture.md` SHALL place each module node under the subgraph whose
label names its rank, and SHALL be parsed by the check rather than read by eye.

#### Scenario: A misplaced diagram node fails

- **WHEN** a module node sits inside a subgraph whose label names a different rank
- **THEN** the check exits non-zero and names the module, its subgraph and its real rank

#### Scenario: An unparsable diagram fails instead of passing

- **WHEN** the mermaid map cannot be parsed
- **THEN** the check exits non-zero with the expected shape rather than reporting success

### Requirement: The documentation parity check runs with the static gates

The check SHALL run in `scripts/run-quality-gates.sh` beside the layering gate, SHALL be
registered as a CTest entry with its own self-test, and SHALL be documented in
`docs/agents/quality-gates.md`. Rule 1.5 in `docs/agents/architecture-rules.md` SHALL be `[now]`
and SHALL name the check.

#### Scenario: The hook runs the parity check

- **WHEN** a commit is prepared with the repository hooks installed
- **THEN** the parity check runs and a drifting document blocks the commit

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
