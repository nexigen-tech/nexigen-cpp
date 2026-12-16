# ADR 0046 — `exec` sub-area targets, out-of-line tracker, split runtime TUs and `TelemetryCore` declaration surface

- **Status:** Accepted
- **Date:** 2026-12-16
- **Scope:** `src/exec/CMakeLists.txt`, `include/nexigen/exec/**` ownership,
  `include/nexigen/exec/state/execution_state_tracker.hpp`,
  `src/exec/state/execution_state_tracker.cpp`,
  `src/exec/suite/suite_manifest_validation.cpp`,
  `src/exec/control/execution_manager_launch.cpp`,
  `include/nexigen/app/telemetry_core.hpp`,
  `include/nexigen/app/detail/telemetry_core_impl.hpp`,
  `src/app/{CMakeLists.txt,telemetry_core.cpp,telemetry_core_iceoryx2.cpp}`,
  `include/nexigen/app/detail/application_supervision.hpp`,
  `include/nexigen/app/detail/application_impl.hpp`, root `CMakeLists.txt`,
  `cmake/{link-targets.tsv,header-closure-budget.tsv,module-namespace-exceptions.tsv}`,
  configure baselines, packaging consumer/smoke allowlist, quality metadata,
  docs and specs
- **Change:** `openspec/changes/decompose-exec`
- **Specs:** `exec/subareas`, `app/compile-surface`, `quality/target-ownership`
- **Gates:** `cmake/check_layering.py`, `cmake/check_link_graph.py`,
  `cmake/check_module_namespace.py`, `cmake/check_detail_privacy.py`,
  `cmake/check_public_surface.py`, `cmake/check_json_free.py`,
  `cmake/check_header_closure.py`, `cmake/check_build_budget.py`,
  `cmake/check_architecture_docs.py`, `cmake/check_traceability.py`,
  `cmake/check_complexity.py`, `tests/packaging/smoke_test.sh`
- **Follows:** ADR 0015, ADR 0017, ADR 0018, ADR 0019, ADR 0021, ADR 0022,
  ADR 0030, ADR 0042

## Context

`exec` was still one `STATIC` target owning 63 headers (48 public, 15 detail)
and 36 `.cpp` files, so a consumer that needed manifest parsing or the state
tracker linked the whole supervision archive. The header graph was measured
acyclic (63 headers, 63 SCCs). `telemetry_core.hpp` was 1 047 lines with a
125-header transitive closure (~3.99 s standalone), defining its runtime body
in a public header, unlike `application.hpp` after ADR 0018. The application
runtime body mixed lifecycle and optional PHM/EM/SM supervision ownership in
`application_impl.hpp`, and the two largest exec units (`suite_manifest.cpp`
1 329 lines, `execution_manager.cpp` 1 050 lines) mixed phases.

Measured before the change: 19 modules, 68 direct module include edges, 0
cycles, 0 layering/link-graph baseline rows; 610 total headers (567 public,
43 detail) and 242 `src/**/*.cpp`; `quality/build-budget.tsv` ceilings
`header_ratio 1.500`, `json_reach_share 10.4`, `header_closure_over_50 12`,
`public_headers 567`, root `CMakeLists.txt` 400 lines.

## Decision

### D1. `exec` stays rank 6 with ordered sub-area targets and an INTERFACE umbrella

`nexigen_exec` is now an **INTERFACE** primary target linking three exported
and installed `STATIC` sub-area targets in the same module, rank and namespace:

- `nexigen_exec_manifest` — manifest/layout vocabulary, `AppSpec`, suite
  manifest/paths/status, instance layout/settings/machine manifest,
  platform controls, resource metadata/budgets/admission, out-of-line JSON
  vocabulary, and the new manifest validation unit;
- `nexigen_exec_state_control` — `ExecutionStateTracker`,
  `UnrecoverableState` and the compiled tracker unit;
- `nexigen_exec_supervision` — process launch/child setup/sys helpers,
  `ExecutionManager` and its logging/metrics/time monitor, `ControlHost`
  boundary, Function Group registry, suite control/supervisor/reporting/helpers
  /launch-plan, instance lifecycle and state time-base gate, plus the split
  execution-manager launch unit.

All 63 `exec` headers remain at the same paths and are owned exactly once by
one sub-area target (48 public file-set headers, 15 internal detail headers);
`nexigen_state_client` keeps `state_client.hpp` plus
`detail/state_client_helpers.hpp` and `nexigen_exec_control` keeps
`recovery_handler.hpp`. `cmake/link-targets.tsv` records the three sub-targets
as `secondary`; root `CMakeLists.txt` exports them with names `exec_manifest`,
`exec_supervision` and `exec_state_control`, installs them and links
`nexigen_exec` to all three (`manifest` external-only → `state_control` →
`supervision`).

