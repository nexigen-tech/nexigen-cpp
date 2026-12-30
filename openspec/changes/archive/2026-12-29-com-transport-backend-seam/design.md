# Design

## Context

See `proposal.md` — Why. At `HEAD` the production component layer already
depends almost entirely on `nexigen::com`: outside `include/nexigen/com/`, the
only production `iox2` use is the inline `query_log_service_shape` in
`logging/iceoryx2_logger.hpp`; production code does not call
`com::detail` or `.handle()`. The leak is concentrated in the `com` facade:
20 installed headers include `<iox2/iceoryx2.hpp>` directly, 60 public headers
reach it transitively, public `handle()` accessors return `iox2` references,
`error.hpp` opens `namespace iox2` for 27 `map_error` declarations, and
`nexigen_com` links `iceoryx2-cxx` publicly.

The repository already contains the two patterns needed for the seam:
`com/pubsub/raw_subscriber.hpp` stores opaque `void*` handles and compiles all
transport work in a `.cpp`; `metrics/meter.hpp` and the app facades keep
public declaration surfaces thin while definitions move out of line. ADR 0025
chose inline transport templates to avoid breaking arbitrary template
payloads; ADR 0048 notes that a true iceoryx2-hidden boundary is a larger
isolation design and keeps build-mode-wide `-frtti` for COM. This change
performs the facade part of that isolation without implementing a second
production IPC.

## Goals / Non-Goals

**Goals:**

- Make `nexigen::com` a transport-neutral public facade: no installed header
  (public or definitions-support) includes or names `iox2`, no public
  signature/layout/handle exposes `iox2`, and consumer translation units need
  no iceoryx2 include paths.
- Define one private compiled backend SPI, select exactly one backend at CMake
  configure time (`NEXIGEN_COM_BACKEND=iceoryx2|stub`, default `iceoryx2`),
  and keep public headers identical for every backend.
- Keep all observable iceoryx2-backed `com` behavior, zero-copy semantics,
  wire type identity, allocation behavior and latency budgets intact.
- Add a non-production `stub` backend that compiles/links the facade and
  representative component translation units without iceoryx2, proving the
  seam is real and future replacements need only a backend implementation.
- Retire the 12th namespace exception, update active specs/tests/registers/
  docs/ADR 0136 and keep the public header count net-zero.

**Non-Goals:**

- Do not implement a production alternate/multi-process zero-copy IPC or a
  functional in-process transport with full semantics; `stub` is a compile/
  link/API-smoke seam only.
- Do not introduce runtime backend plugins, a shared-library ABI, hidden
  visibility/RTTI localization, or remove iceoryx2 from static link resolution
  inside `nexigenConfig.cmake`.
- Do not rename `Iceoryx2Logger`, `Iceoryx2Policy`, `iceoryx2_*` sink headers
  or `sinks.iceoryx2` config keys; they stay compatibility facades over
  `nexigen::com`.
- Do not change wire protocol/layout or existing high-level component APIs;
  removing public native handles and changing facade object layouts is a
  deliberate source/ABI break for native-handle callers.

## Decisions

### D1. Backend SPI shape and ownership

Use a **private semantic backend SPI** with opaque handles and raw byte views:
the backend implements the operations the current `com` facade needs
(node/service lifecycle, service builder options, pub-sub loan/send/receive/
sample release, event notifier/listener, WaitSet create/attach/wait/callback,
request-response client/server/pending/active request, blackboard/field
reader/writer/entry, raw service introspection/type details, and service-shape
query). `com` owns all public vocabulary/types, template layout and type
metadata, service naming/`RunScope`, JSON/formatters, telemetry/meter behavior,
E2E/schema wrappers and error vocabulary. Backend functions return
`com::Error` (or raw descriptor PODs), never backend-specific types.

Rationale: this preserves the existing public behavior and test suite with the
least semantic risk, while the public side has zero backend types/includes.
Alternative rejected: a minimal shared-memory channel SPI with patterns built
in `com`; it could make a future backend smaller, but requires rewriting
request-response/field/waitset semantics now and is not needed to establish
the seam. The SPI is documented as semantic rather than a mirror of iox2
internals, so a future backend may compose these operations from its own
primitives.

