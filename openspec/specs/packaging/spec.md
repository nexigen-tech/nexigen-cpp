# packaging Specification

## Purpose

Defines how nexigen-cpp is installed and consumed as a CMake package: the
header and library layout, exported targets, version compatibility, transitive
dependency discovery, and optional command-line tool installation.

## Requirements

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

### Requirement: Transitive dependency discovery

The installed package configuration SHALL resolve `Threads` and
`nlohmann_json` with `find_dependency` before defining the imported targets.
For the COM package with the iceoryx2 backend it SHALL resolve its private
bundled backend archives from the install prefix without `find_package` or
`find_dependency(iceoryx2-cxx)`.

#### Scenario: Consumer links without manual dependency setup

- **WHEN** an external project links `nexigen::logging` and includes `<nexigen/logging/console_logger.hpp>`
- **THEN** it configures, compiles, and links without the consumer calling `find_package(Threads)` or `find_package(nlohmann_json)` itself

#### Scenario: COM consumer needs no iceoryx2 package

- **WHEN** an external project configures and links `nexigen::com` from an installed package built with the default iceoryx2 backend while no `iceoryx2-cxx` CMake package is available
- **THEN** `find_package(nexigen CONFIG REQUIRED)` succeeds without `find_package`/`find_dependency(iceoryx2-cxx)`, the consumer links against the private bundled backend archives, and its compile commands contain no iceoryx2 include path or compile definition

#### Scenario: Stub package remains free of iceoryx2 package resolution

- **WHEN** the installed package was built with `NEXIGEN_COM_BACKEND=stub`
- **THEN** its package config has no `find_dependency(iceoryx2-cxx)` and no bundled iceoryx2 backend target or archives, and a consumer links `nexigen::com` using only the nexigen package

### Requirement: Private COM backend artifacts stay inside the install prefix

The installed COM package SHALL keep the iceoryx2 backend artifacts private:
the static archives `libiceoryx2_cxx.a` and `libiceoryx2_ffi_c.a` and the
iceoryx2 license and notice files SHALL be installed under the nexigen
prefix, and no iceoryx2 headers, shared libraries, CMake configs or CMake
modules SHALL be installed.

#### Scenario: Bundled archives and notices are installed

- **WHEN** `cmake --install` runs after a COM build with the iceoryx2 backend
- **THEN** the private archives exist under `<libdir>/nexigen/private/` and the iceoryx2 license and notice files exist under `share/doc/nexigen/third-party/iceoryx2/`

#### Scenario: Public iceoryx2 artifacts are not installed

- **WHEN** the same COM install runs
- **THEN** the prefix contains no iceoryx2 headers, no `libiceoryx2_*.so` libraries, no `iceoryx2-*Config.cmake` files and no `iceoryx2-cmake-modules` directory

#### Scenario: Stub package bundles no iceoryx2 artifacts

- **WHEN** `cmake --install` runs after a build with `NEXIGEN_COM_BACKEND=stub`
- **THEN** no private iceoryx2 backend archives, iceoryx2 headers or iceoryx2 CMake package files are installed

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
### Requirement: Platform infrastructure executables are COM-only

The executable targets `nexigen-exec`, `nexigen-recd`, `nexigen-chronod`, `nexigen-sm`, and `nexigen-phmd` SHALL be defined and built only when `NEXIGEN_ENABLE_COM=ON`. With `NEXIGEN_ENABLE_COM=OFF` the configuration SHALL omit those targets and their COM-dependent tests/tools rather than providing fallback executables; COM-free library targets and the remaining COM-free cells SHALL keep building as before.

#### Scenario: COM-free configure omits infrastructure executables

- **WHEN** the project is configured with `NEXIGEN_ENABLE_COM=OFF` and tools enabled
- **THEN** none of the five infrastructure executable targets is defined or built and no configuration error is raised for their absence

#### Scenario: COM-enabled configure builds all five

- **WHEN** the project is configured with `NEXIGEN_ENABLE_COM=ON` and tools enabled
- **THEN** `nexigen-exec`, `nexigen-recd`, `nexigen-chronod`, `nexigen-sm`, and `nexigen-phmd` are all built and their smoke/CLI tests are registered

#### Scenario: Com-free libraries remain buildable

- **WHEN** the COM-free configuration builds its test matrix
- **THEN** the library targets still build and pass and only the infrastructure executable targets/tests are excluded

#### Scenario: Global COM-free matrix removal stays separate

- **WHEN** this change is applied
- **THEN** the global COM-free library cells in `quality/test-matrix.tsv` remain unless changed by a separate decision
