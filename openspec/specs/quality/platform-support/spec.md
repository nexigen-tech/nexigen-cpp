# quality/platform-support Specification

## Purpose

Defines the supported platform tiers, build-profile guarantees and synchronized
platform/module configuration contract so Linux-only support and COM-free/COM/
stub build profiles are explicit, enforceable and consistent across docs, CMake
and OpenSpec context.

## Requirements

### Requirement: Platform support tiers and fail-closed Linux guard

The project SHALL document Linux x86-64 as the sole Tier 1 platform, Linux
ARM64 as Tier 2 experimental with no CI, latency, ABI or package guarantees,
and non-Linux platforms as unsupported. An unsupported non-Linux configure
SHALL fail with a diagnostic naming Linux-only support and the Tier 1/Tier 2
split.

#### Scenario: Tier 1 and Tier 2 are documented consistently

- **WHEN** the architecture decision record, canonical platform-support page, README and `openspec/config.yaml` are inspected
- **THEN** they identify Linux x86-64 as the only Tier 1 platform, Linux ARM64 as Tier 2 experimental without CI/latency/ABI/package guarantees, non-Linux as unsupported, and contain no `cross-platform` claim

#### Scenario: Non-Linux configure fails closed

- **WHEN** the project is configured for a non-Linux `CMAKE_SYSTEM_NAME`
- **THEN** configure exits non-zero before module setup with a diagnostic naming Linux-only support and the Tier 1 Linux x86-64 / Tier 2 Linux ARM64 experimental split

#### Scenario: Linux x86-64 configure remains available

- **WHEN** the project is configured on Linux x86-64 with a supported compiler and CMake version
- **THEN** configure succeeds and the existing COM-free, COM and stub options remain available

### Requirement: Build profiles have explicit guarantees

The project SHALL document three build profiles: Base/COM-free
(`NEXIGEN_ENABLE_COM=OFF`, default and supported, no Rust/iceoryx2,
`-fno-rtti`), Full/COM+iceoryx2 (`NEXIGEN_ENABLE_COM=ON`, producer needs
Rust/cargo, `-frtti`, installed package needs no Rust/iceoryx2 package), and
Seam/stub (non-production, test-only, fail-closed).

#### Scenario: Base COM-free profile is declared supported

- **WHEN** the platform-support documentation, CMake defaults and packaging contract are inspected
- **THEN** `NEXIGEN_ENABLE_COM=OFF` is the default supported base profile, needs no Rust or iceoryx2, compiles with `-fno-rtti`, and retains the documented COM-free library/tool/package subset

#### Scenario: Full COM profile separates producer and consumer requirements

- **WHEN** the platform-support documentation and packaging configuration are inspected
- **THEN** COM+iceoryx2 build requires Rust/cargo at producer time and `-frtti`, while the installed COM package resolves its private bundled iceoryx2 backend without Rust or `find_dependency(iceoryx2-cxx)`

#### Scenario: Stub remains non-production

- **WHEN** the platform-support documentation, production test matrix and packaging contract are inspected
- **THEN** `NEXIGEN_COM_BACKEND=stub` is documented as non-production test-only seam smoke, absent from production matrix cells, free of iceoryx2 artifacts, and never claimed as a release profile

### Requirement: Config module map is synchronized by the architecture-docs gate

The architecture-docs gate SHALL require the `openspec/config.yaml`
namespace/directory map to contain exactly the modules declared in
`cmake/layering.tsv`, each rooted at `include/nexigen/<module>/`, and SHALL
reject missing, extra, duplicate or malformed entries and any `cross-platform`
claim.

#### Scenario: Config module map matches the layering authority

- **WHEN** the architecture-docs gate runs on a valid tree
- **THEN** the module set parsed from `openspec/config.yaml` exactly equals the modules in `cmake/layering.tsv`, every map line carries the expected `include/nexigen/<module>/` path and the gate reports no platform-config error

#### Scenario: Missing extra duplicate or malformed module rows fail closed

- **WHEN** a fixture `openspec/config.yaml` omits a module, adds an unknown module, duplicates a module row or has a malformed mapping line
- **THEN** the architecture-docs gate exits non-zero naming the offending module or line

#### Scenario: Cross-platform claim is rejected

- **WHEN** a fixture `openspec/config.yaml` contains the `cross-platform` token in its project/platform context
- **THEN** the architecture-docs gate exits non-zero naming the configuration file, line and forbidden token

#### Scenario: Existing required config markers survive synchronization

- **WHEN** the synchronized `openspec/config.yaml` is checked by existing quality tests
- **THEN** previously mandated ADR and registry markers remain present and those quality tests stay green

### Requirement: Active platform documentation is truthful and linked

Active platform documentation SHALL link the canonical platform-support page
and SHALL NOT claim cross-platform support, Tier 1 ARM64 support, COM-free
`nexigen-chronod`, or fixed hand-written CTest counts.

#### Scenario: Canonical platform contract is linked

- **WHEN** README, architecture, project-overview and project-brief documentation are inspected
- **THEN** they link the ADR or platform-support page and state the Tier 1 Linux x86-64 and Tier 2 experimental ARM64 contract consistently

#### Scenario: Stale platform claims are removed

- **WHEN** active documentation is scanned for outdated platform/profile statements
- **THEN** no page claims cross-platform support, Tier 1 ARM64, that `nexigen-chronod` builds without COM, or a fixed hand-written CTest count
