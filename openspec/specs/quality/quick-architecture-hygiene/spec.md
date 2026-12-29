# quality/quick-architecture-hygiene Specification

## Purpose
Apply five small, low-risk architecture hygiene fixes: deduplicate the JSON
contract `_ident` helper, unify chrono clock fault injection on the shared core
hook, refresh stale risk-registry reasons, correct ADR/CHANGELOG factual text
and clear the stale TODO baseline block (ADR 0129).

## Requirements

### Requirement: JSON contract renderer reuses the model identifier helper

`cmake/json_contract_render.py` SHALL import `_ident` from
`cmake/json_contract_model.py` instead of defining a second copy; private
top-level helpers across `cmake/json_contract_*.py` SHALL have a single owner
with an acyclic import graph, while generated outputs, manifest v3, reports
and guards remain byte-identical.

#### Scenario: `_ident` has one definition and one owner

- **WHEN** `cmake/json_contract_model.py`, `json_contract_render.py` and the other `cmake/json_contract_*.py` modules are inspected with AST/import checks
- **THEN** `_ident` is defined only in `json_contract_model.py`, `json_contract_render.py` imports it from that module, no duplicate top-level private function names exist across the modules, and the import graph stays acyclic

#### Scenario: Deduplication keeps generated outputs byte-identical

- **WHEN** `generate_json_schema_contracts.py --root . --check` and `check_json_contract_generated.py --root . --report` run
- **THEN** all generated headers, units and manifest v3 remain byte-identical to baseline, report keeps 24 validators/26 profiles/1 normalizer/9 owners, `engine_copies=0` and 390/5426/5816 line counts, and invalid inputs still write nothing

#### Scenario: Existing tooling and schema suites remain equivalent

- **WHEN** generator/runtime/compiled-data/contract fixture and schema gates run after the import cleanup
- **THEN** all existing assertions pass without weakening, helper/facade line ceilings stay respected, and no new Python module or public API is introduced

#### Scenario: No production or surface drift from helper cleanup

- **WHEN** build-budget, public-surface, header and module gates run
- **THEN** modules 19, public headers 500/553/53, `source_cpp` 283, CLI 23, generated ceilings and JSON/closure metrics remain unchanged

### Requirement: Chrono clock fault injection uses the shared core hook

`Timestamp::now()` SHALL consult
`core::fault_injection::fault(FaultPoint::Chrono_clock_gettime)`; public
`include/nexigen/chrono/timestamp.hpp` SHALL contain no
`g_clock_fault_for_test` global, and chrono tests SHALL use only the existing
hook/flag helpers while preserving all assertions and non-fault behavior.

#### Scenario: Public timestamp header has no test-only global

- **WHEN** `include/nexigen/chrono/timestamp.hpp` is inspected
- **THEN** it contains no `g_clock_fault_for_test` symbol/global, includes `<nexigen/core/fault_injection.hpp>`, and `Timestamp::now()` checks `FaultPoint::Chrono_clock_gettime` through `core::fault_injection::fault(...)` before reading the clock

#### Scenario: Chrono fault tests use only the shared hook

- **WHEN** `tests/chrono/chrono_test.cpp`, `chrono_provider_test.cpp`, `provider_counters_test.cpp` and their support headers are inspected and run
- **THEN** no reference to `g_clock_fault_for_test` remains, tests install/clear `chrono_fault_hook` and `g_clock_fault` via `core::fault_injection::set_fault_hook`, every existing check and `@scenario` annotation is preserved, and fault-injection-enabled chrono suites pass

#### Scenario: Non-fault builds compile out the hook with no clock regression

- **WHEN** normal (fault-injection-disabled) builds/tests compile `Timestamp::now()` and header/budget gates run
- **THEN** `fault()` is the constant-false stub, `Timestamp::now()` still makes one `CLOCK_MONOTONIC_RAW` read with no allocation/lock/throw, and header-size/closure/JSON-free/build-budget gates remain within unchanged ceilings

#### Scenario: All chrono clock failure paths share one fault point

- **WHEN** `Timestamp::now()`, `src/chrono/utc_offset.cpp` and chrono/time-sync fault tests are inspected
- **THEN** all use the single `core::fault_injection::FaultPoint::Chrono_clock_gettime` mechanism, and no second public or module-local test flag remains

### Requirement: Positive-floor risk reasons report current coverage

Every positive-floor row in `quality/traceability-risk.tsv` SHALL carry a
current reason without stale `measured 0/N ... at baseline` text; the 21
affected rows SHALL report actual bound/total coverage from
`quality/scenario-map.tsv` without changing capability, tier, floor or ADR
columns.

#### Scenario: Twenty-one stale reasons are refreshed from current data

- **WHEN** the 21 positive-floor rows previously matching `measured 0/\d+` are compared with `quality/scenario-map.tsv` and the scenario-map computation
- **THEN** each reason contains the actual `bound/total` coverage for that capability, no `measured 0/` or `at baseline` stale claim remains in those rows, and their capability/tier/floor/ADR columns are byte-identical

#### Scenario: Registry row and floor integrity stay unchanged

