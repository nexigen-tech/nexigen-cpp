# Spec Delta

## MODIFIED Requirements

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

## ADDED Requirements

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
