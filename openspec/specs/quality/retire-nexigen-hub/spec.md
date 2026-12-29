# quality/retire-nexigen-hub Specification

## Purpose

Defines the complete retirement of the superseded `nexigen-hub` module,
executable, tests and orphan HTTP parser/fuzz target while keeping
`nexigen-observe` as the sole observability console and updating all active
contracts, budgets, records and verification.

## Requirements

### Requirement: Hub module and executable are completely removed

The `hub` module and `nexigen-hub` executable SHALL be deleted with their public
headers, source units, target/export/install rules, tests, packaging probes and
docs references; no compatibility shim, alias target, replacement `/api/*`
route or new public header is added, and all build/quality counters move to the
post-hub inventory.

#### Scenario: Hub sources targets and capability specs are gone

- **WHEN** the tree is inspected after the change
- **THEN** `include/nexigen/hub/`, `src/hub/`, `tools/nexigen-hub/`, `tests/hub/`, the four `openspec/specs/hub/*` capabilities, `nexigen_hub`/`nexigen::hub` target/export/install entries and hub packaging probes do not exist, while `nexigen-observe` remains intact

#### Scenario: Installed package and tools omit hub

- **WHEN** COM and COM-free builds configure, install and run packaging smoke/consumer checks
- **THEN** no hub header, archive, export target or `nexigen-hub` binary is produced or installed, installed tools are `nexigen-exec`/`nexigen-export` (COM/always respectively), and the packaging consumer no longer references `nexigen::hub`

#### Scenario: Module graph and facts reflect eighteen modules

- **WHEN** layering, link-graph, public-surface and architecture-doc gates run
- **THEN** `cmake/layering.tsv` and `cmake/link-targets.tsv` declare 18 modules without `hub`, no new module/target/header/edge/shim exists, and facts read 18 modules, 534 headers (480 public + 54 detail), 274 `source_cpp` and 22 CLI tools

#### Scenario: Hub tests and scheduling entries are gone

- **WHEN** tests and the canonical eight-cell matrix are inspected and run with `-j 64` sequentially
- **THEN** `nexigen_hub_tests`, `nexigen_hub_cli_tests`, `nexigen_hub_help`, hub PCH/coverage entries and hub coverage regex targets are absent, all cells pass with zero failures and only pre-existing named skips, and COM-free and COM configuration remain valid

### Requirement: HTTP parser helper and its fuzz target are retired

`include/nexigen/core/http_parse.hpp` and its HTTP parser fuzz target/corpus
SHALL be removed with the hub consumer; the fuzz contract, CI matrix, status
gate and active documentation SHALL describe the five remaining fuzz targets
without adding a replacement target or public header.

#### Scenario: HTTP parser header and fuzz artifacts are deleted

- **WHEN** `include/`, `tests/fuzz/`, `cmake/Fuzzers.cmake`, CI workflows, fuzz scripts and active docs are inspected
- **THEN** `http_parse.hpp`, `http_parse_fuzz.cpp`, `corpus/http_parse/`, `nexigen_http_parse_fuzz`, its CI/status entries and active examples are absent, while no non-hub source includes the removed header

#### Scenario: Five remaining fuzz targets stay registered

- **WHEN** `cmake/check_fuzz_status.py`, `cmake/Fuzzers.cmake`, `scripts/run-fuzz-matrix.sh` and `.github/workflows/ci.yml` are inspected and self-tested
- **THEN** the registry lists exactly `eds_sdo`, `nxrec_reader`, `mcap_chunk`, `settings_json` and `schema_descriptor`; the status self-test passes for five fresh targets and no removed target is required

#### Scenario: Fuzz contract and docs move from six to five

- **WHEN** `openspec/specs/quality/definition-of-done/spec.md` and active README/quality docs are inspected
- **THEN** the fuzz requirement and regression checks name five targets (no HTTP parser), the fuzz-matrix examples list five, and no active claim says six fuzz targets exist

#### Scenario: Removed parser leaves clean public and JSON evidence

- **WHEN** public-header, build-budget, JSON-free and header-cost gates run
- **THEN** the removed header is absent from CMake/install/public-surface/JSON-free inventories, no stale path row remains, and the JSON-free list is 209 headers with 6 direct JSON carriers unchanged

### Requirement: Build budgets and ratchet retirement are authoritative

`quality/build-budget.tsv` SHALL record the measured post-hub values with ADR
0133, and `cmake/check_ratchet.py` SHALL allow removing the retired `hub`
ratchet rows only when an accepted ADR names the exact gate and scope; all
remaining budgets/floors SHALL stay enforced without silent relaxation.

#### Scenario: Build-budget rows equal measured post-hub values

- **WHEN** `check_build_budget.py --root .` runs
- **THEN** it reports `public_headers` 480, `header_ratio` 0.9375 (480/512 cpp), `json_reach_share` 1.5 % (7/480), `json_direct_carriers` 6 and `header_closure_over_50` 0, with rows citing ADR 0133 where values change and all shrink-only/ADR governance checks passing

#### Scenario: ADR-backed ratchet row retirement is fail-closed

- **WHEN** `check_ratchet.py` checks the tree and its self-test fixture removing a ratchet row without an ADR
- **THEN** `coverage.module hub` and `traceability.scenario hub` are accepted as removed only because ADR 0133 names both gate/scope pairs, while an unbacked removal exits non-zero with the gate/scope diagnostic

