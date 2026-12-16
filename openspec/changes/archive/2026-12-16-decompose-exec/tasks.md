# Tasks

Build and test with `-j 64`. This change decomposes `exec` into ordered sub-area targets
inside the same module, moves the state tracker and two large exec units apart, splits
`app/telemetry_core.hpp` into a declaration surface plus compiled built-in instantiations and
definitions support, and splits the supervision half of the application runtime body. Update
Doxygen comments in every edited header and the mermaid/diagram text in `docs/architecture.md`.

## 1. Split `exec` into sub-area targets

- [x] 1.1 In `src/exec/CMakeLists.txt` introduce `nexigen_exec_manifest`,
  `nexigen_exec_state_control` and `nexigen_exec_supervision` STATIC targets and make
  `nexigen_exec` an INTERFACE umbrella linking them; reassign the 63 headers and the compiled
  units exactly as listed in design D1 (manifest/layout, state tracker +
  `unrecoverable_state`, supervision, with COM targets keeping `state_client.hpp` +
  `state_client_helpers.hpp` and `recovery_handler.hpp`). Keep the include directories,
  `_GNU_SOURCE` definition and `nexigen_precompile` on the three STATIC targets (not the
  umbrella). Verify `cmake --build build-verify -j 64` (COM-free) and
  `cmake --build build-release-com -j 64` (COM) configure and build.
- [x] 1.2 Set explicit `target_link_libraries` by design D1 (manifest -> core/runtime/chrono/
  contracts/app; state_control -> manifest/core/contracts; supervision -> manifest/
  state_control/core/runtime/chrono/app/contracts/logging/metrics + Threads; umbrella ->
  all three; keep `nexigen_state_client`/`nexigen_exec_control` link edges). Add the three
  new targets as `secondary` rows in `cmake/link-targets.tsv`, export them with
  `EXPORT_NAME exec_manifest`, `exec_supervision`, `exec_state_control` and add them to
  `NEXIGEN_EXPORT_TARGETS` in `CMakeLists.txt`. Verify `python3 cmake/check_layering.py`,
  `python3 cmake/check_link_graph.py` (zero baseline rows) and
  `python3 cmake/check_architecture_docs.py --root .` after updating docs metadata.
- [x] 1.3 Regenerate `tests/quality/fixtures/configure-baseline-{com,nocom}.tsv` for the new
  target graph and verify both `nexigen_configure_equivalence` entries pass; update
  `tests/quality/link_graph_gate_test.py` with same-module sub-area scenarios (downward pass,
  upward `include without link` failure, umbrella propagation). Verify the new self-test cases
  and the full `nexigen_link_graph_gate_selftest` pass.
- [x] 1.4 Update `docs/architecture.md` module table row for `exec` (primary `nexigen_exec`,
  type `INTERFACE`, 63 headers) and the `exec` section layout/target prose; update the
  `exec` rows in `docs/project-brief.md`, `docs/project-overview.md` and
  `docs/project-overview-rus.md` (type `INTERFACE` where the table declares a type); keep the
  68-edge mermaid map unchanged. Run `python3 cmake/check_architecture_docs.py --root .` and
  verify parity.

## 2. Out-of-line tracker and split the two large exec units

- [x] 2.1 Move `ExecutionStateTracker` member bodies, private helpers, `to_string()` and the
  free `to_string` from `include/nexigen/exec/state/execution_state_tracker.hpp` into a new
  `src/exec/state/execution_state_tracker.cpp` owned by `nexigen_exec_state_control`; keep the
  same public class, signatures, Doxygen contract and state transitions, and compile the unit
  into the target. Verify the header compiles standalone without COM and all process-types/
  state-client/app-suite tests pass through `nexigen_exec`.
- [x] 2.2 Split `src/exec/suite/suite_manifest.cpp` along its existing phases into
  `suite_manifest.cpp` (type/serialization/parsing entry points) and a validation unit owned
  by `nexigen_exec_manifest`; split `src/exec/control/execution_manager.cpp` into
  `execution_manager.cpp` (layout/start/stop/status orchestration) and an execution-manager
  launch unit (child setup, `fork`/`setsid`/`execvp` handshake) owned by
  `nexigen_exec_supervision`. Keep symbols, JSON fields, diagnostics, exit status and CLI
  behavior identical; verify `python3 cmake/check_complexity.py --threshold 15` is green and
  every new file is smaller than its pre-split file.
- [x] 2.3 Verify the exec/state/suite tests, `nexigen-em`/`nexigen-exec` CLI tests and the
  packaging smoke test for installed exec headers/archives in both COM modes. Confirm the
  exec public header count stays 48 public + 15 detail and no forwarding shim is introduced.

## 3. Split `app/telemetry_core.hpp`

