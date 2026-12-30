# quality/public-surface-exception-closure Specification

## Purpose
Retire the three remaining structural public-surface exceptions by folding COM
error mapping declarations into the existing error vocabulary header,
consolidating chrono 128-bit/map helpers into `DomainCoefficient`, promoting
shared JSON helpers/runtime to named core namespaces, and lowering the public
ceiling/facts to a zero-row registry (ADR 0131).

## Requirements

### Requirement: 128-bit helpers and domain maps consolidate into DomainCoefficient

`core/int128.hpp` and `chrono/domain_map.hpp` SHALL be retired by moving the
portable helpers into `nexigen::chrono::detail` and the existing map functions
into `chrono/domain_coefficient.hpp`; inline hot-path semantics SHALL stay
unchanged, with no new public header, detail header or source unit.

#### Scenario: Retired paths are absent and declarations move into DomainCoefficient

- **WHEN** `include/nexigen/core/int128.hpp`, `include/nexigen/chrono/domain_map.hpp` and `include/nexigen/chrono/domain_coefficient.hpp` are inspected
- **THEN** both old headers are absent, `domain_coefficient.hpp` declares the two 128-bit types and six helpers in `nexigen::chrono::detail` plus `domain_scale_shift`/`map_forward`/`map_reverse`/`reciprocal_scale_q32`/`scale_moved_ppm` in `nexigen::chrono`, and no old include path remains in active sources or tests

#### Scenario: Portable 128-bit and map behavior stay identical

- **WHEN** chrono math suites exercise both `__SIZEOF_INT128__` fast paths and portable fallback paths plus saturation boundaries
- **THEN** products, logical shifts, 128/64 division, signed/unsigned multiply-shift clamping, reciprocal zero/non-zero and all map forward/reverse results match the pre-change values with inline arithmetic and no allocation or lock

#### Scenario: DomainCoefficient header stays within budgets and privacy rules

- **WHEN** `check_public_surface.py`, `check_header_size.py`, `check_header_closure.py`, `check_layering.py` and `check_detail_privacy.py` run
- **THEN** `domain_coefficient.hpp` stays below 1 000 lines and is backed by its public `DomainCoefficient` declarations without a row or detail-protection baseline growth, no `core/detail` include is added, and all 40 closure budgets remain satisfied without raising any ceiling

#### Scenario: Chrono, core and recorder consumers migrate cleanly

- **WHEN** chrono, core and recorder targets/tests include the consolidated header and CMake ownership lists are checked
- **THEN** all consumers use `chrono/domain_coefficient.hpp` and `nexigen::chrono::detail` helpers, both retired headers are removed from public `FILE_SET` lists, `source_cpp` stays 283, and no module, CLI tool, target or link edge changes

### Requirement: JSON field vocabulary and schema runtime use named core namespaces

`core/json_field.hpp` SHALL remain the existing installed header and SHALL
replace `nexigen::core::detail` with named `nexigen::core::json_field` for field
readers and `nexigen::core::json_schema` for validation runtime declarations;
callers, generator and regenerated owner pairs SHALL migrate without changing
behavior, layout or budgets.

#### Scenario: Named namespaces replace the detail namespace

- **WHEN** `include/nexigen/core/json_field.hpp` and `src/core/json_field.cpp` are inspected
- **THEN** the header contains named `nexigen::core::json_field` reader helpers and `nexigen::core::json_schema` descriptor/runtime declarations with no `nexigen::core::detail` namespace, `src/core/json_field.cpp` defines the runtime in `nexigen::core::json_schema`, and `check_public_surface.py` reports the header as public API without a row

#### Scenario: Generator and in-repo callers use the named namespaces

- **WHEN** generator write/check mode and source scans run
- **THEN** `cmake/json_contract_model.py`/`render.py` emit `::nexigen::core::json_schema` aliases, all ten `generated/json_schema_validation.{hpp,cpp}` pairs and production manifest regenerate deterministically, all in-repo reader/runtime references use the named namespaces, and no active `core::detail::json_schema` or `core::detail::read_*` reference remains

