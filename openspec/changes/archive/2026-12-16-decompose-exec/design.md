# Design

## Context

See `proposal.md` — Why. Facts measured at the start of this change (2026-12-16):

- 19 modules, 68 direct module include edges, 0 cycles, 0 rank violations, 0 baseline rows;
  `exec` is R6, 63 headers (48 public, 15 detail), 36 `.cpp` files (~8.9k source lines);
  `app` is R5, 31 headers (29 public, 2 detail); total 610 headers (567 public, 43 detail),
  `src/` `.cpp` = 242. `contracts` is R1 and core-only from `fba300d` (ADR 0045).
- The `exec` header include graph is acyclic: 63 headers, 63 SCCs (all singletons). The
  cross-subdirectory edges form a DAG whose vocabulary/config files (`process_state`/
  `process_type`/`terminated_by`/`destination` vocabulary, `platform_controls`, `start_options`,
  `execution_dependency`, `state_dependent_startup_config`, suite metadata/state/status/paths,
  `AppSpec`, `SuiteManifest`, instance layout/file-I/O/settings, resource metadata/budgets)
  feed both the supervision and state-control units. `nexigen_exec` is one STATIC target and
  globs all non-COM `.cpp` files; `nexigen_exec_control` and `nexigen_state_client` are the
  only secondary targets.
- `app/application.hpp` is 584 lines, 25 project-header closure (budget 50),
  `detail/application_impl.hpp` 552 lines (closure 193), `application_impl_definitions.hpp`
  206 lines, and two `app/detail/` definitions-support headers are installed in COM builds.
  `app/telemetry_core.hpp` is 1 047 lines, closure 125, standalone include ~3.99 s;
  `app/policies/iceoryx2_policy.hpp` is 140 closure (~4.4 s). `TelemetryCore` has `SignalWatcher`,
  `signal_owner`, `TelemetryCorePolicy`, `TelemetryCore` and `make_telemetry_core` in one header;
  `Application<Policy>` has explicit instantiations in `src/app/application_<policy>.cpp`
  and a definitions support header, while `TelemetryCore` has neither.
- `tests/app/telemetry_core_test.cpp` accesses `app::detail::SignalWatcher` directly;
  `tests/app/app_test_support.hpp`, `tests/app/time_base_e2e_test.cpp` and 10 example TUs call
  `make_telemetry_core<CustomPolicy, ...>`; built-in policies are `ConsolePolicy`, `FilePolicy`,
  `NullPolicy` and the canonical `Iceoryx2Policy<'I','C','E','X', SharedNodeProvider>`.
- `docs/architecture.md` module table currently lists `exec` as `STATIC`, 63 headers; `app`
  as `STATIC`, 31 headers. `quality/build-budget.tsv` has `public_headers 567`,
  `header_ratio 1.500`, `header_closure_over_50 12`, `json_reach_share 10.4%`,
  `json_direct_carriers 17`. `quality/ratchet.tsv` has module floors `exec 96.2`
  (COM `95.6`) and `app 96.9` (COM `94.8`).
- No concurrent/atomic component is added: the existing `alignas(64)` stop-reason atomic in
  `TelemetryCore` stays and the signal watcher/global owner move unchanged. No layout,
  alignment, shard sizing or `std::memory_order` change is introduced; the run loop keeps the
  same acquire/release/acq_rel stop protocol and remains allocation-free and lock-free.

## Goals / Non-Goals

**Goals:**

- Partition `exec` into three acyclic sub-area libraries (`manifest/layout`, `state_control`,
  `supervision`) under an INTERFACE umbrella `nexigen_exec`, with every header owned by
  exactly one target, all targets exported/installed, no rank/module/include-path/symbol change,
  and a mechanically checked same-module target link graph.
- Move `ExecutionStateTracker` definitions out of line, and split `suite_manifest.cpp` and
  `execution_manager.cpp` along their existing phase seams without behavior/CCN changes.
