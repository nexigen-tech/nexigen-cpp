# quality/detail-privacy Specification

## Purpose

Defines the public header surface of the package: `detail/` headers are private to the
module and are not installed, a public header does not include its module's `detail/`
headers, every installed public header compiles on its own, and pre-existing leaks are
recorded and driven to zero.

## Requirements

### Requirement: A public header does not include its module's detail headers

A header under `include/nexigen/<module>/` that is not itself under `detail/` SHALL NOT
include a header under `include/nexigen/<module>/detail/`. The rule applies to a `detail/`
directory at any depth below the module, for example `nexigen/hw/can/detail/`. The check
SHALL report each violation as `header -> detail header` and fail unless the pair is recorded
in the dated baseline.

#### Scenario: A public header including own detail fails

- **WHEN** `nexigen/metrics/meter.hpp` includes `nexigen/metrics/detail/layout.hpp` and the pair is not baselined
- **THEN** the detail-privacy check exits non-zero and names both headers

#### Scenario: A detail header may use its module's detail

- **WHEN** a header under `nexigen/metrics/detail/` includes another header under `nexigen/metrics/detail/`
- **THEN** the check reports nothing

#### Scenario: Another module's detail is still forbidden

- **WHEN** any header includes a `detail/` header of a different module
- **THEN** the layering check reports it, independently of this gate

### Requirement: The detail baseline is dated and shrink-only

Violations that existed when the gate was introduced SHALL be listed in
`cmake/detail-api-baseline.tsv` with the public header, the detail header, a deadline and a
reason. A new violation SHALL fail. A stale row (the include is gone) and an expired row
SHALL each fail, so the list only shrinks.

#### Scenario: A new include fails

- **WHEN** a public header gains an include of its module's `detail/`
- **THEN** the check fails unless a baseline row exists, and adding a row is rejected

#### Scenario: A fixed include leaves a stale row

- **WHEN** a baselined include is removed from the header
- **THEN** the check fails and asks for the row to be deleted

#### Scenario: An expired row fails

- **WHEN** a row's deadline is earlier than the check date
- **THEN** the check fails and names the row

### Requirement: Installed public headers are self-contained

Every header installed under `<prefix>/<includedir>/nexigen/` SHALL compile as the only
project include of a translation unit, using only the installed tree and the declared
dependencies.

#### Scenario: Each installed header compiles alone

- **WHEN** a generated translation unit that includes one installed public header is compiled against the installed prefix for every installed public header
- **THEN** all of them compile

#### Scenario: A missing include is caught before release

- **WHEN** a public header drops an include it needs and the packaging test runs
- **THEN** the packaging test fails and names the header and the missing symbol

### Requirement: Detail headers are not installed

The install rules SHALL place exactly the public headers of the package, defined as the
headers under `include/nexigen/` that are not under a `detail/` directory, and SHALL NOT
install any `detail/` header.

#### Scenario: The installed tree has no detail directory

- **WHEN** `cmake --install <build-dir> --prefix <prefix>` runs
- **THEN** no path under `<prefix>/include/nexigen/*/detail/` exists

#### Scenario: The public set is complete

- **WHEN** the installed header count is compared with the count of non-detail headers in the source tree for the modules the configuration builds
- **THEN** the two counts are equal and every public header path of those modules is present

A COM-free package omits the COM-facing headers of `app`, `contracts` and `exec`, because they
include `com` headers the package does not ship; there the installed set is a subset of the
source public set and every installed path still exists in it.
