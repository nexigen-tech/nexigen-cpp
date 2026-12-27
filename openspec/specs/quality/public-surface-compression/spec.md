# quality/public-surface-compression Specification

## Purpose

Guard the compressed installed public header surface: hold the public header
count at 500 headers (77 removals, 553 total), preserve symbols, layouts,
behavior and external contracts through consolidation, enforce the lowered
shrink-only build budget, and keep the net-zero-or-smaller layout rule and
ADR 0122 inventory traceable.

## Requirements

### Requirement: The installed public header surface is compressed to the 500-header ceiling

The repository SHALL reduce the installed public header count from 577 to 500
(77 removals, no additions), lowering total headers from 630 to 553 with 53
`detail/` headers while keeping 19 modules, 274 `source_cpp` and 23 CLI tools,
following the ADR 0122 inventory and bounded frozen-value grouping exception.

#### Scenario: Public surface meets the 500-header ceiling

- **WHEN** the header tree under `include/nexigen/` is counted after the change
- **THEN** there are exactly 500 public headers, 53 detail headers and 553 total headers, with 19 modules, 274 `source_cpp` files and 23 CLI tools unchanged

#### Scenario: Removed inventory covers exactly 77 public headers

- **WHEN** the ADR 0122 removal inventory is checked against the deleted header paths
- **THEN** exactly 77 public headers were removed across app (2), canopen (21), chrono (5), com (8), core (8), diagnostics (1), exec (9), hub (1), hw (5), logging (3), metrics (1), phm (1), recorder (4), runtime (3), synchro (3), tracing (1) and wire (1), and no non-inventory public header was deleted

#### Scenario: Frozen-value grouping follows the amended layout rule

- **WHEN** `openspec/config.yaml`, `docs/agents/architecture-rules.md` and AGENTS.md are inspected for the file-per-entity policy
- **THEN** they keep one header per behavior-bearing class/entity but permit the ADR 0122 exception for small frozen value/vocabulary records merged into their owning existing public header, and no behavior-bearing class or config-api-pinned header was merged

#### Scenario: No compatibility shims remain for removed headers

- **WHEN** the removed header paths are searched for alias, forwarding or shim headers
- **THEN** none exists, no `// nexigen-shim:` marker was added, `quality/shim-budget.tsv` counts stay at zero, and external consumers are documented as migrating to the owning headers as a BREAKING source change

#### Scenario: Removed public headers disappear from includes and install sets

- **WHEN** `include/`, `src/`, `tests/`, `tools/`, `examples/`, CMake `FILE_SET HEADERS` lists and installed packages are inspected
- **THEN** no removed path remains referenced or installed, and ownership/install checks report exactly 500 installed public headers plus the 11 definitions-support rows

### Requirement: The PCH prelude leaves the public surface and JSON budget metrics drop

`nexigen/core/pch.hpp` SHALL move to `src/core/pch.hpp` with PCH, CMake and
configure fixtures updated, and the change SHALL lower `json_reach_share` to
1.4 % (7/500), `json_direct_carriers` to 6, `public_headers` to 500 and
`header_ratio` to 0.984 in the same change.

#### Scenario: PCH prelude leaves the installed surface

- **WHEN** the package headers and PCH configuration are inspected
- **THEN** `include/nexigen/core/pch.hpp` no longer exists, `src/core/pch.hpp` is used by `nexigen_precompile`, the prelude content and per-target PCH behavior are unchanged, and neither COM nor COM-free installs contain the PCH path

#### Scenario: JSON reach and direct carriers lower to the measured values

- **WHEN** the header graph and build-budget gate run after consolidation
- **THEN** `json_reach_share` is 1.4 % (7 of 500 headers) and `json_direct_carriers` is 6, with both shrink-only ceilings lowered in `quality/build-budget.tsv` and the JSON-free header list pruned from 241 to 219 entries

#### Scenario: Header ratio and closure ceilings are lowered to measurement

- **WHEN** `check_build_budget.py --root .` compares the measured values with the recorded ceilings
- **THEN** `public_headers` is 500, `header_ratio` is 0.984 (500/508) and both ceilings were lowered in this change, while `header_closure_over_50` stays at or below 2 (lowered to the measured value if consolidation removes a wide header) and fan-in/closure/size gates pass

#### Scenario: Authorities and tests match the new measured values

- **WHEN** the quality specifications, quality docs and repository-level gate tests are inspected
- **THEN** `quality/public-surface`, `app/compile-surface`, `docs/agents/quality-gates.md`, `tests/quality/spec_consistency_test.py`, `tests/quality/config_api_gate_test.py` and `tests/quality/json_contract_generated_gate_test.py` agree on 500 public headers, 553 total headers, ratio 0.984, 7/500 JSON reach and 6 direct carriers

### Requirement: Consolidated headers preserve behavior, CMake ownership and external contracts

Merging declarations into owning headers SHALL preserve symbol namespaces,
signatures, memory layout, `to_string`, `std::formatter`, JSON and runtime
behavior; CMake ownership, config-api, JSON schemas and platform contracts
SHALL remain unchanged except the smaller installed header set.

#### Scenario: Merged symbols preserve behavior and layout