- Make `telemetry_core.hpp` a budgeted declaration surface with compiled built-in
  instantiations, a definitions-support header for custom policies, and unchanged lifecycle,
  signal, rollback and handle-lifetime behavior.
- Split the supervision half of the application runtime body into
  `app/detail/application_supervision.hpp`, keeping the public `application.hpp` surface and
  budgets unchanged.
- Keep every static gate green with zero new baseline rows, pass both COM and COM-free builds,
  the packaging smoke test, both coverage tiers and the Debug/Release/TSan/ASan test matrices,
  and update all measured facts/budgets from fresh measurements.

**Non-Goals:**

- No new module, rank change, namespace change, public header addition/removal or include-path
  change for `exec`; no change to any `exec/*` or `app/*` runtime requirement/scenario.
- No new serialization/transport abstraction, no change to `to_string`/formatter/JSON, payload
  layout/identity or CLI output.
- No shim for any moved path (no path moves; no release tag; ADR 0021/0040/0043 policy).
- No extraction of a fourth exec area or of the GUI/`hub` monoliths (separate items in
  `TODO.md`); no change to `com`, `phm`, `sm`, `synchro` or the telemetry component types.
- No change to the `TelemetryCore` public names, template parameters, method signatures or
  policy concept semantics; no type-erasure of the policy.

## Decisions

### D1. `exec` stays one module, split into ordered sub-area targets

Keep `cmake/layering.tsv` untouched (`exec` rank 6); keep `include/nexigen/exec/**` paths and
the `nexigen::exec` namespace. Replace the single `nexigen_exec` STATIC with:

- **`nexigen_exec_manifest`** (STATIC, secondary, module `exec`) — lower sub-area, manifest and
  layout. Owns public headers: `control/{execution_dependency,platform_controls,
  root_function_group,start_options,start_report}.hpp`,
  `instance/{app_spec,deterministic_client,instance_file_io,instance_layout,instance_settings,
  machine_manifest,manifest_accessor,settings_digest}.hpp`,
  `process/{executable_digest,exit_metadata,process_lifecycle,process_state,process_type,
  sys_helpers,terminated_by}.hpp`, `resource/{admission_control,cgroup_budget,host_capacity,
  resource_metadata}.hpp`, `state/state_dependent_startup_config.hpp`,
  `suite/{impact_on_app_suite_operability,suite_app_metadata,suite_app_status,suite_exit,
  suite_manifest,suite_metadata,suite_paths,suite_state,suite_status}.hpp`; detail headers
  `process/detail/path_utils.hpp`, `resource/detail/{cpu_stat,cpu_validation,throttle_tracker}.hpp`,
  `suite/detail/{suite_helpers,suite_json,suite_launch_plan}.hpp`; compiled units
  `vocabulary_json.cpp`, `instance/{deterministic_client,machine_manifest,manifest_accessor}.cpp`,
  `process/process_lifecycle.cpp`, `resource/{admission_control,cgroup_budget,cpu_stat,
  host_capacity,throttle_tracker}.cpp`, `state/state_dependent_startup_config.cpp`,
  `control/{execution_dependency,platform_controls,root_function_group}.cpp`,
  `suite/{suite_helpers,suite_launch_plan,suite_manifest}.cpp` plus the new manifest-validation
  unit. Links PUBLIC `nexigen_core nexigen_runtime nexigen_chrono nexigen_contracts nexigen_app`.
- **`nexigen_exec_state_control`** (STATIC, secondary, module `exec`) — state control vocabulary
  and tracker. Owns public `state/{execution_state_tracker,unrecoverable_state}.hpp`; compiled
  unit `state/execution_state_tracker.cpp` (new, definitions moved out of line). Links PUBLIC
  `nexigen_exec_manifest nexigen_core nexigen_contracts`.
