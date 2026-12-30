# Proposal

## Why

The long-term goal is to replace iceoryx2 with another transport (possibly a
future in-house IPC) without rewriting components. Almost all production code
already talks only to `nexigen::com`: outside `com`, the only direct `iox2`
use is one logging capacity helper, no production code calls
`com::detail`, and no production component calls `.handle()`. The problem is
inside the current `nexigen::com` boundary: 20 public headers include
`<iox2/iceoryx2.hpp>` directly, 60 public headers reach it transitively, public
handles expose `iox2::` types, `error.hpp` opens `namespace iox2` for 27
`map_error` overloads (the 12th shrink-only namespace exception), and
`nexigen_com` propagates iceoryx2 include paths publicly.

As long as transport templates and handles remain inline over `iox2`, a future
transport swap requires editing public COM headers, tests/tools that use native
handles and possibly components. This change creates the transport seam now,
without implementing a second multi-process zero-copy IPC. A minimal stub
backend only proves the seam compiles and links without iceoryx2; the default
iceoryx2 backend is the production implementation.

## What Changes

- **Transport-free public COM facade (BREAKING for native-handle callers and
  public ABI layouts):** move all installed `com` headers (and the logging
  service-shape helper) off `iox2`; public types use only `nexigen`/standard
  types plus opaque handles/raw byte views. Remove public `.handle()` methods,
  move `map_error` into private compiled sources, retire
  `com/variable_payload_type.hpp`, and add one transport-neutral seam header
  so the public header count stays net-zero. `com-groups.tsv` lists all 64
  public `com` headers as vocabulary; the `com/pubsub/error.hpp → iox2`
  namespace exception is removed (12 → 11 rows).
- **Compile-time backend SPI:** select exactly one backend with
  `NEXIGEN_COM_BACKEND` (default `iceoryx2`). The public `nexigen::com` headers
  are identical for every backend; private compiled backend units under
  `src/com/backend/` include iceoryx2 and implement the opaque SPI. Iceoryx2
  becomes a private/link-only dependency of the backend, with no iceoryx2
  compile include paths propagated to consumers. Future transports implement
  the same private SPI without changing components or public `nexigen::com`
  headers.
- **Iceoryx2 behavior preserved:** keep exact observable `com` semantics:
  zero-copy loan/write/send and receive views, custom headers, variable-size
  payloads, events/WaitSet, request-response, field/blackboard, raw
  introspection/schema metadata, service options/limits, error mapping,
  type-layout mismatch checks, wire type identity and meter/telemetry paths.
  No new full IPC implementation is added now.
- **Stub backend seam proof:** add an explicit test-only `stub` backend
  (`-DNEXIGEN_COM_BACKEND=stub`) that builds `nexigen_com` without iceoryx2
  and proves public headers plus representative components compile/link
  unchanged. It is not the default, not a production IPC, and implements only
  the documented minimal in-process smoke subset; unsupported operations fail
  closed with structured `com::Error`.
- **Capabilities, ADR, gates and records:** add `com/transport-backend`
  (5 requirements / 20 scenarios) with a dedicated <=500-line test and both
  Python CTest branches; update `com/compiled-units`, `com/service-management`
  and `quality/public-surface-exception-closure`; add ADR 0136 documenting the
  SPI, ownership boundary, options/capabilities and migration path. Add a gate
  rejecting `iox2` includes/tokens in any installed header, update packaging
  public-header/compile-command probes to run without iceoryx2 include paths,
  and refresh docs, traceability, facts, expected-facts and ledger closeout.

## Capabilities

### New Capabilities

- `com/transport-backend`: transport-neutral public COM facade, compile-time
  backend selection and private SPI, iceoryx2 backend parity, non-production
  stub smoke backend, and verification/gates for future transport replacement.

### Modified Capabilities

- `com/compiled-units`: the public `com` surface becomes entirely
  transport-free; transport bodies and headers move into private compiled
  backend units instead of public transport templates.
- `com/service-management`: the protocol-independent boundary now guarantees
  that no installed header or public signature exposes `iox2`, and that a
  different backend can replace iceoryx2 without component changes.
- `quality/public-surface-exception-closure`: `error.hpp` no longer declares
  `map_error`/iox2 forward declarations; `variable_payload_type.hpp` is
  retired and replaced by a transport-neutral seam header with net-zero public
  surface.

## Impact

- **Performance/latency/memory allocation:** public typed templates stay thin;
  transport operations cross one compiled backend boundary instead of inline
  iceoryx2 C++ wrappers. No new copy, heap allocation, mutex, spinlock or
  hot-path atomic is introduced; sample payloads remain raw shared-memory
  pointers and creation-time allocations stay creation-time only. Existing
  budgets remain mandatory: `com_publish_receive` p999 688 ns,
  `waitset_try_wait_drain` 6435 ns, `logging_emit_drain` 392513 ns,
  allocation traps on `send_copy`/ISR/logger paths, Release LTO and all
  sanitizer/latency gates; the seam is measured and regressions block closure.
- **Public surface/API:** 480 public headers / 534 total / 54 detail stay
  unchanged (one retired header replaced by one seam header); 64-row
  `com-groups.tsv` becomes all vocabulary (64/0 transport); namespace
  exceptions 12 → 11; `source_cpp` 274 → 276 (two new backend units, existing
  iceoryx2-specific units moved under the backend); high-level component
  sources do not change, but public `.handle()` callers and ABI layouts do.
- **Facts:** after archive modules 18, headers 534 (480 public + 54 detail),
  `source_cpp` 276, CLI 22, capabilities 249, requirements 1 913, scenarios
  5 880, ADRs 135, archived changes 427; risk rows 249; final ledger closeout
  989 → 1 084 data rows (95 final snapshots, zero preflight).
- **Out of scope:** a production custom/multi-process zero-copy IPC, runtime
  backend plugins, localizing `-frtti` (ADR 0048 stays global for COM),
  renaming public `Iceoryx2*`/`sinks.iceoryx2` compatibility names, and
  hiding the static iceoryx2 link dependency from `nexigenConfig.cmake`.
