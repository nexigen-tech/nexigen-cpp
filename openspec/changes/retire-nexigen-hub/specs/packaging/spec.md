# Spec Delta

## MODIFIED Requirements

### Requirement: Installable header and library tree

The project SHALL install public headers under `include/nexigen/` (not `detail/`) and
module archives using `GNUInstallDirs`. Installed detail-header exceptions SHALL be
exactly `cmake/definitions-support.tsv` rows allowed for the COM mode (`both` always,
`com_only` only with `NEXIGEN_ENABLE_COM=ON`): twelve rows, four `both`, eight `com_only`
(four synchro/detail support headers). No other `detail/` header or `.cpp`/`.cc`/`.c`
file SHALL install under `<prefix>/<includedir>`.

#### Scenario: Headers are installed

- **WHEN** `cmake --install <build-dir> --prefix <prefix>` runs after a default build
- **THEN** `<prefix>/include/nexigen/` contains the core, chrono, logging, metrics, tracing, diagnostics, app, and exec public headers, and contains no `hub` directory or headers

#### Scenario: Detail headers are not installed

- **WHEN** the same install runs
- **THEN** no path under `<prefix>/include/nexigen/*/detail/` exists except the `cmake/definitions-support.tsv` rows allowed for that COM mode (currently four `both` support headers in COM-free and all twelve in a COM build)

#### Scenario: No source file is installed under include

- **WHEN** the same install runs
- **THEN** no file ending in `.cpp`, `.cc` or `.c` exists under `<prefix>/include/`

#### Scenario: Every installed header compiles on its own

- **WHEN** a translation unit that includes one installed public header is compiled against the installed prefix, for every installed public header
- **THEN** every such unit compiles

#### Scenario: Archives are installed

- **WHEN** the same install runs
- **THEN** the static archive of every compiled module exists in `<prefix>/lib/`, including `core`, `runtime` and the telemetry, app, exec, recorder, canopen and hardware modules that are built, and no `nexigen_hub` archive is installed

### Requirement: Exported CMake package

The project SHALL install a `nexigenTargets.cmake` export set, a
`nexigenConfig.cmake`, and a `nexigenConfigVersion.cmake`, so an external
project can locate the package with `find_package(nexigen CONFIG REQUIRED)`.

#### Scenario: External discovery succeeds

- **WHEN** a project sets `CMAKE_PREFIX_PATH` to the install prefix and calls `find_package(nexigen 0.1 CONFIG REQUIRED)`
- **THEN** configuration succeeds and the `nexigen::core`, `nexigen::chrono`, `nexigen::logging`, `nexigen::metrics`, `nexigen::tracing`, `nexigen::diagnostics`, `nexigen::app`, `nexigen::exec` and remaining non-hub module targets are defined, while no `nexigen::hub` target exists

#### Scenario: Incompatible version is rejected

- **WHEN** a project requests a version whose major or minor differs from the installed one
- **THEN** `find_package` reports an incompatible version instead of accepting it

### Requirement: Command-line tools install when built

When `NEXIGEN_BUILD_TOOLS` is `ON`, the install rules SHALL place the
`nexigen-exec` (COM-enabled builds) and `nexigen-export` executables in
`<prefix>/bin/`; no `nexigen-hub` executable or hub probe SHALL be installed.

#### Scenario: Tools are installed

- **WHEN** the project is configured with tools enabled and installed
- **THEN** `<prefix>/bin/nexigen-export` is executable, `<prefix>/bin/nexigen-exec` is executable when `NEXIGEN_ENABLE_COM=ON`, and no `nexigen-hub` binary is installed

#### Scenario: Tools are skipped when disabled

- **WHEN** the project is configured with `-DNEXIGEN_BUILD_TOOLS=OFF` and installed
- **THEN** neither executable is produced or installed
