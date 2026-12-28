# Tasks

Retire the three remaining structural public-surface exceptions:
`com/error_mapping.hpp`, `core/int128.hpp` (+ `chrono/domain_map.hpp`), and
`core/json_field.hpp` detail-namespace row. Achieve zero rows in
`cmake/public-surface.tsv`, lower public headers 497 → 494 / ratio to
494/522 / facts to 548 (494 public + 54 detail), promote JSON helpers/runtime
to named core namespaces, update generator/regenerated outputs/specs/docs/
tests/facts, add capability/ADR 0131. No runtime behavior/API/schema/contract
change; closure >50 stays 2 (separate follow-up). Heavy runs sequential `-j 64`;
full matrix only final wave.

## 0. Baseline and inventory

- [x] 0.1 Confirm clean baseline `HEAD d157e5a2`: facts 19 modules, 551
  headers (497 public + 54 detail), 283 `source_cpp`, 23 CLI, 248
  capabilities, 1 932 requirements, 5 918 scenarios, 129 ADRs, 421 archived;
  build budget 497 / 0.9521072796934866 (497/522) / 1.4 % (7/497) / 6 / 2;
  `public-surface.tsv` 3 rows; `com-groups.tsv` 65 (33 vocabulary, 32
  transport); definitions-support 12 (4 both, 8 com_only); JSON-free 219;
  closure-budget 40; header-size 0; records `check_architecture_docs.py --root .
  --check-change-facts openspec/changes/close-public-surface-exceptions` before
  matches. Never edit historical ADRs/archives.
- [x] 0.2 Capture exact user/symbol inventories: 11 public COM adapters including
  `nexigen/com/error_mapping.hpp`; all 27 `iox2` error enum declarations and fixed `uint8_t`
  underlying types; chrono/recorder/test include sites of `core/int128.hpp` and
  `chrono/domain_map.hpp`; all ~120 `core/json_field.hpp` includers, generator
  aliases and ~82 `core::detail::` call-site files; active tests/docs hardcoding
  497/551/54/3 rows/0.952/65/1.4%-of-497 and JSON alias strings. Save baseline
  outputs of affected gates.

## 1. Fold COM error mapping into the vocabulary header (D1)

- [x] 1.1 Delete `include/nexigen/com/error_mapping.hpp`; add forward
  declarations for all 27 pinned `iox2` error enums (`iox2::...` and
  `iox2::bb::SemanticStringError`, `enum class ... : std::uint8_t;`) and the
  27 `[[nodiscard]] Error map_error(...) noexcept` declarations with Doxygen
  comments to existing `include/nexigen/com/pubsub/error.hpp` inside
  `namespace nexigen::com::detail`. Keep `<iox2/iceoryx2.hpp>` and
  `<nlohmann/json.hpp>` out of `error.hpp` (no new include). Change
  `src/com/pubsub/error_mapping.cpp` include to
  `<nexigen/com/pubsub/error.hpp>`. Remove old include from all 11 COM adapter
  headers (they already include `error.hpp`), update tests/support includes
  (`tests/com/com_test_support.hpp`, `error_mapping_test.cpp`,
  `com_vocabulary_test.cpp`, `com_services_test.cpp`) and add explicit
  `<iox2/iceoryx2.hpp>` to tests that need enum values.
- [x] 1.2 Update registries/CMake: remove `../../include/nexigen/com/
  error_mapping.hpp` from `src/com/CMakeLists.txt`; remove
  `com/error_mapping.hpp` row from `cmake/com-groups.tsv` (65 → 64: 33
  vocabulary, 31 transport) and `cmake/public-surface.tsv`; leave
  `cmake/json-free-headers.txt` / definitions-support as appropriate (12 rows).
  Do not add a new header, target, edge or `.cpp` (`source_cpp` stays 283).
- [x] 1.3 Verify `check_com_dependencies.py` (64 headers, 33/31),
  `check_json_free.py` (219), `check_public_surface.py` (error.hpp backed
  without row), `check_header_closure.py`, `check_header_size.py`,
  `check_layering.py`, `check_detail_privacy.py`; build/test COM vocabulary,
  error-mapping and service/event/field adapter suites in COM and COM-free
  configs; verify standalone include compile of `com/pubsub/error.hpp` and that
  all 27 mapping overloads/switch arms behave identically.

