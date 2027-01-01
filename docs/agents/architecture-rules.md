# Architecture rules

Rules for placing code, adding dependencies and creating modules, so that a new
decision does not recreate the cycle the include graph had before ADR 0015
(`app`, `exec`, `metrics`, `phm`, `sm`, `tracing`). Read this page before
adding a header to a module, adding an `#include` that crosses a module boundary,
or creating a module.

Authority: `docs/adr/0015-module-layering.md` (decision),
`cmake/layering.tsv` (ranks), `cmake/check_layering.py` and
`cmake/check_architecture_docs.py` (gates),
`openspec/specs/quality/module-layering/spec.md` and
`openspec/specs/contracts/shared-contracts/spec.md` (contracts);
`docs/adr/0048-com-rtti-mode.md` and `cmake/check_rtti_policy.py`
(RTTI/exception build-mode policy).

Status markers: **[now]** = enforced mechanically by the repository today (a gate
or a build that fails), **[review]** = a convention that holds by practice and
code review, with no mechanical check. A rule that becomes mechanical changes its
marker and gets a line in the Refinement log.

---

## 1. Dependency direction

| # | Rule | Status |
|---|---|---|
| 1.1 | A module includes only strictly **lower-ranked** modules and itself. Same-rank includes are forbidden. | [now] |
| 1.2 | The rank table is data (`cmake/layering.tsv`). Changing a rank or adding a module row is a reviewed edit with a line in an ADR. | [now] |
| 1.3 | The include graph is the truth and the CMake link graph must agree with it: every module a file includes is reachable through a declared link with the required visibility, and no link points up or sideways in rank. An include in a header is resolved against the header's **owning target**; a sibling target of the same module does not satisfy it. Same-module sub-area targets may form an ordered chain under an INTERFACE primary umbrella, and that same-module target graph must be acyclic (`check_link_graph.py` reports include-without-link and target-cycle violations; no baseline row may be added). | [now] |
| 1.4 | Guarded includes (`#if NEXIGEN_ENABLE_COM`) count as dependencies. A back-edge does not disappear in the default build. | [now] |
| 1.5 | The documented ranks in `docs/architecture.md`, `docs/project-brief.md`, `docs/project-overview-rus.md` and `docs/project-overview.md` must say the same thing as the rank table, and the diagram must place each module under the subgraph whose label names its rank. | [now] (`cmake/check_architecture_docs.py`) |
| 1.6 | Every header under `include/nexigen/` is listed by exactly one target in a `FILE_SET HEADERS`, or is an internal source of that target when it lives under `detail/`. An unowned, doubly-owned or wrong-module header fails `cmake/check_link_graph.py`. | [now] |
| 1.7 | A header never includes a `.cpp`, `.cc` or `.c` file. Template definitions a consumer must see are delivered as a **definitions-support header** — installed, but not in the public `FILE_SET HEADERS` and not public API — never as a source inside a header. Policy declaration headers and the metrics meter/provider declarations are declaration surfaces too: concrete logger/sink/settings bodies and the JSON parser live in the installed `policies_impl.hpp`/`com_policy_impl.hpp` support headers, and the concrete instrument headers plus `Meter::create_*` template bodies live in installed `metrics/detail/meter_impl.hpp` (ADR 0047, ADR 0050). The synchro generator/consumer/runner facades are declaration surfaces over opaque `detail::Sync*Impl` state with their template bodies in the COM-only installed `synchro/detail/sync_{generator,consumer,runner}_impl.hpp` support headers (ADR 0053). | [now] (`cmake/check_header_prints.py`, ADR 0022, ADR 0047, ADR 0050, ADR 0053) |
| 1.8 | **The namespace matches the module.** Every top-level namespace block in a header under `include/nexigen/<module>/` is `nexigen::<module>` or a sub-namespace of it. `std` (formatter specialisations) is allowed by construction, and `nexigen::core` only when the block holds nothing but `EnumTraits` specialisations; any other namespace is a row with a reason in `cmake/module-namespace-exceptions.tsv`, and that file is shrink-only. | [now] (`cmake/check_module_namespace.py`, ADR 0026) |
| 1.9 | **Documented facts, metadata, ADR index and specification hygiene match the tree.** The covered documents and `README.md` carry one generated facts region (`--write` refreshes it); module tables state the real primary target, CMake library type and per-module header count (including an INTERFACE primary umbrella such as `nexigen_exec`; its exported sub-area targets stay in the module row prose and `cmake/link-targets.tsv`); the `docs/architecture.md` mermaid edges equal the direct module include graph; `docs/adr/README.md` lists every `docs/adr/NNNN-*.md` exactly once with resolving links and is excluded from the `adrs` fact count; and every spec requirement body is at most 500 characters with an authored, non-placeholder `## Purpose`. | [now] (`cmake/check_architecture_docs.py`, ADR 0042, ADR 0081) |

Current ranks (the authority is `cmake/layering.tsv`):

```
0 core
1 runtime, wire, contracts
2 chrono, com
3 diagnostics, hw, logging, metrics, tracing
4 recorder, phm, sm, canopen
5 app, synchro
6 exec
```

If you need an edge the table forbids, the answer is **not** an exception. Pick
one of:

1. the type you need belongs in a lower module (move it, section 2);
2. a shared vocabulary is missing (extract it, section 2.2);
3. the dependency is inverted: the lower module takes an interface or callback and
   the higher module supplies it.

## 2. Where does a type go

| # | Rule | Status |
|---|---|---|
| 2.1 | A type lives in the **lowest module that every user can depend on**. Never in the module that happens to implement it first. Plain wire-format values shared by a protocol module and its transport adapters belong in `wire` (rank 1); drivers, channel configuration and behavior stay in `hw`. | [review] |
| 2.2 | A payload or enum sent between two or more modules lives in `contracts` (rank 1; depends only on `core`, including `core::concepts::Message`, and never includes or links `com`). COM-dependent behavior lives in its COM-gated module, for example `ApplicationStateReporter` in `sm`. The implementing module keeps behavior (clients, managers, trackers), not vocabulary. Plain wire-format vocabulary (values that travel on a bus or are derived from it, for example `CanMessage` and channel status) is the `wire` boundary, not `contracts`; `wire` depends only on `core` and stays telemetry-free. | [review] |
| 2.3 | Vocabulary (enums, payload structs, error codes) and behavior are separate headers. Behavior includes vocabulary, never the reverse. | [review] |
| 2.4 | One top-level type per header, named after the type. | [review] (`openspec/config.yaml`) |
| 2.5 | Daemon logic (a session, a run loop, signal handling) lives in `tools/<daemon>/`, not in a library module. `tools/` main files stay thin. | [now] for library entry points (`cmake/check_layering_review_rules.py`); [review] for daemon main thinness |
| 2.6 | A type in `detail/` is promoted to the public set only when it appears in a public signature, a `constexpr` value or a default argument. A hot-path/template body that cannot move out of line stays public and is listed in `cmake/public-surface.tsv` with a reason and a deadline. | [now] (`cmake/check_public_surface.py`, ADR 0023) |
| 2.7 | Thread, worker, shard-pool, ring-buffer and affinity primitives live in `runtime` (rank 1), never in `core`. `core` stays vocabulary, settings and integrity. Every runtime type is declared in `nexigen::runtime` (sub-namespaces `affinity`, `thread_management_detail`, `settings_io`); only the `EnumTraits` tables stay in `nexigen::core`. A runtime header is JSON-free; its JSON and `std::formatter` surfaces live in `_json`/`_format` companion headers. | [now] (`cmake/check_layering.py`, `cmake/check_json_free.py`, `cmake/check_module_namespace.py`, ADR 0024, ADR 0026) |
| 2.8 | A module must not know that a *specific* sibling daemon exists. | [now] (`cmake/check_layering_review_rules.py`, ADR 0076) |
| 2.9 | **Installed COM headers are transport-free vocabulary.** Every row in `cmake/com-groups.tsv` is `vocabulary` (the `transport` group is retired): no installed header under `include/nexigen/` may contain a direct/transitive `<iox2/...>` include, `namespace iox2`, or non-comment `iox2` token, and no `com` header may reach `iox2/iceoryx2.hpp` or `nlohmann/json.hpp`. JSON is declared with `<nlohmann/json_fwd.hpp>` and defined in compiled units; transport mechanics live only in private compiled backend units under `src/com/backend/` behind the opaque-handle SPI in `com/transport_backend.hpp`, selected by `NEXIGEN_COM_BACKEND` (`iceoryx2` default/`stub` smoke). | [now] (`cmake/check_com_dependencies.py`, `cmake/check_header_closure.py`, `cmake/check_rtti_policy.py`, ADR 0025, ADR 0136) |
| 2.10 | A **domain composition layer** belongs to the module that owns the domain, not to a tool. The decoded-frame model, the SDO/PDO/NMT/EMCY decoders, the node registry, the router rebuild and the EDS cache are `nexigen::canopen::decode` (secondary target `nexigen_canopen_decode`); a consumer links that target instead of copying the sources, and a tool keeps only its presentation and its own history. A new composition layer is a secondary target in its module, never a new rank and never a tool-local library. | [review] (`cmake/check_layering.py`, `cmake/check_link_graph.py`, ADR 0028) |
| 2.11 | A settings aggregate (for example `app::Settings`) may expose a subsystem through an accessor over opaque storage when the subsystem's complete settings tree would otherwise enter every consumer; the storage keeps the aggregate copyable and is published on the cold path through a `set_<subsystem>` writer. Adding a value member to an aggregate is a deliberate storage decision, not a default: check the header's closure budget first. | [review] (ADR 0036) |
| 2.12 | **Wire vocabulary stays plain and lowest-rank.** A header belongs in `wire` (rank 1, namespace `nexigen::wire`, target `nexigen_wire`) when it describes a value that travels on a wire or is derived from it (including the POD schema-layout vocabulary in `wire/schema/`, namespace `nexigen::wire::schema`) and its include closure is only `core` plus `wire` headers. It never includes `com`, `chrono`, `app`, `recorder`, `hw`, `logging` or `metrics`; behavior, drivers, channel config/tracker, rings/filters and transport glue stay in `hw`; CLI options live in the tool-support layer (`tools/can-support`). `wire` is telemetry-free and owns no runtime boundary. | [now] for rank-1 include closure (`cmake/check_layering.py`); [review] for membership classification (ADR 0040, ADR 0043) |

`contracts` today owns the state and recovery vocabulary: `AppState`, `StateResult`,
`StateAck`, `StateCommand`, `RootStateQuery`, `RootFunctionGroup`,
`Recovery{Reason,Action,Outcome,Request,Response,Ack,Notification}`,
`GroupStatePayload`, `TriggerRequest/Response`, `TransitionResult`, and the pure
`application_state_service` name helper. It depends only on `core` (rank 1) and
never includes or links `com`. Behavior (`StateClient`, `SupervisedEntity`,
`RecoveryAckTracker`, `StateManager`, `suite_state`) stays with its module, while
COM-dependent readiness reporting (`ApplicationStateReporter`) lives in the
COM-gated `sm` module (`include/nexigen/sm/application_state_reporter.hpp`,
namespace `nexigen::sm`).

Decision test before putting a type in module M: list who will use it in six
months. If the list contains a module of equal or lower rank than M, the type is
in the wrong place.

## 3. `detail/` and shared utilities

| # | Rule | Status |
|---|---|---|
| 3.1 | `<module>/detail/` is private to `<module>`. Another module does not include it, except for the documented installed definitions-support headers named by rule 3.6. | [now] |
| 3.2 | A daemon in `tools/` may include `detail/` of the one module it wraps, nothing else. | [now] |
| 3.3 | If a second module needs something from `detail/`, it is not detail. Promote it to a public header (named, documented, tested) and leave `detail/` for what is actually private. | [review] |
| 3.4 | Shared utilities go in a **named** namespace (`core::settings_io`, `core::sink_io`), never in a second bare `detail::` that can collide in a test translation unit. | [now] (`cmake/check_layering_review_rules.py`, ADR 0076; lesson of `fixed_writer`, `affinity`) |
| 3.5 | `core/detail` is baselined and may not grow. New shared utilities start public. | [now] |
| 3.6 | `detail/` is private to the module **and to the package**: a public header under `include/nexigen/<module>/` does not include its own module's `detail/`. Existing pairs live in `cmake/detail-api-baseline.tsv` and are enforced by `cmake/check_detail_privacy.py`; the rows only shrink (a committed `# ceiling` rejects a new row) because `detail/` is not installed. The installed definitions-support exceptions and the only allowed cross-module `detail/` includes are exactly the rows of `cmake/definitions-support.tsv` (ADR 0051; currently twelve rows: four `both`, eight `com_only`, including the synchro detail definitions support added by ADR 0053/0130 — `sync_faults.hpp` alongside the three `sync_*_impl.hpp` headers — and the COM-free tracer provider support added by ADR 0090); the registry is the single authority for header, COM mode, owner, ADR and reason, and all rows are excluded from every public `FILE_SET HEADERS`. CMake install (`cmake/DefinitionsSupport.cmake`), `cmake/check_layering.py`, `tests/quality/install_surface_test.py` and `tests/packaging/smoke_test.sh` read that registry, selecting `both` in both modes and `com_only` only with COM; a missing, malformed or duplicate row fails closed. Do not duplicate the header list in a gate, CMake or shell consumer. A promoted helper keeps its `detail` namespace; only its path moves into the public set. | [now] (`cmake/check_definitions_support.py`, ADR 0051) |
| 3.7 | The `tools/` layer may hold **generic shared infrastructure** for its own programs: `tools/viewer-common/` with `nexigen_viewer_common` (GUI-free viewer state) and `nexigen_viewer_common_ui` (theme and splash, built only under a GUI gate), and `tools/can-support/` with `nexigen_can_tool_support` (`CanClient`, `CanToolOptions`, `EdsBinding` in namespace `nexigen::tools::can`). The viewer layer must not depend on one viewer's window, capture thread, command line or domain model, and a viewer must include the shared header instead of carrying a copy — `cmake/check_viewer_duplication.py` fails a re-fork, and the exemptions in `cmake/viewer-duplication-exceptions.tsv` carry a reason (ADR 0027). The CAN support layer is build-tree/tool-only (not installed), added unconditionally before tests so COM-free parser tests build with tools disabled, and is linked by CAN tools/tests instead of `hw` (ADR 0044). `tools/json-contracts/` with `nexigen_json_contract_support` (namespace `nexigen::tools::contracts`) is build-tree-only test support for the generated JSON schema descriptors and bounded subset validator: no installed headers, no module rank, links only `nexigen_core` and `nlohmann_json::nlohmann_json`, and production modules never include or link it (ADR 0109, `docs/agents/json-schema-conformance.md`). Tool-local observability libraries under `tools/nexigen-observe/` (`nexigen_observe_model/host/live/log/http/ui_assets`) follow the same rule: build-tree-only, no installed `include/nexigen/` headers, no module rank row, only downward public module links (never `nexigen_probe_protocol`), read-only outside the validated own log directory and explicit snapshot output, and registered in `cmake/check_layering_review_rules.py` `DAEMON_MODULES` mapped to the non-module owner `observe` for sibling-daemon naming review. `tools/host-facts/` with `nexigen_host_facts` (namespace `nexigen::tools::host`) is the single read-only procfs/sysfs owner for host/hardware tools: build-tree-only, no installed headers or module rank, links only downward modules (`core`, `runtime`), exposes `kHostSources` and one bounded fact/cache/warning model, and is guarded by `cmake/check_host_facts.py` (ADR 0106). | [now] (`cmake/check_viewer_duplication.py`, `cmake/check_layering.py`, `cmake/check_link_graph.py`, `cmake/check_host_facts.py`) |

