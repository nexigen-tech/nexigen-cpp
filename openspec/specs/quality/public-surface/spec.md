# quality/public-surface Specification

## Purpose

Defines the supported public surface of the package: which headers may be installed, under
what rule a header is promoted out of `detail/`, how the surface is budgeted so it cannot
grow silently, and how exceptions are recorded and retired.

## Requirements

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

### Requirement: Hot-path template state may stay public

A header SHALL stay public and be listed in `cmake/public-surface.tsv` with a reason and a
deadline when demoting it would put pointer indirection or an out-of-line call on a recording
hot path, or when its body cannot move to a compiled unit without explicit instantiation of
every policy combination.

#### Scenario: Hot-path template state stays public

- **WHEN** demoting a header would put `unique_ptr` indirection or an out-of-line call on the recording path
- **THEN** the header stays public and is listed in `cmake/public-surface.tsv` with a reason and a deadline

### Requirement: The installed surface is budgeted and shrink-only

The repository SHALL record the installed public header count and the
header-to-source ratio as ceilings in `quality/build-budget.tsv`. A value above
its ceiling SHALL fail the build-budget check; a decrease SHALL lower the
ceiling in the same change; a recorded ceiling above the measured value SHALL
also fail. Raising either ceiling SHALL require an ADR that names the metric
and the new value.

#### Scenario: A new public header raises the count

- **WHEN** a change installs a header that was not in the recorded set
- **THEN** the build-budget check fails until the ceiling is deliberately raised by an ADR naming the metric and the new value, or the header is moved to `detail/`

#### Scenario: Consolidation lowers the ceiling

- **WHEN** a header is demoted and the installed count drops
- **THEN** the recorded ceiling is lowered in the same change, so the surface cannot grow back

#### Scenario: The reviewed ratio target is met

- **WHEN** the ratio is measured after this change
- **THEN** it is below 1.00, the installed count is at most 497 (at least 80 removals/consolidations), the shrink-only public-header and ratio ceilings are lowered in the same change when they decrease, and the ratio carries no dated target

#### Scenario: A stale ceiling fails

- **WHEN** the recorded ceiling is above the measured count or ratio
- **THEN** the build-budget check fails and asks for the ceiling to be lowered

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

### Requirement: The listed-surface rule covers promoted detail headers

The accepted-list rule SHALL apply to a public-path header whose declarations live in the
module's `detail` namespace. A header that declares in the module's public namespace SHALL be
treated as API by construction and SHALL NOT need a row.

#### Scenario: A public-namespace header needs no row

- **WHEN** an installed public header declares its types in the module's public namespace
- **THEN** it is accepted without a `public-surface.tsv` row