## 2. Consolidate chrono 128-bit helpers and domain maps (D2)

- [x] 2.1 Delete `include/nexigen/core/int128.hpp` and
  `include/nexigen/chrono/domain_map.hpp`. Move the portable `int128`/`uint128`
  types and six helpers into `namespace nexigen::chrono::detail` in
  `include/nexigen/chrono/domain_coefficient.hpp` preserving the
  `__SIZEOF_INT128__` fast path, fallback logic, loops and int64/uint64
  clamping. Move `domain_scale_shift`, `map_forward`, `map_reverse`,
  `reciprocal_scale_q32`, `scale_moved_ppm` into `namespace nexigen::chrono`
  in the same header before `DomainCoefficient`; remove old includes; keep
  header <1 000 lines (~430) and no new project includes.
- [x] 2.2 Update all consumers/tests/includes: `src/chrono/kalman2.cpp`,
  `time_base_device.cpp`, `time_base_host_domain.cpp`,
  `time_base_estimator.cpp`, `include/nexigen/chrono/time_base_estimator.hpp`,
  `src/recorder/time_base_resolver.cpp`, chrono test support/source and any
  test including `domain_map.hpp`; switch helper qualification from
  `nexigen::core::detail::*` to `nexigen::chrono::detail::*` and include
  `chrono/domain_coefficient.hpp`. Remove both headers from
  `src/core/CMakeLists.txt` and `src/chrono/CMakeLists.txt` public
  `FILE_SET HEADERS`; remove `core/int128.hpp` from `cmake/public-surface.tsv`.
- [x] 2.3 Verify `check_public_surface.py` accepts `domain_coefficient.hpp`
  backed by public `DomainCoefficient` declarations (no row), no stale
  `core/int128.hpp`/`chrono/domain_map.hpp` references remain in active
  sources/tests/CMake; `check_header_size.py` 0 rows, closure budgets 40 rows
  hold, `check_layering.py`/`check_detail_privacy.py` green (no `core/detail`
  include growth, no new detail-support row); run targeted chrono/recorder/
  core tests including int128/map boundary/saturation/__int128 and fallback
  coverage.

## 3. Promote JSON helpers and schema runtime to named core namespaces (D3)

- [x] 3.1 In `include/nexigen/core/json_field.hpp`, replace the outer
  `namespace nexigen::core::detail` with named
  `namespace nexigen::core::json_field` (all field readers/helpers) and
  `namespace nexigen::core::json_schema` (descriptor constants/types/
  `ValidationFailure`/`validate_descriptor`/`normalize_lowercase_path`); keep
  the file path installed/public, retain declarations/Doxygen, no `detail`
  namespace, no function bodies added, header remains <1 000 lines (694).
  Update definitions/namespace in `src/core/json_field.cpp` to
  `nexigen::core::json_schema`.
- [x] 3.2 Migrate all in-repo call sites and tests/tools/examples/
  benchmarks from `core::detail::read_*`, `to_*`, `collect_*`, fixed helpers
  to `core::json_field::*`; migrate runtime aliases/types/function references
  from `::nexigen::core::detail::json_schema::*` to
  `::nexigen::core::json_schema::*`; update `tests/core/
  json_schema_runtime_test.cpp`, test support/helpers, `examples/...` and
  `check_json_field_vocabulary.py` docs/messages. Keep
  `check_json_field_vocabulary.py` canonical path `include/nexigen/core/
  json_field.hpp`; no `core::detail::` JSON references remain in active files.
- [x] 3.3 Update generator constants/templates:
  `cmake/json_contract_model.py` (`PRODUCTION_*` alias constant),
  `cmake/json_contract_render.py` header/unit aliases (`ValidationFailure`,
  descriptor types/constants/`validate_descriptor`/`normalize_lowercase_path`)
  to `::nexigen::core::json_schema`; run `python3
  cmake/generate_json_schema_contracts.py --root . --write` twice, then
  `--check`; verify all ten owner `generated/json_schema_validation.{hpp,cpp}`
  pairs and `tools/json-contracts/generated/json_schema_production_descriptors.tsv`
  regenerate deterministically; update digests/expected fixtures; verify 28
  schemas/24 validators/26 profiles/1 normalizer/9 owners, header/unit totals
  390/5 426 (<=800/<=8 000), engine copies 0.
