# ADR 0136: COM transport backend seam

- **Status:** Accepted
- **Date:** 2026-12-29
- **Deciders:** nexigen-cpp maintainers
- **Related:** ADR 0025, ADR 0048, ADR 0131

## Context

`nexigen::com` was a header-inline facade over iceoryx2: 20 installed public
headers included `<iox2/iceoryx2.hpp>` directly (19 COM headers plus
`logging/iceoryx2_logger.hpp`), 60 public headers reached it transitively,
public `.handle()` accessors exposed `iox2::` types, `com/pubsub/error.hpp`
opened `namespace iox2` for 27 error-mapping declarations (the 12th shrink-only
namespace exception), and `nexigen_com` propagated iceoryx2 include paths and
compile definitions to consumers. A future transport replacement would have
required editing public COM headers, components and native-handle tests.

## Decision

### D1 — Transport-neutral public facade and opaque handles

`nexigen::com` becomes a transport-free facade. Installed COM headers declare
only `nexigen`/standard types plus opaque backend handles (`void*` aliases) and
raw byte views; public `.handle()` accessors and public `iox2` members are
removed. `include/nexigen/com/variable_payload_type.hpp` retires and
`include/nexigen/com/transport_backend.hpp` is the single installed seam
header, keeping the installed surface net-zero at 480 public / 534 total / 54
detail headers with zero `cmake/public-surface.tsv` rows and 64 `com-groups.tsv`
rows all classified `vocabulary`. `com/pubsub/error.hpp` stays pure vocabulary;
all 27 `map_error` declarations and definitions move into private compiled
backend units, and the `com/pubsub/error.hpp -> iox2` namespace exception row is
deleted (12 -> 11 exceptions).

Public facade objects store opaque handles and raw payload/header pointers.
Typed access remains inline cast/placement-new over the raw views, preserving
zero-copy loan/send/receive, variable-size payload views, move semantics,
`noexcept`/error contracts, meter paths and telemetry allocation behavior. No
new `alignas(64)` placement, sharding or memory-order policy is introduced.

### D2 — Private semantic backend SPI and compile-time selection

`transport_backend.hpp` declares namespace-scope backend entry points in
`nexigen::com::backend` covering node/service names, service inspection, pub-sub
and raw samples, event notifier/listener, WaitSet create/attach/wait/callback,
request-response client/server/pending/active request, field/blackboard
reader/writer/entry, and wire type descriptors. Backend functions return
`com::Error` or raw descriptor PODs, never backend-specific types; `com` owns
vocabulary, JSON/formatters, naming/`RunScope`, E2E/schema wrappers and meter
paths. The SPI is semantic rather than a mirror of iceoryx2 internals so a
future backend may compose these operations from its own primitives.

`NEXIGEN_COM_BACKEND` is a CMake cache string selecting exactly one backend at
configure time: `iceoryx2` (default, production) or `stub` (explicit,
non-production seam smoke). Unsupported values fail configure naming both
allowed values. `src/com/CMakeLists.txt` selects backend sources explicitly;
only backend units and backend-specific tests may include iceoryx2. Iceoryx2 is
fetched/configured and linked only for `NEXIGEN_ENABLE_COM=ON` with backend
`iceoryx2`. `nexigen_com` links `iceoryx2-cxx::static-lib-cxx` privately
(link-only): no iceoryx2 include path or compile definition is propagated to
the target interface or consumer compile commands. The installed
`nexigenConfig.cmake` keeps `find_dependency(iceoryx2-cxx)` only for an
iceoryx2 COM package and leaves the substitution empty for stub. Static link
resolution is not hidden at this stage; a future fully self-contained shared
library packaging is separate work.

### D3 — Type identity and RTTI rule