A new installed header `include/nexigen/com/transport_backend.hpp` declares
only opaque handle aliases (`void*`/small integer IDs) and namespace-scope
backend entry declarations in `nexigen::com::backend`; it adds no new public
enum/struct/class with serialization semantics. `com/variable_payload_type.hpp`
is retired, keeping the installed header count net-zero (480 public / 534
total / 54 detail; zero `cmake/public-surface.tsv` rows). `cmake/com-groups.tsv`
keeps 64 rows, all classified `vocabulary`.

### D2. Type-erased facade mechanics

Public classes keep their existing high-level API but replace direct transport
members/bodies with opaque handles and raw pointers:

- `Node`, `ServiceName`, `WaitSet`, `WaitSetGuard`, `WaitSetAttachmentId`,
  `EventNotifier`, `EventListener`, `RawSubscriber` hold opaque pointer-sized
  handles; constructors/destructors and operations call compiled backend
  functions. `RawSubscriber` already demonstrates this pattern.
- `Sample<T,H>`, `SampleMut<T,H>`, `SampleMutUninit<T,H>`,
  `VariableSample<T>`, `VariableSampleMut<T>` hold a sample handle plus raw
  payload/header pointers and sizes; typed access is inline cast/placement-new;
  release/send/assume-init call compiled functions. No per-sample heap
  allocation is added.
- `Publisher<T,H,M>`, `Subscriber<T,H,M>`, `Client<Req,Resp>`,
  `Server<Req,Resp>`, `PendingResponse<Req,Resp>`, `ServerRequest<Req,Resp>`,
  `Field<T>`, `FieldListener<T>`, `Event*` and `Variable*` remain thin typed
  templates. They compute `sizeof`/`alignof`/type descriptors, pass options to
  compiled backend entry points, and expose typed views over raw backend
  pointers. Meter/telemetry contracts stay at the public template layer where
  they use only `nexigen` concepts.
- `WaitSet` callback paths pass a non-allocating `(function pointer, void*
  context)` pair to the backend; the callback still receives only
  `nexigen::com` types.
- Public `.handle()` accessors are removed. Internal tests/tools that need raw
  iceoryx2 handles use a non-installed `tests/` support header; production
  components compile without changes.

### D3. Type identity, layout and compile-mode policy

`com` computes the backend type descriptor in public templates:
`sizeof(T)`/`alignof(T)` and a name string matching current iceoryx2 identity
(`T::IOX2_TYPE_NAME` when present; otherwise `"__cxx__abi__" +
typeid(T).name()`; `void` maps to `"()"`). `H` follows the same rule, and
variable payloads keep `VariablePayloadOptions::type_name` plus dynamic
variant. This preserves raw-iox2 service interoperability and wire identity.
The helper uses `typeid` under one explicit reviewed `// NX_ALLOW_RTTI COM
wire identity` line in the seam/header area; ADR 0048's `-frtti` mode for COM
builds and `-fno-rtti` for COM-free builds stay unchanged, and no `iox2`
header is visible to user TUs. If an external consumer used
`iox2::TypeNameSpecialization<T>` directly, that transport-specific
customization is replaced by `T::IOX2_TYPE_NAME` or an explicit type-name
argument documented in ADR 0136.

### D4. Iceoryx2 backend implementation

The iceoryx2 backend is compiled in private source units and uses the
iceoryx2 C API/runtime type details (`iox2_service_builder_*_set_*_type_details`,
fixed/dynamic payload and user-header descriptors, raw payload/header
pointers, C-API handles) or private C++ adapters where types are fixed, so
arbitrary user `T`/`H` never needs a library-side template instantiation.
Existing `src/com/pubsub/error_mapping.cpp` and
`src/com/pubsub/raw_subscriber.cpp` move under
`src/com/backend/iceoryx2/`; two new tracked units are added:
`src/com/backend/iceoryx2/transport_backend.cpp` and
`src/com/backend/stub/transport_backend.cpp` (`source_cpp` 274 → **276**).
All 27 error mappings remain private definitions with identical switch arms
and `noexcept` behavior.