- [x] 3.4 Verify JSON semantics/runtime invariants: `check_json_contract_
  generated.py --report`, `check_json_schema_enforcement.py`,
  `check_json_schema_compatibility.py`, `check_json_schema_field_coverage.py`,
  `check_json_schema_runtime_test.py`/C++ runtime/parity/conformance tests,
  profile 26 rows unchanged, ValidationFailure layout/first-failure order/
  allow_empty/lowercase/noexcept/diagnostics unchanged, direct JSON carriers 6,
  reach 1.4 % (7/494), JSON-free 219, layering/detail-privacy/public-surface
  gates green (no row for json_field.hpp).

## 4. Zero-row public surface, ceilings and active specs/docs/tests (D4)

- [x] 4.1 Make `cmake/public-surface.tsv` header-only (0 data rows); remove
  rows for `com/error_mapping.hpp`, `core/int128.hpp`, `core/json_field.hpp`.
  Update `quality/build-budget.tsv`: `public_headers 494 494`, `header_ratio
  0.946360153256705 0.946360153256705`, both citing
  `0131-close-public-surface-exceptions.md`; keep JSON rows 1.4/6, closure 2,
  other rows unchanged. Verify `check_build_budget.py` reports 494 public
  headers, ratio 0.946 (494/522), JSON reach 1.4 % (7 of 494), direct 6 of 494,
  2 closures >50; `check_public_surface.py` reports `ok (494 public header(s),
  0 listed)`; `check_com_dependencies.py` 64 (33/31); closure 40, header-size 0,
  JSON-free 219, definitions 12.
- [x] 4.2 Update authoritative specs via MODIFIED deltas:
  `quality/public-surface` scenario "at most 494 (at least 83 removals/
  consolidations)"; `app/compile-surface` built-in policy scenario ceiling
  494; `core/serialization` shared vocabulary namespace
  `nexigen::core::json_field` (keep requirement body <=500 chars); JSON-schema
  capability requirements naming `nexigen::core::detail::json_schema` to
  `nexigen::core::json_schema` (`quality/json-schema-runtime`,
  `production-validation`, `compiled-data`, `conformance`). Keep scenario
  titles unchanged where requirements are MODIFIED; keep requirement bodies
  <=500 chars.
- [x] 4.3 Add ADR `docs/adr/0131-close-public-surface-exceptions.md` (Accepted,
  2026-12-28) recording baseline, D1–D3 decisions/migrations, exact ceilings
  494 and 0.946360153256705 (494/522), facts 548/494/54, com-groups 64,
  public-surface 0 rows, unchanged JSON/closure/header-size budgets, rejected
  alternatives (including moving json_field to core/detail, adding new header,
  moving mapper into transport include), risks/mitigation and verification;
  add `docs/adr/README.md` row and CHANGELOG entry. Update active docs/config:
  `openspec/config.yaml` (ceiling 494, ADR 0131 summary),
  `AGENTS.md`, `README.md`, `TODO.md` current claims,
  `docs/agents/quality-gates.md`, `architecture-rules.md`, config-api and
  json-schema docs, `docs/architecture.md` (including Mermaid if affected),
  project overview/brief/Russian overview `.doc`, `GLOSSARY*.md`; update
  Doxygen comments in touched headers; keep historical ADRs/archives frozen.
- [x] 4.4 Update active tests/fixtures hardcoded current values and JSON
  aliases: `public_surface_retirement_test.py` (3 rows/497/551/54/0.952/65 →
  0/494/548/54/0.946/64 and no "three rows remain" current claim),
  `public_surface_compression_test.py` (497→494, 54 stays, 551→548, 3→0, 65→64,
  12 stays, ratio 0.946360153256705, output 494/0, `config.yaml` 494),
  `config_api_gate_test.py`, `json_contract_generated_gate_test.py`,
  `json_schema_runtime_test.py`, `json_schema_compiled_data_test.py`,
  `json_schema_compiled_data_ownership_test.py`,
  `json_schema_enforcement_gate_test.py`, `json_schema_compiled_data_support.py`,
  `quick_architecture_hygiene_test.py`, `test_suite_retirement_test.py`,
  `archive_fact_corrections_test.py`, `critical_scenario_traceability_test.py`,
  `quality_gates_docs_gate_test.py`, `definitions_support_test.py`,
  `spec_consistency_test.py`/fixtures and any other active current-count
  assertion; never weaken assertions or rewrite historical records.