- **`nexigen_exec_supervision`** (STATIC, secondary, module `exec`) — supervision and suite
  control. Owns public `control/{control_host,execution_manager,execution_manager_logging,
  execution_manager_metric_sink,execution_manager_metrics,function_group_registry}.hpp`,
  `instance/instance_lifecycle.hpp`, `process/child_process.hpp`,
  `suite/{app_suite,suite_control}.hpp`; detail `control/detail/execution_time_monitor.hpp`,
  `instance/detail/instance_stop.hpp`, `process/detail/child_setup.hpp`,
  `state/detail/time_base_gate.hpp`, `suite/detail/{suite_reporting,suite_runtime_state,
  suite_supervisor}.hpp`; compiled units `control/{control_host,execution_manager,
  execution_manager_logging,execution_manager_metric_sink,execution_manager_metrics,
  execution_time_monitor,function_group_registry}.cpp`,
  `instance/{instance_lifecycle,instance_stop}.cpp`,
  `process/{child_process,child_setup}.cpp`, `state/time_base_gate.cpp`,
  `suite/{suite_control,suite_reporting,suite_supervisor}.cpp` plus the new
  execution-manager-launch unit. Links PUBLIC `nexigen_exec_manifest
  nexigen_exec_state_control nexigen_core nexigen_runtime nexigen_chrono nexigen_app
  nexigen_contracts nexigen_logging nexigen_metrics` and PRIVATE `Threads::Threads`.
- **`nexigen_exec`** (INTERFACE, primary umbrella, module `exec`) links `INTERFACE
  nexigen_exec_manifest nexigen_exec_supervision nexigen_exec_state_control`; keeps the
  include directory and public compile definitions. It owns no headers itself; all 63 exec
  headers remain owned exactly once (48 public, 15 detail). The existing COM-gated secondary
  targets keep their ownership: `nexigen_state_client` owns `state/state_client.hpp` (plus
  internal `state/detail/state_client_helpers.hpp` and `state/state_client.cpp`), and
  `nexigen_exec_control` owns `control/recovery_handler.hpp` (plus its three COM units).

Target dependency order is acyclic: `manifest` (external only) <- `state_control` <-
`supervision`; the umbrella links all three; `nexigen_state_client` links `nexigen_exec` +
`nexigen_com`; `nexigen_exec_control` links `nexigen_state_client` + `nexigen_com` + metrics
COM. Because `check_link_graph.py` resolves header includes against the owning target, an
include from a lower sub-area target to a higher target's header fails unless that target is
linked (which would create a cycle and fail the build), so no baseline row is added.

Add `nexigen_exec_manifest`, `nexigen_exec_supervision`, `nexigen_exec_state_control` (roles
`secondary`) to `cmake/link-targets.tsv`; export them with `EXPORT_NAME exec_manifest`,
`exec_supervision`, `exec_state_control` and add them plus `nexigen_exec` to
`NEXIGEN_EXPORT_TARGETS`. Attach `nexigen_precompile` to the three STATIC targets, not the
INTERFACE umbrella. Regenerate both configure-baseline fixtures; `nexigen_install_surface_test`
and `tests/packaging/smoke_test.sh` must see every public exec header and archive. Update
`docs/architecture.md` module table (`nexigen_exec` type `INTERFACE`), the `exec` section and
the extra-target prose, and the matching rows of `docs/project-brief.md`,
`docs/project-overview.md`, `docs/project-overview-rus.md`; module edges stay 68 and no rank
changes.

### D2. Cold-path tracker definitions and the two large exec units

Move `ExecutionStateTracker` member bodies (and its private helpers/`to_string`, plus the free
`to_string`) from the header into `src/exec/state/execution_state_tracker.cpp`; declarations,
Doxygen, class layout and API stay identical. This gives `nexigen_exec_state_control` a real
compiled unit and keeps the header declarative; the class is single-threaded cold path, so the
extra call boundary has no hot-path latency impact. Tests that include the header and link
`nexigen_exec` or `nexigen_state_client` keep working through the umbrella/secondary links.

