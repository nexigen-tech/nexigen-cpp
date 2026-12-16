# Proposal

## Why

`decompose-exec` is the last open item in the `TODO.md` section that follows
[ADR 0015](../../../docs/adr/0015-module-layering.md). The module directories were regrouped under
`exec/{suite,instance,process,resource,control,state}/` and `com/` by ADR 0019, and the
`application.hpp` facade became a declaration surface in ADR 0018, but the two root problems
named by the follow-up are still measurable in the tree (2026-12-16):

- **`exec` is still one STATIC target.** `nexigen_exec` owns **63 headers** (48 public, 15
  detail), compiles **36 `.cpp` files** (~8.9k source lines), and links every consumer — a test
  that only needs manifest parsing or the state tracker links and links the whole supervision
  archive. The header include graph of `exec` is acyclic (we measured 63 headers and no header
  cycle), so the single target can be split into ordered sub-area libraries without moving a
  single public path, rank or symbol. The COM-gated `nexigen_state_client` and
  `nexigen_exec_control` already prove the secondary-target pattern.
- **`telemetry_core.hpp` is still a runtime body in a public header.** It is **1 047 lines**,
  its transitive project-include closure is **125 headers** (the largest app public closure),
  standalone inclusion costs ~3.99 s on this host, and it defines `TelemetryCore<Policy>`,
  `SignalWatcher`, `TelemetryCorePolicy`, the process-global signal owner and the factory in
  one header. `split-application` (ADR 0018) fixed `application.hpp` with the declaration
  surface + compiled definitions + explicit built-in policy instantiations + definitions-support
  header pattern, and `app/compile-surface` already documents the pattern; `TelemetryCore`
  never got the same treatment.
- **The application runtime body still mixes lifecycle and supervision.** `application.hpp` is
  now a 584-line declaration surface (closure 25, budget 50), but
  `detail/application_impl.hpp` is a 552-line class that owns the event loop, telemetry,
  instruments and all optional PHM/EM/SM supervision handles, and includes all `com`, `phm`
  and `sm` supervision headers. The supervision half can live in a named detail helper with a
  clear ownership boundary.
- **The two largest exec TUs still mix phases and sub-areas.** `suite_manifest.cpp` is 1 329
  lines (manifest parsing/serialization and validation helpers in one unit) and
  `execution_manager.cpp` is 1 050 lines (layout/start/stop orchestration and the fork/exec
  launch phase in one unit). `refactor-exec-code-structure` explicitly deferred these splits.

As a result the follow-up is still open with `telemetry_core.hpp` over the ~1 000-line rule-7.2
threshold and the module decomposition stopping at directories instead of link units.

## What Changes

### 1. `exec` sub-area targets inside the same module

- Keep `exec` a single **rank-6** module with the same namespace (`nexigen::exec`), include
  paths, 63 headers (48 public, 15 detail) and external module edges (68 direct module edges
  overall). Add three secondary STATIC sub-area targets in `src/exec/CMakeLists.txt`:
  - **`nexigen_exec_manifest`** — manifest/layout: suite manifest/schema/metadata/paths/state
    vocabulary, `AppSpec`, layout/file-IO/settings, machine manifest and manifest accessor,
    platform/start controls, resource metadata/budgets/admission, `StateDependentStartupConfig`,
    and the vocabulary JSON unit;
  - **`nexigen_exec_state_control`** — state-control vocabulary and tracker:
    `ExecutionStateTracker`, `UnrecoverableState`, and the compiled tracker unit;
  - **`nexigen_exec_supervision`** — supervision: process launch/child setup/sys helpers,
    `ExecutionManager` and its logging/metrics/time monitor, `ControlHost` boundary, function
    group registry, suite control/supervisor/reporting/helpers/launch plan, instance lifecycle
    and state time-base gate.
  The primary `nexigen_exec` target becomes an **INTERFACE umbrella** that links the three
  sub-area targets; existing consumers that link `nexigen::exec` keep every symbol and header.
  `nexigen_state_client` and `nexigen_exec_control` remain the COM-gated secondary targets and
  keep their ownership of `state_client.hpp` and `recovery_handler.hpp`.