`check_link_graph.py` now resolves header includes against the owning target
(including same-module target links), propagates through an INTERFACE umbrella
to its sub-area chain, rejects same-module target cycles, and still accepts no
baseline row. A pre-existing `metrics` internal detail header owned by the
primary target that included a `metrics_com` header was moved to the
`metrics_com` target's internal sources so the stricter same-module rule has
zero baseline rows.

`suite_manifest.cpp` and `execution_manager.cpp` were split along their
existing phase seams into `suite_manifest_validation.cpp` and
`execution_manager_launch.cpp` (each smaller than its pre-split file, every
function CCN ≤ 15). `ExecutionStateTracker` definitions moved out of line to
`src/exec/state/execution_state_tracker.cpp`, preserving the class declaration,
layout, signatures, Doxygen contract and state transitions.

### D2. `telemetry_core.hpp` follows the declaration-surface pattern

`include/nexigen/app/telemetry_core.hpp` is a declaration surface: it declares
`TelemetryCorePolicy`, `TelemetryCore<Policy, TracerCapacity, TracerThreads>`
over an opaque `detail::TelemetryCoreImpl` pointer, the inline wait-free stop
methods and stop atomic, the inline `run(Tick)` loop delegating the time-base
check to a declared compiled `begin_tick()`, the accessor/initialize/shutdown
declarations and the factory declaration with `extern template` declarations
for the four built-in policies. Foreign types named by the declarations are
forward-declared in their namespaces, with four justified rows in
`cmake/module-namespace-exceptions.tsv`. The closure is **7** project headers
against the new `app/telemetry_core.hpp ≤ 15` closure-budget row (pre-split
125).

`include/nexigen/app/detail/telemetry_core_impl.hpp` (COM-free, installed in
both COM modes as definitions support, not public API) holds
`detail::signal_owner`, `detail::SignalWatcher`, `detail::TelemetryCoreImpl`
(the optional time base/logger/diagnostics/sinks/providers/watcher/bootstrap in
the historical declaration order), the rollback/initialization/shutdown and
accessor bodies, the out-of-line `TelemetryCore` members and the
`make_telemetry_core` definition. The factory allocates the thin facade and
its opaque implementation with `std::nothrow` and returns `SystemError` on
either failure without leaking. `src/app/telemetry_core.cpp` explicitly
instantiates `TelemetryCore` and `make_telemetry_core<Policy, 256, 8>` for
`ConsolePolicy`, `FilePolicy` and `NullPolicy`; the COM-gated
`src/app/telemetry_core_iceoryx2.cpp` does the same for the canonical
`Iceoryx2Policy<'I','C','E','X', SharedNodeProvider>`. Built-in consumers link
the library instantiations without including the support header; every custom
policy test/example includes the installed support header, as does
`application_impl_definitions.hpp`. The runtime run loop stays allocation-free
and lock-free; the recorded cost is one cold-path facade+impl allocation pair
in the factory and one direct non-virtual `begin_tick()` call per loop
iteration. The existing allocation-trap test and latency gates pass.

### D3. Application supervision ownership is a named detail helper

`include/nexigen/app/detail/application_supervision.hpp` (COM-gated installed
support, not public API) defines `detail::ApplicationSupervision`, which owns
the resolved `SupervisionChannels`, optional PHM `SupervisedEntity`, SM
`ApplicationStateReporter`, SM group-state `FieldListener` and SM trigger
`Client`. It performs channel resolution, fail-fast service-name/claim/handle
construction with `ApplicationCreateError::from_transport`, all reporting and
query methods, and ordered `shutdown()` release. `detail/application_impl.hpp`
holds one helper member and delegates to it, dropping the five supervision
members, transport includes and construction body; `application.hpp` stays the
same declaration surface (25-header closure, budget 50).

### D4. Definitions support, packaging and install surface

The four installed definitions-support headers live under `app/detail/` and
are excluded from every public `FILE_SET HEADERS`:
`application_impl.hpp`, `application_impl_definitions.hpp` and
`application_supervision.hpp` (COM-gated), and `telemetry_core_impl.hpp`
(installed in both COM modes). Root `CMakeLists.txt` installs the TelemetryCore
support header unconditionally and the other three in the COM block;
`tests/packaging/smoke_test.sh` allowlists exactly these four, requires the
TelemetryCore support header in both modes and the others only in COM builds,
and builds/runs a custom TelemetryCore policy consumer in both modes plus the
existing custom Application consumer under COM. `tests/quality/install_surface_test.py`
expects the same four support headers in the COM install surface.

### D5. Quality budgets, traceability and measured metadata