Public templates compute wire descriptors from `sizeof(T)`/`alignof(T)` and a
single helper preserving `T::IOX2_TYPE_NAME`, native `u8`..`f64` spellings,
`void -> "()"` and the fallback `"__cxx__abi__" + typeid(T).name()`. The helper
carries the reviewed `// NX_ALLOW_RTTI COM wire identity` markers and is
guarded by compiler RTTI availability so COM-free `-fno-rtti` probes still
compile. ADR 0048's global COM `-frtti` / COM-free `-fno-rtti` policy is
unchanged. The `iox2::TypeNameSpecialization` customization dependency is
removed; external callers use `T::IOX2_TYPE_NAME` or the documented explicit
type-name option. This preserves raw iceoryx2 service interoperability and wire
identity.

### D4 — Iceoryx2 backend parity and stub limits

`src/com/backend/iceoryx2/` contains `error_mapping.cpp`, `raw_subscriber.cpp`
and `transport_backend.cpp`; `src/com/backend/stub/transport_backend.cpp`
exports every backend symbol without iceoryx2 (two new tracked `.cpp` units,
`source_cpp` 274 -> 276). The iceoryx2 backend preserves pub-sub, events and
WaitSet, request-response, field/blackboard, variable payloads, raw service
introspection/schema metadata, options/limits, type-layout mismatch checks,
error mapping and meter paths, using runtime type-detail setters and raw sample
pointers so arbitrary user `T`/`H`/`Req`/`Resp` need no library-side template
instantiation. `logging/iceoryx2_logger.hpp` removes its inline
`__has_include(<iox2/iceoryx2.hpp>)` block; `query_log_service_shape` calls the
transport-neutral `com::query_pub_sub_service_shape` declaration.

The stub backend is single-threaded, in-process and carries no shared-memory,
thread, zero-copy or latency claim. It implements only the documented
seam-smoke subset (vocabulary, service-name validation/clone/equality, node
identity and structured `com::Error` fail-closed returns) and is never the
default or part of the production test matrix.

### D5 — Ownership and capability matrix

| Capability / behavior | Owner | Iceoryx2 backend | Stub backend |
|---|---|---|---|
| Public vocabulary, JSON, formatters, naming, E2E/schema wrappers | `nexigen::com` | shared | shared |
| Typed templates, sample views, meter/telemetry accounting | `nexigen::com` headers | shared | shared |
| Wire type descriptors / RTTI identity | public helper | shared (`__cxx__abi__` / `IOX2_TYPE_NAME`) | shared |
| Node lifecycle, service-name validation | backend | iceoryx2 node/service-name | stub sentinel + in-process string |
| Pub-sub/loan/send/receive, custom headers, variable payloads | backend | full iceoryx2 semantics | fails closed with `CreationFailed` |
| Events, WaitSet, request-response, field/blackboard | backend | full iceoryx2 semantics | fails closed with `CreationFailed` |
| Raw service introspection/schema/timeouts/options | backend | iceoryx2 runtime details and error mappings | fails closed / absent |
| Hot-path scheduling, atomics, memory orders | backend | unchanged iceoryx2 transport | none (no transport) |

Options structs remain public API; capacity/queue/history/overflow fields are
hard contracts honored by iceoryx2. Transport-specific limits (node limits,
signal handling mode, runtime type details) are backend capabilities a future
backend must honor or map explicitly.

### D6 — Public ABI and migration

Removing native handles and changing facade object layouts is an intentional
source/ABI break for native-handle callers. High-level component sources stay
behaviorally and API-compatible; the seam allowed only minimal
include/header-relocation changes needed to keep existing closure budgets:
explicit `telemetry_spool_config.hpp` includes in the owner
`src/com/telemetry_spool.cpp` and its component/tool consumers
`src/exec/control/execution_manager_metric_sink_com.cpp` and
`tools/nexigen-metrics-bridge/src/bridge_runtime.cpp` (after
`telemetry_spool.hpp` stopped pulling that config header), and moving
`detail::InputAttachment`/`OutputAttachment` definitions from
`application_ports.hpp` beside the facade in `application.hpp` while
`application_ports.hpp` re-includes `application.hpp` for compatibility and
`application_events.hpp` relies on the facade include instead of the extra
ports hop. No backend-specific conditional or transport-native handle enters
component sources. Native-handle tests/tools move to the non-installed
`tests/support/com_raw_test_support.hpp` helper, which recreates raw iceoryx2
nodes/service names from public text identity; only backend-specific iceoryx2
test targets link iceoryx2 explicitly. External callers migrate from
`.handle()` to public `nexigen::com` operations or, for transport diagnostics
only, a private backend-specific helper. Compatibility names
`Iceoryx2Logger`, `Iceoryx2Policy`, `iceoryx2_*` sink headers and
`sinks.iceoryx2` config keys stay unchanged.

