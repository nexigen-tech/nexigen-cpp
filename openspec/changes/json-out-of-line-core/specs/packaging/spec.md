# Spec Delta

## Purpose

Defines how nexigen-cpp is installed and consumed as a CMake package: the
header and library layout, exported targets, version compatibility, transitive
dependency discovery, and optional command-line tool installation.

## MODIFIED Requirements

### Requirement: Installable header and library tree

The project SHALL define install rules that place the public headers of the package — the
headers under `include/nexigen/` that are not under a `detail/` directory — under
`<prefix>/<includedir>/nexigen/`, and every built module archive under `<prefix>/<libdir>/`,
using the `GNUInstallDirs` conventions. A header under a `detail/` directory SHALL NOT be
installed, except the two documented definitions-support headers
`nexigen/app/detail/application_impl.hpp` and
`nexigen/app/detail/application_impl_definitions.hpp`. No `.cpp`, `.cc` or `.c` file SHALL be
installed under `<prefix>/<includedir>/`.

#### Scenario: Headers are installed

- **WHEN** `cmake --install <build-dir> --prefix <prefix>` runs after a default build
- **THEN** `<prefix>/include/nexigen/` contains the core, chrono, logging, metrics, tracing, diagnostics, app, execution_manager, and hub public headers

#### Scenario: Detail headers are not installed

- **WHEN** the same install runs
- **THEN** no path under `<prefix>/include/nexigen/*/detail/` exists except `nexigen/app/detail/application_impl.hpp` and `nexigen/app/detail/application_impl_definitions.hpp`

#### Scenario: No source file is installed under include

- **WHEN** the same install runs
- **THEN** no file ending in `.cpp`, `.cc` or `.c` exists under `<prefix>/include/`

#### Scenario: Every installed header compiles on its own

- **WHEN** a translation unit that includes one installed public header is compiled against the installed prefix, for every installed public header
- **THEN** every such unit compiles

#### Scenario: Archives are installed

- **WHEN** the same install runs
- **THEN** the static archive of every compiled module exists in `<prefix>/lib/`, including `core`, `runtime` and the telemetry, app, exec, hub, recorder, canopen and hardware modules that are built
