# Architecture Decision Records

This directory is the append-only record of the project's architecture
decisions. Each `NNNN-slug.md` file is a historical record written when the
decision was made; all current records have status **Accepted**. Later ADRs may
amend or supersede earlier decisions, so use the map below to find the current
decision for a topic before reading individual records.

## Current decisions by area

- **Time base and telemetry:** [ADR 0001](0001-time-source-policy.md),
  [ADR 0006](0006-time-base-publication-substrate.md),
  [ADR 0002](0002-telemetry-handle-lifetime.md),
  [ADR 0003](0003-telemetry-diagnostics.md),
  [ADR 0074](0074-canview-default-timebase.md).
- **Observability and application identity:**
  [ADR 0004](0004-app-id-identity.md),
  [ADR 0005](0005-observability-embedding.md),
  [ADR 0097](0097-retire-legacy-sink-aliases.md),
  [ADR 0100](0100-retire-prometheus-exposition.md),
  [ADR 0101](0101-metrics-observable-labels.md).
- **Modules and layering:**
  [ADR 0015](0015-module-layering.md),
  [ADR 0017](0017-link-graph-gate.md),
  [ADR 0019](0019-module-surface.md),
  [ADR 0024](0024-core-runtime-module.md),
  [ADR 0026](0026-runtime-namespace.md),
  [ADR 0037](0037-diagnostics-as-leaf-module.md),
  [ADR 0045](0045-contracts-core-only.md),
  [ADR 0075](0075-shrink-module-namespace-exceptions.md),
  [ADR 0076](0076-layering-review-rules-gate.md).
- **Public and install surface:**
  [ADR 0020](0020-install-public-surface.md),
  [ADR 0021](0021-shim-retirement.md),
  [ADR 0023](0023-public-surface-consolidation.md),
  [ADR 0051](0051-definitions-support-registry.md),
  [ADR 0077](0077-public-surface-and-definitions-shrink.md),
  [ADR 0082](0082-public-installable-closeout.md),
  [ADR 0086](0086-public-surface-wave2.md).
- **Compile surface and header cost:**
  [ADR 0018](0018-application-compile-surface.md),
  [ADR 0022](0022-custom-policy-definitions.md),
  [ADR 0030](0030-header-cost-metrics.md),
  [ADR 0036](0036-narrow-wide-headers.md),
  [ADR 0046](0046-decompose-exec.md),
  [ADR 0047](0047-app-compile-surface-wave2.md),
  [ADR 0050](0050-metrics-meter-compile-surface.md),
  [ADR 0053](0053-synchro-header-compile-surface.md),
  [ADR 0059](0059-compile-surface-wave3.md),
  [ADR 0062](0062-compile-surface-wave4.md),
  [ADR 0065](0065-compile-surface-wave5.md),
  [ADR 0079](0079-compile-surface-wave6.md),
  [ADR 0088](0088-logging-producer-header-split.md),
  [ADR 0089](0089-header-size-cost-budget.md),
  [ADR 0092](0092-suite-platform-orchestration-headers.md).
- **JSON and serialization:**
  [ADR 0016](0016-json-free-vocabulary.md),
  [ADR 0031](0031-json-out-of-line-core.md),
  [ADR 0032](0032-json-out-of-line-modules.md),
  [ADR 0035](0035-json-out-of-line-wave-4.md).
- **Transport, hardware and COM:**
  [ADR 0008](0008-hardware-domain-access-seam.md),
  [ADR 0025](0025-com-compiled-units.md),
  [ADR 0048](0048-com-rtti-mode.md),
  [ADR 0136](0136-com-transport-backend-seam.md),
  [ADR 0140](0140-bundle-iceoryx2-private-config.md).
- **Platform support and build profiles:**
  [ADR 0141](0141-platform-support-and-build-profiles.md).
- **CANopen, CAN and wire vocabulary:**
  [ADR 0028](0028-canopen-decoders.md),
  [ADR 0040](0040-wire-can-vocabulary.md),
  [ADR 0043](0043-wire-schema-layout.md).
- **Measurement and performance:**
  [ADR 0038](0038-latency-measurement.md),
  [ADR 0039](0039-latency-budget.md),
  [ADR 0060](0060-measurement-protocol.md),
  [ADR 0073](0073-logging-latency-gate-25ns.md),
  [ADR 0078](0078-compile-measurement-calibration.md),
  [ADR 0137](0137-release-bar-evidence-calibration.md).
