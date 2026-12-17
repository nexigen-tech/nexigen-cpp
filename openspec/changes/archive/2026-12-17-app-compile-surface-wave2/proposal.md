# Proposal

## Why

The remaining top compile-cost headers are all in `app` (`quality/header-cost.tsv`,
2026-12-16, GCC 15.2, release flags, standalone include):

| Header | Median / p95 | Project closure |
|---|---:|---:|
| `app/detail/application_impl_definitions.hpp` | 4212.0 / 4699.1 ms | 196 |
| `app/policies/iceoryx2_policy.hpp` | 4005.8 / 4022.5 ms | 140 |
| `app/detail/application_impl.hpp` | 3808.5 / 4093.8 ms | 153 |

`app/policies/console_policy.hpp` and `file_policy.hpp` also have closure 116 (about 2.5 s
each), `null_policy.hpp` 88 and `policies.hpp` 129. Five of the eleven public headers whose
closure exceeds 50 are policy headers, and `header_closure_over_50 = 11`:
`iceoryx2_policy.hpp`, `policies.hpp`, `file_policy.hpp`, `console_policy.hpp` and
`null_policy.hpp`. `iceoryx2_policy.hpp` additionally includes `<nlohmann/json.hpp>` for its
inline template JSON pair, making every consumer parse the full JSON parser even when it never
serializes a policy.

The root causes are structural rather than incidental:

- **Policy headers are implementation headers.** Each policy header includes its concrete
  logger, metric sink, trace sink and settings headers (for `iceoryx2_policy.hpp`: 64-closure
  logger, 40-closure metric sink, 36-closure trace sink, 35-closure meter, 49-closure tracing
  settings and the full JSON parser) just to declare a stateless struct with three static
  hooks. `policies.hpp` therefore drags all three COM-free policy implementations into every
  consumer.
- **`application_impl.hpp` still carries all runtime bodies and state.** `Application<Policy>`
  is already a declaration surface (ADR 0018), but its compiled body header
  `detail/application_impl.hpp` defines every method inline and includes
  `application_events.hpp` (57 closure), concrete metrics instruments
  (`counter`/`gauge`/`explicit_histogram`/`meter`), `embedded_time_base.hpp`,
  `app_settings.hpp`, supervision, event consumer set and transport node. The definitions
  umbrella `application_impl_definitions.hpp` is the union of that header and
  `telemetry_core_impl.hpp` (126 closure), reaching closure 196 and 4.7 s p95.
- The `app/compile-surface` split pattern (ADR 0018/0022/0046) already solved this for
  `Application` and `TelemetryCore`: public declaration surface + installed definitions
  support + compiled built-in instantiations. The same pattern has not yet been applied to
  the policy headers or to the `ApplicationImpl` body, and the policy headers still inline the
  template JSON pair that ADR 0032 explicitly allows for templates.

The result is an architectural inconsistency: the facade is cheap (25 closure), but the
policy/definitions headers a consumer includes to *use* the facade cost 3–10× more than the
facade itself. This change applies the established declaration-surface pattern to the heavy
`app` headers without adding a module, rank or public header.

## What Changes

- **Policy headers become declaration surfaces with installed definitions support.**
  `app/policies/{console,file,null,iceoryx2}_policy.hpp` and `policies.hpp` keep the same
  public paths, policy structs, nested aliases, static hook declarations, `to_string`,
  formatter and JSON declarations, but no longer include concrete logger/sink/settings or
  `<nlohmann/json.hpp>` implementation headers. Shared forward declarations live in
  `app/policies/policies.hpp` (with justified module-namespace rows for `logging`, `metrics`,
  `tracing`). COM-free policy hook definitions move to installed support
  `app/detail/policies_impl.hpp`; COM-gated Iceoryx2 hook/node/template-JSON definitions move
  to installed support `app/detail/iceoryx2_policy_impl.hpp` (including the parser and the
  shared-node provider). The library's built-in policy/telemetry units include the support
  headers; tests/examples/packaging consumers that call hooks, serialize policies or
  `static_assert(TelemetryCorePolicy<...>)` include the support header they need. Policy
  behavior, diagnostics, formatters and JSON output stay byte-identical.
- **Split `ApplicationImpl` into a declaration surface and optional definitions.**
  `app/detail/application_impl.hpp` declares `ApplicationImpl<Policy>` over an opaque
  `std::unique_ptr<detail::ApplicationImplState<Policy>>` (declaration surface, closure ≤ 50).
  The state/body lives in `app/detail/application_impl_state.hpp`; core definitions
  (`application_impl_definitions.hpp`) keep the lifecycle/bootstrap/run/shutdown/supervision
  surface without pulling event transport or concrete metric instrument headers; instrument
  methods move to installed `app/detail/application_instruments_definitions.hpp`; event
  definitions remain in the public `app/application_events.hpp`. Built-in library units include
  all definitions headers they instantiate; custom policies include core plus only the optional
  definitions header(s) they use (`application_instruments_definitions.hpp` for
  `counter`/`gauge`/`histogram`, `application_events.hpp` for `subscribe`/`publish`).