- **WHEN** the moved types/functions are compiled and exercised through their new owning headers, including the internal-only `sha256.hpp` helper-namespace rename
- **THEN** namespaces, signatures, `noexcept`/`constexpr` qualifiers, sizes/alignment, diagnostics, `std::format` and `to_json`/`from_json` output match the pre-change behavior and golden tests pass unchanged

#### Scenario: CMake ownership and install surface match the compressed tree

- **WHEN** the module `FILE_SET HEADERS` lists, ownership map, install-surface test and packaging smoke test run in COM and COM-free modes
- **THEN** each of the 500 public headers belongs to exactly one owning target/module, the 11 definitions-support headers remain the only installed detail headers, no private header is installed, no module edge or target was added or removed, and the removed-header rows are pruned from `cmake/header-closure-budget.tsv` (42→40) and `cmake/com-groups.tsv` (75→67) while vocabulary/transport groups stay valid

#### Scenario: Config API and external contracts stay unchanged

- **WHEN** `check_config_api --report`, JSON schema compatibility/generated/field-coverage/enforcement gates and platform-contract gates run
- **THEN** the config API registry remains `# config_api 3` with all 72 types and 23 pinned headers present, all 28 JSON schemas (24 config) stay at `schemas_version 1` with `migration_candidates=0`, all 13 platform contracts remain valid, and no removed header is a config-api, schema-catalog or platform-contract source

#### Scenario: Existing runtime and hot paths remain unchanged

- **WHEN** the logging, metrics, tracing, chrono, com, app, exec, hub, recorder, phm, sm, synchro, canopen, hw, wire, runtime and core test suites run
- **THEN** outputs, formats, defaults, diagnostics, degraded paths, latency/allocation invariants and public header-printing rules match the pre-change results

### Requirement: The public-surface budget and net-shrink policy remain enforced

`cmake/check_build_budget.py` SHALL enforce the lowered shrink-only ceilings;
a new public header SHALL require removing or merging another public header or
an ADR naming the metric and new value, and the layout and budget rules SHALL
state this net-shrink policy.

#### Scenario: New public header fails closed above the ceiling

- **WHEN** a fixture adds a 501st public header without lowering another or adding an ADR that names `public_headers` and the new value
- **THEN** the build-budget check fails naming `public_headers`, the measured value and the recorded ceiling, and the fixture test covers the failure

#### Scenario: Lowering below the ceiling requires the same-change ratchet

- **WHEN** a fixture removes a public header while leaving the recorded `public_headers` ceiling at 500 or leaves `header_ratio` above the measured value
- **THEN** the build-budget check fails asking for the ceiling to be lowered in the same change

#### Scenario: Net-shrink rule and layout exception are documented

- **WHEN** architecture-rules rule 7.4/7.8, `docs/agents/config-api.md`-adjacent layout guidance, AGENTS.md, `docs/agents/quality-gates.md` and ADR 0122 are inspected
- **THEN** they require net-zero-or-smaller public surface for new headers (or a value-naming ADR), document the frozen-value grouping exception and the 500-header ceiling, and state that the existing `public-surface.tsv` six rows are unchanged

#### Scenario: Removed-header reintroduction and stale lists fail closed

- **WHEN** a fixture reintroduces a removed header, adds a shim for it, or leaves a removed path in `cmake/json-free-headers.txt`, CMake header lists or `cmake/public-surface.tsv`
- **THEN** the relevant gate (`check_public_surface`, `check_build_budget`, `check_json_free`, `check_layering` or install-surface) fails naming the offending path

### Requirement: Traceability, ADR, documentation and final matrix verification record the compression

Capability `quality/public-surface-compression` SHALL bind 20 scenarios at
floor 100.0; ADR 0122 SHALL record the BREAKING removals, inventory, layout
exception and migration; facts, docs, amendments and final sequential
full-matrix verification SHALL be completed.

#### Scenario: Traceability and facts reflect the compressed tree

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check`, `check_ratchet.py` and `check_architecture_docs.py --show-facts` run after archive
- **THEN** `quality/public-surface-compression` is bound at floor 100.0 (20/20), all 240 capabilities meet floors, facts are modules 19, headers 553 (500 public + 53 detail), `source_cpp` 274, CLI 23, capabilities 240, requirements 1 891, scenarios 5 756, ADRs 121 and archived changes 413

#### Scenario: ADR and documentation record the compression and migration

- **WHEN** ADR 0122, `docs/agents/config-api.md`/quality-gates/architecture rules, AGENTS.md, CHANGELOG, GLOSSARY/GLOSSARY_RUS, `docs/architecture.md` mermaid/facts/module tables, project overview/brief/README and affected module docs/specs are inspected
- **THEN** they record the 500-header ceiling, the 77 removed headers and their owning destinations, the BREAKING migration without shims, the file-per-entity exception, the updated budget/spec values and the final matrix outcome, and `check_docs_links.py` is green

#### Scenario: Final sequential verification and full matrix pass

- **WHEN** strict OpenSpec validation, static quality gates, targeted suites, CI tier, both coverage tiers and the canonical eight-cell `scripts/run-test-matrix.sh -j 64` run sequentially in this final wave
- **THEN** all steps/cells pass with zero failures and only existing named skips, temporary-copy negative fixtures fail closed for new/removed/mis-budgeted headers, facts/archives/amendments are current and the worktree is clean with no generated logs committed