#### Scenario: JSON field and schema behavior stays byte-equivalent

- **WHEN** schema compatibility, field-coverage, conformance/parity and runtime tests run
- **THEN** all 28 schemas (24 config), 62 valid/114 invalid examples, 24 validators/26 profiles/1 normalizer, node/field/required counts, `ValidationFailure` layout, first-failure path/keyword order, allow-empty/lowercase behavior, diagnostics and `JSON_NOEXCEPTION=1` noexcept behavior equal baseline

#### Scenario: JSON surface and budgets stay valid

- **WHEN** public-surface, build-budget, JSON-free, header-size, closure, layering and detail-privacy gates run
- **THEN** `core/json_field.hpp` stays installed and below 1 000 lines with no new header or `core/detail` move, direct JSON carriers stay 6 and reach stays 1.4 % (7 of 494), JSON-free stays 219, generated headers/units stay 390/5 426 lines within 800/8 000 ceilings with zero engine copies, and no budget or floor is raised

### Requirement: Public-surface exceptions reach zero and ceilings lower to measurement

`cmake/public-surface.tsv` SHALL contain zero data rows; `quality/build-budget.tsv`
SHALL lower `public_headers` to 494 and `header_ratio` to `494/522 =
0.946360153256705` with ADR 0131; facts SHALL become 548 headers (494 public,
54 detail) and `com-groups.tsv` 64 rows while all other measured surfaces stay
unchanged.

#### Scenario: Public-surface registry is empty and the gate reports zero rows

- **WHEN** `cmake/public-surface.tsv` and `check_public_surface.py --root .` are checked
- **THEN** the registry contains only its header comment and the gate reports `ok (494 public header(s), 0 listed)`, with no stale row for any retired header and no unlisted detail-namespace public header

#### Scenario: Public ceilings are lowered exactly with ADR 0131

- **WHEN** `check_build_budget.py`, `check_public_surface.py` and `spec_consistency_test.py` run
- **THEN** the report shows 494 public headers, ratio 0.946 (494/522), JSON 1.4 % (7 of 494), direct 6, closure >50 = 2; `public_headers`/`header_ratio` rows equal measured value and target citing ADR 0131; `quality/public-surface` states at most 494 with at least 83 removals/consolidations and `app/compile-surface` states ceiling 494

#### Scenario: Registries, facts and active specs reflect the zero-row surface

- **WHEN** `check_architecture_docs.py --show-facts`/`--write`, `check_definitions_support.py`, `check_com_dependencies.py`, `check_json_free.py` and active docs checks run
- **THEN** facts are 19 modules, 548 headers (494 public + 54 detail), 283 `source_cpp`, 23 CLI tools; `com-groups.tsv` is 64 rows (33/31), definitions-support stays 12 (4 `both`, 8 `com_only`), JSON-free stays 219, closure-budget stays 40 and header-size stays 0, and active `openspec/config.yaml`, rules, quality docs, README/AGENTS and glossaries match

#### Scenario: Remaining gates and negative fixtures stay fail-closed

- **WHEN** layering, detail-privacy, install/packaging, header-closure/header-size, config-api and public-surface negative fixtures run
- **THEN** no public header, detail header, source unit, module, CLI tool, target or link edge is added; stale/missing/expired rows and unbacked detail headers still fail; all 40 closure budgets, 219 JSON-free headers, 14 platform contracts and 28 schemas pass; and no ceiling, floor or ratchet is relaxed

### Requirement: Capability tests records and final verification bind the closure

Capability `quality/public-surface-exception-closure` SHALL bind 20 scenarios
at floor 100.0 via `tests/quality/public_surface_exception_closure_test.py`;
ADR 0131, traceability, scenario map, facts, docs and final sequential
verification SHALL record the zero-row surface with closure >50 left as an
explicit follow-up.

#### Scenario: New test and CTest register all twenty scenarios

