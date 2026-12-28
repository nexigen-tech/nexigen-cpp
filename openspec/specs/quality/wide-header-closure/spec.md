# quality/wide-header-closure Specification

## Purpose
Close the last two public headers above transitive closure 50
(`app/application_events.hpp` 63 and `logging/iceoryx2_logger.hpp` 61) to at
most 49 each by trimming façade/cold-path includes, moving pointer-only types to
forward declarations and encapsulating the iceoryx2 config behind compiled
pimpl/cold helpers; lower `header_closure_over_50` to zero and register both
facades at 49 (ADR 0132).

## Requirements

### Requirement: Application event header closure stays at or below 50

`app/application_events.hpp` SHALL have a transitive project-include closure of
at most 50 headers (target 49) without adding a public header, changing
`Application` event declarations/signatures/behavior or growing any module
namespace exception; `app/application.hpp` SHALL forward-declare pointer-only
`tracing::Tracer` and metric instrument templates through existing app
forward-declaration blocks.

#### Scenario: Include graph measures event and facade closures within budget

- **WHEN** `check_header_closure.py --report` / `header_graph` measure the headers
- **THEN** `app/application_events.hpp` closure is at most 50 (expected 49) and `app/application.hpp` closure drops to at most 25 (expected 24), with no header over 50 and no new public/detail header

#### Scenario: Facade uses existing forward declarations and trims heavy includes

- **WHEN** `application.hpp`, `app/telemetry_identity.hpp` and `core/settings_source.hpp` are inspected
- **THEN** `telemetry_identity.hpp` keeps the `tracing::Tracer` and metric instrument forward declarations in its existing namespace blocks, `application.hpp` includes `telemetry_identity.hpp`/`settings_source.hpp` and no `tracing/tracer.hpp`, `metrics/meter.hpp` or `core/settings_diagnostic.hpp`, and `settings_source.hpp` forward-declares `SettingsDiagnostic` without a new module-namespace exception row

#### Scenario: Consumers include owning definitions explicitly

- **WHEN** active sources/tests/examples/packaging fixtures that use `run(Tick)`/`logger()` or complete `SettingsDiagnostic` are inspected and compiled
- **THEN** `application_events.hpp` no longer includes `application_templates.hpp`, those TUs include `application_templates.hpp`/`core/settings_diagnostic.hpp` explicitly, and all CMake, packaging and compile-surface consumer probes compile in COM and COM-free builds

#### Scenario: Event API and behavior stay identical

- **WHEN** event channels/consumers/producers and app runtime event tests run
- **THEN** every `subscribe`/`publish` overload, payload/callback error path, diagnostic and hot-path behavior matches baseline with no new allocation, lock, target, module edge or public signature change

### Requirement: Iceoryx2 logger header closure stays at or below 50

`logging/iceoryx2_logger.hpp` SHALL have a transitive project-include closure of
at most 50 headers (expected 49) via compiled pimpl/cold helpers for
`ValidatedIceoryx2LoggerConfig` and its Builder, explicit include trimming and
moving the Logger concept compile pin to the COM test, with no new header,
source unit, target, module edge or namespace exception.

#### Scenario: Logger closure drops to 49 and config stays COM-free

- **WHEN** `check_header_closure.py --report` and the COM/COM-free builds run
- **THEN** `logging/iceoryx2_logger.hpp` closure is 49 (from 61), its COM-free configuration declarations compile without `<iox2/iceoryx2.hpp>`, and no new header/source/target/module edge/exception row exists

#### Scenario: Validated config and Builder public contract is preserved

- **WHEN** `ValidatedIceoryx2LoggerConfig` and nested `Builder` are inspected by config-api and value tests
- **THEN** public names, accessors, setters, `build`, `from_json`/`to_json`, settings factory, private immutable storage, copy/move value semantics and non-default/non-aggregate guarantees are preserved; `check_config_api.py` reports 72 types/258 rows/23 headers and only existing `iceoryx2_logger_config.cpp` owns definitions

#### Scenario: Cold-start defaults, capacity and diagnostics stay identical

- **WHEN** logging/logger/settings/config/log-daemon tests run
- **THEN** builder defaults (including run-scoped service name), capacity checks, initialization order, validation field names, JSON round-trips, worker spec and diagnostics match baseline, with the shared capacity rule implemented once in an existing compiled logging unit

#### Scenario: Logger hot path and concept guarantee remain intact

- **WHEN** logging hot-path/allocation/quiescence tests and the COM logger test inspect the type
- **THEN** `LoggerCore`/`Producer`/`AsyncWorker`/`Iceoryx2Sink` remain untouched and inline, the `concepts::Logger<Iceoryx2Logger<>>` static pin lives in the COM test (FileLogger precedent), and all logging tests pass with unchanged latency/allocation behavior

### Requirement: Closure ceiling is zero and guards are registered

`quality/build-budget.tsv` SHALL lower `header_closure_over_50` from 2 to 0
with ADR 0132; `cmake/header-closure-budget.tsv` SHALL register
`app/application_events.hpp` and `logging/iceoryx2_logger.hpp` at 49 each
(rows 40 → 42) without raising any existing budget; active specs/docs/tests
SHALL match and negative regressions SHALL fail closed.

#### Scenario: Header closure ceiling reaches zero

- **WHEN** `check_build_budget.py --root .` runs
- **THEN** it reports 494 public headers, ratio 0.946360153256705 (494/522), JSON 1.4 % (7/494), direct 6 and **0 closure(s) over 50**, with `header_closure_over_50 0 0` citing ADR 0132 and all other rows unchanged