Split `src/exec/suite/suite_manifest.cpp` (1 329 lines) into the existing phase boundaries:
`suite_manifest.cpp` keeps type/serialization entry points and section `read_*` parsers, while
`suite_manifest_validation.cpp` holds validation helpers; both stay owned by
`nexigen_exec_manifest`. Split `src/exec/control/execution_manager.cpp` (1 050 lines) into
`execution_manager.cpp` (layout/start/stop/status orchestration and state helpers) and
`execution_manager_launch.cpp` (child setup, `fork`/`setsid`/`execvp` handshake and launch
helpers); both stay owned by `nexigen_exec_supervision`. No public symbol, JSON field,
diagnostic text, exit status or CLI behavior changes; keep every function CCN ≤ 15.

### D3. `TelemetryCore`: declaration surface, compiled built-ins, definitions support

`include/nexigen/app/telemetry_core.hpp` becomes a declaration surface in the ADR 0018
pattern:

- Keeps the `TelemetryCorePolicy` concept, the `TelemetryCore<Policy, TracerCapacity,
  TracerThreads>` class declaration over `std::unique_ptr<detail::TelemetryCoreImpl<Policy,
  TracerCapacity, TracerThreads>>`, the inline wait-free stop-state methods (`request_stop`,
  `stop_requested`, `stop_reason`) with the existing `alignas(64)` `std::atomic<StopReason>`
  `stop_reason_` member, and the inline `run(Tick)` template loop. The loop delegates the
  time-base check to a declared `begin_tick()` non-template member defined in the compiled
  definitions, so per-tick execution adds one direct non-virtual call, no allocation and no
  lock. Accessors `initialize`, `shutdown`, `logger`, `metrics`, `tracer`, `chrono`, `meter`,
  `tracer_for`, the destructor and `make_telemetry_core` are declared; `make_telemetry_core`
  gets `extern template` declarations for the four built-in policies.
- Forward-declares the foreign types named by the declaration surface
  (`chrono::TimeBaseClient`; `logging::Settings`; `metrics::MetricProvider`/`Meter`/`Settings`;
  `tracing::TracerProvider`/`Tracer`/`Settings`) without including their headers; the module
  namespace exceptions table gains justified rows for `app/telemetry_core.hpp` in
  `nexigen::chrono`, `nexigen::logging`, `nexigen::metrics`, `nexigen::tracing` (same reason as
  the existing `app/application.hpp` rows: forward declarations of types named by the facade).
  `cmake/header-closure-budget.tsv` gets `app/telemetry_core.hpp` ≤ 15 (measured after the
  split; the pre-split value is 125). The public header includes only `core/result.hpp`,
  `app/stop_reason.hpp`, standard `<atomic>/<concepts>/<cstddef>/<memory>/<type_traits>/
  <utility>` and the installable app policy/identity declarations needed by the concept.
- `include/nexigen/app/detail/telemetry_core_impl.hpp` (installed definitions support,
  COM-free, not public FILE_SET) receives `detail::signal_owner` and `detail::SignalWatcher`
  (the tests include this header for the watcher probes), `detail::TelemetryCoreImpl` holding
  the optional time base/logger/diagnostics/sinks/providers/signal watcher/bootstrap, the
  initialization/build/rollback/shutdown helpers with the existing reverse-declaration order,
  the out-of-line `TelemetryCore` members (including the `static_assert`s for the logger/sink
  concepts), and the `make_telemetry_core` definition. It includes the telemetry headers
  (`chrono`, `logging`, `metrics`, `tracing`, `runtime`) that the old header pulled into every
  consumer.
- `src/app/telemetry_core.cpp` (COM-free) and COM-gated
  `src/app/telemetry_core_iceoryx2.cpp` include the definitions support and explicitly
  instantiate `TelemetryCore<Policy>` and `make_telemetry_core<Policy>` for `ConsolePolicy`,
  `FilePolicy`, `NullPolicy` and the canonical `Iceoryx2Policy<'I','C','E','X',
  SharedNodeProvider>`; the non-COM file is in the glob, the COM file is excluded from the
  non-COM list and added in the `NEXIGEN_ENABLE_COM` block. `make_telemetry_core` now allocates
  the thin `TelemetryCore` facade and its `TelemetryCoreImpl` on the cold path; a failure of
  either allocation returns `SystemError` and leaks nothing. `application_impl_definitions.hpp`
  includes `detail/telemetry_core_impl.hpp` so custom `Application<Policy>` drivers keep
  working; custom `TelemetryCore` test/example TUs include the same support header.