#### Scenario: Traceability and risk registries drop hub capabilities

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run
- **THEN** the four hub risk/traceability rows and hub capability specs are removed, `quality/retire-nexigen-hub` is bound 20/20 at floor 100.0, the risk registry has 247 rows (critical 103 / standard 94 / low 50), the ratchet has 68 rows, and global/tier floors are raised by script with no floor lowered

#### Scenario: Supporting quality evidence is refreshed without stale hub rows

- **WHEN** configure-equivalence, measurement-calibration, tidy, header-cost and JSON-free gates run
- **THEN** both configure fixtures exclude hub targets/sources, the incremental sample no longer names `src/hub/discovery.cpp`, header-cost/sample both have 48 protocol-v1 headers within the unchanged 5 000 ms hard bound, tidy baseline is 77 rows/241 findings, and no stale hub row remains

### Requirement: Active contracts docs and TODO describe the post-hub tree

Active specifications, documentation, Mermaid diagrams, glossaries and backlog
SHALL describe the post-hub system with no dangling hub routes/headers/tools,
while historical ADRs, archived changes, dated analysis snapshots and saved
exploration records stay byte-identical and no new schema/contract/default is
introduced.

#### Scenario: Active specs and diagrams are hub-free and strict-valid

- **WHEN** `openspec validate --specs --strict`, `check_architecture_docs.py` and diagram/rank checks run
- **THEN** hub capabilities are gone, modified contracts reflect 480 public headers and five fuzz targets, the architecture rank table/diagrams show 18 modules without a hub node/edge, `nexigen-observe` is the sole observability console, and counts are 247 capabilities / 1 903 requirements / 5 840 scenarios

#### Scenario: Active prose and navigation have no broken hub references

- **WHEN** `check_docs_links.py`, `check_quality_gates_docs.py` and docs tests run
- **THEN** `docs/nexigen-hub.md` and `docs/articles/hub.md` are deleted, README/architecture/project brief+overviews/glossaries/observe/docs agents/articles/mkdocs contain no active hub instructions or links, the generated quality summary matches authorities, and historical records stay byte-identical

#### Scenario: TODO keeps historical status and drops the hub dashboard item

- **WHEN** `TODO.md` and `quality/quick-architecture-hygiene` tests/spec are inspected
- **THEN** the historical 2026-12-25 note and later sections stay intact, the open `nexigen-hub` dashboard item and any claim that hub remains planned are removed, and the quick-hygiene scenario accepts the retired item without weakening its other assertions

#### Scenario: Preserved contracts and observability tool stay unchanged

- **WHEN** public-surface, platform-contract, config-api, JSON-schema/runtime/enforcement, host-metrics/facts and `nexigen-observe` build/guard tests run
- **THEN** public-surface stays zero-row at 480 headers, 14 platform contracts/28 schemas/config-api 72/258/23 and host registries pass, `nexigen-observe` remains independent of the removed hub and tool-local, and no schema/example/diagnostic/default changes occur

### Requirement: Records tests and final verification close hub retirement

Capability `quality/retire-nexigen-hub` SHALL be bound by a dedicated
20-scenario quality test and CTest registration, recorded in ADR 0133 and
traceability/facts/ledger closeout, and closed only after sequential
verification passes with no lightened gates.

#### Scenario: Retirement test and CTest bind all twenty scenarios

- **WHEN** `tests/quality/retire_nexigen_hub_test.py` and `tests/CMakeLists.txt` are inspected and the test runs
- **THEN** the test is at most 500 lines, has exactly 20 `@scenario quality/retire-nexigen-hub#...` annotations, passes, and `nexigen_retire_nexigen_hub_test` is registered in both Python branches with quality label, timeout 120 and skip-return-77 fallback

#### Scenario: ADR traceability and facts record the retirement

- **WHEN** `check_adr_index.py`, traceability/risk/scenario-map gates and `check_architecture_docs.py --show-facts` run after archive
- **THEN** ADR 0133 is Accepted on 2026-12-29 and indexed, `quality/retire-nexigen-hub` is bound 20/20 standard floor 100.0, and facts are 18 modules, 534 headers (480 public + 54 detail), 274 `source_cpp`, 22 CLI, 247 capabilities, 1 903 requirements, 5 840 scenarios, 132 ADRs and 424 archived changes

#### Scenario: Final sequential verification passes without lowering

- **WHEN** static gates, targeted app/logging/packaging/quality tests, `validate.sh --tier ci`, both coverage tiers and the canonical eight-cell matrix run sequentially with `-j 64`
- **THEN** all steps/cells pass with zero failures and only existing named skips, coverage floors and remaining ratchet/budget thresholds are not lowered, and the only documented value increases are ADR 0133 `json_reach_share` 1.5 and script-raised traceability floors

#### Scenario: Single-pass ledger closeout leaves historical records frozen

- **WHEN** `record_archive_fact_corrections.py --root . --write --successor retire-nexigen-hub --date 2026-12-29` runs after archive and `graphify update .` completes
- **THEN** the ledger adds one snapshot per unresolved archive with no duplicate keys, predecessor archives/expected-facts and historical ADRs remain byte-identical, facts stay recorded, and the worktree is clean after the change commit
