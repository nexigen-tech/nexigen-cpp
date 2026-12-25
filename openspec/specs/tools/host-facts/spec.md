# tools/host-facts Specification

## Purpose
Defines the single shared build-tree-only read-only procfs/sysfs collection layer, canonical host-fact registry, degradation/warning semantics, bridge/observe adapter contract preservation and consistency gate owned by `tools/host-facts` (ADR 0106).

## Requirements

### Requirement: Shared host-facts layer owns procfs/sysfs collection

The shared read-only L1 host and hardware collection SHALL live in `tools/host-facts/` as the build-tree-only STATIC target `nexigen_host_facts` in namespace `nexigen::tools::host`, with headers under `tools/host-facts/include/nexigen/tools/host/`, injected procfs/sysfs roots, bounded parsing, and no installed public headers or module rank; bridge and observe SHALL link it instead of duplicating parsers.

#### Scenario: Shared layer target and namespace resolve

- **WHEN** a tool or test translation unit includes a header from `tools/host-facts/include/nexigen/tools/host/`
- **THEN** it compiles in `nexigen::tools::host` and links the `nexigen_host_facts` STATIC target

#### Scenario: Shared layer is tool-local only

- **WHEN** a build is installed into a scratch prefix or module ranks are inspected
- **THEN** no `nexigen/tools/host/*` header is installed, `cmake/layering.tsv` gains no row, and public header facts stay 580 public / 53 detail

#### Scenario: Bridge and observe link the shared target

- **WHEN** `tools/nexigen-metrics-bridge` and `tools/nexigen-observe` CMake targets are inspected
- **THEN** both link `nexigen_host_facts` and neither compiles its own procfs/sysfs parser sources

#### Scenario: Adapters carry no direct file-open parsing

- **WHEN** bridge `src/l1_collector.cpp` and observe `src/host/host_collector.cpp` are scanned
- **THEN** each includes a shared header and contains no direct `::open`, `fopen`, or `std::ifstream` procfs/sysfs access

### Requirement: Canonical host-fact registry is the single source of truth

`quality/host-facts.tsv` SHALL be a versioned strict registry (`# facts_version 1`) of canonical host facts with kind, unit, source, bridge-metric mapping, observe-path mapping, status and owner, checked by `cmake/check_host_facts.py` against `quality/host-metrics.tsv`, the adapters and the `host-facts` platform-contract row (ADR 0106).

#### Scenario: Registry schema and uniqueness are validated

- **WHEN** `quality/host-facts.tsv` is parsed
- **THEN** every row has unique fact id, valid kind, non-empty unit and source, status `stable|experimental`, owner `tools/host-facts`, and at least one non-`-` consumer mapping

#### Scenario: Bridge L1 metrics map one-to-one to facts

- **WHEN** the catalog gate compares the registry with `quality/host-metrics.tsv`
- **THEN** each of the 37 `l1` metrics appears in exactly one `bridge_metric` cell and every non-`-` mapping resolves to an `l1` metric row

#### Scenario: Breaking fact row needs a version bump

- **WHEN** an existing fact is removed or its kind, unit, source, mappings or status changes without `facts_version` above the baseline
- **THEN** `check_host_facts.py` exits non-zero naming the fact and both versions

#### Scenario: Platform contract row stays synchronized

- **WHEN** `facts_version` or the registry source marker differs from the `host-facts` row in `quality/platform-contracts.tsv` (`host-fact-model`, ADR 0106)
- **THEN** the gate exits non-zero naming both values and the platform-contract row

#### Scenario: Unregistered or orphan mapping fails

- **WHEN** a registry mapping references an unknown metric or field, or a known procfs/sysfs fact is emitted without a registry row
- **THEN** the gate exits non-zero naming the fact, mapping and owner

### Requirement: Shared model preserves degradation and warning semantics

The shared layer SHALL expose bounded typed host facts and source statuses (`none`, `missing`, `permission`, `malformed`, `transient`), cache slow sources across samples, perform only read-only opens, degrade only the affected source, and preserve warning thresholds and kinds for IRQ/softirq rates, imbalance, RT overlap, thermal/hwmon, EDAC and PCIe AER.

#### Scenario: Partial source degradation is isolated

- **WHEN** one `/proc` or `/sys` source is absent, permission-denied or malformed on a fixture root
- **THEN** only that source is marked unavailable with path and error class while other facts still populate