- Root `CMakeLists.txt` installs `app/detail/telemetry_core_impl.hpp` unconditionally (it is
  COM-free), while the existing COM block additionally installs
  `app/detail/application_supervision.hpp`. `tests/packaging/smoke_test.sh` allowlists the four
  `app/detail/` definitions-support headers (two application, one supervision helper, one
  telemetry core support) and checks the telemetry support header in both COM modes; the app
  test `telemetry_core_test.cpp` includes the support header for `SignalWatcher` probes; custom
  policy tests/examples include it (`app_test_support.hpp`, `time_base_e2e_test.cpp`,
  `examples/app/*`, `examples/suite/ex_suite_app.cpp`, `examples/integration/*`). Add a
  packaging consumer that instantiates a custom `TelemetryCore` policy with the installed
  support header and add built-in TelemetryCore link probes beside the existing Application
  probes.

### D4. Split the application runtime body's supervision half

Keep `include/nexigen/app/application.hpp` unchanged as the public declaration surface (no
new public header; API and 25-header closure stay; budget 50). Create
`include/nexigen/app/detail/application_supervision.hpp` with a
`detail::ApplicationSupervision` helper that owns the resolved `SupervisionChannels`, the
optional PHM `SupervisedEntity`, the SM `ApplicationStateReporter`, the SM group-state
`FieldListener` and trigger `Client`, and implements construction (fail-fast name/service
creation and rollback), `report_checkpoint`, `report_health`, `report_ready`, `group_state`,
`trigger` and `shutdown` (releasing the handles in the existing order). The helper includes
`com/field/field.hpp`, `com/pubsub/client.hpp`, `sm/application_state_reporter.hpp`,
`phm/supervised_entity.hpp`, contracts payloads and supervision-channel types;
`detail/application_impl.hpp` includes it, holds one helper member, delegates its public
supervision methods and drops the corresponding five members/includes and `create_supervision`
body. Behavior, `ApplicationCreateError` transport mapping, diagnostics and rollback order are
unchanged; the helper is a private detail header installed with the COM definitions-support
chain (not public API, not part of the public header count).

### D5. Gates, tests, specs, docs and measured metadata

- Every static gate must stay green with zero baseline rows: `check_layering`,
  `check_link_graph` (new same-module target ownership scenarios), `check_module_namespace`
  (new justified exceptions), `check_detail_privacy`, `check_public_surface` (567 public
  headers unchanged), `check_com_dependencies`, `check_json_free`, `check_header_closure` (new
  TelemetryCore row), `check_build_budget`, `check_architecture_docs`, `check_traceability`,
  `check_vocabulary`. `tests/quality/link_graph_gate_test.py` gains scenarios for same-module
  downward/upward target links and the umbrella; configure baselines are regenerated; packaging
  smoke covers both COM modes.
- Tests add a declaration-only TelemetryCore compile-surface probe, built-in policy link
  probes for `make_telemetry_core<Console/File/Null/Iceoryx2>`, a custom-policy packaging
  consumer, and a test that exec sub-area headers include only allowed same-module
  targets; existing `nexigen_exec_*`, `nexigen_state_client*`, `nexigen_suite_*`,
  `nexigen_app_*`, examples and CLI/e2e suites must pass unchanged. Doxygen comments in all
  touched headers are updated.