## 4. Optional dependencies and gating

| # | Rule | Status |
|---|---|---|
| 4.1 | An optional dependency (iceoryx2, GUI, FFmpeg, MCAP) enters through a **separate INTERFACE/adapter target** (`nexigen_logging_com`, `nexigen_tracing_com`), never through the base module. | [review] |
| 4.2 | The base module compiles and links with the gate OFF. Every new gate is covered by a build that has it OFF. | [now] |
| 4.3 | A module that exists only with a gate is gated as a whole (`phm`, `sm`, `synchro` with `NEXIGEN_ENABLE_COM`). Do not split one module into a gated half and an ungated half. | [now] |
| 4.4 | `recorder` does not link COM, media, MCAP or FFmpeg; `nexigen-export` is a separate target above it. | [now] |
| 4.5 | **RTTI/exception mode is build-mode-wide, never target- or source-local.** COM-free is `-fno-exceptions -fno-rtti`; COM-on is `-fno-exceptions -frtti` for every project TU through `nexigen_options` (ADR 0048). Production sources in `include/`, `src/`, `tools/`, `examples/` and `benchmarks/` contain no `typeid`, `dynamic_cast`, `<typeinfo>` or `std::type_info` except the single reviewed `wire_type_name<T>()` helper in `include/nexigen/com/transport_backend.hpp` carrying `// NX_ALLOW_RTTI COM wire identity` per-line markers; tests may opt in only for ABI pins. `cmake/check_rtti_policy.py` checks both production sources and compile-command modes; the public helper preserves `IOX2_TYPE_NAME`, `void -> "()"` and `"__cxx__abi__" + typeid(T).name()` wire identity without leaking iceoryx2 headers (ADR 0136). | [now] (`cmake/check_rtti_policy.py`, ADR 0048, ADR 0136) |
| 4.6 | **COM transport backend is private and compile-time selected.** `NEXIGEN_COM_BACKEND` accepts `iceoryx2` (default; `nexigen_com` privately links the nexigen-owned wrapper target `nexigen::_com_backend_iceoryx2` over `iceoryx2-cxx::static-lib-cxx`) or `stub` (non-production seam smoke without iceoryx2); unsupported values fail configure naming both. For the iceoryx2 backend the installed package is self-contained: `cmake/Iceoryx2Backend.cmake` uses CMake 3.28+ `FetchContent_Declare(... EXCLUDE_FROM_ALL)` to keep iceoryx2 install rules out of the parent prefix, installs only the private archives `libiceoryx2_cxx.a` and `libiceoryx2_ffi_c.a` under `<libdir>/nexigen/private/` plus the iceoryx2 license/notice files under `share/doc/nexigen/third-party/iceoryx2/`, and the generated `nexigenConfig.cmake` defines `nexigen::_com_backend_iceoryx2` from those archives before `nexigenTargets.cmake` with no `find_dependency(iceoryx2-cxx)`. No iceoryx2 headers, shared libraries, CMake configs or `iceoryx2-cmake-modules` are installed; the stub package emits an empty block with no private target, archive or iceoryx2 dependency. Components and installed COM headers never branch on the backend or include `src/com/backend/`. | [now] (`cmake/check_com_dependencies.py`, packaging probes, ADR 0136, ADR 0140) |

## 5. Hot path and cold path

| # | Rule | Status |
|---|---|---|
| 5.1 | Hot-path code is header-inline and allocation-free; cold code (formatting, JSON, I/O, settings) is compiled once under `src/<module>/` so consumer TUs stay lean. | [review] |
| 5.2 | A module that owns a hot path stays telemetry-free and returns structured results; the runtime/service layer owns logger and meter (see AGENTS.md, Observability). | [review] (rank gate `cmake/check_layering.py` isolates telemetry modules (rank 3) from lower ranks; runtime/service telemetry ownership remains a review judgment) |
| 5.3 | Do not add a dependency from a lower module to a higher one for logging or metrics. Take a sink or meter by reference at construction. | [now] for dependency direction (`cmake/check_layering.py`); [review] for taking a sink or meter by reference at construction |
| 5.4 | Hot-path and vocabulary headers include `error_code.hpp` / `enum_engine.hpp`, not the umbrella `result.hpp` or `enum_traits.hpp`. A header on `cmake/json-free-headers.txt` never reaches the `nlohmann/json.hpp` parser (a forward declaration is allowed). | [now] (`check_json_free.py`) |
| 5.5 | A public header that provides `to_json`/`from_json` for a non-template type declares the pair with `<nlohmann/json_fwd.hpp>`; it includes `enum_engine.hpp` for the names and never `enum_traits.hpp`. The definitions compile in the module's library — beside the header (`src/<module>/<type>_json.cpp`) or in a grouping unit such as `src/<module>/vocabulary_json.cpp` — so a consumer that only includes the header never parses JSON. A definition is **never** moved into a companion `*_json.hpp` header a consumer must include: that would satisfy the share without helping a consumer. `enum_traits.hpp` stays in the unit. A template pair that cannot be compiled stays inline and includes the parser explicitly. An inline `to_json` template or diagnostic JSON helper that cannot move wholesale out of line includes only `nlohmann/json_fwd.hpp` and delegates construction to a non-template compiled helper in the owning module's existing unit; factory-bound live handles keep `to_json` and deliberately omit `from_json` (ADR 0059). | [now] (`check_json_free.py`, `check_build_budget.py`, `cmake/audit_json_carriers.py`, ADR 0032, ADR 0059) |

## 6. Duplication and isolation

| # | Rule | Status |
|---|---|---|
| 6.1 | Two copies are a smell; **three copies are a task**. Extract into `core` under a named namespace (precedent: `FixedWriter`, `settings_io`, `sink_pack::Fanout`, `core::affinity`). | [review] |
| 6.2 | A comment that says "copied on purpose to keep modules isolated" must state which dependency it avoids. If the dependency is on a *shared lower module* that every module already links, the isolation argument is void. | [review] |
| 6.3 | Do not extract before the third copy if the contracts differ (the runner-flavor affinity stayed separate because its contract is different). | [review] |

## 7. Size and shape

| # | Rule | Status |
|---|---|---|
| 7.1 | Cyclomatic complexity ≤ 15 per function (target 12). | [now] (`check_complexity.py`) |
| 7.2 | A header over ~1 000 lines or a module directory over ~60 public headers needs a stated reason in its owning spec or an issue under `.scratch/` to split it. Split headers along declaration/definitions seams: a budgeted public facade declares the API over opaque `detail/` state, its runtime bodies and template definitions live in installed definitions-support headers under `detail/` (with compiled built-in instantiations in `src/<module>/`), and large translation units are split along their phase seams while keeping every function CCN ≤ 15. The budgeted public facades `app/application.hpp` (≤ 50), `app/telemetry_core.hpp` (≤ 15), the four policy declaration surfaces (≤ 30 each), `metrics/meter.hpp` (closure 11, target ≤ 20), `metrics/metric_provider.hpp` (20, target ≤ 30) and the definitions-support headers `app/detail/application_impl_state.hpp` (budget 60, measured 56; carries `ApplicationImpl<Policy>`, `ApplicationImplState<Policy>` and `ApplicationSupervision`), `app/detail/application_impl_definitions.hpp` (budget 112, measured 103), `app/detail/application_instruments_definitions.hpp` (budget 85, measured 81), `app/detail/telemetry_core_impl.hpp` (budget 80, measured 74) and `metrics/detail/meter_impl.hpp` (measured 34) plus the synchro declaration surfaces `synchro/sync_generator.hpp` (measured 38), `synchro/sync_consumer.hpp` (42) and `synchro/sync_runner.hpp` (44) and their installed COM-only support headers `synchro/detail/sync_generator_impl.hpp` (budget 89, measured 76), `sync_consumer_impl.hpp` (77) and `sync_runner_impl.hpp` (86) (ADR 0053) are checked mechanically by `cmake/check_header_closure.py` against `cmake/header-closure-budget.tsv`; `application_impl_state.hpp` is the declaration surface over opaque state, with optional instruments/events definitions and policy support split out (ADR 0047, ADR 0077); `metric_provider.hpp` declares the provider over opaque `MetricProviderImpl` and `meter.hpp` declares the factory over lightweight headers, with concrete instrument headers and `Meter::create_*` template bodies in installed `metrics/detail/meter_impl.hpp` (ADR 0050); the synchro generator/consumer/runner facades declare their public API over opaque `Sync*Impl` state with definitions in the installed COM-only synchro support headers (ADR 0053); the installed definitions-support set and its COM modes are declared once in `cmake/definitions-support.tsv` (ADR 0051); the `exec` large units `suite_manifest.cpp` and `execution_manager.cpp` are split into validation/launch units in `nexigen_exec_manifest`/`nexigen_exec_supervision`. Headers over 1 000 lines are enforced by `cmake/check_header_size.py` against the shrink-only `cmake/header-size-budget.tsv` with a row-count `# ceiling` and a required closure-budget row (ADR 0089); ADR 0090 split the last two oversized headers (`tracing/tracer_provider.hpp` with installed COM-free `tracing/detail/tracer_provider_impl.hpp`, and `metrics/exponential_histogram.hpp` helper block into `metrics/instrument_helpers.hpp`), leaving `# ceiling 0` with no rows. | [now] (`check_header_closure.py`, `check_header_size.py`, `check_definitions_support.py`) |
| 7.3 | Build-budget fan-in ≤ 150, with JSON reachability (`json_reach_share`, `json_direct_carriers`) and closure concentration (`header_closure_over_50`) budgeted as shrink-only shares; the JSON rows' targets are met and carry no date, and `header_closure_over_50` is met at 0/0 with no date after ADR 0132 (history ADR 0065/0075/0079; ADR 0030, ADR 0032). Ceiling, target or target-date relaxations require an ADR naming the metric (and, for a value increase, the new value) and are rejected against the committed baseline by `check_build_budget.py` (ADR 0049, ADR 0098). A header that many modules include is foundational and listed in `quality/foundational-headers.txt`. | [now] (`check_build_budget.py`) |
| 7.4 | A change that makes a module's public surface larger is justified in the proposal's Impact section, and the public header count stays net-zero-or-smaller: replace/merge an existing public header or remove one, or carry an ADR naming `public_headers` and the new value. The file-per-entity layout keeps one header per behavior-bearing class/entity and per config-api type, with the inventory-bounded ADR 0122 exception for small frozen value/vocabulary records grouped into their existing owning public header and per-module concepts grouped into one existing concepts header. | [now] for the 480-header ceiling (`cmake/check_build_budget.py`, ADR 0049, ADR 0086, ADR 0098, ADR 0122, ADR 0130, ADR 0131, ADR 0133); [review] for per-change justification in the proposal's Impact section |
| 7.5 | A public facade **declares**, it does not define: the runtime body and state live in `detail/`, compiled units under `src/<module>/` provide the definitions, and the header's include closure is budgeted. | [now] for `app/application.hpp` and `app/telemetry_core.hpp` (`check_header_closure.py`); [review] elsewhere |
| 7.6 | A facade, type or adapter header lives in the file set of the module target that owns it: `*_com` headers belong to the `*_com` target, not to the primary target it adapts. A module's build file is `src/<module>/CMakeLists.txt`; the root file does not define targets. | [now] |
| 7.7 | A test source file (`.cpp`/`.hpp` under `tests/` or `tools/*/tests/`) over **1 500 lines** needs a row in `cmake/test-size-budget.tsv` with a ceiling, deadline and reason. New over-threshold files fail `cmake/check_test_size.py`; listed rows are shrink-only and must be split along suite seams into files at or below 1 500 lines, preserving registered CTest names and `@scenario` bindings. A row becomes stale when the file falls to 1 500 lines or below, and expires at its deadline. After wave 3 (ADR 0124) the registry is retired to **`# ceiling 0` with no rows**; the gate mechanics remain active for any future over-threshold source. | [now] (`cmake/check_test_size.py`) |
| 7.8 | Shared payload vocabulary has one public path in `contracts`; module alias headers over `contracts` are forbidden. Implementation-only helpers live in `detail/`. A raise of the `public_headers` or `header_ratio` ceiling requires an ADR that names the metric and the new value. The installed surface is net-zero-or-smaller (ADR 0122): new headers replace/merge an existing header or carry an ADR naming `public_headers` and the new value; the bounded frozen value/vocabulary grouping exception keeps one header per behavior-bearing class/entity and per config-api type, and `cmake/public-surface.tsv` is header-only with zero data rows. | [now] (`check_build_budget.py`, `check_public_surface.py`, `check_layering.py`; ADR 0098, ADR 0122, ADR 0130, ADR 0131) |
| 7.9 | Public construction-configuration surfaces across modules are pinned by the unified `quality/config-api.tsv` (`# config_api 3`, columns `module`, `header`, `type`, `member`, `role`, `adr`) and checked by `cmake/check_config_api.py`; ADR 0120 retired the raw top-level config DTOs and compatibility overloads without shims, and ADR 0121 encapsulated all policy option values and best-effort loader snapshots as immutable classes in existing headers. Validated configs/policies are immutable values with private storage, read-only accessors, a nested `Builder` (fluent setters plus `build(std::string_view* failure_field = nullptr) -> core::Result<Validated*>`) backed by the single private validation unit, static validated `from_json`/`to_json`, and validated settings factories (`make_validated_*_config(const Settings&)`/validated loaders). Policy types (`LoggerPolicyConfig`, `FileLogPolicy`, `RotationConfig`, `ThrottleConfig`, `SpamProtectionConfig`, `MetricCapacityConfig`, `HardwareDomainConfig`) use role `validated-policy`; loader result snapshots (`logging::{Settings,Sinks,LoggerOptions}`, `metrics::{Settings,Settings::Options,Sinks}`, `tracing::{Settings,Settings::Options,Sinks}`, `chrono::{Settings,Settings::Options}`, `app::{Settings,SupervisionSettings,SupervisionSettings::Claim}`) use role `validated-loader`, expose read-only accessors/nested builders and are populated only through module-private staging/friend helpers or module-owned update APIs; they are never accepted by construction APIs without builder/validated conversion. The backend-neutral telemetry vocabulary (ADR 0139) uses `ComLogger`/`ValidatedComLoggerConfig`, `ComMetricSink`/`ValidatedComMetricSinkConfig`, `ComTraceSink`/`ValidatedComTraceSinkConfig`, `ComPolicy`/`BuiltInComPolicy`, and `Sinks::com()`/`with_com`/`set_com` with no old aliases or shim headers. The gate extracts qualified nested `Outer::Builder` public methods (including `Settings::Options::Builder`) and compares them exactly with `builder-setter`/`builder-build` rows, requires zero public data members/mutable storage/setters, verifies static factories and private storage, enforces data-driven `MODULE_RULES` for validated/policy/loader roles, and rejects old `policy-option`/`loader-dto` rows, reintroduced raw config types/overloads/`config_error`/raw supervision resolution/shims; the registry v3 has 72 types, 258 rows, 0 raw members, 15 validated configs, 7 policy types, 14 loader type records, 36 builders with 222 builder methods and 23 headers. | [now] (`cmake/check_config_api.py`, ADR 0112, ADR 0113, ADR 0114, ADR 0115, ADR 0116, ADR 0117, ADR 0118, ADR 0119, ADR 0120, ADR 0121) |

