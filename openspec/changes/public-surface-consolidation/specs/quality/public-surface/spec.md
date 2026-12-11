# Spec Delta

## Purpose

Defines the supported public surface of the package: which headers may be installed, under
what rule a header is promoted out of `detail/`, how the surface is budgeted so it cannot
grow silently, and how exceptions are recorded and retired.

## ADDED Requirements

### Requirement: Promotion out of detail requires a public signature

A header SHALL be promoted from `include/nexigen/<module>/detail/` to the module's public
set only when the type it declares appears in a public signature, a `constexpr` value or a
default argument of a public declaration. A header whose type is used only inside an inline
body, or only as a private member of a public type, SHALL stay in `detail/` and the public
header SHALL be adapted (definition moved to a compiled unit, member made opaque).

#### Scenario: A signature type is promoted

- **WHEN** a public function returns a type declared in `detail/` by value
- **THEN** that type's header moves to the module's public set and is installed

#### Scenario: An inline-body-only helper is not promoted

- **WHEN** a `detail/` type is used only inside the body of an inline function
- **THEN** the type stays in `detail/`, and the function's definition moves to a compiled unit so the public header no longer includes the detail header

#### Scenario: A member-only type is made opaque

- **WHEN** a public type holds a `detail/` type as a member by value and the type is not conceptually public
- **THEN** the member becomes opaque and the public header no longer includes the detail header

#### Scenario: A header-only template may be promoted

- **WHEN** a `detail/` header is a base or member of a public template whose body cannot move to a compiled unit without changing its contract
- **THEN** the header may be promoted, and the promotion is recorded with a reason

### Requirement: The installed surface is budgeted and shrink-only

The repository SHALL record the installed public header count and the header-to-source
ratio as ceilings in `quality/build-budget.tsv`. A value above its ceiling SHALL fail the
build-budget check; a decrease SHALL lower the ceiling in the same change.

#### Scenario: A new public header raises the count

- **WHEN** a change installs a header that was not in the recorded set
- **THEN** the build-budget check fails until the ceiling is deliberately raised with a reason, or the header is moved to `detail/`

#### Scenario: Consolidation lowers the ceiling

- **WHEN** a header is demoted and the installed count drops
- **THEN** the recorded ceiling is lowered in the same change, so the surface cannot grow back

#### Scenario: The ratio target is unchanged

- **WHEN** the ratio is measured after this change
- **THEN** it is at most 1.60, and the 1.4 target with its 2027-03-31 date stays as recorded

### Requirement: Accepted non-signature public headers are listed and dated

A public installed header that is not backed by a signature (a promoted helper kept for a
documented reason) SHALL be listed in `cmake/public-surface.tsv` with a module, a reason and
a deadline. An unlisted such header SHALL fail the check; a listed header whose reason no
longer holds, or whose deadline passed, SHALL fail.

#### Scenario: An unlisted helper fails

- **WHEN** a public header is not in a signature and has no `public-surface.tsv` row
- **THEN** the check fails and names the header

#### Scenario: An expired row fails

- **WHEN** a row's deadline is earlier than the check date
- **THEN** the check fails and names the row

#### Scenario: The list only shrinks

- **WHEN** a listed header is demoted or a signature starts using it
- **THEN** its row is deleted in the same change and the check reports it as stale if it remains