- The sub-area link graph is acyclic and mechanically checked by the existing
  `cmake/check_link_graph.py` owner-target resolution:
  `manifest -> (external)`, `state_control -> manifest`, `supervision -> manifest +
  state_control`, `nexigen_exec (umbrella) -> all three`, COM targets -> `nexigen_exec` and
  `nexigen_com`. No sub-area links upward; no module edge or rank changes.
- Move `ExecutionStateTracker`'s cold-path method definitions out of line into
  `src/exec/state/execution_state_tracker.cpp` owned by `nexigen_exec_state_control`; the
  public header keeps the same class, signatures and Doxygen contract.
- Split the two largest exec TUs along their existing phase seams:
  `suite_manifest.cpp` into serialization/parsing and validation units under the manifest
  target, and `execution_manager.cpp` into orchestration and launch (`fork`/`setsid`/`execvp`
  handshake) units under the supervision target. No symbol, JSON, CLI or process behavior
  changes; complexity stays ≤ 15.

### 2. Split `app/telemetry_core.hpp` along the `application.hpp` pattern

- Make `include/nexigen/app/telemetry_core.hpp` a **declaration surface**:
  `TelemetryCorePolicy`, the `TelemetryCore<Policy, TracerCapacity, TracerThreads>` class
  declaration over an opaque `std::unique_ptr<detail::TelemetryCoreImpl<...>>`, the inline
  stop-flag methods (`request_stop`, `stop_requested`, `stop_reason`) and `run(Tick)` loop, the
  `make_telemetry_core` declaration and `extern template` declarations for the built-in
  policies. The header includes no runtime implementation headers; add a
  `cmake/header-closure-budget.tsv` row (`app/telemetry_core.hpp` ≤ 15).
- Move the runtime state and method bodies into
  `include/nexigen/app/detail/telemetry_core_impl.hpp` (installed definitions support, COM-free,
  not public API): `detail::SignalWatcher` + process-global `signal_owner`,
  `detail::TelemetryCoreImpl`, `TelemetryCore` out-of-line members and `make_telemetry_core`.
  A custom policy includes this header in the one TU that instantiates it.
- Compile the library instantiations in `src/app/telemetry_core.cpp` (COM-free policies) and the
  COM-gated `src/app/telemetry_core_iceoryx2.cpp`; update `src/app/CMakeLists.txt`, the root
  install list, packaging allowlist and all custom-policy tests/examples to include the
  definitions support header. `application_impl_definitions.hpp` includes it so custom
  `Application<Policy>` instantiations continue to work.
- No behavior change: initialization order, rollback, shutdown order, signal ownership,
  `Conflict` semantics and handle lifetime remain exactly as specified by `app/application`.
  The only runtime cost is one cold-path allocation in `make_telemetry_core` (the opaque impl
  and the small facade object) and one out-of-line `begin_tick` call per run-loop iteration; the
  run loop stays allocation-free and lock-free and the latency gates must verify the cost.

### 3. Finish the `application.hpp` split at its runtime body

- Keep `include/nexigen/app/application.hpp` as the unchanged declaration surface (API, 25
  project-header closure, ≤ 50 budget; no new public header).
- Extract the optional supervision ownership out of `detail/application_impl.hpp` into a new
  detail helper `include/nexigen/app/detail/application_supervision.hpp`
  (`detail::ApplicationSupervision`): channel resolution, PHM `SupervisedEntity`, SM
  `ApplicationStateReporter`, SM group-state listener, SM trigger client and their
  creation/reporting/shutdown. `ApplicationImpl` holds/delegates to it and no longer includes
  the supervision transport headers directly. The helper is installed with the COM definitions
  support chain; behavior, diagnostics and `app/supervision` scenarios are unchanged.

### 4. Mechanical, docs and test updates

- Add `cmake/link-targets.tsv` rows and export/install entries for the three exec sub-area
  targets; refresh `tests/quality/fixtures/configure-baseline-{com,nocom}.tsv`; update
  packaging smoke tests and the four app detail definitions-support allowlist entries.