## 8. Compatibility when things move

| # | Rule | Status |
|---|---|---|
| 8.1 | A moved public header leaves **no shim** unless a tagged release exposed the old path. Then the shim carries the marker `// nexigen-shim: forwards to <new header>` plus `using` aliases, a row in `quality/shim-budget.tsv` and a deadline of one release; a shim without a released consumer is a defect, not a default. | [now] (`check_layering.py`) |
| 8.2 | Repository code (including tests and examples) uses the new path. Only the compatibility test for a released path may include a shim; when the last shim for a path is removed, that test is removed in the same change. | [now] |
| 8.3 | A move never changes size, alignment, offsets, `to_string`, formatter or JSON form of a payload. A golden test captures them before the move. | [review] |
| 8.4 | A breaking rename or removal is marked **BREAKING** in the proposal and has a deprecation window recorded in an ADR; a source-breaking encapsulation of public mutable configuration values/types (ADR 0121 policy/loader immutability) is recorded as **BREAKING** in its proposal/ADR and removes the mutable API without compatibility shims. | [review] |
| 8.5 | A payload's namespace is part of its transport identity: iceoryx2 derives a plain payload's service identity from the mangled C++ type name unless it defines `IOX2_TYPE_NAME` (ADR 0015). Moving or renaming a payload changes it, which is safe only for processes built from one tree. Define `IOX2_TYPE_NAME` before moving a payload that needs cross-release wire compatibility. | [review] |
| 8.6 | Moving code can change a module's scored line set. Lowering a `quality/ratchet.tsv` floor is allowed only with an ADR naming the gate (`check_ratchet.py`); measure after the move and do not lower floors pre-emptively. | [now] |
| 8.7 | Externally visible platform contracts (run-scoped service names, status snapshots, binary formats, IPC/offline protocol versions, settings JSON schemas and host metric catalogs) are registered in `quality/platform-contracts.tsv`. An existing row changes only with a version bump and a **new** ADR naming the contract and `platform-contracts`; removal fails; every registered source marker must match the registry. Host metric catalogs (`quality/host-metrics.tsv`) carry a `# catalog_version N` source marker that must match the `host-metric-catalog` platform-contract row's version and marker, and emitted probe/metrics-bridge descriptors must match the catalog. External JSON contracts are registered in `quality/json-schemas.tsv` with schema files `schemas/*.schema.json` and golden examples under `schemas/examples/`; breaking JSON schema changes require a higher schema version and a new accepted ADR naming the schema and `json-schema-contracts`, the `json-schema-catalog` platform-contract row must match `schemas_version` and its marker, and the gate validates examples and baseline compatibility. Registered descriptors under `tools/json-contracts/` are generated from the catalog and must be regenerated and fresh (`check_json_contract_generated.py`), a registered schema change requires shared Python/C++ parity fixtures and a real-emitter/parser conformance probe in addition to version/ADR, and production code must not depend on the generated test-support descriptors (`docs/agents/json-schema-conformance.md`). Every registered `config` schema additionally has private owner-local generated validators in the owning module/tool (`src/<owner>/generated/json_schema_validation.hpp` or `tools/<tool>/src/generated/...`) invoked by its owner parser translation unit before projection; generated production headers are never installed/public and never included across modules. Declared validation profiles in `quality/json-schema-profiles.tsv` (`partial`, context-specific `manifest`/`full`, `allow_empty`, `lowercase`) generate profile validators and normalizers; every production loader consumes the generated validator result (no discarded/cast return), best-effort loaders record bounded structured `failure.path`/`failure.keyword` diagnostics without duplicating same-path legacy diagnostics, and suite-manifest dependency-state normalization and recorder manifest empty-`session_root` handling use generated helpers instead of hand-coded parser special cases. Every schema property path is covered by `quality/json-schema-field-coverage.tsv` and probe registry `tests/contracts/fixtures/field-coverage-probes.tsv` (`emitter`, `parser` and for config schemas `parser-partial`), enforced by `check_json_schema_field_coverage.py` and `check_json_schema_enforcement.py`, with parity fixtures and generated profile/normalizer tests (`docs/agents/json-schema-production-validation.md`, `docs/agents/json-schema-enforcement.md`). The four logger-config JSON dialects (`file-logger-config`, `console-logger-config`, `iceoryx2-logger-config`, `log-daemon-config`) are registered under owner `logging` with ADR 0113, golden examples, partial profiles, generated private validators consumed by `from_json`/the daemon parser and full field coverage while `logging.json` (`logging-config`) is version 2 with `sinks.com` and retired-key rejection (ADR 0139), and its frozen `iceoryx2-logger-config` ID/file keeps a neutral historical title. The three standalone metrics config dialects (`metric-provider-config`, `metric-daemon-config`, `iceoryx2-metric-sink-config`) are registered under owner `metrics` with ADR 0115, golden examples, partial profiles, generated private validators consumed by their `from_json` functions and full emitter/parser/parser-partial field coverage while `metrics.json` (`metrics-config`) is version 2 with `sinks.com` and retired-key rejection (ADR 0139), and its frozen `iceoryx2-metric-sink-config` ID/file keeps a neutral historical title. The three standalone tracing config dialects (`tracer-provider-config`, `trace-daemon-config`, `iceoryx2-trace-sink-config`) are registered under owner `tracing` with ADR 0116, golden examples, partial profiles, generated private validators consumed by their `from_json` functions and full emitter/parser/parser-partial field coverage while `tracing.json` (`tracing-config`) is version 2 with `sinks.com` and retired-key rejection (ADR 0139), and its frozen `iceoryx2-trace-sink-config` ID/file keeps a neutral historical title. The two standalone chrono config dialects (`chrono-provider-config`, `time-base-daemon-config`) are registered under owner `chrono` with ADR 0117, golden examples, partial profiles, generated private validators consumed by their `from_json` functions and daemon loader, and full emitter/parser/parser-partial field coverage while `chrono.json` (`chrono-config`) stays unchanged (ADR 0117). The spool JSON dialect (`telemetry-spool-config`) is registered under owner `com` with ADR 0118, golden examples, a partial profile, a generated private validator consumed by `from_json` before projection and full emitter/parser/parser-partial field coverage while the spool binary format remains unchanged (ADR 0118). The validation engine is one hand-written private runtime declared in existing `include/nexigen/core/json_field.hpp` (`nexigen::core::json_schema`) and compiled once in `src/core/json_field.cpp`; the ten owner-generated headers are declaration-only (shared-runtime include/alias, schema markers and `validate_*`/`normalize_*` declarations) and are paired with private compiled `src/<owner>/generated/json_schema_validation.cpp` units carrying the `constexpr` descriptor tables and out-of-line definitions, guarded against inline engine tokens in either output (`engine_copies=0`, headers ≤800 lines, compiled units ≤8 000 lines, manifest `# production_descriptors 3` with `source`), and are never installed or cross-module included (ADR 0123, ADR 0126). `quality/json-schema-profiles.tsv` is the versioned `json-schema-profiles` platform contract (kind `json-schema-profiles`, source marker `schema_profiles N`), synchronized with its registry row; semantic profile changes require a higher version plus a new ADR-backed row, while version decreases, removals, marker drift and malformed headers fail closed (ADR 0123). Tooling itself is bound too: the JSON-contract generator is a thin CLI facade over bounded private model/compiler/render/guard modules (helper <=600, facade <=200, acyclic DAG) and compiled-data acceptance tests are split into support/surface/ownership modules bounded at 500 lines, while archived expected-fact closeout corrections use the append-only `quality/archive-fact-corrections.tsv` ledger (or legacy `amendment.md`) with the deterministic `record_archive_fact_corrections.py` helper; every ledger `successor` must resolve to an active change directory or an archived change name/suffix, and only the ADR 0134/0135 one-time baseline repairs may edit an archived `expected-facts.tsv` (ADR 0127, ADR 0134, ADR 0135). | [now] (`check_contract_compatibility.py`, `check_host_metrics_catalog.py`, `check_json_schema_compatibility.py`, `check_json_contract_generated.py`, `check_json_schema_field_coverage.py`, `check_json_schema_enforcement.py`; ADR 0104, ADR 0105, ADR 0107, ADR 0109, ADR 0110, ADR 0111, ADR 0113, ADR 0115, ADR 0116, ADR 0117, ADR 0118, ADR 0123, ADR 0127, ADR 0134) |

## 9. Adding a new module

Do all of this in the same change, in order (`scripts/run-quality-gates.sh` fails the
change at step 1 if the module is missing from the table):

1. A row in `cmake/layering.tsv` with a rank and a one-line reason. If no rank fits,
   the module is probably two modules.
2. `include/nexigen/<module>/`, `src/<module>/`, `tests/<module>/`, `examples/<module>/`.
3. A CMake target with an explicit `target_link_libraries` that matches the
   includes; gate it if it needs an optional dependency (section 4).
4. Capability specs under `openspec/specs/<module>/`, each requirement with
   WHEN/THEN scenarios.
5. The observability decision (AGENTS.md, Observability): runtime boundary, event
   and metric owners, `OBS-*` scenarios or an explicit "none".
6. A coverage floor in `quality/ratchet.tsv` from the first commit and a CTest entry.
7. `GLOSSARY.md` / `GLOSSARY_RUS.md` terms and the `docs/architecture.md` diagram.
8. An ADR if the module introduces a rank, an exception to a rule here, or a new
   cross-module contract.

## 10. Exceptions and baselines

Run the gate yourself: `python3 cmake/check_layering.py` (also in
`scripts/run-quality-gates.sh`, CI and CTest as `nexigen_layering_gate`). Output
is `file:line: from -> to (include)`.


- An exception to a **[now]** rule (or a justified deviation from a **[review]** rule) is a baseline row with a deadline and a
  reason, never a silent include. Rows only shrink.
- The ADR must name the rule it breaks and the removal condition. Prefer a
  dated baseline row over a rule edit.
- Do not "temporarily" add a sibling include to finish a feature. Extract the
  shared type first; the feature is smaller afterwards.

## 11. Pre-implementation checklist

Before opening a change that touches module boundaries, answer in the proposal:

- [ ] Which modules does the new code include, and are all of them lower-ranked?
- [ ] Which types cross a module boundary, and are they in `contracts` or `core`?
- [ ] Which `detail/` headers does it touch, and are they in its own module?
- [ ] Does a gate OFF build still compile?
- [ ] Which existing spec or ADR does it contradict (flag it, section "Flag ADR conflicts" in `docs/agents/domain.md`)?
- [ ] Which docs change (`architecture.md`, GLOSSARY, quality-gates, this page)?