#### Scenario: Both former wide facades are registered at 49

- **WHEN** `cmake/header-closure-budget.tsv` and `check_header_closure.py` are inspected
- **THEN** the registry has 42 data rows including `app/application_events.hpp` 49 and `logging/iceoryx2_logger.hpp` 49 citing ADR 0132, all existing budgets are unchanged/not raised, and `check_header_closure.py` reports `ok (42 header(s))`

#### Scenario: Active specs, docs and facts track zero closure

- **WHEN** `spec_consistency_test.py`, architecture docs/facts/quality summary, docs-links and active doc checks run
- **THEN** `app/compile-surface` states `header_closure_over_50` at most 0 and measured application closure 24, `docs/agents/quality-gates.md` reports closure 0 and 42 rows, active config/rules/README/AGENTS/glossaries/CHANGELOG match, and facts are 548 headers (494 public + 54 detail), 283 `source_cpp`, 23 CLI, 250 capabilities, 1 942 requirements, 5 958 scenarios, 131 ADRs, 423 archived changes

#### Scenario: Closure regression fixtures fail closed

- **WHEN** negative fixtures add a >50 public header, leave a stale/missing closure-budget row, or grow either registered facade
- **THEN** the build-budget/header-closure gates exit non-zero naming the ceiling/header, no budget/floor is relaxed, and no new exception, shim or budget increase is accepted

### Requirement: Runtime, contracts and header-cost evidence remain valid

The decomposition SHALL preserve public/API/schema/config contracts and
hot-path invariants while refreshing the recorded header-cost sample within
unchanged bounds; no new public header, source unit, module, target, link edge,
namespace exception or concurrency/atomic behavior is introduced.

#### Scenario: Public, schema and config contracts stay unchanged

- **WHEN** public-surface, install-surface, config-api, platform-contract, JSON-schema/runtime/enforcement and contract gates run
- **THEN** public headers stay 494 with zero public-surface rows, config-api stays 72 types/258 rows/23 headers, 28 schemas/14 contracts/24 validators/26 profiles/1 normalizer pass, and no schema/example/diagnostic/default changes

#### Scenario: Hot paths, allocation and sanitizer behavior stay unchanged

- **WHEN** allocation/latency/logger tests and Debug/Release/TSan/ASan matrix cells run
- **THEN** event and logger producer hot paths stay allocation-free and lock-free, no new `alignas`/shard sizing/`std::memory_order` logic is added, and all cells pass with zero failures and only existing named skips

#### Scenario: Header-cost sample is refreshed within unchanged bounds

- **WHEN** `measure_header_cost.py --build-dir build-release-com --runs 5 --warmup 1` runs after the code changes
- **THEN** `quality/header-cost.tsv` contains 49 protocol-v1 rows with every median/p95/max below the 5 000 ms hard bound, no protocol/sample/spread threshold changes, and the stale Dec-16 `quality/release-bar.tsv` number is not used as current evidence

#### Scenario: COM and COM-free configurations and packaging stay valid

- **WHEN** the project configures/builds COM and COM-free modes and runs packaging/install smoke tests
- **THEN** the config-only iceoryx2 header path compiles in COM-free mode, COM logger targets/tests pass, installed headers remain 494 with 12 definitions-support rows, and no new target, module edge, CLI or header is added

### Requirement: Tests records and final verification close wide headers

Capability `quality/wide-header-closure` SHALL bind 20 scenarios at floor 100.0
via `tests/quality/wide_header_closure_test.py`; ADR 0132, traceability, risk
rows, scenario map, facts, documentation and single-pass archive closeout SHALL
record the zero closure ceiling and clean final verification.

#### Scenario: New capability test and CTest register all twenty scenarios

- **WHEN** `tests/quality/wide_header_closure_test.py` and `tests/CMakeLists.txt` are inspected and the test runs
- **THEN** the test is at most 500 lines, contains exactly 20 `@scenario quality/wide-header-closure#...` annotations, passes, and `nexigen_wide_header_closure_test` is registered in both Python branches with quality label, timeout 120 and skip-return-77 fallback

#### Scenario: Existing active tests and fixtures match zero-closure counts

- **WHEN** public-surface/compression/retirement/exception-closure, JSON compiled-data, test-suite, docs-gate, spec-consistency and quality tests run
- **THEN** current `2 closure(s) over 50`, `header_closure_over_50 2 2`, 40-row and at-most-2 expectations are updated to 0 closure(s), `0 0`, 42 rows and at-most-0 plus 49/49 closures (app 24), assertions are not weakened, and historical ADRs/archives remain byte-identical

#### Scenario: Traceability and risk rows bind the capability

- **WHEN** `check_traceability.py`, `check_ratchet.py` and `gen_scenario_map.py --check` run after archive
- **THEN** `quality/wide-header-closure` is bound 20/20 at standard floor 100.0, capabilities and risk rows are 250, scenario-map/floors are regenerated by script without lowering, all capabilities meet floors, and facts are 250/1 942/5 958/131/423

#### Scenario: Final sequential verification passes with clean ledger closeout

- **WHEN** static gates, targeted app/logging/config/packaging/quality suites, CI tier, both coverage tiers and the canonical eight-cell matrix run sequentially with `-j 64`, followed by single-pass ledger closeout
- **THEN** all steps/cells pass with zero failures and only existing named skips, the ledger appends one snapshot per unresolved archive for successor `close-wide-header-closures`/date 2026-12-29 with no duplicate keys, predecessor archives stay byte-identical, `graphify update .` runs, and the final worktree is clean