- Measure after the change: coverage tiers (both; moving lines between targets keeps the
  module buckets, new cpp lines change totals — lower/update ratchet rows only by measurement
  with ADR 0046 naming `coverage.module` if needed), build budget (`public_headers` stays 567,
  `header_ratio` drops with three new `.cpp` units, `header_closure_over_50` drops when
  `telemetry_core.hpp` leaves the wide tail, `json_reach_share`/`json_direct_carriers`
  measured), header-cost sample/release bar, tidy/config baselines. Update docs module tables
  (`app` 33 headers incl. two new detail headers; `exec` type `INTERFACE`/63 headers; total
  headers 612 = 567 public + 45 detail; `source_cpp` 247), `--write` facts blocks, ADR 0046,
  architecture rules (rule 1.9 metadata, rule 3.6 four support headers, rule 7.2 reason for
  split headers, refinement log), quality-gates table, `TODO.md` tick `decompose-exec`,
  `CHANGELOG.md`, and `quality/traceability.tsv` rows for `exec/subareas`,
  `app/compile-surface`, `quality/target-ownership`.

## Risks / Trade-offs

- **Target split can create a same-module cycle or an ownership gap** → the header DAG is
  measured acyclic; ownership is partitioned by the explicit table in D1, all 63 headers are
  owned once, and `check_link_graph.py` fails any header whose owner lacks a propagating link
  to the included target; configure/`check_configure_baseline` catches target link drift.
- **`nexigen_exec` type change from STATIC to INTERFACE touches packaging/docs** → all three
  sub-targets are exported and installed; `nexigen::exec` remains the public alias and
  transitively provides every archive/symbol; docs table/facts gate enforces the `INTERFACE`
  metadata; packaging smoke checks archives and installed headers in both COM modes.
- **`TelemetryCore` declaration/definitions split can break custom-policy TUs** → the support
  header is installed unconditionally and included in every custom-policy TU (tests, examples,
  packaging consumer, and transitively `application_impl_definitions.hpp`); `extern template`
  keeps built-in consumers linking the compiled instantiations; negative compile probe remains
  the concept check.
- **Opaque TelemetryCore changes cold-path allocation and per-tick call** → one extra cold-path
  allocation in `make_telemetry_core` and one direct `begin_tick` call per loop iteration; the
  run loop and stop path remain allocation-free/lock-free/wait-free; existing allocation-trap
  and latency gates verify; no heap allocation in `run`/`request_stop`/`stop_requested`.
- **Moving `ExecutionStateTracker` definitions out of line changes symbols** → inline weak
  definitions become archive symbols in `nexigen_exec_state_control`; all consumers link
  `nexigen::exec` (umbrella) or `nexigen_state_client` (COM); tests, packaging and symbol
  checks confirm no public header/API change and identical behavior.
- **Header/JSON/closure budgets shrink** → measure after the split and lower shrink-only
  ceilings in the same change per ADR 0030; do not lower ratchet floors without measurement and
  ADR 0046 naming the gate.

## Migration Plan

1. Create `nexigen_exec_manifest`, `nexigen_exec_state_control`, `nexigen_exec_supervision`
   and the INTERFACE `nexigen_exec`; reassign the 63 headers and source lists from the D1
   table; update link-targets/export/install/configure baselines; verify both configure modes
   and the link-graph/ownership gates.
2. Move `ExecutionStateTracker` definitions to `src/exec/state/execution_state_tracker.cpp`;
   split `suite_manifest.cpp` and `execution_manager.cpp`; run complexity/unit tests.
3. Split `telemetry_core.hpp` into declaration + `detail/telemetry_core_impl.hpp`; add the two
   compiled instantiation units, CMake ownership/install, exceptions/budget rows; update custom
   policy TUs and app/packaging tests.
4. Extract `detail/application_supervision.hpp` from `application_impl.hpp`; update detail
   ownership/install/allowlist; verify `app/supervision` tests unchanged.
5. Update tests/probes, traceability, docs/tables/facts, ADR 0046, rules, TODO, CHANGELOG;
   measure coverage/build-budget/header-cost/tidy.
6. Run static gates, packaging smoke both COM modes, both coverage tiers, tidy, full
   Debug/Release/TSan/ASan matrices (`-j 64`), `graphify update .`,
   `openspec validate decompose-exec --strict`, then archive. Rollback is a single revert; no
   runtime/data migration.