## 12. Privileged tools

| # | Rule | Status |
|---|---|---|
| 12.1 | Privileged tools are the registered exceptions under `tools/`: one row in `cmake/privileged-tools.tsv` names the tool directory, an opt-in CMake option defaulting to `OFF`, the exact allowed capability set, `read_only=true` and an accepted ADR mentioning `privileged-tools` and the tool path. Production sources contain no banned control/actuation syscall or token, tool CMake installs only the executable `RUNTIME` artifact and no headers, and tests plus the security ADR are required. New privileged behavior requires a registry and ADR update; the boundary is checked by `cmake/check_privileged_tools.py` (ADR 0102). | [now] (`cmake/check_privileged_tools.py`, ADR 0102) |

## Refinement log

- 2027-01-01: `decompose-tool-monoliths-wave2` landed (ADR 0145). Split the
  eight remaining ≥850-line production tool translation units into private
  seams under `tools/probe-protocol/src` (`probe_types_*`), `tools/nexigen-probe/src`
  (`probe_cli_*`), `tools/nexigen-sm` (`sm_options`/`sm_state`/`sm_transitions`/
  `sm_channels`/`sm_runtime`, with tool-private `nexigen_sm_runtime` static
  target linked by the daemon and its internal tests), `tools/nexigen-export`
  (`export_options`/`export_jsonl`/`export_formats`/`export_commands`),
  `tools/host-facts/src` (`host_parsers_proc_cpu|io|irq|rt`),
  `tools/nexigen-metrics-bridge/src` (`bridge_runtime_collectors|session|control`),
  `tools/nexigen-logview/model` (`log_view_model_views|ingest|query`) and
  `tools/nexigen-logd` (`logd_storage`/`logd_session`). Lowered `header_ratio`
  0.8955 → 0.8618 (480/557 `.cpp`, ADR 0145); public headers stay 480/534,
  `source_cpp` 276, modules 18, schemas/contracts unchanged; remapped
  logd/sm tidy rows without increasing totals, kept both coverage tiers and
  every floor including `coverage.file tools/nexigen-phmd/main.cpp` green, and
  preserved all CLI/wire/JSON/log/host-fact contracts, test names, assertions/
  `@scenario` bindings and privileged-probe guarantees.

- 2027-01-01: `split-phmd-supervision` landed (ADR 0144). Split the remaining
  931-line phmd `phmd_supervision.cpp` translation unit into behavior-preserving
  private `phmd_status.cpp` (285), `phmd_recovery.cpp` (322),
  `phmd_claims.cpp` (176) and `phmd_fault_recovery.cpp` (170) units in the
  existing `nexigen_phmd_runtime` target; `phmd_state.hpp` layouts/declarations,
  WaitSet/poll ordering, atomic memory orders, public headers (480/534) and
  `source_cpp` (276) are unchanged. Lowered `header_ratio` 0.9006 → 0.8955
  (480/536 `.cpp`, ADR 0144), lowered the tidy baseline mapping from 4
  `phmd_supervision.cpp` findings to 3 in `phmd_recovery.cpp` plus one
  eliminated in `phmd_claims.cpp` (79 baseline rows / 237 → 236 findings, production 20),
  and kept every coverage floor including
  `coverage.file tools/nexigen-phmd/main.cpp` 85.0.

- 2027-01-01: `decompose-tool-monoliths` landed (ADR 0143). Split the six
  remaining production tool translation units over 1,300 lines into private
  seams under `tools/probe-protocol/src`, `tools/nexigen-probe/src`,
  `tools/nexigen-observe/src/{live,http}`, `tools/nexigen-phmd` and
  `tools/nexigen-recd`; rule 7.2 large-TU split now leaves `probe_codec.cpp`
  and `probe_service.cpp` as thin/removed entry units, `live_model.cpp`/
  `http_server.cpp` reduced to their core ownership/loop units, and eliminates
  textual `main.cpp` inclusion in `phmd`/`recd` internal tests via private
  `nexigen_phmd_runtime`/`nexigen_recd_runtime` static targets. Lowered
  `header_ratio` 0.9339 → 0.9006 (480/533 `.cpp`, ADR 0143); public headers
  stay 480/534, `source_cpp` 276, modules 18, schemas/contracts unchanged;
  mapped phmd/recd tidy rows to the new files (77/241 → 79/237 findings) and
  kept both coverage tiers green; no behavior, public header, test identifier
  or privileged-probe token change.

- 2027-01-01: `refresh-header-efficiency-evidence` landed. Reconfigured and
  built `build-release-com` on `HEAD aac06839` (one commit past the planned
  `61ca4444` baseline; facts and evidence unchanged) and sequentially
  refreshed `quality/header-cost.tsv` (`--runs 5 --warmup 1`, 2027-01-01: max
  median 3 178.0 ms on `synchro/detail/sync_generator_impl.hpp`, max p95/max
  3 321.6 ms on `synchro/detail/sync_consumer_impl.hpp`, spread range
  3.3–20.9 %, worst spread 20.9 % on
  `hw/can/com/can_transmitter.hpp`) and `quality/release-bar.tsv`
  (`--skip-heavy`, 8 PASS / 0 FAIL / 4 SKIP, live `header-cost` PASS for the
  48-header sample: median 477 ms, p95 3039 ms, worst spread 16.5 % on
  `logging/log_daemon_config.hpp`, 135.6 s; values unnormalized). Synchronized
  current-state docs (`docs/agents/quality-gates.md`, `docs/architecture.md`,
  `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md`) without touching historical dated records;
  protocol, 48-header sample, runs/warmup, nine-column schema, 5 000 ms hard
  bound, gate order/verdict semantics and all budgets/specs/ADRs are
  unchanged; the only test edit refreshes the hardcoded header-cost date
  expectation in `tests/quality/wide_header_closure_test.py` to `2027-01-01`.
  `expected-facts.tsv` keeps computed `before` facts and changes only
  `archived_changes 436 -> 437` on archive.

- 2026-12-31: `refresh-quality-evidence-hygiene` landed. Reconfigured and built
  `build-release-com` on `HEAD 74d91591` after ADR 0140 and sequentially
  refreshed `quality/header-cost.tsv` (`--runs 5 --warmup 1`, 2026-12-31: max
  median 2 989.2 ms on `synchro/detail/sync_runner_impl.hpp`, max p95/max
  3 255.8 ms on `synchro/detail/sync_generator_impl.hpp`, spread range
  1.4–17.1 %, worst spread 17.1 % on
  `exec/suite/detail/suite_runtime_state.hpp`) and `quality/release-bar.tsv`
  (`--skip-heavy`, 8 PASS / 0 FAIL / 4 SKIP, live `header-cost` PASS for the
  48-header sample: median 475 ms, p95 2953 ms, worst spread 17.8 % on
  `app/supervision_settings.hpp`, 134.3 s; values unnormalized). Synchronized
  current-state docs (`docs/agents/quality-gates.md`, `docs/architecture.md`,
  `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md`) without touching historical dated records;
  protocol, 48-header sample, runs/warmup, nine-column schema, 5 000 ms hard
  bound, gate order/verdict semantics and all budgets/specs/ADRs are
  unchanged. `expected-facts.tsv` keeps computed `before` facts and changes
  only `archived_changes 434 -> 435` on archive.

- 2026-12-31: `bundle-iceoryx2-private-config` landed (ADR 0140). Raised the
  CMake minimum to 3.28, declared iceoryx2 `EXCLUDE_FROM_ALL`, moved the
  build-tree wrapper target `nexigen::_com_backend_iceoryx2`, archive/license
  install rules and generated package-config block into
  `cmake/Iceoryx2Backend.cmake`, and made the installed iceoryx2 COM package
  self-contained from `<libdir>/nexigen/private/` with no
  `find_dependency(iceoryx2-cxx)` and no public iceoryx2 headers, shared
  libraries or CMake package files. The root `CMakeLists.txt` stays at the
  400-line budget; no public header/API, wire format, schema, backend ABI,
  hot path or allocation behavior changed.

- 2026-12-30: `com-telemetry-neutral-names` landed (ADR 0139). Renamed the
  public telemetry surface to the backend-neutral `Com*` vocabulary with a
  clean break (no aliases/shim headers): `ComLogger`,
  `ValidatedComLoggerConfig`, `detail::ComSink`, `ComSinkSettings`,
  `ComMetricSink`, `ValidatedComMetricSinkConfig`, `ComMetricSinkSettings`,
  `ComTraceSink`, `ValidatedComTraceSinkConfig`, `ComTraceSinkSettings`,
  `ComPolicy`, `BuiltInComPolicy` and `com_shared_node()`, with
  `logging/com_logger.hpp` closure still 49 and `public_headers` 480.
  Migrated logging/metrics/tracing settings to schema `@2` with `sinks.com`,
  rejected retired `sinks.iceoryx2` with an actionable diagnostic naming
  `sinks.com`, and kept the frozen `iceoryx2-logger-config`,
  `iceoryx2-metric-sink-config` and `iceoryx2-trace-sink-config` IDs/files as
  historical external contract identities with neutral titles/descriptions.
  Left the private iceoryx2 backend, wire/service identity, packaging, old
  ADRs and archives unchanged; archived closeout facts
  18/534/480/54/276/22/249/1916/5889/138/430 with the 1 473-row ledger (196
  new closeout snapshots, zero preflight); post-archive relocation of the three
  telemetry capabilities and scenario titles completed.

- 2026-12-30: `test-cycle-budget-triage` landed (ADR 0138). Re-measured the
  clean all-PASS matrix (wall sum 1 323 s baseline → 1 249 s final), removed
  the isolated `nexigen_packaging_tests` lock from `nexigen-heavy-com`
  (keeping `nexigen_com_tests`), bounded the nested stub build and isolated
  compile-cost/CAN scheduling without changing test names, assertions,
  timeouts, skips or contracts, diagnosed and pinned the `asan-com` CAN
  ring-fill race, and refreshed all ten report-only ceilings
  (66/270/64/262/90/309/68/312 and 185/456; 10/10 `within`, coverage
  160.21/396.13 s). Updated quality-gates/project-overview/brief/architecture,
  TODO (item closed), README, ADR index, AGENTS, openspec config, CHANGELOG,
  glossaries and traceability notes to final facts
  18/534/480/54/276/22/249/1913/5880/137/429 with the 1 277-row ledger (97
  snapshots, zero preflight). No production code, header, target, schema,
  floor or contract changed.

- 2026-12-30: `refresh-release-bar-evidence` landed (ADR 0137). Refreshed the
  tracked `quality/release-bar.tsv` with `cmake/release_bar.py --skip-heavy`
  against `build-release-com` (8 PASS / 0 FAIL / 4 SKIP, live `header-cost`
  PASS for the 48-header sample: median 472 ms, p95 2898 ms, worst spread
  19.2 % on `sm/sm_manifest.hpp`, below the 5 000 ms hard bound; values
  unnormalized), added the compiler-free gate/order/verdict/sample-count
  calibration guard and fixtures to `measurement_calibration_test.py` without
  timing assertions, and synchronized the `quality/header-cost` spec,
  TODO/traceability/quality-gates docs, ADR/index and records to final facts
  18/534/480/54/276/22/249/1913/5880/136/428 with the 1 180-row ledger (96
  final snapshots, zero preflight). No production code, header, target,
  budget, schema or floor changed.

- 2026-12-29: `fix-record-integrity-closeout` landed (ADR 0135). Restored the
  archived `docs-record-integrity` `expected-facts.tsv` `before` column to
  `18/534/480/54/274/22/247/1903/5840/132/424` (keeping `after`
  `18/534/480/54/274/22/248/1908/5860/133/425`), switched the post-archive
  archive-freeze test to the modified-files-only
  `git diff --name-only --diff-filter=M b2fba659 -- openspec/changes/archive`
  diff while still asserting only the authorized `retire-nexigen-hub`
  `expected-facts.tsv` modification, and synchronized the test/ledger/prose
  facts (`134` ADRs, `426` archived changes, `989` ledger rows with `93`
  `docs-record-integrity` and `94` `fix-record-integrity-closeout` rows, zero
  preflight). No production code, header, build target or budget changed.

- 2026-12-29: `com-transport-backend-seam` landed (ADR 0136). Made the
  installed `nexigen::com` headers transport-free (zero `iox2` includes/tokens,
  opaque handles/raw byte views, public `.handle()` accessors removed,
  `variable_payload_type.hpp` retired for `transport_backend.hpp`), moved 27
  error mappings and transport mechanics into private compiled
  `src/com/backend/` units (`source_cpp` 274 → 276), and added the
  `NEXIGEN_COM_BACKEND=iceoryx2|stub` compile-time backend selection with a
  private link-only iceoryx2 backend and fail-closed non-production stub.
  Retired the 12th namespace exception (12 → 11), classified all 64
  `com-groups.tsv` rows as vocabulary with a zero-baseline installed-header
  encapsulation scan, lowered `header_ratio` 0.9375 → 0.9339 (480/514) without
  raising any ceiling, added capability `com/transport-backend` (5
  requirements/20 scenarios, standard/100.0) and ADR 0136, and refreshed
  specs/docs/tests/facts to 18/534/480/54/276/22/249/1913/5880/135/427 with
  the final 1 084-row ledger (95 snapshots, zero preflight). Refreshed the
  48-header header-cost sample on 2026-12-30 (max median 3 167.9 ms, max
  p95/max 3 203.5 ms, worst spread 23.8 %; timing corroborating only).