- **Quality gates, coverage and test cycle:**
  [ADR 0010](0010-honest-coverage-baseline.md),
  [ADR 0041](0041-honest-tidy-baseline.md),
  [ADR 0049](0049-build-budget-governance.md),
  [ADR 0057](0057-viewer-coverage-tiers.md),
  [ADR 0061](0061-test-architecture-hygiene.md),
  [ADR 0063](0063-coverage-debt-wave3.md),
  [ADR 0064](0064-scenario-traceability-wave1.md),
  [ADR 0067](0067-disambiguate-scenario-headings.md),
  [ADR 0068](0068-test-cycle-performance.md),
  [ADR 0072](0072-scenario-traceability-wave4.md),
  [ADR 0080](0080-test-cycle-critical-path.md),
  [ADR 0083](0083-scenario-traceability-wave5.md),
  [ADR 0085](0085-scenario-traceability-wave6.md),
  [ADR 0087](0087-scenario-traceability-soundness.md),
  [ADR 0091](0091-risk-based-traceability.md),
  [ADR 0093](0093-traceability-floor-ratchet.md),
  [ADR 0094](0094-coverage-debt-wave4.md),
  [ADR 0102](0102-privileged-tool-boundary.md),
  [ADR 0138](0138-test-cycle-budget-triage.md).
- **Documentation and records:**
  [ADR 0042](0042-architecture-facts-parity.md),
  [ADR 0071](0071-archive-facts-static-gate.md),
  [ADR 0081](0081-docs-truth-adr-index-and-concise-requirements.md),
  [ADR 0084](0084-specifications-and-requirements-closeout.md),
  [ADR 0134](0134-documentation-record-integrity.md),
  [ADR 0135](0135-repair-record-integrity-closeout.md).
- **Tools and viewers:**
  [ADR 0027](0027-viewer-common.md),
  [ADR 0029](0029-canmon-decode.md),
  [ADR 0044](0044-can-tool-support.md),
  [ADR 0052](0052-hub-http-server-decompose.md),
  [ADR 0054](0054-canview-window-decompose.md),
  [ADR 0055](0055-logview-window-decompose.md),
  [ADR 0056](0056-viewer-ui-convergence.md).

## ADR index

