# packaging Specification

## Purpose

Defines how nexigen-cpp is installed and consumed as a CMake package: the
header and library layout, exported targets, version compatibility, transitive
dependency discovery, and optional command-line tool installation.

## Requirements

### Requirement: Installable header and library tree

The project SHALL define install rules that place public headers under `include/nexigen/` (not `detail/`) and every built module archive using `GNUInstallDirs`. Only the nine documented definitions-support headers SHALL be installed as detail exceptions: the eight `app/detail/` headers (six COM-only: `application_impl.hpp`, `application_impl_definitions.hpp`, `application_impl_state.hpp`, `application_instruments_definitions.hpp`, `application_supervision.hpp`, `iceoryx2_policy_impl.hpp`; COM-free `telemetry_core_impl.hpp` and `policies_impl.hpp` in both modes) plus `metrics/detail/meter_impl.hpp` in both modes. No `.cpp`, `.cc` or `.c` file SHALL be installed under `<prefix>/<includedir>`.

#### Scenario: Headers are installed

- **WHEN** `cmake --install <build-dir> --prefix <prefix>` runs after a default build
- **THEN** `<prefix>/include/nexigen/` contains the core, chrono, logging, metrics, tracing, diagnostics, app, exec, and hub public headers

#### Scenario: Detail headers are not installed

- **WHEN** the same install runs
- **THEN** no path under `<prefix>/include/nexigen/*/detail/` exists except the nine documented definitions-support headers allowed for that COM mode: three COM-free support headers (`telemetry_core_impl.hpp`, `policies_impl.hpp`, `metrics/detail/meter_impl.hpp`) in both modes and all nine in a COM build

#### Scenario: No source file is installed under include

- **WHEN** the same install runs
- **THEN** no file ending in `.cpp`, `.cc` or `.c` exists under `<prefix>/include/`

#### Scenario: Every installed header compiles on its own

- **WHEN** a translation unit that includes one installed public header is compiled against the installed prefix, for every installed public header
- **THEN** every such unit compiles

#### Scenario: Archives are installed

- **WHEN** the same install runs
- **THEN** the static archive of every compiled module exists in `<prefix>/lib/`, including `core`, `runtime` and the telemetry, app, exec, hub, recorder, canopen and hardware modules that are built

### Requirement: Exported CMake package

The project SHALL install a `nexigenTargets.cmake` export set, a
`nexigenConfig.cmake`, and a `nexigenConfigVersion.cmake`, so an external
project can locate the package with `find_package(nexigen CONFIG REQUIRED)`.

#### Scenario: External discovery succeeds

- **WHEN** a project sets `CMAKE_PREFIX_PATH` to the install prefix and calls `find_package(nexigen 0.1 CONFIG REQUIRED)`
- **THEN** configuration succeeds and the `nexigen::core`, `nexigen::chrono`, `nexigen::logging`, `nexigen::metrics`, `nexigen::tracing`, `nexigen::diagnostics`, `nexigen::app`, `nexigen::exec`, and `nexigen::hub` targets are defined

#### Scenario: Incompatible version is rejected

- **WHEN** a project requests a version whose major or minor differs from the installed one
- **THEN** `find_package` reports an incompatible version instead of accepting it

### Requirement: Transitive dependency discovery

The installed package configuration SHALL resolve `Threads` and
`nlohmann_json` with `find_dependency` before defining the imported targets.

#### Scenario: Consumer links without manual dependency setup

- **WHEN** an external project links `nexigen::logging` and includes `<nexigen/logging/console_logger.hpp>`
- **THEN** it configures, compiles, and links without the consumer calling `find_package(Threads)` or `find_package(nlohmann_json)` itself

### Requirement: Command-line tools install when built

When `NEXIGEN_BUILD_TOOLS` is `ON`, the install rules SHALL place the
`nexigen-exec` and `nexigen-hub` executables in `<prefix>/bin/`.

#### Scenario: Tools are installed

- **WHEN** the project is configured with tools enabled and installed
- **THEN** `<prefix>/bin/nexigen-exec` and `<prefix>/bin/nexigen-hub` are executable

#### Scenario: Tools are skipped when disabled

- **WHEN** the project is configured with `-DNEXIGEN_BUILD_TOOLS=OFF` and installed
- **THEN** neither executable is produced or installed