- 2026-12-29: `docs-record-integrity` landed (ADR 0134). Restored the
  archived `retire-nexigen-hub` `expected-facts.tsv` `before` column to the
  creation-commit baseline (`19/548/494/54/283/23/250/1942/5956/131/423`),
  removed 92 superseded `retire-nexigen-hub-preflight` rows from
  `quality/archive-fact-corrections.tsv` (`894 → 802`), made
  `archive_fact_corrections.py` and `record_archive_fact_corrections.py`
  reject unresolved successors with path/line/successor diagnostics and added
  `--self-test` coverage, and synchronized TODO/risk/traceability/docs prose to
  post-hub 480/534 and 5-of-10 `1213 s` test-cycle truth. Added capability
  `quality/documentation-integrity` (5 requirements/20 scenarios,
  standard/100.0), its test/CTest and ADR 0134; no production code or budget
  changed.

- 2026-12-29: `retire-nexigen-hub` landed (ADR 0133). Deleted the `hub`
  module (`include/nexigen/hub/**`, `src/hub/**`), `nexigen-hub` executable,
  `tests/hub/**`, four hub capability specs and packaging probes, and retired
  the orphaned HTTP parser header plus its fuzz target/corpus; `public_headers`
  lowered 494 → 480, `header_ratio` to 0.9375 (480/512) then 0.9339 (480/514),
  `json_reach_share`
  recorded at 1.5 % (7/480) with ADR 0133, and `check_ratchet.py` gained
  fail-closed ADR-backed retired-row handling for `coverage.module hub` and
  `traceability.scenario hub`; `nexigen-observe` remains the sole observability
  console.

- 2026-12-29: `close-wide-header-closures` landed (ADR 0132). Combined the
  app facade include trim (`tracing::Tracer` + metric instrument forwards in
  `telemetry_identity.hpp`, explicit `application_templates.hpp`/
  `settings_diagnostic.hpp` consumer includes) with iceoryx2 logger config
  pimpl/compiled cold helpers (`ValidatedComLoggerConfig`/`Builder` behind
  compiled `Impl`/`State` pointers, shared compiled capacity rule, `Logger`
  concept pin moved to the COM test), closing `app/application.hpp` 37 → 24,
  `app/application_events.hpp` 63 → 49 and `logging/com_logger.hpp`
  61 → 49. Lowered `header_closure_over_50` 2 → 0 (ceiling 0, target 0, ADR
  0132), registered both former wide facades at 49 (closure-budget rows 40 →
  42) without raising any existing budget, refreshed the 49-row 2026-12-29
  header-cost sample (max median 3 242.1 ms, max p95/max 3 458.3 ms, worst
  spread 15.4 %; timing corroborating only), added capability
  `quality/wide-header-closure` (5 requirements/20 scenarios,
  standard/100.0), and updated specs/docs/tests/facts with no new public/
  detail header, source unit, module, CLI, target or namespace exception.

- 2026-12-28: `close-public-surface-exceptions` landed (ADR 0131). Folded
  `com/error_mapping.hpp` declarations into `com/pubsub/error.hpp`, moved
  portable 128-bit helpers and domain maps into
  `chrono/domain_coefficient.hpp`, promoted JSON field helpers/schema runtime
  to named `nexigen::core::json_field`/`nexigen::core::json_schema` namespaces
  in existing `core/json_field.hpp`, and emptied `cmake/public-surface.tsv`
  (3 -> 0 rows). Lowered `public_headers` to 494 and `header_ratio` to
  494/522 = 0.946360153256705, reduced `com-groups.tsv` to 64 rows, added
  capability `quality/public-surface-exception-closure` (5 requirements/20
  scenarios, standard/100.0), and updated specs/docs/tests/facts while JSON
  reach, direct carriers, closure, header-size and JSON-free budgets stay
  unchanged.

- 2026-12-28: `retire-low-risk-public-surface` landed (ADR 0130). Folded
  `com/event_time_source.hpp` declarations into
  `com/event/event_header.hpp` and `com/event_sequence_tracker.hpp`
  declarations into `com/event/event_consumer.hpp` (compiled definitions stay
  in their existing source units), moved `synchro/sync_faults.hpp` to the
  COM-only `synchro/detail/sync_faults.hpp` definitions support (12 rows: 4
  `both`/8 `com_only`), lowered `public_headers` to 497 and `header_ratio` to
  497/522 = 0.9521072796934866, reduced `public-surface.tsv` to three rows and
  `com-groups.tsv` to 65 rows, added capability
  `quality/public-surface-retirement` (5 requirements/20 scenarios,
  standard/100.0), and updated specs/docs/tests/facts while JSON reach, direct
  carriers, closure, header-size and JSON-free budgets stay unchanged.

- 2026-12-28: `quick-architecture-hygiene` landed (ADR 0129). Deduplicated
  `_ident` (renderer imports the model owner), routed `Timestamp::now()` fault
  injection through the shared `Chrono_clock_gettime` hook and removed the
  public `g_clock_fault_for_test` global (moving the synchro locked-gauge
  update out of line to preserve closure budgets), refreshed 21 stale positive-floor risk
  reasons with current bound/total coverage, corrected ADR 0128/0127 and
  CHANGELOG factual text, cleared the stale TODO baseline block, and added
  capability `quality/quick-architecture-hygiene` (5 requirements/20
  scenarios, standard/100.0).

- 2026-12-28: `streamline-schema-tooling-closeout` landed (ADR 0127).
  Decomposed `cmake/generate_json_schema_contracts.py` (1 576 -> 111 lines)
  into bounded private `json_contract_model`/`compiler`/`render`/`guard`
  modules (190/428/518/439 lines, helper <=600, facade <=200, acyclic DAG),
  split `json_schema_compiled_data_test.py` into 197-line support plus 12- and
  8-scenario surface/ownership suites (<=500 lines each) with both CTests,
  added the append-only 16-column `quality/archive-fact-corrections.tsv`
  ledger, strict `archive_fact_corrections.py`, deterministic
  `record_archive_fact_corrections.py` check/write helper and
  `quality/tooling-closeout-efficiency` (5 requirements/20 scenarios). Legacy
  amendments remain accepted and byte-identical; no production C++/header/
  schema/contract/generated-output or budget/ceiling change.

- 2026-12-28: `compile-generated-schema-data` landed (ADR 0126). Generated
  production owner outputs became paired private files: declaration-only
  `src/<owner>/generated/json_schema_validation.hpp` plus compiled
  `src/<owner>/generated/json_schema_validation.cpp` owning `constexpr` tables and
  out-of-line definitions over the shared runtime; manifest
  `production_descriptors 3` adds `source`; ceilings are 800 header lines and
  8 000 unit lines (measured 390 + 5 426 = 5 816, `engine_copies=0`).
  `source_cpp` 275 → 283, total `.cpp` 512 → 522, `header_ratio`
  0.9578544061302682 (500/522); existing owner targets and conformance link
  closure compile the units, configure baselines and coverage exclusions
  updated; public headers 500/553/53, modules 19, CLI 23 and schemas unchanged.

- 2026-12-27: `split-test-suites-wave3` landed (ADR 0124). Rule 7.7 wave 3
  split the final nine over-threshold suites along their existing seams:
  `tests/sm/sm_test.cpp` → `sm_test.cpp` + `sm_root_ucm_test.cpp` +
  `sm_lsm_test.cpp` + `sm_lsm_runtime_json_test.cpp`;
  `tools/nexigen-logview/tests/logview_model_test.cpp` → four
  `logview_model_*_test.cpp` files; `tests/com/com_failures_test.cpp` → three
  files; `tests/exec/execution_manager_test.cpp` → three files;
  `tests/app/app_runtime_test.cpp` → three files;
  `tests/phm/phm_test.cpp` → three files;
  `tests/app/telemetry_core_test.cpp` → three files;
  `tests/exec/state_client_test.cpp` → three files; and
  `tests/logging/log_daemon_test.cpp` → two files, each group with a local
  support header and added only to its existing executable. All files are
  ≤1 500 lines; all 198 original `@scenario` annotations and check counts stay
  unchanged. `cmake/test-size-budget.tsv` is retired to **`# ceiling 0` with no
  rows** while `cmake/check_test_size.py` remains active; new
  `tests/quality/test_suite_retirement_test.py` binds 20 scenarios. Facts after
  archive: capabilities 242, requirements 1 901, scenarios 5 796, ADRs 123,
  archived changes 415; headers 553/500/53, `source_cpp` 275 and CLI 23
  unchanged.

- 2026-12-27: `consolidate-json-schema-runtime` landed (ADR 0123). Extracted
  the duplicated inline JSON-schema validation engine from all ten
  owner-generated production headers into one private runtime declared in
  existing `include/nexigen/core/json_field.hpp` and compiled once in
  `src/core/json_field.cpp`; generated headers are compact tables/aliases/
  thin wrappers (11 136 → 5 446 lines, `engine_copies=0`, ceiling 6 000);
  registered `quality/json-schema-profiles.tsv` as the versioned
  `json-schema-profiles` platform contract with baseline-aware semantic
  compatibility in `check_json_schema_enforcement.py`; `source_cpp` 275,
  `header_ratio` 500/509 = 0.9823182711198428, 14 platform contracts, public
  headers stay 500/553/53, schemas/examples/behavior unchanged.

- 2026-12-25: `privileged-tools-contract` landed (ADR 0102). Rule 12.1
  became **[now]** with `cmake/check_privileged_tools.py`, the strict registry
  `cmake/privileged-tools.tsv`, the initial read-only opt-in row for
  `tools/nexigen-probe` (`NEXIGEN_BUILD_PROBE=OFF`), eight fixture scenarios in
  `quality/privileged-tools`, CTest/runner wiring and
  `docs/agents/privileged-tools.md`.

- 2026-12-10: page created from the include-graph analysis (19 rank violations,
  6 foreign-`detail` includes, 863 `core/detail` references).
- 2026-12-10: `layering-contracts` landed (commit `78e47cc`, ADR 0015). Rank,
  foreign-`detail`, shim and baseline rules are enforced by
  `cmake/check_layering.py`; the baseline holds only `core/detail` ceilings (73
  includes in 16 modules). Remaining **[review]** items are placement judgments the
  gate cannot decide (2.1, 2.2, 2.5, 3.3), size limits (7.2) and wire-compatibility
  notes (8.3, 8.5). Follow-ups tracked in `TODO.md`: `split-core-runtime`,
  `decompose-exec`, `per-module-cmake`, `promote-core-shared-utilities`, shim
  removal.
- 2026-12-10: rule 1.3 became **[now]** (`link-graph-gate`, ADR 0017). The
  declared link graph is enforced against the include graph by
  `cmake/check_link_graph.py`, driven by `cmake/link-targets.tsv` and
  `cmake/link-graph-baseline.tsv`.
- 2026-12-12: `shim-removal` landed (ADR 0021). All 118 shims are gone; a shim is
  now a recorded, dated compatibility measure with a row in
  `quality/shim-budget.tsv`, enforced by `cmake/check_layering.py`. Rule 8.1 no
  longer makes a shim the default for a moved header.
- 2026-12-12: `custom-policy-definitions` landed (ADR 0022). Rule 1.7 became
  **[now]**: `cmake/check_header_prints.py` fails when a header includes a source
  file. Template definitions for a custom policy ship as a definitions-support
  header, installed but outside the public set; the package's `detail/`
  exception is limited to those two headers and checked by
  `tests/packaging/smoke_test.sh`.
- 2026-12-12: `public-surface-consolidation` landed (ADR 0023). Rule 2.6 became
  **[now]**: `cmake/check_public_surface.py` requires every promoted helper to be
  signature-backed or listed with a dated reason in `cmake/public-surface.tsv`.
  The installed surface fell from 566 to 554 headers; hot-path/template headers
  stay public and are recorded rather than force-demoted.
- 2026-12-13: `gate-stale-layering-rows` landed. The 16 zero-count
  `core-detail-count` rows are deleted, so the count rule is symmetric: an
  include without a row and a row without an include both fail, and a duplicate
  row fails by name. `cmake/layering-baseline.tsv` is header-only, and
  `promote-core-shared-utilities` is closed.
- 2026-12-13: `architecture-docs-parity` landed. Rule 1.5 became **[now]**:
  `cmake/check_architecture_docs.py` checks the module tables of
  `docs/architecture.md`, `docs/project-brief.md` and
  `docs/project-overview-rus.md` against `cmake/layering.tsv`, and checks the
  `docs/architecture.md` mermaid map by rank. The two overview documents now
  state `R0`–`R7` and include `runtime` and `contracts`.
- 2026-12-14: `extract-wire-module` landed (ADR 0040). `wire` joins rank 1 for
  plain CAN wire vocabulary (closure only `core` + `wire`), rule 2.1/2.2 name
  the boundary and rule 2.12 records the membership test; `canopen` lowers from
  rank 7 to 4 because it no longer includes or links `hw`.
- 2026-12-14: `architecture-facts-parity` landed (ADR 0042). Rule 1.5 covers
  `docs/project-overview.md` too and rule 1.9 becomes **[now]**: the extended
  `cmake/check_architecture_docs.py` checks generated facts regions (with
  `--write`), module target/type/header-count metadata and mermaid edge parity
  with the direct include graph across four architecture documents and README.

- 2026-12-15: `wire-schema` landed (ADR 0043). Rule 2.12 names the POD schema-layout
  vocabulary in `wire/schema/` (`nexigen::wire::schema`): `recorder`, `hw` and `synchro`
  consume `FieldDescriptor`/macros/`fields_to_json` from `wire`; `hw -> recorder` and
  `synchro -> recorder` edges are gone (70 -> 69 direct module edges) and no shim is kept.
- 2026-12-15: `can-client-to-tools` landed (ADR 0044). `CanClient`, `CanToolOptions`
  and `EdsBinding` moved from `hw` to the tool-only `tools/can-support`
  (`nexigen_can_tool_support`, namespace `nexigen::tools::can`), removing
  `hw -> app`; `hw` lowers from rank 6 to rank 3 (69 -> 68 direct module edges).
  Rule 3.7 covers the CAN tool-support layer; rules 7.2/7.5 now name
  `app/application.hpp` as the only closure-budgeted public facade.
