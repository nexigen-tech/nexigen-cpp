# ADR 0132: Close wide header closures

- **Status:** Accepted
- **Date:** 2026-12-29
- **Deciders:** nexigen-cpp maintainers
- **Related:** ADR 0018, ADR 0046, ADR 0047, ADR 0049, ADR 0060, ADR 0077,
  ADR 0079, ADR 0122, ADR 0131

## Context

After ADR 0131 the installed public surface was 494 headers with a zero-row
`cmake/public-surface.tsv`, but `quality/build-budget.tsv` still pinned
`header_closure_over_50 = 2`. The two remaining public headers whose transitive
project-include closure exceeded 50 headers were:

- `app/application_events.hpp` — closure **63** (com 25, core 11, tracing 9,
  app 6, metrics 6, contracts 4, chrono 1, phm 1). The event template bodies
  need the event transport graph, while `app/application.hpp` additionally
  pulled the whole `tracing/tracer.hpp` graph, the `metrics/meter.hpp` graph and
  the `core/settings_diagnostic.hpp` chain; the convenience include of
  `app/application_templates.hpp` added one more header.
- `logging/iceoryx2_logger.hpp` — closure **61** (logging 24, com 16, core 14,
  runtime 5, chrono 2). The logger template needs `LoggerCore`/`Iceoryx2Sink`,
  while configuration declarations and cold-start helpers pulled the
  `logging/settings.hpp` tree, `logger_options.hpp`, `run_scope.hpp`,
  `service_naming.hpp`, the unused `logger_cold_path.hpp` and the
  `logger_concept.hpp` pin.

The header graph simulation showed that trimming the app facade chain and
lowering the logger's cold configuration chain would bring both headers to 49
headers without adding a header, source unit, target, module edge or
module-namespace exception.

## Decision

### A1 — Trim the application facade and event includes

- `include/nexigen/app/telemetry_identity.hpp` extends its existing
  `nexigen::metrics` and `nexigen::tracing` forward-declaration blocks with the
  metric instrument templates `Counter`, `Gauge`, `ExplicitBucketHistogram` and
  `template <std::size_t, std::size_t> class Tracer`. Because the header also
  feeds the lightweight policy declaration headers (whose closure budgets stay
  7 / 7 / 10 / 7), the metric policy enum names are **opaque forward
  declarations** (`enum class AccessPolicy : std::uint8_t;`,
  `enum class ResetPolicy : std::uint8_t;`, `using core::ConcurrencyPolicy;`)
  rather than includes; `core/enum_engine.hpp` carries the single opaque
  `enum class ConcurrencyPolicy : std::uint8_t;` forward declaration (same
  module namespace, zero new include edges). No module-namespace exception row
  is added.
- `include/nexigen/app/application.hpp` replaces `tracing/tracer.hpp` with
  `app/telemetry_identity.hpp`, removes `metrics/meter.hpp` (keeping the
  direct access/reset/policy enum includes required by the aliases) and
  replaces `core/settings_diagnostic.hpp` with `core/settings_source.hpp`;
  `core/settings_source.hpp` forward-declares `struct SettingsDiagnostic;` in
  its own core namespace.
- `include/nexigen/app/application_events.hpp` drops the convenience
  `application_templates.hpp` include and documents the explicit-include rule.
  Translation units that call `Application::run(Tick)`/`logger()` include
  `app/application_templates.hpp` (or a definitions-support header that does)
  explicitly; units that read `SettingsDiagnostic` fields include
  `core/settings_diagnostic.hpp` (the detail definitions headers and the CAN rx
  tool now include it explicitly).

Measured result: `app/application.hpp` closure 37 → **24**;
`app/application_events.hpp` closure 63 → **49**.

### L1 — Encapsulate the iceoryx2 logger configuration and cold helpers

- `include/nexigen/logging/iceoryx2_logger.hpp` forward-declares
  `LoggerPolicyConfig`, `ThrottleConfig`, `SpamProtectionConfig` and `Settings`
  in `nexigen::logging`. `ValidatedIceoryx2LoggerConfig` and its nested
  `Builder` keep their public names, accessors, setters, `build`, `from_json`/
  `to_json`, settings factory, immutability and value semantics, but private
  storage moves behind `Impl`/`State` pointers with out-of-line special members
  and accessors in existing `src/logging/iceoryx2_logger_config.cpp`.
- `Builder()` is out-of-line in that unit, where the `com::run_scoped_service`
  default service name and shared log-service constants live.
- The inline `initialize(const Settings&)` calls the compiled
  `detail::check_iceoryx2_capacity(...)` helper. The capacity rule itself lives
  once in `src/logging/settings.cpp` (`detail::check_capacity_runtime`) and is
  shared by the `check_capacity` template and the iceoryx2 helper, preserving
  field order, field names and diagnostics.
- The inline validated initializer reads the policy fields through compiled
  `detail::iceoryx2_*` accessors so the public header no longer needs the
  `logger_options.hpp` definition.
