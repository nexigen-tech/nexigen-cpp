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
includes SHALL be counted and baselined, not forbidden outright, until they are
promoted to public headers.

#### Scenario: A foreign detail include fails the check

- **WHEN** a file under `src/hub/` includes a header under `nexigen/exec/detail/` and the pair is not in the baseline
- **THEN** the layering check exits non-zero and names the file, line and included header

#### Scenario: A daemon may use its own module's detail

- **WHEN** `tools/nexigen-metricsd` includes a header under `nexigen/metrics/detail/`
- **THEN** the check reports no violation

#### Scenario: core detail is baselined

- **WHEN** a file includes a header under `nexigen/core/detail/`
- **THEN** the check counts it against the per-module core-detail baseline and fails only if the count grows

### Requirement: Existing violations are recorded in a dated, shrink-only baseline

Violations that existed when the gate was introduced SHALL be listed in a tracked
baseline with a deadline and a reason per row. A new violation not in the
baseline SHALL fail the check. A baseline row whose violation no longer exists
SHALL fail the check as stale, and a row past its deadline SHALL fail the check.
Baseline rows SHALL NOT be added after the gate lands, except to reduce the
recorded count.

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