- 2026-12-16: `contracts-com-split` landed (ADR 0045). `contracts` lowers from
  rank 3 to rank 1 and becomes core-only (18 headers, no `com` include/link);
  `contracts -> com` is removed and `app -> sm` is added (68 direct module
  edges, no shim). `ApplicationStateReporter` moves to the COM-gated `sm`
  (`<nexigen/sm/application_state_reporter.hpp>`, namespace `nexigen::sm`),
  while `application_state_service` stays in `contracts/app_state.hpp`; rule
  2.2 names the core-only boundary and the COM-gated behavior placement.
- 2026-12-16: `decompose-exec` landed (ADR 0046). `exec` stays rank 6 and
  namespace `nexigen::exec`, but `nexigen_exec` becomes an INTERFACE umbrella over
  the ordered static sub-areas `nexigen_exec_manifest`,
  `nexigen_exec_state_control` and `nexigen_exec_supervision`; every exec header
  is owned once and the same-module target graph is acyclic, enforced by
  `check_link_graph.py` (same-module ownership resolution, umbrella propagation
  and target-cycle rejection). `ExecutionStateTracker` moved out of line;
  `suite_manifest.cpp` and `execution_manager.cpp` split along their phase seams.
  `app/telemetry_core.hpp` became a ≤ 15 closure-budget declaration surface over
  the installed COM-free `app/detail/telemetry_core_impl.hpp`, with compiled
  built-in instantiations in `src/app/telemetry_core*.cpp`; the runtime body
  delegates supervision to `detail::ApplicationSupervision` (later merged into
  `app/detail/application_impl_state.hpp` by ADR 0077). Rule 3.6
  now names all four installed definitions-support headers, rule 1.9 covers the
  INTERFACE primary umbrella metadata, rules 7.2/7.5 name both budgeted public
  facades and the split-header rationale.
- 2026-12-17: `app-compile-surface-wave2` landed (ADR 0047). The four public
  policy headers and `policies.hpp` became declaration surfaces over shared
  forward declarations in `telemetry_identity.hpp` (closures 7–10, no JSON
  parser), with hook and template
  JSON definitions in the installed COM-free `app/detail/policies_impl.hpp` and
  COM-only `app/detail/com_policy_impl.hpp`. The then-separate application
  declaration header became a declaration surface over opaque
  `ApplicationImplState` (closure 26); core
  custom-policy definitions stay in `application_impl_definitions.hpp`
  (closure 180), instruments moved to the optional
  `application_instruments_definitions.hpp` (closure 92), and events remain in
  `application_events.hpp`. Rule 3.6 now names all eight installed
  definitions-support headers; rules 1.7/7.2 record the policy/declaration split;
  `header_closure_over_50` lowers 11 → 6 and `json_direct_carriers` 17 → 16.
- 2026-12-17: `formalize-com-rtti` landed (ADR 0048). Rule 4.5 became **[now]**:
  RTTI/exception mode is build-mode-wide (`-fno-exceptions` always; COM-free
  `-fno-rtti`, COM-on `-frtti` through `nexigen_options`) with no local
  target/source overrides; production sources stay RTTI-construct-free and
  `cmake/check_rtti_policy.py` checks both production sources and project
  compile-command flags, while tests may opt in only for ABI pins. Local
  `-frtti` overrides and `tools/nexigen-canview/model/rtti_anchor.cpp` were
  removed; `openspec/config.yaml`, architecture/brief/overview/README and the
  quality-gates page were synchronized.
- 2026-12-17: `quality-docs-governance` landed (ADR 0049). Rule 7.3 now records
  baseline-backed build-budget governance: `quality/build-budget.tsv` has a
  per-row `adr` cell and `check_build_budget.py` rejects ceiling/target/target-date
  relaxations against `HEAD` (or `--baseline`/`--git-ref`) unless the row names
  an existing ADR mentioning the metric, with legacy four-column baseline
  compatibility and unchanged shrink-only/stale/dated-target checks. Active
  quality-gates, RTTI guide/article wording and the packaging support-header
  spec were synchronized (including the build-enforced MCAP `-fexceptions`
  benchmark exception contract).
- 2026-12-17: `metrics-meter-compile-surface` landed (ADR 0050). `metrics/meter.hpp`
  became a declaration surface over lightweight identity/policy/core headers
  (closure 35 → 11) and `metrics/metric_provider.hpp` declares the provider over
  opaque `detail::MetricProviderImpl` (closure 48 → 20); concrete instrument
  headers and `Meter::create_*` template bodies moved to installed
  `metrics/detail/meter_impl.hpp` (closure 35, the ninth definitions-support
  header, installed in both COM modes). `metrics_settings.hpp` and
  `tracing_settings.hpp` now include their config headers instead of sink headers,
  `application.hpp` names the individual policy enums, and legal declaration
  trims lower the telemetry floor (`telemetry_core_impl.hpp` 126 → 95,
  `application_impl_definitions.hpp` 180 → 149). `cmake/check_layering.py`
  allows the documented installed support headers as cross-module detail
  includes with zero baseline rows; rule 3.6/7.2 record the nine-header set and
  budgets, and `quality/build-budget.tsv` lowers `json_reach_share` 9.3 → 8.5 %.
- 2026-12-18: `definitions-support-registry` landed (ADR 0051). The installed
  definitions-support headers and allowed cross-module `detail/` includes are
  declared once in `cmake/definitions-support.tsv` (strict five-column TSV;
  nine rows: three `both`, six `com_only`) with shared validation in
  `cmake/check_definitions_support.py`, configure-time loader/install helper
  `cmake/DefinitionsSupport.cmake`, and fail-closed layering, install-surface
  and packaging-smoke consumers. Root `CMakeLists.txt` shrank 399 → 394 lines
  under the unchanged 400-line ceiling; rules 3.6/7.2 point to the registry as
  the single authority.
- 2026-12-18: `hub-http-server-decompose` landed (ADR 0052). Rule 7.2's large-TU
  split moved `HttpServer` internals into the source-private socket-free
  `src/hub/http_router.{hpp,cpp}` (routing/response construction) and
  `src/hub/http_sse_hub.{hpp,cpp}` (SSE sessions/replay/live/heartbeat/close),
  shrinking the main hub HTTP server unit 854 → 398 lines and `HttpServer::Impl`
  ~756 → 339 lines; low-level socket/epoll helpers stay in existing
  `src/hub/http_transport.{hpp,cpp}`. Every touched function stays within the
  CCN ≤ 12 target, no `include/`/public headers/targets/edges changed, and
  `header_ratio` lowered 1.485 → 1.477 (567/384).
- 2026-12-18: `synchro-header-compile-surface` landed (ADR 0053).
  `synchro/{sync_generator,sync_consumer,sync_runner}.hpp` became declaration
  surfaces over opaque `detail::Sync*Impl` state (closures 102/91/98 →
  28/34/36) with their former template bodies in the COM-only installed
  `synchro/detail/sync_{generator,consumer,runner}_impl.hpp` support headers
  (103/92/100). The registry now names twelve rows (three `both`, nine
  `com_only`), the three public headers join the budgeted facades and sampled
  header-cost set, `header_closure_over_50` lowers 6 → 3, `json_reach_share`
  lowers 8.5 → 7.9 % (45/567), and new declaration-support/negative-link
  probes cover the split without public-header, module or target changes.
- 2026-12-19: `compile-surface-wave3` landed (ADR 0059). Rule 5.5 gained the
  delegated diagnostic-helper rule: an inline `to_json` template/helper that
  cannot move wholesale to `.cpp` includes only `nlohmann/json_fwd.hpp` and
  delegates construction to a non-template compiled helper in the owning
  module's existing unit, while factory-bound live handles keep `to_json` and
  deliberately omit `from_json`. `metrics` record/classification and concrete
  instrument payloads, `tracing` span-record/ADL enum plus tracer/guard/composite
  diagnostic writers, and `app/supervision_settings` were split this way;
  `exec/instance/detail/instance_stop.hpp` now includes
  `resource_metadata.hpp` directly and the logging daemon config header uses
  `json_fwd`. `json_reach_share` lowers 7.9 → 1.8 % (10/567),
  `json_direct_carriers` 16 → 8, 35 public headers join
  `cmake/json-free-headers.txt` (242 entries), closures lower
  `instance_stop` 14 → 7, `span_record` 10 → 9, `application_impl_definitions`
  149 → 148 and `telemetry_core_impl` 95 → 94, and the header-cost sample grows
  35 → 41; no public header, `.cpp`, module, edge or target was added.
- 2026-12-20: `measurement-hardening` landed (ADR 0060). Deterministic
  include-graph metrics remain the acceptance authority for compile-surface
  changes; sampled timing is corroborating evidence only and is inconclusive
  when an unchanged control header drifts more than 15 % median or the run's
  spread is unstable. `cmake/measure_header_cost.py` gained discarded warmup
  compiles, rotated interleaved measured rounds, `runs`/`spread_pct` columns
  and a protocol comment in the nine-column `quality/header-cost.tsv`;
  `cmake/measure_build_budget.py` gained warmup, interleaved sample TUs,
  per-TU median/spread reporting and a compiler-free self-test while keeping
  the five-column build-budget TSV and report-only `incremental_p95_ms`
  (1 523.9 → 728.4 ms); `release_bar.py` parses nine columns and reports worst
  spread without adding a spread gate or recorded-median comparison. Both new
  self-tests are registered in CTest; no public header, `.cpp`, module, edge,
  target or enforced budget row was added or changed.
- 2026-12-20: `test-architecture-hygiene` landed (ADR 0061). The two COM test
  monoliths were split by domain under `tests/com/` (including separate
  `com_services_test.cpp` and shared support headers/sources) with the same
  target/CTest names, suite order and check totals; every new file stays within
  CCN 15. `cmake/coverage_report.py` now classifies `tools/` test-only paths
  (`tests/` segment or `_test`/`_tests` basename stem) into a separately printed
  test-only count excluded from scored module/aggregate ratios while product
  headers covered by test objects remain scored; `coverage_report.py --self-test`
  is a CTest entry. Existing coverage floors, ratchet rows and exclusions stayed
  unchanged, backed by focused product tests in the colocated viewer/tool suites.
  The synchro faulted-restart and logging idle/barrier test races were fixed at
  their synchronization seams (bounded event-driven waits and a test-only logging
  accessor), with no production hot-path or public-API change.
- 2026-12-20: `compile-surface-wave4` landed (ADR 0062). `ApplicationSupervision`
  and `ExecutionTimeMonitor` became declaration surfaces over compiled pimpls in
  existing units (lazy allocation only on the cold active path; hot/query paths
  remain allocation-free), synchro metric registration moved out-of-line into
  `src/synchro/endpoint_stats.cpp` while raw instrument increments stay inline,
  `SignalWatcher` and the command-line settings loader became compiled helpers,
  and `suite_runtime_state.hpp` uses forward declarations. Closures lower
  `application_impl_definitions` 148 → 129, `application_impl_state` 64 → 47,
  `application_supervision` 40 → 13, `telemetry_core_impl` 94 → 90,
  `sync_generator_impl` 103 → 97, `sync_consumer_impl` 92 → 86,
  `sync_runner_impl` 100 → 94, `execution_time_monitor` 55 → 43 and
  `suite_runtime_state` 66 → 46; the header-cost sample grows 41 → 48, with
  the deterministic graph metrics deciding. No public header, support header,
  `.cpp`, module, edge, target, registry row or enforced budget row was added.
- 2026-12-20: `compile-surface-wave5` landed (ADR 0065). Time-trace-driven
  targets moved the fixed time-base/bootstrap runtime behind
  `detail::TelemetryCoreRuntime` in `src/app/telemetry_core.cpp`, hid the
  application consumer set and embedded time base behind compiled guards in
  `src/app/settings_bootstrap.cpp`, replaced synchro `EventChannel` wrappers
  with direct endpoint creation, and made `ExecutionManagerMetrics` a
  declaration surface over a compiled `Impl`. Closures lower
  `telemetry_core_impl` 90 → 74, `application_impl_definitions` 129 → 98,
  `application_impl_state` 47 → 36, `sync_generator_impl`/`sync_consumer_impl`/
  `sync_runner_impl` 97/86/94 → 87/76/85, `execution_time_monitor` 43 → 17 and
  `suite_runtime_state` 46 → 20. `hw/can/com/virtual_can_driver.hpp` became a
  declaration surface over a compiled `Impl` (closure 60 → 16), lowering
  `header_closure_over_50` 3 → 2 and growing the header-cost sample 48 → 49;
  `app/application_events.hpp` (55), `logging/com_logger.hpp` (64),
  `app/policies/com_policy.hpp` (10) and `com/pubsub/node.hpp` (4) were
  audited and left unsplit. No public header, support header, `.cpp`, module,
  edge, target, registry row or exclusion was added.
- 2026-12-20: `test-cycle-performance` landed (ADR 0068). Test-cycle
  performance work stayed in test code/scripts, `cmake/report_test_cycle.py`,
  `quality/test-cycle-budget.tsv` and docs/spec artifacts only; report-only
  wall-time budgets cover the eight matrix cells and two coverage tiers with a
  compiler-free self-test (`nexigen_test_cycle_report_selftest`), and no
  production header, `.cpp`, module, edge, target, registry row, ratchet
  floor, coverage exclusion or compile budget changed.
