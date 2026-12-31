# Spec Delta

## ADDED Requirements

### Requirement: Installed COM package is self-contained for its selected backend

The installed COM package SHALL be self-contained for its selected backend:
the default iceoryx2 package SHALL resolve its private backend from the
install prefix without an external `iceoryx2-cxx` CMake package, while a stub
package SHALL remain free of iceoryx2 artifacts and link dependencies.
Installed headers and consumer compile commands SHALL stay transport-free in
both cases.

#### Scenario: Iceoryx2 package links without an external iceoryx2 package

- **WHEN** a consumer configures, links and runs against an installed default iceoryx2 COM package while `iceoryx2-cxx` is unavailable to `find_package`
- **THEN** the package config contains no `find_dependency(iceoryx2-cxx)`, the consumer links through the bundled private backend, and the consumer compile commands contain no iceoryx2 include path or compile definition

#### Scenario: Stub package stays iceoryx2-free

- **WHEN** a consumer configures, links and runs against an installed package built with `NEXIGEN_COM_BACKEND=stub`
- **THEN** the package config has no iceoryx2 dependency or private backend target, the package contains no iceoryx2 archives, headers or CMake configs, and unsupported transport operations fail closed with structured `com::Error`

#### Scenario: Public COM headers are identical across backends

- **WHEN** the installed public COM headers of an iceoryx2 package and a stub package are compared and inspected
- **THEN** the installed header set is identical and contains no `<iox2/...>` include, `namespace iox2` block or non-comment `iox2` token