- **WHEN** `tests/quality/public_surface_exception_closure_test.py` and `tests/CMakeLists.txt` are inspected and the test runs
- **THEN** the test is at most 500 lines, contains exactly 20 `@scenario quality/public-surface-exception-closure#...` annotations, passes, and `nexigen_public_surface_exception_closure_test` is registered in both Python branches with quality label, timeout 120 and skip-return-77 fallback

#### Scenario: Existing active tests and fixtures track zero-row counts

- **WHEN** public-surface/compression/retirement, config-api, JSON-schema/runtime/compiled-data/ownership, quick-hygiene, tooling, archive/critical, definitions and docs quality tests run
- **THEN** current 497/551/54/3-row/0.952/65/1.4%-of-497 expectations are updated to 494/548/54/0-row/0.946/64 and named JSON namespaces, assertions are not weakened, and historical ADRs/archives remain frozen byte-identical

#### Scenario: Traceability and risk rows bind the capability

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run after archive
- **THEN** `quality/public-surface-exception-closure` is bound 20/20 at standard floor 100.0, risk rows and capabilities are 249, scenario-map/floors are regenerated by script without lowering, all capabilities meet floors, and facts are 249 capabilities / 1 937 requirements / 5 938 scenarios / 130 ADRs / 422 archived changes

#### Scenario: Final sequential verification passes with clean ledger closeout

- **WHEN** static gates, targeted com/chrono/core/json-schema/packaging/quality suites, CI tier, both coverage tiers and the canonical eight-cell matrix run sequentially with `-j 64`, followed by single-pass ledger closeout
- **THEN** all steps/cells pass with zero failures and only existing named skips, the ledger appends one snapshot per unresolved archive for successor `close-public-surface-exceptions`/date 2026-12-28 with no duplicate keys, predecessor archive bytes stay identical, `graphify update .` runs, and the final worktree is clean

### Requirement: COM error mapping lives in the private backend seam

`com/error_mapping.hpp` remains retired. Its 27 `map_error` declarations and definitions SHALL live in private compiled backend units and SHALL NOT appear in `com/pubsub/error.hpp`, which SHALL stay transport-free with no `namespace iox2` forward declarations. `com/variable_payload_type.hpp` SHALL be retired and replaced by one transport-neutral seam header so the public header count stays 480 with zero-row `public-surface.tsv`.

#### Scenario: Old header stays removed and mapping moves behind backend

- **WHEN** `include/nexigen/com/error_mapping.hpp`, `include/nexigen/com/pubsub/error.hpp` and backend sources are inspected
- **THEN** the old header is absent, `error.hpp` is vocabulary-only with no `iox2` forward declarations or `map_error`, the 27 mappings remain in private compiled backend sources, and `variable_payload_type.hpp` is retired in favor of the seam header

#### Scenario: Error vocabulary header stays lightweight and backed

- **WHEN** `check_com_dependencies.py`, `check_json_free.py`, `check_public_surface.py` and standalone header compilation run
- **THEN** `error.hpp` remains vocabulary with neither `iox2/iceoryx2.hpp` nor `nlohmann/json.hpp` in its include closure, JSON-free count stays 219, public-surface remains 0 listed rows at 480 public headers, and the seam header introduces no unbacked public surface

#### Scenario: Error mapping behavior and source units stay identical

- **WHEN** COM error-mapping, vocabulary, service, event and field suites run
- **THEN** all 27 mapping overloads, switch arms, defaults and `noexcept` results match pre-change behavior, definitions stay compiled out-of-line, and `source_cpp` increases only by the two planned seam backend units (274 → 276)

#### Scenario: COM registries and CMake drop the retired paths

- **WHEN** `cmake/com-groups.tsv`, `cmake/public-surface.tsv`, CMake sources and active code are searched
- **THEN** no `com/error_mapping.hpp` or `com/variable_payload_type.hpp` row or include remains, `com-groups.tsv` has 64 rows all vocabulary, `public-surface.tsv` stays zero-row, and backend paths are selected exclusively by `NEXIGEN_COM_BACKEND`