- Add a same-module sub-area scenario to `tests/quality/link_graph_gate_test.py`, compile
  surface probes for the TelemetryCore declaration surface, TelemetryCore built-in link probes
  and a packaging consumer for a custom TelemetryCore policy. Extend the app test include of
  `SignalWatcher` to the detail support header.
- Update architecture facts/tables/diagrams (`app` headers 31 -> 33, `nexigen_exec` type
  `INTERFACE`, exec sub-area prose; module edges stay 68), ADR 0046, architecture rules,
  traceability, TODO and CHANGELOG; measure coverage/build-budget/header-cost and update
  shrink-only ceilings by measurement.

**Performance, latency, time and memory-allocation impact:** no exec runtime behavior, hot path
allocation or latency change; `ExecutionStateTracker` and the split exec TUs are cold path.
`TelemetryCore` keeps the same run-loop contract (no allocation, no locks, wait-free stop
atomic) and the existing allocation-trap test; the opaque implementation adds one cold-path
heap allocation at construction, and the per-tick `begin_tick` helper is a direct
non-virtual call measured by the latency suite. Payload layouts, JSON, `to_string`,
formatters, identities and wire compatibility are unchanged.

## Capabilities

### New Capabilities

- `exec/subareas`: `exec` stays one rank-6 module while its headers and sources are owned by
  ordered sub-area targets (`nexigen_exec_manifest`, `nexigen_exec_state_control`,
  `nexigen_exec_supervision`) under the `nexigen_exec` INTERFACE umbrella; the sub-area link
  graph is acyclic and ownership is checked by the link-graph gate; `ExecutionStateTracker` is
  compiled out of line; exec behavior and public surface are unchanged.

### Modified Capabilities

- `app/compile-surface`: `TelemetryCore` follows the budgeted declaration-surface + compiled
  built-in instantiation + definitions-support pattern; the application runtime body separates
  supervision into `detail/application_supervision.hpp`; the definitions-support list grows to
  four `app/detail/` headers with updated packaging and closure budgets.
- `quality/target-ownership`: a module may expose ordered sub-area targets inside its rank
  with an INTERFACE primary umbrella and an acyclic same-module target link graph; every header
  remains owned by exactly one target and sub-area targets are exported and installed.

No existing `exec/*` behavior requirement changes: existing `exec/*` capabilities keep their
requirements and scenarios unchanged.

## Impact

Files: `include/nexigen/exec/**` (ownership only plus out-of-line tracker header edits),
`src/exec/CMakeLists.txt`, `src/exec/**` (new tracker/validation/launch units),
`include/nexigen/app/telemetry_core.hpp`, new
`include/nexigen/app/detail/telemetry_core_impl.hpp` and
`include/nexigen/app/detail/application_supervision.hpp`, `include/nexigen/app/detail/application_impl.hpp`,
`src/app/{CMakeLists.txt,telemetry_core.cpp,telemetry_core_iceoryx2.cpp}`,
`src/app/application.cpp` support includes, tests/examples with custom `TelemetryCore` policies,
`tests/CMakeLists.txt`, `tests/quality/link_graph_gate_test.py`,
`tests/packaging/{smoke_test.sh,consumer/*}`, `cmake/{link-targets.tsv,header-closure-budget.tsv,module-namespace-exceptions.tsv}`,
`tests/quality/fixtures/configure-baseline-{com,nocom}.tsv`,
`quality/{traceability.tsv,ratchet.tsv,build-budget.tsv,header-cost.tsv}`,
`docs/{architecture.md,project-brief.md,project-overview.md,project-overview-rus.md}`,
`docs/agents/{architecture-rules.md,quality-gates.md}`, `docs/adr/0046-decompose-exec.md`,
`TODO.md`, `CHANGELOG.md`, and OpenSpec delta specs.

No new module, rank, public header, wire format or external dependency is added. Public header
count stays 567; total headers grow 610 -> 612 (two detail definitions-support headers, detail
43 -> 45); `src/` `.cpp` count grows by five (the tracker unit, the two split exec units, the non-COM
telemetry core instantiation and the COM-gated Iceoryx2 telemetry instantiation: 242 -> 247)
and the header-ratio/closure/budget rows are re-measured and lowered where the measurement
allows.
