# quality/shim-retirement Specification

## Purpose
Defines how compatibility shim headers are governed: a shim is a recorded, dated measure with
a budget that only shrinks, it exists only to serve consumers of a release that still needs the
old path, and the repository converges to zero.

## Requirements

### Requirement: The shim count is budgeted per module and only shrinks

The repository SHALL record the number of marked shim headers per module in
`quality/shim-budget.tsv` with a deadline per row. The check SHALL fail when a module has more
shims than its recorded count, when a row's count is not lowered after a removal, and when a
non-zero row's deadline has passed. A zero row is inert so the all-zero table stays valid
after its deadline.

#### Scenario: A new shim exceeds the budget

- **WHEN** a header gains the shim marker and its module has no spare budget
- **THEN** the layering check fails and names the module and the new shim

#### Scenario: A removal lowers the row

- **WHEN** a shim is deleted
- **THEN** the module's row is lowered in the same change, and failing to lower it fails the check as stale

#### Scenario: An expired non-zero row fails

- **WHEN** a non-zero row's deadline is earlier than the check date
- **THEN** the check fails and names the row

### Requirement: A shim exists only for a released consumer

A shim SHALL exist only when at least one released version exposed the old path. Before the
first release, and after the release that retires a path, the shim SHALL be removed. The
release status SHALL be verifiable from the repository (`git tag` and the changelog), and the
decision SHALL be recorded.

#### Scenario: No release, no shim

- **WHEN** the repository has no release tag and a change moves a public header
- **THEN** no shim is left behind, and the changelog records the new path

#### Scenario: A released path keeps one window

- **WHEN** a released version exposed a path and a change moves the header
- **THEN** a shim is added with a budget row and a deadline of one release, and it is removed in the next change after that release

### Requirement: A shim forwards to an existing header and nothing else

A shim SHALL contain only a forwarding include of an existing header, namespace aliases and
comments, and SHALL carry the marker. A shim whose target does not exist, or that declares a
type or function of its own, SHALL fail the check.

#### Scenario: A dangling shim fails

- **WHEN** a shim forwards to a path that does not exist in the tree
- **THEN** the check fails and names the shim and the missing target

#### Scenario: A shim with extra content fails

- **WHEN** a marked shim declares a type, a function or a constant of its own
- **THEN** the check fails and names the file

### Requirement: The repository never includes a shim

No file under `include/`, `src/`, `tools/`, `tests/` or `examples/` SHALL include a marked
shim, except a compatibility test that exists only to assert the aliases. When the last shim
for a path is removed, its compatibility test SHALL be removed in the same change.

#### Scenario: Repository code uses the new path

- **WHEN** the tree is scanned after a move
- **THEN** no include of a shim is found outside the compatibility test

#### Scenario: Removing the last shim removes its test

- **WHEN** the `contracts` shims are deleted
- **THEN** `tests/contracts/shim_compat_test.cpp` is deleted in the same change and the suite still builds