| ADR | Title | Status | Area |
|---|---|---|---|
| [0001](0001-time-source-policy.md) | Time source policy for telemetry and recorded data | Accepted | Time base |
| [0002](0002-telemetry-handle-lifetime.md) | Telemetry handle lifetime spans the Infrastructure object | Accepted | Telemetry |
| [0003](0003-telemetry-diagnostics.md) | Telemetry diagnostics channel | Accepted | Telemetry |
| [0004](0004-app-id-identity.md) | Application identity is a manifest-driven 16-byte code | Accepted | Application identity |
| [0005](0005-observability-embedding.md) | Observability is embedded by the runtime, not the core | Accepted | Observability |
| [0006](0006-time-base-publication-substrate.md) | Time base publication substrate and canonical scale | Accepted | Time base |
| [0007](0007-estimation-regimes.md) | Two estimation regimes for domain coefficients | Accepted | Time base |
| [0008](0008-hardware-domain-access-seam.md) | Hardware domain access seam | Accepted | Hardware |
| [0010](0010-honest-coverage-baseline.md) | Honest coverage baseline and the one sanctioned floor decrease | Accepted | Quality gates |
| [0011](0011-com-branch-baseline.md) | `com` branch coverage starts at the measured baseline | Accepted | Quality gates |
| [0012](0012-clang-tidy-baseline.md) | clang-tidy starts from an expiring baseline | Accepted | Quality gates |
| [0013](0013-remaining-module-floors.md) | The remaining module floors and their dated targets | Accepted | Quality gates |
| [0014](0014-hardware-tool-glue-floor.md) | The `tools-hw` bucket, its measured floor and dated target | Accepted | Quality gates |
| [0015](0015-module-layering.md) | Module layering gate and the shared `contracts` module | Accepted | Modules and layering |
| [0016](0016-json-free-vocabulary.md) | JSON-free core vocabulary and the listed-header gate | Accepted | Compile surface |
| [0017](0017-link-graph-gate.md) | Link-graph gate and the all-options-on model | Accepted | Modules and layering |
| [0018](0018-application-compile-surface.md) | Application compile surface | Accepted | Compile surface |
| [0019](0019-module-surface.md) | Header ownership, per-module build files and module subdivisions | Accepted | Modules and layering |
| [0020](0020-install-public-surface.md) | The installed public surface is the package contract | Accepted | Public and install surface |
| [0021](0021-shim-retirement.md) | A compatibility shim is a recorded, dated measure | Accepted | Public and install surface |
| [0022](0022-custom-policy-definitions.md) | Custom policies are delivered as a definitions-support header | Accepted | Public and install surface |
| [0023](0023-public-surface-consolidation.md) | The installed public surface is demoted by signature, with hot-path exceptions | Accepted | Public and install surface |
| [0024](0024-core-runtime-module.md) | A `runtime` module between `core` vocabulary and its users | Accepted | Modules and layering |
| [0025](0025-com-compiled-units.md) | Compiled `com` vocabulary and the transport split | Accepted | Transport and COM |
| [0026](0026-runtime-namespace.md) | The runtime module owns `nexigen::runtime` | Accepted | Modules and layering |
| [0027](0027-viewer-common.md) | The shared viewer layer (`tools/viewer-common`) | Accepted | Tools and viewers |
| [0028](0028-canopen-decoders.md) | CANopen decoders belong to the CANopen module | Accepted | CANopen and CAN |
| [0029](0029-canmon-decode.md) | `canmon` gains an opt-in CANopen decode mode | Accepted | Tools and viewers |
| [0030](0030-header-cost-metrics.md) | Header cost metrics: the ratio becomes a reference; JSON reach and closure carry the targets | Accepted | Compile surface |
| [0031](0031-json-out-of-line-core.md) | Out-of-line JSON for the core vocabulary | Accepted | JSON and serialization |
| [0032](0032-json-out-of-line-modules.md) | Out-of-line JSON for the module vocabulary | Accepted | JSON and serialization |
| [0033](0033-json-out-of-line-wave-2.md) | Out-of-line JSON wave 2: tracing, metrics, synchro, app | Accepted | JSON and serialization |
| [0034](0034-json-out-of-line-wave-3.md) | Out-of-line JSON wave 3: hw, recorder, logging, hub, phm, contracts | Accepted | JSON and serialization |
| [0035](0035-json-out-of-line-wave-4.md) | Out-of-line JSON wave 4: core, sm, runtime, diagnostics | Accepted | JSON and serialization |
| [0036](0036-narrow-wide-headers.md) | Narrowing the wide header set: mechanical and structural cuts | Accepted | Compile surface |
| [0037](0037-diagnostics-as-leaf-module.md) | `diagnostics` stays a leaf public module | Accepted | Modules and layering |
| [0038](0038-latency-measurement.md) | Latency measurement: five pinned scenarios, a versioned artifact and no budget yet | Accepted | Measurement |
| [0039](0039-latency-budget.md) | Latency budget: the measured baseline becomes a failing gate | Accepted | Measurement |
| [0040](0040-wire-can-vocabulary.md) | CAN wire vocabulary in a rank-1 `wire` module | Accepted | CANopen and CAN |
| [0041](0041-honest-tidy-baseline.md) | The clang-tidy baseline is pinned, counted and shrink-only | Accepted | Quality gates |
| [0042](0042-architecture-facts-parity.md) | Architecture facts parity in docs and README | Accepted | Documentation and records |
| [0043](0043-wire-schema-layout.md) | POD schema-layout vocabulary in `wire::schema` | Accepted | CANopen and CAN |
| [0044](0044-can-tool-support.md) | Tool-only CAN support in `tools/can-support` | Accepted | Tools and viewers |
| [0045](0045-contracts-core-only.md) | Core-only rank-1 `contracts` and COM-gated readiness reporter | Accepted | Modules and layering |
| [0046](0046-decompose-exec.md) | `exec` sub-area targets, out-of-line tracker, split runtime TUs and `TelemetryCore` declaration surface | Accepted | Compile surface |
| [0047](0047-app-compile-surface-wave2.md) | Policy declaration surfaces, split `ApplicationImpl`, and optional application definitions | Accepted | Compile surface |
| [0048](0048-com-rtti-mode.md) | Build-mode-wide RTTI policy for COM builds | Accepted | Transport and COM |
| [0049](0049-build-budget-governance.md) | Baseline-backed build-budget governance | Accepted | Quality gates |
| [0050](0050-metrics-meter-compile-surface.md) | Metrics meter/provider declaration surfaces and installed `metrics/detail/meter_impl.hpp` | Accepted | Compile surface |
| [0051](0051-definitions-support-registry.md) | Single definitions-support registry | Accepted | Public and install surface |
| [0052](0052-hub-http-server-decompose.md) | Hub HTTP server decomposition into router, SSE hub and transport seams | Accepted | Tools and viewers |
| [0053](0053-synchro-header-compile-surface.md) | Synchro header declaration surfaces and installed `synchro/detail/*_impl.hpp` | Accepted | Compile surface |
| [0054](0054-canview-window-decompose.md) | Canview GUI window decomposition into private UI modules | Accepted | Tools and viewers |
| [0055](0055-logview-window-decompose.md) | Logview GUI window decomposition into private UI modules | Accepted | Tools and viewers |
| [0056](0056-viewer-ui-convergence.md) | Viewer UI convergence: shared pane descriptor and process-time helper | Accepted | Tools and viewers |
| [0057](0057-viewer-coverage-tiers.md) | Canonical viewer-enabled COM coverage tier and coverage tiers | Accepted | Quality gates |
| [0058](0058-coverage-debt-wave2.md) | Coverage debt wave 2 — tools-hw, hw, COM and com-viewers closure | Accepted | Quality gates |
| [0059](0059-compile-surface-wave3.md) | Compile surface wave 3 — out-of-line inline diagnostic JSON delegation | Accepted | Compile surface |
| [0060](0060-measurement-protocol.md) | Measurement protocol — deterministic graph metrics decide, hardened timing corroborates | Accepted | Measurement |
| [0061](0061-test-architecture-hygiene.md) | Test architecture hygiene — COM test split, product-only coverage, flake root causes | Accepted | Quality gates |
| [0062](0062-compile-surface-wave4.md) | Compile surface wave 4 — app/synchro/exec support declaration surfaces | Accepted | Compile surface |
| [0063](0063-coverage-debt-wave3.md) | Coverage debt wave 3 — COM app, dated file targets and COM residual triage | Accepted | Quality gates |
| [0064](0064-scenario-traceability-wave1.md) | Scenario traceability wave 1 — truthful annotations and staged module floors | Accepted | Quality gates |
| [0065](0065-compile-surface-wave5.md) | Compile surface wave 5 — time-trace audit, compiled runtime/support boundaries and public closure floor | Accepted | Compile surface |
| [0066](0066-scenario-traceability-wave2.md) | Scenario traceability wave 2 — four capabilities bound truthfully and staged module floors raised | Accepted | Quality gates |
| [0067](0067-disambiguate-scenario-headings.md) | Disambiguate duplicate scenario headings and complete wave-2 bindings | Accepted | Quality gates |
| [0068](0068-test-cycle-performance.md) | Test-cycle performance and report-only wall-time budgets | Accepted | Quality gates |
| [0069](0069-scenario-traceability-wave3.md) | Scenario traceability wave 3 — four more capabilities bound truthfully and staged module floors raised | Accepted | Quality gates |
| [0070](0070-mutation-wave1.md) | Mutation wave 1 — behavior tests and raised module floors | Accepted | Quality gates |
| [0071](0071-archive-facts-static-gate.md) | Archive facts enforced by the normal static gate | Accepted | Documentation and records |
| [0072](0072-scenario-traceability-wave4.md) | Scenario traceability wave 4 — four capabilities bound truthfully, tool-local test scan and staged module floors raised | Accepted | Quality gates |
| [0073](0073-logging-latency-gate-25ns.md) | Logging latency gate is 25 ns on dedicated hardware | Accepted | Measurement |
| [0074](0074-canview-default-timebase.md) | Canview default timebase matches the viewer specification | Accepted | Time base |
| [0075](0075-shrink-module-namespace-exceptions.md) | Shrink module namespace exceptions with owning-module headers | Accepted | Modules and layering |
| [0076](0076-layering-review-rules-gate.md) | Mechanize the objective reviewed layering rules | Accepted | Modules and layering |
| [0077](0077-public-surface-and-definitions-shrink.md) | Shrink public-surface and definitions-support registries | Accepted | Public and install surface |
| [0078](0078-compile-measurement-calibration.md) | Compile-measurement calibration (sample paths, compiler-free check, fresh baselines) | Accepted | Measurement |
| [0079](0079-compile-surface-wave6.md) | Compile-surface wave 6 — CAN bridge declaration surfaces | Accepted | Compile surface |
| [0080](0080-test-cycle-critical-path.md) | Test-cycle critical path (scheduling, gate runner, integration fixture) | Accepted | Quality gates |
| [0081](0081-docs-truth-adr-index-and-concise-requirements.md) | Docs truth, ADR index and concise requirement text | Accepted | Documentation and records |
| [0082](0082-public-installable-closeout.md) | Public and installable surface closeout | Accepted | Public and install surface |
| [0083](0083-scenario-traceability-wave5.md) | Scenario traceability wave 5 — four capabilities bound truthfully and staged module floors raised | Accepted | Quality gates |
| [0084](0084-specifications-and-requirements-closeout.md) | Specifications and requirements closeout — authority-bound spec truth and compiler-free consistency test | Accepted | Documentation and records |
| [0085](0085-scenario-traceability-wave6.md) | Scenario traceability wave 6 — recorder capture, logging settings, CANopen core and viewer bound truthfully | Accepted | Quality gates |
| [0086](0086-public-surface-wave2.md) | Public-surface wave 2 — retire six helper rows and lower the public header ceiling to 549 | Accepted | Public and install surface |
| [0087](0087-scenario-traceability-soundness.md) | Scenario traceability soundness — static owner resolution, validated CI evidence and a read-only map gate | Accepted | Quality gates |
| [0088](0088-logging-producer-header-split.md) | Logging producer header split — move the anti-spam controller into `spam_shard_state.hpp` | Accepted | Compile surface |
| [0089](0089-header-size-cost-budget.md) | Header-size cost budget — shrink-only registry and closure rows | Accepted | Compile surface |
| [0090](0090-header-size-budget-zero.md) | Header-size budget zero — split the two oversized headers | Accepted | Compile surface |
| [0091](0091-risk-based-traceability.md) | Risk-based traceability — per-capability tiers, floors and dated targets | Accepted | Quality gates |
| [0092](0092-suite-platform-orchestration-headers.md) | Nested sink-settings headers raise the public-header ceiling | Accepted | Compile surface |
| [0093](0093-traceability-floor-ratchet.md) | Traceability floor ratchet — raise measured floors and lock per-capability baselines | Accepted | Quality gates |
| [0094](0094-coverage-debt-wave4.md) | Coverage debt wave 4 — close baseline coverage gates and raise measured floors | Accepted | Quality gates |
| [0095](0095-test-size-budget.md) | Test source size budget — shrink-only registry, rule 7.7 and split of the two largest suites | Accepted | Quality gates |
| [0096](0096-test-suites-wave2.md) | Test suites wave 2 — split the next four suites, ceiling 13 → 9 and `tier:low` floor correction | Accepted | Quality gates |
| [0097](0097-retire-legacy-sink-aliases.md) | Retire legacy sink aliases — single nested settings schema and rejection diagnostics | Accepted | Observability |
| [0098](0098-public-surface-wave3.md) | Public-surface wave 3 — remove contract aliases, demote internal exec headers and require value-named ceiling ADRs | Accepted | Compile surface |
| [0099](0099-stale-traceability-floor-gate.md) | Stale traceability floor gate — fail `--check` on stale floors and raise deterministically with `--update-floors` | Accepted | Quality gates |
| [0100](0100-retire-prometheus-exposition.md) | Retire Prometheus exposition — history-only metrics daemon | Accepted | Observability |
| [0101](0101-metrics-observable-labels.md) | Metrics observable labels — bounded labels, ObservableCounter, gap metadata and format 4 | Accepted | Observability |
| [0102](0102-privileged-tool-boundary.md) | Privileged-tool boundary — registered opt-in read-only tools | Accepted | Quality gates |
| [0103](0103-metrics-bridge-manifest-header.md) | Metrics bridge manifest header — public `MetricsBridgeConfig` | Accepted | Observability |
| [0104](0104-platform-contracts-compatibility.md) | Platform contracts compatibility — registry, version markers and baseline gate | Accepted | Quality gates |
| [0105](0105-host-metric-catalog.md) | Host metric catalog — versioned registry, source extraction and compatibility gate | Accepted | Observability |
| [0106](0106-host-facts-layer.md) | Host facts layer — shared read-only procfs/sysfs collection and canonical registry | Accepted | Observability |
| [0107](0107-json-schema-contracts.md) | External JSON schema contracts — versioned catalog, golden examples and compatibility gate | Accepted | Quality gates |
| [0108](0108-coverage-debt-wave5.md) | Coverage debt wave 5 — close archived-change floor debt and raise measured floors | Accepted | Quality gates |
| [0109](0109-json-schema-conformance.md) | JSON schema conformance — generated C++ descriptors, shared validation engine and real-emitter probes | Accepted | Quality gates |
| [0110](0110-json-schema-production-validation.md) | JSON schema production validation — private generated validators, parser integration and field coverage | Accepted | Quality gates |
| [0111](0111-json-schema-enforcement.md) | JSON schema enforcement — declared profiles, consumed validation and generated normalizers | Accepted | Quality gates |
| [0112](0112-logging-config-api.md) | Logging config API — nested policies, canonical placement and field registry | Accepted | Observability |
| [0113](0113-validated-logger-config.md) | Validated logger config — parse-don't-validate construction and registered config schemas | Accepted | Observability |
| [0114](0114-config-api-guardrail.md) | Unified config API guardrail — multi-module registry and data-driven gate | Accepted | Quality gates |
| [0115](0115-metrics-config-api.md) | Metrics config API — validated construction, capacity policy and registered schemas | Accepted | Observability |
| [0116](0116-tracing-config-api.md) | Tracing config API — validated construction, centralized invariants and registered schemas | Accepted | Observability |
| [0117](0117-chrono-config-api.md) | Chrono config API — validated construction, centralized invariants and registered schemas | Accepted | Observability |
| [0118](0118-com-spool-config-api.md) | COM spool config API — validated construction, centralized invariants and registered schema | Accepted | Observability |
| [0119](0119-app-settings-validation.md) | App settings validation — immutable validated app/supervision settings, strict fail-closed boundary and preserved best-effort loaders | Accepted | Observability |
| [0120](0120-retire-raw-config-api.md) | Retire raw construction config API — nested builders, validated JSON/settings factories and guardrail v2 | Accepted | Observability |
| [0121](0121-encapsulate-loader-policy-configs.md) | Encapsulate policy and loader configs — immutable policy/loader snapshots, private staging and guardrail v3 | Accepted | Observability |
| [0122](0122-compress-public-surface.md) | Compress public surface — 77-header consolidation, PCH demotion, net-shrink rule and lowered budget (ADR 0122) | Accepted | Quality gates |
| [0123](0123-shared-json-schema-runtime.md) | Shared private JSON-schema validation runtime — one compiled core engine, compact generated tables/wrappers and versioned profile contract (ADR 0123) | Accepted | Quality gates |
| [0124](0124-split-test-suites-wave3.md) | Test suites wave 3 — split the final nine suites and retire the test-size registry to `# ceiling 0` (ADR 0124) | Accepted | Quality gates |
| [0125](0125-quality-gates-doc-parity.md) | Quality-gates numeric summary parity — generated region, fail-closed gate, stale prose sync and `initial_spec/` retirement (ADR 0125) | Accepted | Quality gates |
| [0126](0126-compiled-schema-data.md) | Compiled generated schema data — declaration-only owner headers, paired compiled units, manifest v3 and 800/8 000 ceilings (ADR 0126) | Accepted | Quality gates |
| [0127](0127-tooling-closeout-efficiency.md) | Tooling closeout efficiency — bounded JSON-contract generator modules, split compiled-data tests and append-only archive-fact corrections ledger (ADR 0127) | Accepted | Quality gates |
| [0128](0128-critical-traceability-closure.md) | Critical traceability closure — all 941 unbound critical scenarios bound, permanent 100 % critical risk policy, closure fixtures and ADR 0128 | Accepted | Quality gates |
| [0129](0129-quick-architecture-hygiene.md) | Quick architecture hygiene — single `_ident` owner, shared chrono fault hook, current risk reasons and factual docs/TODO cleanup (ADR 0129) | Accepted | Quality gates |
| [0130](0130-retire-low-risk-public-surface.md) | Retire low-risk public-surface exceptions — fold event-time helpers/tracker into existing headers, demote synchro sync_faults and lower ceilings to 497 | Accepted | Public and install surface |
| [0131](0131-close-public-surface-exceptions.md) | Close public-surface exceptions — fold COM error mapping, consolidate chrono math, promote JSON named namespaces and reach zero rows | Accepted | Public and install surface |
| [0132](0132-close-wide-header-closures.md) | Close wide header closures — trim app facade/event includes, encapsulate iceoryx2 logger config and lower `header_closure_over_50` to zero | Accepted | Public and install surface |
| [0133](0133-retire-nexigen-hub.md) | Retire `nexigen-hub` module, tool and orphan HTTP parser/fuzz target; lower public surface to 480 and record ADR-backed ratchet-row retirement | Accepted | Public and install surface |
| [0134](0134-documentation-record-integrity.md) | Documentation record integrity — restore archived baseline, clean and validate archive-fact ledger successors, synchronize active prose | Accepted | Documentation and records |
| [0135](0135-repair-record-integrity-closeout.md) | Repair record-integrity closeout — restore archived `docs-record-integrity` baseline, fix post-archive modified-only guard, final facts | Accepted | Documentation and records |
| [0136](0136-com-transport-backend-seam.md) | COM transport backend seam — transport-free public facade, private compile-time-selected backend SPI and non-production stub | Accepted | Transport, hardware and COM |
| [0137](0137-release-bar-evidence-calibration.md) | Release-bar evidence calibration — refreshed 48-header report, compiler-free gate/sample-count guard and active-record sync | Accepted | Quality gates |
| [0138](0138-test-cycle-budget-triage.md) | Test-cycle budget triage and scheduling refresh — packaging lock removal, probe isolation, CAN affinity fix and fresh report-only ceilings | Accepted | Quality gates |
| [0139](0139-com-telemetry-neutral-names.md) | COM-neutral telemetry names — `Com*` clean break, `sinks.com` v2 dialect with retired-key rejection and frozen sink-config schema IDs | Accepted | Observability |
| [0140](0140-bundle-iceoryx2-private-config.md) | Bundle iceoryx2 privately — installed self-contained COM backend, private archives/licenses, CMake 3.28 and remaining static-link trade-off | Accepted | Transport, hardware and COM |
| [0141](0141-platform-support-and-build-profiles.md) | Platform support tiers and build profiles — Tier 1 Linux x86-64, Tier 2 Linux ARM64 experimental, Base/Full/Stub profiles and synchronized config map | Accepted | Platform support |
| [0142](0142-standard-traceability-closure.md) | Standard traceability closure — 39 zero-floor capabilities / 658 scenarios bound, CMake-indexed tool-local scanner and raised standard floors | Accepted | Quality gates |
| [0143](0143-decompose-tool-monoliths.md) | Decompose tool monoliths — six >1,300-line tool units split into private seams with tool-private runtime targets, lower `header_ratio` and migrated coverage/tidy floors | Accepted | Quality gates |
| [0144](0144-split-phmd-supervision.md) | Split phmd supervision — 931-line `phmd_supervision.cpp` divided into status/recovery/claims/fault-recovery private units with lower `header_ratio` and remapped tidy baseline | Accepted | Quality gates |
| [0145](0145-decompose-tool-monoliths-wave2.md) | Decompose tool monoliths wave 2 — eight ≥850-line tool units split into private seams, `nexigen_sm_runtime`, lower `header_ratio` and remapped tidy baseline | Accepted | Quality gates |
| [0146](0146-standard-residual-traceability-closure.md) | Standard residual traceability closure — 14 capabilities / 250 residual scenarios bound, closed-standard target 100 % policy, semantic audit and guardrail fixtures | Accepted | Quality gates |
| [0147](0147-low-tier-quality-traceability-closure.md) | Low-tier quality traceability closure — 20 capabilities / 371 residual scenarios bound, shared guardrail and ratcheted floors | Accepted | Quality gates |