- [x] 3.1 Rewrite `include/nexigen/app/telemetry_core.hpp` as the declaration surface from
  design D3: keep `TelemetryCorePolicy`, the `TelemetryCore` template declaration over the
  opaque `detail::TelemetryCoreImpl` pointer, inline `request_stop`/`stop_requested`/
  `stop_reason` with the `alignas(64)` stop-reason atomic, inline `run(Tick)` delegating the
  time-base check to a declared `begin_tick()`, declarations of `initialize`/accessors/
  `shutdown`/destructor, the `make_telemetry_core` declaration and `extern template`
  declarations for the four built-in policies. Forward-declare the named foreign types
  without including their headers; add the justified `nexigen::chrono`, `nexigen::logging`,
  `nexigen::metrics`, `nexigen::tracing` rows for `app/telemetry_core.hpp` to
  `cmake/module-namespace-exceptions.tsv`; add the `app/telemetry_core.hpp` row (≤ 15
  headers) to `cmake/header-closure-budget.tsv`. Update Doxygen file/class comments.
- [x] 3.2 Create `include/nexigen/app/detail/telemetry_core_impl.hpp` containing
  `detail::signal_owner`, `detail::SignalWatcher`, `detail::TelemetryCoreImpl`, the
  out-of-line `TelemetryCore` member definitions (preserving the initialization,
  diagnostics, rollback, shutdown and signal-ownership order), the concept `static_assert`s
  and the `make_telemetry_core` definition. Ensure two allocations (facade + impl) are checked
  for `std::nothrow` failures and return `SystemError` without leaking. Make
  `detail/application_impl_definitions.hpp` include it so custom `Application<Policy>`
  instantiations still compile.
- [x] 3.3 Add `src/app/telemetry_core.cpp` (COM-free explicit instantiations of
  `TelemetryCore<Policy>` and `make_telemetry_core<Policy>` for `ConsolePolicy`, `FilePolicy`,
  `NullPolicy`) and COM-gated `src/app/telemetry_core_iceoryx2.cpp` (canonical
  `Iceoryx2Policy<'I','C','E','X', SharedNodeProvider>`). Update `src/app/CMakeLists.txt`:
  exclude the Iceoryx2 unit from the non-COM glob and add it in the COM gate; add
  `detail/telemetry_core_impl.hpp` as a COM-free internal source and
  `detail/application_supervision.hpp` in the COM block. Install
  `detail/telemetry_core_impl.hpp` unconditionally in root `CMakeLists.txt` and the
  application supervision helper in the COM support block.
- [x] 3.4 Update every custom `TelemetryCore` policy TU to include
  `nexigen/app/detail/telemetry_core_impl.hpp` (`tests/app/app_test_support.hpp`,
  `tests/app/time_base_e2e_test.cpp`, `examples/app/*`, `examples/suite/ex_suite_app.cpp`,
  `examples/integration/*` custom-policy TUs); update `tests/app/telemetry_core_test.cpp` to
  include the support header for its `SignalWatcher` probes. Verify built-in-policy TUs
  (`examples/app/wait_loop_common.hpp`) need no definitions include. Add a declaration-only
  TelemetryCore compile-surface probe, built-in TelemetryCore link probes for all four
  policies (COM-gated Iceoryx2 probe), and a custom-policy packaging consumer using the
  installed definitions support.
- [x] 3.5 Update `tests/packaging/smoke_test.sh` to allowlist the four `app/detail/` support
  headers (`application_impl.hpp`, `application_impl_definitions.hpp`,
  `application_supervision.hpp` in COM builds, `telemetry_core_impl.hpp` in both modes), check
  the presence rules, and build the new packaging consumer. Run the packaging smoke test on a
  COM build and a COM-free build and verify every public header still compiles standalone.

## 4. Split the application runtime supervision body

- [x] 4.1 Create `include/nexigen/app/detail/application_supervision.hpp` with
  `detail::ApplicationSupervision` owning the resolved `SupervisionChannels`, optional PHM
  `SupervisedEntity`, SM `ApplicationStateReporter`, SM group-state `FieldListener` and SM
  trigger `Client`, plus construction (including service-name/claim resolution and fail-fast
  transport error mapping), reporting/query methods and `shutdown()` release in the existing
  order. Include the supervision transport headers here instead of in
  `detail/application_impl.hpp`; add the header to the COM PRIVATE target sources.
- [x] 4.2 Replace the five supervision members, `create_supervision` and the forwarding
  method bodies in `detail/application_impl.hpp` with one `ApplicationSupervision` member and
  delegation; keep `application.hpp` unchanged (API, docs, 25-header closure, ≤ 50 budget) and
  keep `application_impl_definitions.hpp` behavior identical. Verify `nexigen_app_tests`,
  the `app/supervision` scenarios, the compile-surface fixture, custom-policy examples and the
  packaging consumer still pass with unchanged expectations.

## 5. Tests, measured quality metadata and traceability

- [x] 5.1 Update `quality/traceability.tsv`: add the `exec/subareas` capability row bound to
  the exec/state/link-graph tests and update `app/compile-surface` and
  `quality/target-ownership` rows for the new tests/probes. Verify
  `python3 cmake/check_traceability.py` passes.