- 2026-12-21: `shrink-module-namespace-exceptions` landed (ADR 0075).
  `cmake/module-namespace-exceptions.tsv` shrank 25 → 11 rows: 14 reviewed
  cross-module namespace blocks were replaced by including existing
  owning-module headers (`app/application`, `application_ports`,
  `telemetry_layout`, `canopen/observability/detail/runtime_metrics`,
  synchro consumer/generator/runner, `hw/can/com` receiver/transmitter), and
  `com/pubsub/node.hpp` gained the module-local `com::EventConsumerSet`
  forward declaration so `sync_runner.hpp` no longer opens `nexigen::com`.
  The 11 retained rows are the deliberate opaque-storage/closure cases
  (`app/application.hpp` com; `app/telemetry_identity.hpp` logging/metrics/
  tracing; `app/app_settings.hpp` tracing; `app/telemetry_core.hpp`
  chrono/logging/metrics/tracing; `core/serialization_mandate.hpp` nexigen;
  `metrics/metric_provider.hpp` runtime). Six dependent
  `cmake/header-closure-budget.tsv` rows were updated to measured closures
  (39/102/55/88/77/86), `header_closure_over_50` rose 2 → 4 with ADR 0075 as
  the decision reference, and no public header, public API, module rank or
  link target changed.
- 2026-12-21: `layering-review-rules-gate` landed (ADR 0076). Rules 2.5
  (library entry-point subset), 2.8 and 3.4 became `[now]` through the new
  fail-closed `cmake/check_layering_review_rules.py` gate (no exception
  baseline; `ok (875 file(s), 3 rule(s) checked)`); rule 2.5 keeps
  `[review]` for daemon main thinness. Rule statuses now also state the
  existing partial coverage: 5.3 direction by `check_layering.py`, 7.4 global
  567-header ceiling by `check_build_budget.py` (ADR 0049), and 2.12 rank-1
  closure by `check_layering.py`, while 5.2 stays `[review]` with the rank
  gate note. The gate is wired into `scripts/run-quality-gates.sh`,
  `scripts/validate.sh`, CI, CTest (`nexigen_layering_review_rules_gate` and
  `nexigen_layering_review_rules_gate_selftest`) and
  `quality/traceability.tsv`; no production header, `.cpp`, module, target,
  rank, baseline or budget changed, and the `quality/module-layering`
  spec delta adds one requirement with four scenarios.
- 2026-12-21: `public-surface-and-definitions-shrink` landed (ADR 0077).
  `cmake/public-surface.tsv` shrank 28 → 13 rows (15 removed) and installed
  public headers 567 → 556: three app helpers moved to `src/` or `detail/` or
  merged into the definitions-support header, five logging/metrics/tracing/
  synchro helpers merged into their owners, three tracing/synchro helpers merged
  into existing detail headers, and four headers lost nested `namespace detail`
  misclassifications (CRC/table helpers became private static members).
  `cmake/definitions-support.tsv` shrank 12 → 10 rows (3 `both`, 7 `com_only`)
  by merging the former application declaration and supervision headers into
  `application_impl_state.hpp`; app/detail support headers are six.
  `quality/build-budget.tsv` lowered `public_headers` 567 → 556 and
  `header_ratio` 1.422 → 1.394; closure budgets for state/definitions/
  instruments lowered to 53/99/76, the closure registry is 40 rows and the
  header-cost sample is 47 headers. No new baseline, exception, requirement,
  scenario, module, rank, link target or `.cpp` was added.
- 2026-12-22: `test-cycle-critical-path` landed (ADR 0080). CTest scheduling
  expresses intent through `cmake/TestScheduling.cmake`: `RUN_SERIAL TRUE`
  remains only for the 9 timing/latency/affinity tests in
  `quality/run-serial-allowlist.tsv` (enforced by
  `cmake/check_test_scheduling.py`), while examples/e2e/tools use
  `RESOURCE_LOCK` mutual exclusion; the CAN bridge/common tests were added to
  that lock to prevent fixed-service collisions. `scripts/run-quality-gates.sh`
  delegates its 28 checks to bounded-parallel `cmake/quality_gate_runner.py`
  (deterministic manifest order, `check_architecture_docs` first; 11.6 → 3.07 s),
  `architecture_facts_integration_test` dropped unused git setup/big copied
  trees (47–50 → 12.5–13.0 s), and `validate.sh --tier ci` dropped the
  incompatible GCC-tree clang-tidy pass (tidy stays `--tier tidy`). Full matrix
  wall 1 460 → 901 s, all eight cells PASS; report-only budgets tightened in
  `quality/test-cycle-budget.tsv` (ADR 0080). No production code, test removal,
  assertion, timeout or coverage/compile-budget/ratchet change; no new public
  type, Doxygen/Mermaid change (generated facts regions refreshed only).

- 2026-12-22: `compile-measurement-calibration` landed (ADR 0078). Repaired
  `cmake/measure_build_budget.py` `SAMPLE` to five present TUs
  (`exec/control/execution_dependency`, `chrono/adjtimex_status`,
  `core/log_level_json`, `metrics/prometheus_render`, `hub/discovery`), added
  compiler-free `tests/quality/measurement_calibration_test.py` / CTest
  `nexigen_measurement_calibration_test` and the `quality/header-cost` spec
  requirement (3 scenarios), and refreshed `quality/header-cost.tsv` (47 rows,
  max median 1 305.0 ms, max p95 1 328.6 ms, worst spread 17.1 % on
  `chrono/timestamp.hpp`) and report-only `incremental_p95_ms`
  (727.0 → 669.3 ms over 25 measured durations from all five TUs). No
  production header/source, CMake target, budget ceiling, ratchet floor,
  coverage exclusion or sample composition change beyond path repair; no new
  public type, Doxygen or Mermaid change.

- 2026-12-22: `compile-surface-wave6` landed (ADR 0079).
  `hw/can/com/can_receiver.hpp` and `hw/can/com/can_transmitter.hpp` became
  declaration surfaces over compiled `Impl` state in their existing cpp files;
  measured closures fell 55 → 43 and 53 → 43, the closure-budget registry grew
  40 → 42 rows, and `header_closure_over_50` lowered 4 → 2 (target 2, ADR
  0079), leaving only the accepted template/class floors
  `app/application_events.hpp` (70) and `logging/com_logger.hpp` (63).
  Header-cost sample grew 47 → 49 with a fresh 2026-12-22 protocol-v1 baseline
  (max median 1 313.1 ms, max p95 1 319.2 ms, worst spread 18.2 %; controls
  within −2.48…+2.14 % but spread tail inconclusive for timing proof under ADR
  0060; deterministic closures decide). Public API/behavior/diagnostics,
  threading, queue capacities and targets unchanged; no spec delta, no new
  header/cpp/module/edge/registry row, no Doxygen/Mermaid change (generated
  facts regions refreshed only).

- 2026-12-22: Validation cycle order tightened after the wave-6 run.
  `scripts/validate.sh` now fails fast right after the static gates and
  working-set `clang-format --dry-run --Werror`: any failure prints
  `VALIDATION RED` and exits before builds, CTest, coverage or matrix work.
  `AGENTS.md` and `docs/agents/quality-gates.md` state the order explicitly
  (`clang-format -i` immediately after editing C++, targeted build/tests and
  static gates, then heavy `validate.sh`/coverage/matrix tiers only once that
  fast loop is green). `tests/quality/validate_script_test.py` adds stub
  `cmake`/`ctest` contract tests proving a static-gate or format failure
  invokes neither. Process, script, test and docs only; no production code,
  budget, gate or fact change.

- 2026-12-22: `docs-truth-and-adr-index` landed (ADR 0081). Active
  documentation was aligned with current facts and residual floors while
  historical wave ladders moved to ADR links; `docs/adr/README.md` added the
  checked index and current-decisions map (ADR count now ignores README);
  all 93 requirement bodies over 500 characters were normalized in place and
  12 placeholder `## Purpose` sections authored; `check_architecture_docs.py`
  gained `check_adr_index`, `check_spec_hygiene`, self-tests and three
  `quality/architecture-facts` scenarios; CI now runs
  `openspec validate --specs --strict`. Rule 1.9 extended accordingly. Docs,
  specs, quality tooling and tests only; no production code, CMake target,
  threshold or ratchet change.

- 2026-12-22: `public-installable-closeout` landed (ADR 0082). Public headers
  556 → 555 (detail 52 → 53, total 608 unchanged): `hub` decoupled from
  `exec::monotonic_now_ns()` onto `chrono::Timestamp`, `sys_helpers.hpp` moved
  to `exec/detail/` (private file set, no shim), `public_headers` ceiling
  556 → 555 and `header_ratio` ceiling 1.394 → 1.391, JSON-free list 242 → 241;
  the `recorder/video_drain.hpp` warning hook moved out of nested `detail`
  (row removed, `VideoDrain` API unchanged). Exact packaging scenario
  annotations (tools install/skip, incompatible-version rejection) raise the
  map to 1 070 / 4 374 = 24.46 %; accepted floors are explicit in
  `docs/agents/quality-gates.md` (12 public-surface rows, 10 definitions-support
  rows, 11 namespace exceptions, 2 closure > 50). No production runtime
  behavior, target semantics, threshold or ratchet change.

- 2026-12-22: `scenario-traceability-wave5` landed (ADR 0083). Bound all 210
  scenarios of `recorder/raw-storage` (54), `hub/http-api` (54),
  `tracing/tracer-provider` (53) and `app/command-line` (49) with truthful
  annotations/focused deterministic tests in existing test suites only
  (`tests/recorder`, `tests/hub`, `tests/tracing`, `tests/app`). Scenario map
  regenerated to 1 280 / 4 374 = 29.26 % (residual 3 094); ratchet 64 → 67
  gates (global floor 29.26, `app` 59.17, new `recorder` 29.67, `hub` 40.0,
  `tracing` 19.55). No production/header/`src/`/tools implementation, CMake
  target, coverage-exclusion, compile-budget or test-cycle-budget change; no
  spec delta.

- 2026-12-22: `specs-and-requirements-closeout` landed (ADR 0084). Corrected
  `quality/definition-of-done` (twelve-gate release bar from
  `cmake/release_bar.py::gates()`, recorded shrink-only header-ratio ceiling
  with no dated target) and `app/compile-surface` (public-header ceiling 555,
  closure budgets 53/99/76, `json_direct_carriers` 8,
  `header_closure_over_50` 2) to match their authorities, and added the
  compiler-free `tests/quality/spec_consistency_test.py` /
  `nexigen_spec_consistency_test` gate with fixture self-test. Existing
  requirement/scenario counts (1 532 / 4 374) and headings preserved; no
  production code, header, CMake target, threshold, ratchet, coverage or
  scenario-map change.

- 2026-12-22: `public-surface-wave2` landed (ADR 0086). Retired six
  public-surface rows by real moves/merges with no shims or API expansion:
  start-report moved to private `exec/control/detail/start_report.hpp`, and
  the fixed-text helpers, spam protection, per-thread metric slot, tracing id
  generator and time-base seqlock merged into `logging/logger_core.hpp`,
  `logging/producer.hpp`, `metrics/sharded_scalar.hpp`,
  `tracing/span_context.hpp` and `chrono/time_base_block.hpp`. Public
  headers 555 → 549, detail 53 → 54, total 608 → 603; `public_headers`
  ceiling 549, `header_ratio` ceiling 1.391 → 1.376, JSON reach 1.8 %
  (10/549), JSON-free 241, public-surface rows 12 → 6; accepted floors are
  6 public-surface rows, 10 definitions-support rows, 11 namespace exceptions
  and 2 closure > 50 headers. Both `quality/public-surface` and
  `app/compile-surface` spec values move 555 → 549; no production behavior or
  API change, no target, threshold/ratchet/coverage or scenario-map change.

- 2026-12-22: `split-logging-producer-header` landed (ADR 0088). Rule 7.2
  reviewability: `logging/producer.hpp` 1 198 → **935 lines** (below the
  ~1 000 threshold) and `logging/spam_shard_state.hpp` 49 → **315 lines** by
  moving `detail::SpamProtection`, its free `to_string` and
  `detail::message_hash` verbatim into the existing installed public anti-spam
  state header. `producer.hpp` remains the include point and keeps the
  `spam_shard_state.hpp`/`spam_protection_config.hpp` includes; the destination
  gains `<string>`, `<cstring>` and `spam_protection_config.hpp`; only unused
  `<string>` is pruned from `producer.hpp`. Public headers 549, detail 54,
  total 603, `header_ratio` 1.376, JSON-free 241, closure > 50 2, budgeted
  closure headers 42, public-surface rows 6, definitions-support 10 and
  namespace exceptions 11 stay unchanged; no API/ABI, behavior, CMake target,
  threshold, ratchet, coverage or scenario-map change. No spec delta; ADRs
  86 → 87 and archived changes 370 → 371 at closeout.

- 2026-12-22: `header-size-cost-budget` landed (ADR 0089). Rule 7.2's ~1 000
  line threshold became mechanically enforced by the deterministic
  `cmake/check_header_size.py` against the shrink-only
  `cmake/header-size-budget.tsv` (`# ceiling 2`: `tracing/tracer_provider.hpp`
  1 157 lines, `metrics/exponential_histogram.hpp` 1 146 lines, both deadline
  2027-03-31), with missing/growth/shrink-without-lowering/stale/expired/
  row-count failures and required closure-budget membership (44 closure rows;
  measured closures 34 and 23). The gate is in the quality-gate runner manifest
  and registered as `nexigen_header_size_gate` plus its fixture self-test in
  both Python branches of `tests/CMakeLists.txt`. No production code, header,
  API/ABI, CMake target, release-bar gate, build-budget row, threshold, floor
  or timing gate change; one ADDED requirement with 6 scenarios in
  `quality/header-cost` moves requirements 1 533 → 1 534, scenarios 4 381 →
  4 387, map 1 472 → 1 478 / 4 387 = 33.69 % (global floor 33.59 → 33.69, 67
  gates unchanged), ADRs 87 → 88 and archived changes 371 → 372 at closeout.

