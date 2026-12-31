# com/transport-backend Specification

## Purpose
Defines a transport-neutral `nexigen::com` facade, a compile-time-selectable private backend seam, an iceoryx2 parity backend and a non-production stub backend used to prove future transport replacement without component rewrites. High-level component sources remain behaviorally and API-compatible; minimal include/header-relocation changes needed to keep existing closure budgets (explicit owner-header includes and moving attachment-base declarations beside their owning facade, with compatibility headers re-including the owner) are intentional and documented in ADR 0136, with no backend-specific conditionals.

## Requirements

### Requirement: Installed COM headers are transport-free

Every installed `nexigen::com` header and the logging service-shape helper SHALL expose only `nexigen`/standard types and opaque handles: no `<iox2/...>` include, `namespace iox2`, non-comment `iox2` token, public native handle or transport dependency. Error-mapping declarations, payload helpers and backend headers SHALL stay in private compiled sources; `variable_payload_type.hpp` SHALL be retired for one transport-neutral seam header, keeping installed public headers net-zero.

#### Scenario: Installed headers contain no iox2

- **WHEN** all installed public and definitions-support headers are scanned and representative headers are preprocessed
- **THEN** there are zero `<iox2/...>` includes, zero non-comment `iox2` tokens or namespace blocks, and compilation succeeds without iceoryx2 include directories

#### Scenario: Error vocabulary stays pure and namespace exception retires

- **WHEN** `com/pubsub/error.hpp`, error-mapping definitions and `cmake/module-namespace-exceptions.tsv` are inspected
- **THEN** `error.hpp` contains only vocabulary, JSON and formatter declarations, the 27 mappings are private compiled definitions, and the `iox2` row is absent so the gate reports 11 exceptions

#### Scenario: Public native handles are gone

- **WHEN** installed `com` headers and production consumers are scanned
- **THEN** `Node`, `ServiceName`, sample, guard and listener types expose no `iox2` handle method or type, production component sources compile with only documented include/header-relocation changes, and only non-installed test support may name iceoryx2

#### Scenario: Header surface stays net-zero

- **WHEN** the public header inventory, `quality/build-budget.tsv`, `cmake/public-surface.tsv` and `cmake/com-groups.tsv` are inspected
- **THEN** `variable_payload_type.hpp` is absent, the transport-neutral seam header exists, counts stay 480 public / 534 total / 54 detail with zero public-surface rows, and `com-groups.tsv` has 64 rows all classified vocabulary with zero transport rows

### Requirement: Backend is selected at configuration time behind a private SPI

`nexigen_com` SHALL select exactly one backend at CMake configure time through `NEXIGEN_COM_BACKEND` (default `iceoryx2`; explicit `stub` for seam smoke). Installed public headers SHALL be identical for every choice. The backend SPI SHALL be private compiled code under `src/com/backend/`; only backend units and backend-specific tests may include iceoryx2; invalid backend names SHALL fail configure.

#### Scenario: Default configure selects iceoryx2 backend

- **WHEN** a COM-enabled build is configured with the default backend value
- **THEN** the iceoryx2 backend unit is compiled and linked privately, public headers are unchanged, and configure succeeds

#### Scenario: Stub configure avoids iceoryx2 dependency

- **WHEN** a COM-enabled build is configured with `NEXIGEN_COM_BACKEND=stub`
- **THEN** configure and build succeed without fetching or finding iceoryx2, and no project compile command contains an iceoryx2 include directory

#### Scenario: Unknown backend fails closed

- **WHEN** `NEXIGEN_COM_BACKEND` is set to an unsupported value
- **THEN** CMake configure fails non-zero naming the supported backend values

#### Scenario: Public consumers see no iceoryx2 include path

- **WHEN** the exported `nexigen::com` interface and packaging public-header compile commands are inspected
- **THEN** no iceoryx2 include directory or compile definition is propagated to consumers, while iceoryx2 link resolution remains private/internal backend wiring

### Requirement: Iceoryx2 backend preserves COM behavior

With `NEXIGEN_COM_BACKEND=iceoryx2`, the compiled backend SHALL preserve all observable `nexigen::com` contracts: zero-copy loan/send/receive with payload/header, variable payloads, events/WaitSet, request-response, field updates/notifications, raw introspection/schema metadata, options/limits, error mapping, type-layout checks and wire identity. High-level component sources SHALL stay behaviorally/API-compatible; only documented closure-budget include/header-relocation changes are allowed.