## Rejected alternatives

- **Public backend headers with inline iceoryx2 templates** — rejected: keeps
  `<iox2/...>` and transport types in the installed surface and still requires
  editing public headers for a transport replacement.
- **Definitions-support iox2 header installed under `detail/`** — rejected:
  definitions-support headers are still installed and would leak the transport
  include path and ABI to consumers.
- **Runtime backend plugins / shared-library ABI** — rejected now: adds
  dispatch, loading and lifetime complexity before the transport boundary is
  stable; compile-time selection proves the seam with a deterministic build.
- **Implementing a full custom IPC now** — rejected: scope would mix a new
  multi-process zero-copy transport with the facade seam and endanger
  behavior/latency parity; `stub` proves the boundary without a second
  production IPC.
- **Hiding the static iceoryx2 link dependency** — rejected for this change:
  installed static archives still need iceoryx2 link resolution through
  `nexigenConfig.cmake`; only header/compile-surface leakage is removed now.
- **Keeping `.handle()` as a deprecated opaque accessor** — rejected: public
  native-handle compatibility conflicts with transport neutrality and would
  preserve the ABI leak.

## Migration

1. Update consumers that called `.handle()` to use `nexigen::com` public
   operations; use `T::IOX2_TYPE_NAME` or explicit type-name options instead of
   `iox2::TypeNameSpecialization`.
2. Choose a backend with `-DNEXIGEN_COM_BACKEND=iceoryx2` (default) or
   `stub` for seam smoke; components and public COM headers stay identical.
3. Keep raw iceoryx2 dependency in backend-specific tests/tools only; link
   `nexigen::com` privately through the package config.

## Verification

Acceptance requires: `scripts/run-quality-gates.sh`,
`scripts/validate.sh --tier ci`, strict OpenSpec validation
(`openspec validate com-transport-backend-seam --strict`, `--specs`,
`--archived`), the new zero-baseline encapsulation gate and self-tests,
`com_dependencies`/module-namespace/layering/header-closure/build-budget/
public-surface/JSON/RTTI gates, packaging public-header probe without iceoryx2
include paths and stub compile/link smoke, COM/event/waitset/request-response/
field/variable/schema/raw/error/allocation/latency suites, sequential Debug,
Release (`-O3 -march=native -flto`), TSan and ASan runs with `-j 64`, both
coverage tiers (`coverage`, `coverage-com`), and the canonical eight-cell
`scripts/run-test-matrix.sh -j 64`. No hot-path allocation, copy or latency
regression is allowed (`com_publish_receive` p999 688 ns,
`waitset_try_wait_drain` 6435 ns, `logging_emit_drain` 392513 ns). The added two backend units lower the reference `header_ratio` from 0.9375
to 0.9339 (480 / 514 `.cpp`) in `quality/build-budget.tsv` with no ceiling
raised. Final facts
before closeout are `18/534/480/54/276/22/249/1913/5880/135/427`; archive
closeout uses `python3 cmake/record_archive_fact_corrections.py --root . --write
--successor com-transport-backend-seam --date 2026-12-29` to append 95 final
snapshots (989 -> 1 084 ledger data rows, zero preflight), followed by
`graphify update .` and clean committed tree verification.