The `query_log_service_shape` path in `logging/iceoryx2_logger.hpp` becomes a
transport-neutral `com` service-inspection declaration implemented by the
backend; `LogServiceShape` and the public `Iceoryx2Logger` template stay
source-compatible. Event, WaitSet, request-response, field/blackboard,
variable payload and raw introspection semantics are delegated through the
backend SPI.

### D5. CMake backend selection and packaging seam

Root CMake gets cache string `NEXIGEN_COM_BACKEND` (allowed `iceoryx2`,
`stub`; default `iceoryx2`; unsupported values fail configure naming allowed
values). Iceoryx2 FetchContent/find logic runs only for
`NEXIGEN_ENABLE_COM=ON` and backend `iceoryx2`. `nexigen_com` links
`iceoryx2-cxx::static-lib-cxx` as a private/link-only dependency; its public
interface and packaging compile commands contain no iceoryx2 include
directories or compile definitions. `nexigenConfig.cmake.in` keeps
`find_dependency(iceoryx2-cxx)` only for a COM package built with the
iceoryx2 backend; a stub package leaves that substitution empty. This hides
headers/include paths from users but deliberately does not solve a fully
self-contained shared-library packaging of static iceoryx2 link libs.

`src/com/CMakeLists.txt` selects the backend source subdirectory explicitly
instead of glob-importing all `.cpp` files. Tests that intentionally include
iceoryx2 (raw service/fault-interaction tests) link the private backend
target/iceoryx2 explicitly only when backend is `iceoryx2`; stub builds build
the seam smoke + public-header compile probe and skip iceoryx2-specific tests.

### D6. Stub backend and future replacement contract

`src/com/backend/stub/transport_backend.cpp` implements every backend symbol
without iceoryx2. It supports only a documented in-process smoke subset
(vocabulary, service-name validation, structured `com::Error` returns and any
minimal loopback path needed by the seam test); unsupported transport
operations fail closed with existing `com::Error` values. It has no threads,
shared memory, discovery or latency claim, is off by default, and is never a
production matrix backend. The real proof is: public headers and
representative components compile/link against `nexigen_com` with
`NEXIGEN_COM_BACKEND=stub`, with compile commands free of iceoryx2 paths.
Future work then adds only a new backend implementation of the same SPI and
selects it via CMake; components and public `nexigen::com` headers stay
unchanged.

### D7. Ownership, options and compatibility

`com` owns the public semantic contract and all `nexigen::com` vocabulary;
the backend owns only transport mechanics. Existing options structs remain
public API; their capacity/queue/history/overflow fields are hard contracts
for the iceoryx2 backend, while transport-specific limits (`max_nodes`,
signal-handling mode, etc.) are documented in ADR 0136 as backend capabilities
that a future backend must either honor or map explicitly. `com` service naming
(`Nexigen/...`, `RunScope`) stays transport-neutral. Existing high-level
component APIs and `Iceoryx2*` compatibility names stay intact.

### D8. Gates, records and verification

Extend/replace the COM dependency gate so every installed header (public and
definitions-support) is checked for direct/transitive `iox2` includes and
non-comment `iox2` tokens/namespace blocks, with zero baseline on completion;
fixtures fail naming file/line. Update `check_module_namespace.py` output to
11 exceptions by deleting the removed row; update `check_com_dependencies.py`
and its fixtures for 64 vocabulary rows; update packaging public-header
compile probes to run without iceoryx2 include paths and assert no iceoryx2
path appears in compile commands; refresh header-closure budgets/header-cost
sample after com closures drop (no budget increase).

Add ADR `0136-com-transport-backend-seam.md` (Accepted) and update the ADR
index, architecture rules/refinement log, quality-gates prose,
`docs/architecture.md` Mermaid diagrams, AGENTS, config, README, CHANGELOG and
glossaries. Add capability `com/transport-backend` (5 requirements / 20
scenarios), test `tests/quality/com_transport_backend_test.py` (≤500 lines,
20 annotations, both Python CTest branches), traceability/risk row (standard
100.0, measured 20/20), scenario-map/traceability updates; modify
`com/compiled-units`, `com/service-management`,
`quality/public-surface-exception-closure` and update the active tests
(`public_surface_exception_closure_test.py`, `wide_header_closure_test.py`,
`com_dependencies_gate_test.py`, raw COM/tool/logging tests) while preserving
active test line bounds and scenario annotations.