- **Update the compile-surface metadata and tests.** Add `cmake/header-closure-budget.tsv` rows
  for the policy declaration surfaces, `application_impl.hpp`, `application_impl_definitions.hpp`,
  `application_instruments_definitions.hpp` and the policy support headers; update
  `cmake/module-namespace-exceptions.tsv`, packaging allowlist/smoke test (eight documented
  `app/detail/` support files), CMake ownership/install lists, compile-surface probes and
  custom-policy tests/consumers/examples; re-measure `quality/header-cost.tsv` and lower the
  shrink-only `quality/build-budget.tsv` ceilings (`header_closure_over_50` 11 -> 6,
  `json_direct_carriers` 17 -> 16, `json_reach_share` measured lower; public headers stay
  567; app headers 33 -> 37; total headers 612 -> 616 = 567 public + 49 detail; source cpp
  count unchanged if no compiled unit is added). Add ADR 0047 with the before/after prototype
  table, update architecture facts/docs/GLOSSARY if terminology changes, and sync the
  `app/compile-surface` spec.

No new public header, module, rank, edge or public API is added. `header_closure_over_50`
drops from 11 to 6 (only the three `synchro` headers, `logging/iceoryx2_logger.hpp`,
`hw/can/com/virtual_can_driver.hpp` and `app/application_events.hpp` remain above 50).

## Capabilities

### Modified Capabilities

- `app/compile-surface`: policy headers are declaration surfaces with installed definitions
  support and closure/JSON budgets; `application_impl.hpp` is a declaration surface with core
  and optional definitions support; the documented definitions-support set grows from four to
  eight `app/detail/` headers; built-in/custom policy and Application behavior stays unchanged.

## Impact

- **Files:** `include/nexigen/app/policies/{policies,console_policy,file_policy,null_policy,
  iceoryx2_policy}.hpp`, new `include/nexigen/app/detail/{policies_impl,iceoryx2_policy_impl,
  application_impl_state,application_instruments_definitions}.hpp`,
  `include/nexigen/app/detail/{application_impl,application_impl_definitions}.hpp`,
  `include/nexigen/app/application_events.hpp` (docs/comments), `src/app/*` CMake/support
  includes and library instantiation units, `tests/app/{policies_test,policies_com_test,
  app_runtime_test,app_test_support.hpp}`, `tests/app/compile_surface/*`, examples/packaging
  consumers, `tests/CMakeLists.txt`, `tests/packaging/{smoke_test.sh,consumer/*}`,
  `cmake/{header-closure-budget.tsv,module-namespace-exceptions.tsv,header-cost-sample.txt}`,
  `quality/{build-budget.tsv,header-cost.tsv}`, generated facts regions and module tables
  (`app` 37 headers, total 616/567/49), `docs/architecture.md`, `docs/agents/architecture-rules.md`
  (rule 3.6 support list), `docs/agents/quality-gates.md`, `docs/adr/0047-*.md`,
  `CHANGELOG.md`.
- **Gates:** `check_header_closure`, `check_build_budget`, `check_module_namespace`,
  `check_public_surface` (567), `check_layering`/`check_link_graph` (no new edges/targets),
  `check_detail_privacy`, `check_header_prints`, packaging smoke COM/COM-free, `check_vocabulary`,
  `check_complexity` (CCN ≤ 15), `check_architecture_docs`, `check_traceability`,
  `openspec validate app-compile-surface-wave2 --strict`.
- **Performance / latency / memory:** no runtime behavior change; cold-path `Application` and
  policy hooks keep the same order/allocation profile; no hot-path code touched. Compile cost:
  measured standalone include median/p95 for the top three app headers must fall materially
  (targets after prototype: `application_impl.hpp` ≥ 50 % median reduction, `iceoryx2_policy.hpp`
  ≥ 60 %, `application_impl_definitions.hpp` ≥ 15 %; closure targets in the spec) and no sampled
  header may regress.
- **Risk:** splitting definitions support can break custom-policy TUs that omit a newly optional
  feature header; docs/spec/packaging/negative/link probes must make the omission diagnosable
  and every example/test/consumer updated in the same change. A prototype must confirm the
  declaration-surface forward declarations compile across all policy include orders before
  budgets are committed; `telemetry_core_impl.hpp` (126 closure) remains the irreducible floor
  of custom `Application`/`TelemetryCore` definitions and is a separate follow-up if needed.