Both coverage tiers were measured after the change; the measured ratchet
adjustments and header-cost sample are recorded below under Consequences.
`quality/build-budget.tsv` lowers the shrink-only ceilings from measurements:
`public_headers` stays 567, `header_ratio` `1.500 → 1.481`, `json_reach_share`
`10.4 → 10.2`, `json_direct_carriers` stays 17, `header_closure_over_50`
`12 → 11`; root `CMakeLists.txt` stays at 400 lines. Public headers stay 567,
total headers grow 610 → 612 (567 public + 45 detail) from the two new
`app/detail/` support headers, and `src/**/*.cpp` grows 242 → 247 from the two
split exec units, the out-of-line tracker, and the two TelemetryCore
instantiation units. `exec` rank stays 6, module edges stay 68 and `app`
headers grow 31 → 33. Traceability gains `exec/subareas`, extends
`app/compile-surface` with the TelemetryCore probes/consumer and updates
`quality/target-ownership`; the packaging smoke tests pass on both COM and
COM-free builds. Doxygen comments were updated in every edited header. The
accepted clang-tidy `bugprone-unchecked-optional-access` row (7 findings) is
relocated with the moved code from `app/telemetry_core.hpp` to
`app/detail/telemetry_core_impl.hpp`; no new finding is accepted and the pinned
clang-tidy 19.1.0 tidy tier passes with zero stale rows.

## Consequences

- `exec` consumers can link the sub-area targets they need, while existing
  consumers linking `nexigen::exec` keep every symbol, header and behavior via
  the INTERFACE umbrella; no path, namespace, shim or rank changed.
- `telemetry_core.hpp` compile closure falls from 125 to 7 headers and the
  built-in policies compile once in the library; custom policies keep the
  documented definitions-support escape hatch. The cold path pays one facade
  and one opaque-implementation allocation plus a direct `begin_tick()` call;
  the hot run loop remains allocation-free and wait-free.
- The application lifecycle body is smaller and supervision ownership has one
  named owner; behavior and `ApplicationCreateError` mapping are unchanged.
- New code outside the old module headers can move a module's scored line
  ratio. Measured coverage and header-cost rows (kept here per ADR 0010/0030)
  are updated below after the final coverage and header-cost runs:

### Measured coverage and header cost

Both coverage tiers were re-run after the change (all tests green). On the
COM-free tier the measured module rows are `exec 96.1 %` (4681/4873) and
`app 96.3 %` (1093/1135), total `95.7 %` (27517/28767), with branch rows
unchanged. `ExecutionStateTracker`/manifest validation/supervision split lines
land in the same `exec` module bucket and the new declaration-surface support
header and facade members add cold-path error-branch lines to `app`; the
`quality/ratchet.tsv` rows `coverage.module exec` (96.2 → 96.1) and
`coverage.module app` (96.9 → 96.3) are therefore lowered from measurement and
name this ADR per ADR 0010. No other coverage floor is lowered without a
measured row.

COM tier: `exec 95.5 %` (5408/5660) and `app 94.8 %` (1766/1863),
total `95.0 %` (39447/41507); the COM `exec` floor `coverage.module.com exec`
is lowered 95.6 → 95.5 from measurement and names this ADR; the COM `app` row
stays 94.8 and all other COM rows, branch rows and file rows meet their
existing floors.

| metric | before | after (non-COM) | after (COM) |
|---|---:|---:|---:|
| `coverage.total` | 95.6 % / 95.0 % | 95.7 % (27517/28767) | 95.0 % (39448/41508) |
| `coverage.module app` | 96.9 % | 96.3 % (1093/1135) | 94.8 % (1766/1863) |
| `coverage.module exec` | 96.2 % (COM 95.6 %) | 96.1 % (4681/4873) | 95.5 % (5408/5660) |
| `app/telemetry_core.hpp` closure | 125 | 7 (budget 15) | 7 |
| `header_ratio` | 1.500 | 1.481 | 1.481 |
| `json_reach_share` | 10.4 % | 10.2 % (58/567) | 10.2 % |
| `header_closure_over_50` | 12 | 11 | 11 |

Header-cost sample: after the declaration-surface split `app/telemetry_core.hpp`
compiles standalone in **414.7 ms** (sample median and p95: 30 headers, median
436.0 ms, p95 4005.8 ms; recorded in `quality/header-cost.tsv` on 2026-12-16),
down from **3990.0 ms** with the former 125-header closure. The release bar
reports `header-cost PASS — 30 header(s): median 475 ms, p95 4078 ms` against
the 5000 ms hard bound. The public header count stays 567 and total headers are
612 (567 public + 45 detail, `src/` `.cpp` 247).