#### Scenario: Read-only access is enforced by construction

- **WHEN** shared-layer sources are scanned and fixture tests run
- **THEN** only `O_RDONLY` reads occur, observed files stay unchanged, and no write, unlink, chmod or sysfs store call exists

#### Scenario: Warning kinds and thresholds are preserved

- **WHEN** the shared warning evaluator runs against bridge and observe fixture thresholds
- **THEN** emitted warning kinds, subjects, values and thresholds match the pre-extraction behavior

#### Scenario: Slow sources are cached across samples

- **WHEN** consecutive samples run against unchanged CPU/inventory/sensor fixtures
- **THEN** cached slow sources are reused within their cache interval and refreshed after it

#### Scenario: Source recovery clears unavailable state

- **WHEN** a previously unreadable fixture source becomes readable on a later sample
- **THEN** its status becomes available and the previous unavailable state is replaced

### Requirement: Bridge and observe adapters preserve existing contracts

The bridge adapter SHALL preserve all 37 `l1` host-metric names, kinds, units, labels, availability/missing/malformed masks, detail caps and sample bounds; the observe adapter SHALL preserve `HostSnapshot` JSON sections, field names, source ids/statuses, warnings, HTTP/API/UI/offline behavior; no public API, CLI flag, metric, label or schema SHALL change.

#### Scenario: Bridge L1 golden samples stay identical

- **WHEN** `nexigen_metrics_bridge_l1_tests` runs on the shared fixture corpus
- **THEN** sample names, labels, values, ordering and detail caps match the pre-extraction golden output

#### Scenario: Bridge availability masks stay identical

- **WHEN** fixture sources are missing or malformed
- **THEN** `available_mask`, `missing_mask`, `malformed_mask` and error count match pre-extraction results

#### Scenario: Observe host snapshot golden JSON stays identical

- **WHEN** `nexigen_observe_host_tests` runs on the shared fixture corpus
- **THEN** serialized `HostSnapshot` sections, source statuses, warning fields and timestamps match pre-extraction output

#### Scenario: Observe API and UI see unchanged data

- **WHEN** observe HTTP, offline, snapshot and UI static tests run
- **THEN** host and hardware responses, field names, warnings and rendered values are unchanged

#### Scenario: No public surface or schema drift occurs

- **WHEN** public-surface, build-budget, host-metric-catalog and platform-contract gates run
- **THEN** public headers stay 580, catalog stays 87 metrics at version 1, and existing contract rows are unchanged

### Requirement: Shared fixtures, consistency tests and docs prove one source

One shared procfs/sysfs fixture corpus under `tools/host-facts/tests/fixtures/` SHALL serve shared, bridge and observe tests; new C++ and gate tests, traceability/risk rows, ADR 0106, docs, rule 3.7, generated facts and amendments SHALL record the single layer and the `host-facts` platform contract.

#### Scenario: Shared fixture corpus drives all three suites

- **WHEN** `nexigen_host_facts_tests`, bridge L1 tests and observe host tests run
- **THEN** all three consume the shared fixture corpus and pass fixture-driven assertions

#### Scenario: Consistency gate and fixture tests pass

- **WHEN** `check_host_facts.py --report` and its fixture test suite run
- **THEN** the gate reports the fact and mapping counts, accepts valid fixtures, and fails closed on unregistered, stale, malformed or version-mismatched rows

#### Scenario: Traceability and scenario map stay current

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run
- **THEN** `tools/host-facts` is bound to existing tests with risk floor 100.0, all capabilities meet floors, and scenario-map floors are updated

#### Scenario: ADR, rules and docs record the layer

- **WHEN** `docs/adr/0106-host-facts-layer.md`, `docs/agents/host-metrics-catalog.md`, `docs/agents/host-facts.md`, rule 3.7, architecture docs, `docs/observe.md` and `docs/metrics-bridge.md` are inspected
- **THEN** the shared owner, registry schema, adapter mapping and rejected alternatives are documented and linked from AGENTS

#### Scenario: Duplicate-parser regression fails

- **WHEN** a bridge or observe source reintroduces direct procfs/sysfs parsing or an unregistered mapping
- **THEN** the consistency gate or its fixture test fails closed naming the offending source or fact