#### Scenario: Zero-copy pub-sub and custom headers survive type erasure

- **WHEN** publisher and subscriber suites loan, write, send and receive payloads with and without custom headers
- **THEN** exact bytes are observed without an extra copy or heap allocation, and mismatched payload layouts fail with `IncompatibleTypeLayout`

#### Scenario: Events waitset request-response and field keep contracts

- **WHEN** existing COM event, WaitSet, request-response and field suites run on the iceoryx2 backend
- **THEN** all pass with existing limits, timeouts, callback identity and notification semantics unchanged

#### Scenario: Runtime schema and raw introspection stay compatible

- **WHEN** raw subscriber, schema announcer and raw iox2 interoperability tests create or open services
- **THEN** payload type names, sizes, alignments and error mappings match pre-change behavior and wire type identity is unchanged

#### Scenario: Hot path and budgets are measured

- **WHEN** Release benchmarks, allocation traps and latency gates run on the default backend
- **THEN** no hot-path heap allocation is added and `com_publish_receive`, waitset and logging budgets pass, with the Debug/Release/TSan/ASan matrix green

### Requirement: Stub backend proves the seam without becoming production IPC

A minimal `stub` backend SHALL compile and link `nexigen_com` and representative component translation units without iceoryx2, implementing only the documented in-process seam smoke subset. It SHALL NOT be selected by default, SHALL fail unsupported transport operations closed with structured `com::Error`, and SHALL carry no multi-process, zero-copy or latency guarantee.

#### Scenario: Stub build compiles and links without iceoryx2

- **WHEN** the project is built with `NEXIGEN_COM_BACKEND=stub`
- **THEN** installed public headers and representative component libraries compile and link without iceoryx2 headers or libraries

#### Scenario: Stub API smoke uses only transport-neutral com

- **WHEN** the seam smoke exercises vocabulary, service-name, error and supported in-process paths
- **THEN** results use only `nexigen::com` types and unsupported operations return structured `com::Error` without crashing

#### Scenario: Stub stays isolated from production default

- **WHEN** default CMake configuration and production test manifests are inspected
- **THEN** the default remains `iceoryx2`, the stub is off by default, and no production matrix cell claims stub IPC behavior

#### Scenario: No component source branches on backend

- **WHEN** representative component sources are compiled in both backend configurations
- **THEN** their sources contain no backend-specific include or conditional and only CMake selects the backend

### Requirement: Backend seam is gated documented and verified

A zero-baseline static gate SHALL reject `iox2` includes, namespace blocks or non-comment tokens in installed headers and fixtures SHALL fail closed. ADR 0136 SHALL record the backend SPI, ownership and capability matrix, options semantics and rejected alternatives; active specs, docs, tests, traceability and ledger closeout SHALL record the new seam and final facts.

#### Scenario: Encapsulation gate rejects iox2 leaks

- **WHEN** an installed public or definitions-support header adds an `iox2` include, namespace block or token
- **THEN** the gate exits non-zero naming the file and line, while the clean tree passes with zero baseline rows

#### Scenario: Docs and ADR record replaceable boundary

- **WHEN** ADR 0136, architecture rules, quality-gates prose, AGENTS, README, CHANGELOG and active specs are inspected
- **THEN** they state all installed COM headers are transport-free, CMake chooses one backend, backend owns transport mechanics, component sources stay behaviorally and API-compatible with documented include/header-relocation allowances, and alternatives/limitations are recorded

#### Scenario: Capability tests and records bind the seam

- **WHEN** the new capability test, CTest registration, traceability/risk rows and scenario map are checked
- **THEN** the test is at most 500 lines with exactly 20 annotations and both Python CTest branches, the risk row is standard/100.0 bound 20/20, and after archive facts are 18/534/480/54/276/22/249/1913/5880/135/427

#### Scenario: Final verification and closeout are fresh

- **WHEN** static gates, stub smoke, packaging public-header probes, strict validations, CI tier, both coverage tiers and the sequential eight-cell matrix run with `-j 64`
- **THEN** all pass, one ledger closeout appends 95 snapshots (989 → 1 084, zero preflight), `graphify update .` runs and the committed worktree is clean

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