## 5. Capability, records, verification and closeout (D5)

- [x] 5.1 Add capability `quality/public-surface-exception-closure` (5
  requirements / 20 scenarios, standard tier floor 100.0) and
  `tests/quality/public_surface_exception_closure_test.py` (<=500 lines, exactly
  20 `@scenario quality/public-surface-exception-closure#...` annotations)
  covering D1–D4 positive checks and negative fixtures (stale/missing
  public-surface row, unbacked detail headers, heavy include in error.hpp,
  old paths/namespaces, raised ceilings, JSON alias drift, closure/JSON/header
  budget invariants, active tests/specs/docs/ADR updates, traceability/final
  verification). Register `nexigen_public_surface_exception_closure_test` in
  both Python branches of `tests/CMakeLists.txt` (`quality`, timeout 120,
  skip-77) and run it.
- [x] 5.2 Update `quality/traceability.tsv` and
  `quality/traceability-risk.tsv` with `quality/public-surface-exception-
  closure` bound to new test/gates (standard 100.0, measured 20/20); refresh
  stale current public-surface count/row reasons; after archive run
  `gen_scenario_map.py --update-floors --root .` (never lower floors), verify
  `check_traceability.py`, `gen_scenario_map.py --check`, `check_ratchet.py`
  (risk rows 249, capabilities 249, 20/20, floors all met).
- [x] 5.3 Run fast loop sequentially: targeted com/chrono/core/json-schema/
  packaging tests; all architecture/static gates including new capability
  test; `openspec validate close-public-surface-exceptions --strict`; `openspec
  validate --specs --strict`; `check_architecture_docs.py --root .
  --check-change-facts openspec/changes/close-public-surface-exceptions`;
  verify new capability 5 req/20 scenarios and modified spec requirement/
  scenario counts preserved, `docs-links` and `spec-consistency` green.
- [x] 5.4 Run sequential heavy verification: `scripts/run-quality-gates.sh`,
  `scripts/validate.sh --tier ci --j 64`, `scripts/validate.sh --tier
  coverage --j 64`, `scripts/validate.sh --tier coverage-com --j 64`, and final
  canonical eight-cell `scripts/run-test-matrix.sh -j 64`; all PASS zero
  failures only existing named skips; verify no budget/floor/ratchet raised,
  no new public/detail/header/source/module/CLI/target/edge and closure >50=2.
- [x] 5.5 Archive closeout: archive this change, then run once
  `python3 cmake/record_archive_fact_corrections.py --root . --write
  --successor close-public-surface-exceptions --date 2026-12-28`; verify one
  snapshot per unresolved archive, no duplicate `(archive,successor,date)`
  rows, predecessor archives byte-identical, zero amendment changes; run
  `gen_scenario_map.py --update-floors --root .`,
  `check_architecture_docs.py --root . --write`,
  `check_quality_gates_docs.py --root . --write`; verify facts: 19 modules,
  548 headers (494 public + 54 detail), 283 `source_cpp`, 23 CLI, 249
  capabilities, 1 937 requirements, 5 938 scenarios, 130 ADRs, 422 archived
  changes; strict active/specs/archived validations; `graphify update .`;
  confirm clean final tree and commit. Keep closure >50 headers and strict
  10/10 closure wave as explicit follow-up.

## Workflow follow-up

- This change closes only the three `public-surface.tsv` rows; the two
  remaining >50-closure headers (`app/application_events.hpp`,
  `logging/iceoryx2_logger.hpp`) and a subsequent `header_closure_over_50`
  2→0 reduction stay separate. No runtime/hot-path/API/schema/contract changes
  are authorized by these artifacts.