- [x] 5.2 Run both coverage tiers (`scripts/validate.sh --tier coverage` and
  `scripts/validate.sh --tier coverage-com --j 64`); update `quality/ratchet.tsv` only from
  measurement per ADR 0010/0046 (do not lower a floor without an ADR naming
  `coverage.module`). Run `python3 cmake/check_build_budget.py` and lower the shrink-only
  `public_headers` (stays 567), `header_ratio`, `header_closure_over_50`,
  `json_reach_share` and `json_direct_carriers` ceilings to the measured values in
  `quality/build-budget.tsv`; re-run the header-cost sample/release bar and record measured
  `app/telemetry_core.hpp` closure/time in the ADR.
- [x] 5.3 Run `scripts/validate.sh --tier tidy` with the pinned analyzer and confirm the new
  targets/files add no stale or new tidy baseline rows; regenerate the configure baselines if
  the configure changed; run all static gates
  (`scripts/run-quality-gates.sh`: layering, link graph, architecture docs, module namespace,
  detail privacy, public surface, com dependencies, json free, header closure, build budget,
  traceability, vocabulary) and verify zero baseline rows/shim entries.

## 6. Architecture model, specs, ADR and close out

- [x] 6.1 Sync the two modified delta specs (`app/compile-surface`, `quality/target-ownership`)
  and the new `exec/subareas` capability into `openspec/specs/` at archive time; update
  `docs/architecture.md` (`exec`/`app` sections, module table headers `app` 31 -> 33 and
  `exec` type `INTERFACE`, total headers 612/567/45, source cpp 247, mermaid unchanged 68
  edges), `docs/project-overview*.md`, `docs/project-brief.md`,
  `docs/agents/architecture-rules.md` (rule 1.9 metadata, rule 3.6 four definitions-support
  headers, rule 7.2 split-header rationale, refinement log) and `docs/agents/quality-gates.md`
  (sub-area targets, closure-budget row, packaging allowlist). Run
  `python3 cmake/check_architecture_docs.py --root . --write`, then verify a second `--write`
  reports zero updates and check mode passes.
- [x] 6.2 Write `docs/adr/0046-decompose-exec.md` covering the exec sub-area targets and
  acyclic order, `ExecutionStateTracker` out-of-line move, two large TU splits, TelemetryCore
  declaration/definitions/instantiation split with measured closure/time, application
  supervision helper split, the four definitions-support headers, the extra allocation/call
  cost, and the updated build/coverage/closure budgets. Update `TODO.md` marking
  `decompose-exec` done with notes (remaining items `P3-30`, latency/hygiene, dashboard) and
  add the `CHANGELOG.md` entry.
- [x] 6.3 Update Doxygen comments in every edited header, verify no public header count change
  (`567`), no new shim and no old path; run `graphify update .`,
  `openspec validate decompose-exec --strict`, and inspect `git status`/`git diff --name-only`
  to confirm only the planned files changed.

## 7. Verification

- [x] 7.1 Run the full static gate ladder `scripts/run-quality-gates.sh`; verify all exit 0,
  `nexigen_exec` INTERFACE with three exported/installed sub-area targets, zero baseline rows,
  `exec` rank 6/63 headers, 68 module edges, `app` 33 headers, total 612/567/45, `source_cpp`
  247, `app/telemetry_core.hpp` closure within its ≤ 15 budget, and the four support headers
  installed as documented.
- [x] 7.2 Compile and pass 100% of unit, integration and CLI tests under Debug, Release
  (`-O3 -march=native -flto` with latency gates), ThreadSanitizer
  (`-DNEXIGEN_ENABLE_TSAN=ON`) and AddressSanitizer (`-DNEXIGEN_ENABLE_ASAN=ON`) with `-j 64`
  (e.g. `scripts/validate.sh --tier ci --j 64` plus the Release/TSan/ASan trees); verify all
  exec/suite/state/EM/app/supervision/compile-surface/latency tests pass, including both COM
  and COM-free configurations.
- [x] 7.3 Run `tests/packaging/smoke_test.sh` on both COM and COM-free builds; run both
  coverage tiers, tidy and release-bar/header-cost measurements; verify the `TelemetryCore`
  run-loop allocation trap and latency gates pass with the recorded extra cold-path allocation
  and `begin_tick` call.
- [x] 7.4 Confirm `TODO.md` has only the next real items open, `openspec validate
  decompose-exec --strict` passes, and archive the change with `openspec-archive`; verify the
  archived specs stay synced and `quality/traceability.tsv` remains valid.

## Workflow follow-up

- Archive the change after review; verify the archived modified/new specs are synced into
  `openspec/specs/` and `quality/traceability.tsv` remains valid.
- Record any measured coverage-ratchet or budget-ceiling adjustment in ADR 0046; do not lower
  floors pre-emptively.
