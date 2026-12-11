# Spec Delta

## Purpose

Defines how nexigen-cpp is installed and consumed as a CMake package: the
header and library layout, exported targets, version compatibility, transitive
dependency discovery, and optional command-line tool installation.

## MODIFIED Requirements

### Requirement: Installable header and library tree

The project SHALL define install rules that place **exactly the public headers** of the
package — the headers under `include/nexigen/` that are not under a `detail/` directory —
under `<prefix>/<includedir>/nexigen/`, and every built module archive under
`<prefix>/<libdir>/`, using the `GNUInstallDirs` conventions. A header under a `detail/`
directory SHALL NOT be installed. The documented custom-policy definitions unit SHALL be
installed as `nexigen/app/application_impl.cpp`; it is an implementation file, not a
header, and does not enter the public header set.

#### Scenario: Headers are installed

- **WHEN** `cmake --install <build-dir> --prefix <prefix>` runs after a default build
- **THEN** `<prefix>/include/nexigen/` contains the core, chrono, logging, metrics, tracing, diagnostics, app, execution_manager, and hub public headers

#### Scenario: Detail headers are not installed

- **WHEN** the same install runs
- **THEN** no path under `<prefix>/include/nexigen/*/detail/` exists

#### Scenario: Every installed header compiles on its own

- **WHEN** a translation unit that includes one installed public header is compiled against the installed prefix, for every installed public header
- **THEN** every such unit compiles

#### Scenario: Archives are installed

- **WHEN** the same install runs
- **THEN** the static archives for the eight compiled modules exist in `<prefix>/lib/`