- **WHEN** `quality/traceability-risk.tsv` is parsed and `check_ratchet.py`/`gen_scenario_map.py --check` run
- **THEN** the registry still has 246 rows, 103 critical/92 standard/51 low tiers, unchanged floors/targets, zero capabilities below floor, and quality-gates summary values are unchanged by reason-only edits

#### Scenario: Repository guard rejects stale positive-floor reasons

- **WHEN** the hygiene test scans all positive-floor rows in `quality/traceability-risk.tsv`
- **THEN** any reason matching `measured 0/` fails with capability/line diagnostics, while the refreshed repository and fixture rows with positive coverage pass

#### Scenario: Risk docs and summary remain synchronized

- **WHEN** `check_quality_gates_docs.py`, `check_docs_links.py` and traceability risk fixture tests run
- **THEN** generated summary parity, docs links and ratchet/risk test suites pass without lowering or raising any floor

### Requirement: ADR and TODO factual text reflects the current tree

ADR 0128 SHALL accurately describe production header/src/tool changes instead
of claiming none, ADR 0127/CHANGELOG SHALL state the actual 368
ownership-test lines, and `TODO.md` SHALL replace stale 2026-12-25
baseline-failure claims with a historical/current status note while retiring
the obsolete hub dashboard item and keeping later sections intact.

#### Scenario: ADR 0128 summary no longer contradicts the closure audit

- **WHEN** `docs/adr/0128-critical-traceability-closure.md` is inspected
- **THEN** the summary states no new public API signatures/header files/schemas/platform contracts/build-budget rows were added while accurately referencing the listed production header/src/tool fixes and test-only chrono fault-injection path, retains all original closure-audit evidence and carries a dated correction note

#### Scenario: Ownership test line references match the file

- **WHEN** `docs/adr/0127-tooling-closeout-efficiency.md`, `CHANGELOG.md` and `wc -l tests/quality/json_schema_compiled_data_ownership_test.py` are compared
- **THEN** the documented line count is `368` (never `372`), with a dated correction note in ADR 0127 if the accepted historical body is preserved, and ADR 0129 records this hygiene change

#### Scenario: TODO top block no longer claims current baseline failures

- **WHEN** the top of `TODO.md` is inspected
- **THEN** the 2026-12-25 coverage/TSan/flake notes are marked historical/superseded with a pointer to the current all-PASS sequential matrix/coverage validation, no active TODO sentence claims those failures currently exist or that hub remains planned, the retired `nexigen-hub` dashboard item is absent, and all later TODO sections remain intact

#### Scenario: Documentation gates accept the corrections

- **WHEN** `check_docs_links.py`, `check_architecture_docs.py`, spec consistency and ADR index gates run
- **THEN** docs links (including the new ADR 0129 index entry), spec hygiene, ADR completeness and facts regions pass with no historical archive or old facts rewritten
### Requirement: Traceability, ADR and final verification record the hygiene change

Capability `quality/quick-architecture-hygiene` SHALL bind 20 scenarios at
floor 100.0 via `tests/quality/quick_architecture_hygiene_test.py`; ADR 0129,
traceability, scenario map, facts and final sequential verification SHALL
record the change, updating capabilities 246->247, requirements 1922->1927,
scenarios 5878->5898, ADRs 127->128 and archived 419->420 with all other facts
unchanged.

#### Scenario: Hygiene test and CTest register all twenty scenarios

- **WHEN** `tests/quality/quick_architecture_hygiene_test.py` and `tests/CMakeLists.txt` are inspected and run
- **THEN** the file is <=500 lines, carries exactly 20 `@scenario quality/quick-architecture-hygiene#...` annotations covering the five fixes, passes, and `nexigen_quick_architecture_hygiene_test` is registered in both Python branches with quality label, timeout and skip-return-77 fallback

#### Scenario: Traceability and risk rows bind the new capability

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run after archive
- **THEN** `quality/quick-architecture-hygiene` is bound 20/20 at standard floor 100.0 in traceability/risk rows, scenario-map/floors are updated by script with nothing lowered, and all 247 capabilities meet floors

#### Scenario: Facts and documentation records reflect the hygiene change

- **WHEN** facts, docs and OpenSpec gates run after archive
- **THEN** facts are 19 modules, 553 headers (500 public + 53 detail), `source_cpp` 283, CLI 23, capabilities 247, requirements 1 927, scenarios 5 898, ADRs 128, archived changes 420; ADR 0129/README/CHANGELOG/AGENTS/config/glossary/quality summary and quick-fix docs are current; strict specs/archived validations and docs links pass

#### Scenario: Final sequential verification passes with clean ledger closeout

- **WHEN** static quality gates, targeted generator/chrono/hygiene suites, CI tier, both coverage tiers and the canonical eight-cell matrix run sequentially with `-j 64`, followed by single-pass ledger closeout
- **THEN** all steps/cells pass with zero failures and only existing named skips, no production API/schema/contract/budget/floor is lowered, existing archived amendment/expected-facts files remain byte-identical, the ledger adds one snapshot per unresolved archive without duplicate `(archive, successor, date)` rows, `graphify update .` is run and the worktree is clean