- 2026-12-22: `zero-header-size-budget` landed (ADR 0090). Retired the two
  temporary >1 000-line rows: moved `TracerProvider` out-of-line cold members
  into the new installed COM-free definitions-support header
  `tracing/detail/tracer_provider_impl.hpp` (361 lines; `tracer_provider.hpp`
  1 157 → 823; `extern template class TracerProvider<1024, 32>` added beside
  the class and the explicit instantiation kept in `src/tracing/provider.cpp`;
  definitions-support rows 10 → 11: 4 `both`, 7 `com_only`), and moved the
  `ExponentialHistogram` bucket helpers into `metrics/instrument_helpers.hpp`
  (128 → 632 lines; `exponential_histogram.hpp` 1 146 → 643; helper closure
  18 → 20). `cmake/header-size-budget.tsv` is `# ceiling 0` with no rows;
  closure budget rows 44 → 42; public headers 549, total 603 → 604
  (detail 54 → 55), `header_ratio` 1.376, JSON-free 241 and closure > 50 2
  unchanged. No production behavior, public API/ABI, CMake target, threshold,
  ratchet, coverage or scenario-map change; no spec delta. ADRs 88 → 89 and
  archived changes 372 → 373 at closeout.
- 2026-12-23: `split-test-suites-wave2` landed (ADR 0096). Rule 7.7 wave 2
  split the next four remaining over-threshold suites along their existing
  suite seams into `tests/chrono/time_base_test.cpp` + `time_base_client_test.cpp`
  + `time_base_contract_test.cpp`, `tests/core/core_test.cpp` +
  `core_runtime_test.cpp` + `core_contract_test.cpp`,
  `tests/chrono/chrono_test.cpp` + `chrono_provider_test.cpp` +
  `chrono_wave1_test.cpp`, and `tests/metrics/metric_provider_test.cpp` +
  `metric_provider_harvester_test.cpp` + `metric_provider_wave3_test.cpp`
  with local support headers, keeping one `main`/allocation trap per
  executable and every CTest name and `@scenario` binding. Registry 13 rows /
  `# ceiling 13` → **nine rows** (ceiling 9, later superseded by wave 3's
  `# ceiling 0`); remaining nine rows unchanged.
  Raised `traceability.scenario` `tier:low` floor 16.89 → **17.18** (measured
  17.19 %); all other ratchet rows, 70 gates and 198 risk floors unchanged. No
  production code, header, target, threshold lowering, floor lowering or spec
  delta.
- 2026-12-23: `retire-legacy-sink-aliases` landed (ADR 0097). Settings-contract
  simplification: removed legacy JSON sink aliases from
  `src/{logging/settings.cpp,metrics/metrics_settings.cpp,tracing/tracing_settings.cpp}`
  (`merge_legacy_flat_file_fields`, `read_legacy_sink`, `merge_legacy_sink_*`)
  and replaced them with rejection diagnostics naming the
  `sinks.file.*`/`sinks.file` replacement; retired top-level
  `log_root_directory`, `max_file_size_bytes` and `sink` are diagnosed and
  ignored, nested `sinks.file` wins, loading returns failure while applying
  remaining valid fields, and narrow `NEXIGEN_*` environment overrides and
  canonical serialization stay unchanged. Updated logging/metrics/tracing
  settings tests and app settings test, `@scenario` bindings, active metrics
  and tracing guide snippets, and header Doxygen notes. Net spec deltas swap
  seven removed scenarios for seven added ones (requirements 1 566 and
  scenarios 4 513 unchanged, bound map 1 632 / 4 513 = 36.16 % with line
  shifts only); no production hot path, `include/` addition, target,
  threshold or floor change. ADRs 95 → 96 and archived changes 380 → 381 at
  closeout.
- 2026-12-23: `test-size-budget` landed (ADR 0095). Rule 7.7 makes the
  test-source threshold mechanical: `cmake/check_test_size.py` enforces the
  shrink-only `cmake/test-size-budget.tsv` over `.cpp`/`.hpp` under `tests/`
  and `tools/*/tests/` at 1 500 lines (15 initial rows, `# ceiling 15`, deadline
  2027-03-31; 40 543 lines). Split `recorder_test.cpp` 5 195 → 6 files and
  `app_suite_test.cpp` 5 125 → 5 files with local support headers, preserving
  one `main`/allocation trap per executable, all CTest names and all
  `@scenario` annotations; registry is now 13 rows / `# ceiling 13`. Gate is in
  `quality_gate_runner.py` and CTest (`nexigen_test_size_gate` +
  `_selftest`, including both Python branches). New fixture test and
  6-scenario requirement in `quality/code-structure`; traceability floors locked
  per ADR 0093. No production code/API/target or threshold lowering.

- 2026-12-24: `public-surface-wave3` landed (ADR 0098). Public headers 581 → **575**,
  detail 56 → **58**, total 637 → **633**: deleted the four module alias headers over
  `contracts` (`application_phase.hpp`, `application_lifecycle_event.hpp`,
  `sm_group_status.hpp`, `sm_status_snapshot.hpp`) and canonicalized every include
  to `contracts/...`, demoted `cgroup_accounting.hpp` and
  `suite_telemetry_profile.hpp` to `include/nexigen/exec/detail/` (`nexigen::exec::detail`,
  private CMake sources). Lowered `public_headers` 581 → **575** and `header_ratio`
  1.377 → **1.363** (575/422), `json_reach_share` 1.7 % (10/575), `json_direct_carriers`
  8, `header_closure_over_50` 2, and app/detail closure budgets 113/61/83 → **111/59/81**.
  `check_build_budget.py` now requires a value-increase ADR to name the new value as a
  number-bounded token (rule 7.8); added rule 7.8, updated the `AGENTS.md` Architecture
  pointer, ADR 0098 and the quality-gates/architecture/project-overview current state;
  both modified specs keep 206 capabilities, 1 634 requirements and 4 769 scenarios, and
  scenario-map line shifts only; no production behavior, hot path, target, threshold or
  floor change. ADRs 96 → 97 and archived changes 384 → 385 at closeout.

- 2026-12-24: `retire-prometheus-exposition` landed (ADR 0100). Deleted the
  Prometheus renderer, exposition buffer, metrics HTTP server/front and unused
  latest-wins aggregator; `nexigen-metricsd` is history-only and opens no
  network listener. `MetricDaemonConfig` drops `bind_address`, `port`,
  `endpoint`, `enable_http` and `http_thread` (retired JSON keys ignored and
  never serialized). Metrics-daemon specs move to 4 requirements / 11
  scenarios; docs, fixtures, tidy/build-budget sample and active
  `nexigen-observe` planning artifacts align to history-only observation;
  `header_ratio` 1.363 → 1.366 with `public_headers` 575 unchanged (ADR 0100).
  No producer hot-path change, new public header, threshold or floor lowering.

- 2026-12-27: `encapsulate-loader-policy-configs` landed (ADR 0121, BREAKING
  source API). Converted the seven policy types and fourteen loader result
  type records to immutable classes with private storage, read-only accessors,
  nested builders and static `from_json`/`to_json` where provided; best-effort
  loaders now write through module-private `src/*/settings_staging.hpp`
  staging/friend helpers and callers/overrides use module-owned builders,
  `with_*` updates or apply helpers; `app::Settings` keeps shared tracing
  storage through `with_tracing`; bumped `quality/config-api.tsv` to
  `# config_api 3` (72 types, 258 rows, 0 raw members, 15 validated configs,
  7 policy types, 14 loader type records, 36 builders, 222 methods) and
  extended `cmake/check_config_api.py` with immutable role checks, qualified
  nested builder extraction and old-member-row rejection; capability
  `quality/config-api-immutability` (5 requirements, 20 scenarios), no public
  header/`source_cpp`/CLI/module/schema/platform-contract/runtime change.

- 2026-12-27: `retire-raw-config-api` landed (ADR 0120, BREAKING source
  API). Removed raw top-level construction config DTOs and compatibility
  overloads/parsers/wrappers across logging/metrics/tracing/chrono/com and raw
  supervision resolution; every validated config/settings type gains a nested
  `Builder` plus static validated `from_json`/`to_json`, settings factories and
  validated loaders. Bumped `quality/config-api.tsv` to `# config_api 2` with
  validated/builder/policy-option/loader-dto rows (51 types, 216 rows, 0 raw
  members, 15 validated types/builders, 23 headers) and extended
  `cmake/check_config_api.py` to extract builder methods and fail closed on
  raw types/overloads/shims/builder drift; all callers, tools, examples, tests
  and docs migrated, loader-DTO exception preserved, capability
  `quality/config-api-retirement` (5 requirements, 20 scenarios), no public
  header/`source_cpp`/CLI/module/schema/platform-contract/runtime change.

- 2026-12-27: `app-settings-validation` landed (ADR 0119). Added immutable
  `ValidatedSupervisionSettings` and `ValidatedAppSettings` plus factories in
  existing `include/nexigen/app/supervision_settings.hpp` and
  `include/nexigen/app/app_settings.hpp`, strict fail-closed
  `load_validated_supervision_settings`/`load_validated_app_settings` wrappers
  over preserved best-effort loaders, `resolve_supervision_channels` validated
  overload and startup consumption in `settings_bootstrap`/`Application`/
  `TelemetryCore`/`ApplicationSupervision`; `suite_telemetry_profile` keeps the
  documented best-effort exception; added module `app` rows and
  `MODULE_RULES["app"]` plus qualified nested type extraction to
  `quality/config-api.tsv`/`cmake/check_config_api.py`; capability
  `app/validated-settings` (5 requirements, 20 scenarios), ADR 0119 and
  `docs/agents/app-settings-validation.md`; no new public header, `source_cpp`,
  target, CLI, platform contract or schema row.

- 2026-12-27: `com-spool-config-validation` landed (ADR 0118). Added immutable
  `ValidatedTelemetrySpoolConfig` and `make_validated_telemetry_spool_config`
  backed by private `src/com/telemetry_spool_config_validation.hpp`;
  `TelemetrySpool::open` gains a validated overload while the raw overload
  delegates through the factory; execution-manager telemetry, logging/metrics
  sinks, metrics bridge, chronod, phmd, sm and tests migrate where natural;
  registered `telemetry-spool-config` schema with examples/profile/generated
  validator/field coverage; added module `com` rows and `MODULE_RULES["com"]`,
  capability `com/spool-config-api` (4 requirements, 16 scenarios), ADR 0118
  and `docs/agents/com-spool-config-api.md`; no new public header, `source_cpp`,
  CLI, platform contract or spool format change.

- 2026-12-27: `chrono-config-validation` landed (ADR 0117). Added immutable
  `ValidatedProviderConfig` and `ValidatedTimeBaseDaemonConfig` factories
  backed by private `src/chrono/chrono_config_validation.hpp` (nested
  `HardwareDomainConfig` validated with its parent); `Provider`,
  `TimeBasePublisher` and `nexigen-chronod` consume validated configs while raw
  overloads delegate compatibly; registered `chrono-provider-config` and
  `time-base-daemon-config` schemas with examples/profiles/generated
  validators/field coverage and legacy `core_mask` acceptance; added module
  `chrono` rows and `MODULE_RULES["chrono"]`, capability `chrono/config-api`
  (5 requirements, 20 scenarios), ADR 0117 and
  `docs/agents/chrono-config-api.md`; no new public header, `source_cpp`,
  CLI, platform contract or `chrono-config` schema change.

- 2026-12-27: `tracing-config-validation` landed (ADR 0116). Added immutable
  `ValidatedTracerProviderConfig`, `ValidatedTraceDaemonConfig` and
  `ValidatedComTraceSinkConfig` factories backed by private
  `src/tracing/tracing_config_validation.hpp`; `TracerProvider`,
  `ComTraceSink` and `nexigen-traced` consume validated configs while raw
  overloads delegate compatibly; registered `tracer-provider-config`,
  `trace-daemon-config` and `iceoryx2-trace-sink-config` schemas with
  examples/profiles/generated validators/field coverage; added module `tracing`
  rows and `MODULE_RULES["tracing"]`, capability `tracing/config-api`
  (5 requirements, 20 scenarios), ADR 0116 and
  `docs/agents/tracing-config-api.md`; no new public header, `source_cpp`,
  CLI, platform contract or `tracing-config` schema change.

- 2026-12-26: `config-api-guardrail` landed (ADR 0114). Replaced
  `quality/logging-config-api.tsv` and `cmake/check_logging_config_api.py`
  with unified `quality/config-api.tsv` (`# config_api 1`) and
  `cmake/check_config_api.py` (`MODULE_RULES` data table for nested/flat/
  removed-header/factory rules); migrated all 34 logging rows without loss;
  renamed fixture/CTests/runner entry to
  `tests/quality/config_api_gate_test.py`,
  `nexigen_config_api_gate`/`nexigen_config_api_gate_selftest` and
  `check_config_api`; added `quality/config-api` capability (4 requirements,
  16 scenarios), ADR 0114 and `docs/agents/config-api.md`; no runtime,
  header, `source_cpp`, CLI, schema or platform-contract change.

- 2026-12-26: `logging-config-encapsulation` landed (ADR 0112). Refactored
  public logger construction configs to compose `LoggerPolicyConfig`
  (in `logger_options.hpp`) and `FileLogPolicy` (in `rotation_config.hpp`),
  made `worker_thread`/`main_thread` the only canonical placement spec
  (removing `background_cpus`/`bg_cpu_affinity` and fallback helpers), merged
  the three config headers into their owning logger headers and moved
  cold-path bodies out of line. Public headers 580 → **577**, total 633 → 630;
  `public_headers` 580 → **577** and `header_ratio` 1.1417 → **1.1358**
  (577/508). Added `quality/logging-config-api.tsv`, strict gate
  `cmake/check_logging_config_api.py`, fixture suite and rule 7.9; legacy
  `background_cpus`/`bg_cpu_affinity` JSON keys map into canonical placement
  when no explicit CPUs are requested. No runtime behavior, defaults,
  `logging.json` schema, platform contract or JSON schema catalog change.