- The logger header drops `logging/settings.hpp`,
  `logging/logger_options.hpp`, `logging/logger_cold_path.hpp`,
  `logging/concepts/logger_concept.hpp`, `com/pubsub/run_scope.hpp` and
  `com/pubsub/service_naming.hpp`; the
  `static_assert(concepts::Logger<Iceoryx2Logger<>>, ...)` pin moves to
  `tests/logging/iceoryx2_logger_test.cpp` alongside the existing
  `QuiescableLogger` pin (FileLogger precedent, ADR 0077).

Measured result: `logging/iceoryx2_logger.hpp` closure 61 → **49**. No header,
source unit, target, module edge or module-namespace exception row is added
(`source_cpp` stays 283).

### Zero closure ceiling, guards and evidence

- `quality/build-budget.tsv` lowers `header_closure_over_50` from 2 to **0**
  (ceiling 0, target 0, citing this ADR); all other rows stay unchanged
  (`public_headers` 494, `header_ratio` 0.946360153256705, JSON reach 1.4 %
  (7/494), direct carriers 6, JSON-free 219, definitions-support 12,
  header-size 0).
- `cmake/header-closure-budget.tsv` registers `app/application_events.hpp` 49
  and `logging/iceoryx2_logger.hpp` 49 citing this ADR (rows 40 → **42**)
  without raising any existing budget; `app/application.hpp` stays at budget 50
  with measured 24.
- `quality/header-cost.tsv` is refreshed on `build-release-com` with the
  unchanged protocol v1, 49-header sample, 5 measured rounds and 1 warmup
  (`runs 5`, `2026-12-29`): max median **3 242.1 ms**, max p95/max
  **3 458.3 ms** (`synchro/detail/sync_generator_impl.hpp`), spread range
  1.5 %–15.4 %, worst spread **15.4 %** (`tracing/tracer.hpp`). Every row stays
  below the 5 000 ms hard bound; the 15.4 % control drift exceeds the 15 %
  decision-process bound, so timing is corroborating only and the deterministic
  include-graph metrics decide. The stale Dec-16 `quality/release-bar.tsv` is
  not treated as current evidence.
- Active `app/compile-surface` spec, config/rules/quality docs, arch/brief/
  overview/glossary/CHANGELOG, tests/fixtures that hardcoded 2 closure(s) or 40
  rows, traceability/risk rows, generated facts and the quality summary track
  the zero ceiling, 42 rows and 24/49/49 closures.

## Rejected alternatives

- **Split `application_events.hpp` into subscribe/publish headers:** input-only
  closure is 56 and output-only 57 before A1; it also adds a public header and
  net-zero swap is not available.
- **Move event definitions behind an opaque compiled helper:** large template/
  API redesign with indirection/allocation on the event path.
- **Include the three metrics policy enum headers in `telemetry_identity.hpp`:**
  raises the four policy declaration-header closures from 7/7/10/7 to 12/12/14/12
  and violates their recorded budgets; opaque enum forward declarations keep
  the same declaration-only contract with zero closure growth.
- **Split the validated iceoryx2 config into a new public config header:** still
  includes the logger base and contradicts the validated-config owner rule.
- **Keep `header_closure_over_50 = 2`:** fails the strict zero-exceedance goal
  and leaves the last two wide public facades unregistered at their budget.

## Verification

- `check_build_budget.py` reports 494 public headers, ratio 0.946 (494/522),
  JSON 1.4 % (7/494), direct 6 and **0 closure(s) over 50**;
  `check_header_closure.py --report` reports 42 rows green with
  `app/application.hpp` 24, `app/application_events.hpp` 49 and
  `logging/iceoryx2_logger.hpp` 49; policy declaration closures stay 7/7/9/7.
- `check_config_api.py` stays 72 types / 258 rows / 23 headers;
  `check_module_namespace.py` stays 12 exceptions; `check_layering.py`,
  `check_public_surface.py`, `check_header_size.py`, JSON-free/com-dependency/
  platform-contract/JSON-schema gates stay green.
- Targeted app/logging/config/packaging suites, COM (`build-release-com`) and
  COM-free (`build-verify`) builds pass; strict OpenSpec validation,
  `check_architecture_docs --check-change-facts`, `scripts/run-quality-gates.sh`,
  `scripts/validate.sh --tier ci --j 64`, both coverage tiers and the sequential
  eight-cell `scripts/run-test-matrix.sh -j 64` matrix pass with zero failures
  and only existing named skips.
- Post-archive facts are 19 modules, 548 headers (494 public + 54 detail), 283
  `source_cpp`, 23 CLI, 250 capabilities, 1 942 requirements, 5 958 scenarios,
  131 ADRs and 423 archived changes; one-pass ledger closeout records
  `python3 cmake/record_archive_fact_corrections.py --root . --write
  --successor close-wide-header-closures --date 2026-12-29`.

## Migration

No runtime behavior, hot-path, schema, contract, config API or public signature
change. Source-level include migration: translation units that relied on
`application_events.hpp` for `run(Tick)`/`logger()` include
`application_templates.hpp` (or the definitions header) explicitly; units that
dereference `SettingsDiagnostic` fields include `core/settings_diagnostic.hpp`;
consumers of the iceoryx2 logger that call methods on `policy()`/`throttle()`
include the owning `logger_options.hpp`/`throttle_config.hpp` headers. Rollback
is a revert of this change and its registry/spec/docs updates.