### Concurrency, layout, atomics and memory allocation

No new concurrent data structure is introduced. Public facade objects replace
transport members with opaque pointer-sized/`void*` handles (no `alignas(64)`
placement, no new sharding or per-thread buffers). The iceoryx2 backend keeps
the existing transport's internal synchronization and memory orders exactly;
the stub backend is single-threaded/in-process and uses no atomics or shared
state. Payload alignment remains `alignof(T)`/`alignof(H)` in the shared slot;
sample views are value objects containing raw pointers/size fields, never
owning allocations. Hot-path calls (`loan_uninit`, `write_payload`, `send`,
`send_copy`, `receive`, sample release, event notify/wait, WaitSet callback
dispatch) perform no heap allocation and take no mutex; creation-time backend
state allocation matches existing transport allocation. If a future backend
needs different sharding/atomics, it must document them in its own ADR and
preserve the public hot-path budgets.

## Risks / Trade-offs

- **Type erasure adds a compiled boundary on the hot path** → keep the SPI
  raw-pointer/POD-only with direct symbols, avoid virtual dispatch, per-call
  allocation and locks; measure `com_publish_receive` p999 (688 ns budget),
  waitset/logging budgets, allocation traps and Release LTO; regressions block
  closure.
- **Wire type identity can drift** → preserve `IOX2_TYPE_NAME`, `void` and
  `__cxx__abi__<typeid(T).name()>` rules exactly; keep raw-iox2 interop and
  golden layout/type-name tests; document the reviewed RTTI helper line.
- **Type-erasure refactor is broad and could regress patterns** → vertical
  slices (pub-sub/samples first, then events/waitset, request-response,
  field/variable/raw/logging), keep existing behavior suites green after each
  slice, use stub compile probe to prevent new iox2 leaks.
- **Public ABI/layout and handle callers break** → intentional; high-level
  component source stays compatible; record migration in ADR 0136 and update
  only tests/tools that used native handles via non-installed helpers.
- **Stub could be mistaken for a usable IPC** → off by default, explicit
  option, no matrix/production claim, structured fail-closed errors, docs/
  tests state its non-production limits.
- **SPI may still be too iceoryx2-shaped** → document required semantic
  operations vs transport capabilities in ADR 0136; keep raw bytes/opaque
  handles and avoid backend-specific types in the public side; future backend
  may implement patterns natively or compose them.

## Migration Plan

1. Add ADR/capability specs and the no-iox2 gate fixture; inventory current
   20 direct / 60 transitive headers and 27 mapping overloads.
2. Define `com/transport_backend.hpp` opaque ABI and private backend SPI;
   move `error_mapping.cpp`/`raw_subscriber.cpp` under the iceoryx2 backend
   and add the iceoryx2 backend unit.
3. Convert non-template classes and sample views, then template ports and
   remaining patterns; move logging shape query; retire
   `variable_payload_type.hpp`; remove public `handle()` methods and update
   tests/tools to non-installed raw support.
4. Add CMake `NEXIGEN_COM_BACKEND` selection, private iceoryx2 link, stub
   backend and packaging/public-header compile probes; run parity/latency/
   allocation suites; remove the 12th namespace exception and update `com-
   groups` to 64 vocabulary rows.
5. Update ADR/docs/specs/tests/registers/facts; run static gates, stub smoke,
   packaging, strict validations, CI tier, both coverage tiers and the
   sequential eight-cell matrix; archive with one final ledger wave
   (successor `com-transport-backend-seam`, 95 snapshots, 989 → 1 084 rows),
   run `graphify update .`, and leave a clean committed tree. Rollback is a
   revert; default iceoryx2 wire protocol is unchanged, while public native
   handles/object layouts are intentionally changed.

## Open Questions

None blocking. The exact number/shape of future backend-specific capability
extensions remains future-backend work; the seam contract freezes only the
current `com` semantics.
