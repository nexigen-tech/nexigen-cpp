# Proposal

## Why

Host observability now spans `nexigen-probe` (L2 collection and probe catalog),
`nexigen-metrics-bridge` (L1 `/proc`/`/sys` collection, L1/L2 conversion into
`nexigen::metrics`, self counters and probe health), the recorder/`metricsd`
storage pipeline, and the upcoming `nexigen-observe` reader. Metric names,
instrument kinds, units, label sets (`source`/`entity`/`cgroup`/`device`),
status and gap semantics are effectively an external contract, but today they
are duplicated as literals:

- `tools/nexigen-metrics-bridge/src/metric_catalog.cpp` owns 37 L1 descriptors,
  19 `bridge.*` self counters and probe-state mapping (`probe.lifecycle`,
  `probe.source.state`);
- `tools/nexigen-probe/src` owns the L2 metric names (`pmu.*`, `resctrl.*`,
  `ebpf.*`, `nvme.*`, `gpu.*`);
- observers/dashboards/history will consume these names and labels directly.

A rename, kind change, unit change or label drift would silently break
dashboards and `.nxrec` continuity, and nothing mechanically checks that probe,
bridge, registry and future observer agree. This change introduces one
versioned host-metric catalog, a deterministic completeness/drift gate, and
registers the catalog as a platform contract (ADR 0104 policy). It does not
change emitted metrics or runtime behavior.

Baseline on clean `HEAD b48d19ab` (after `logging-file-retention-placement`):
19 modules, 633 headers (580 public + 53 detail), 273 `src/` `.cpp`, 22 CLI
tools, 218 capabilities, 1 758 requirements, 5 189 scenarios, 103 ADRs,
394 archived changes; `quality/scenario-map.tsv` 2 351 / 5 189 = 45.31 %
(70 ratchet gates + 218 risk floors).

## What Changes

- **Add `quality/host-metrics.tsv`.** Versioned catalog with
  `# catalog_version 1` and strict columns
  `# metric<TAB>kind<TAB>unit<TAB>source<TAB>labels<TAB>status<TAB>owner`.
  Initial rows cover all current host metrics: 37 bridge L1 descriptors, 19
  `bridge.*` self counters, 2 probe health/state gauges, and 29 L2 probe
  metrics (exact count measured from code during implementation and recorded in
  ADR 0105). `kind` is `statistics|observable-counter-u64|
  observable-counter-double|state`; `source` is `l1|l2|self|probe`; `labels`
  is a comma-separated subset of `source,entity,cgroup,device` including
  `source,entity`; `status` is `stable|experimental`; `owner` is an existing
  module or `tools/<tool>`.
- **Add `cmake/check_host_metrics_catalog.py`.** Build-free gate
  (`--root`, `--registry`, `--baseline`, `--git-ref`, `--report`):
  - validates catalog version, strict columns, unique metric names, kind/unit/
    source/labels/status/owner, required `source,entity` labels;
  - extracts emitted descriptors/names from the owning production sources:
    bridge `kL1Catalog` (name/unit/kind) and `kSelfNames`/`kSelfSuffixes`,
    probe state names (`probe.lifecycle`, `probe.source.state`), and probe L2
    metric name literals (`pmu.*`, `resctrl.*`, `ebpf.*`, `nvme.*`, `gpu.*`);
  - fails for unregistered emitted metrics, stale/unemitted registered rows,
    kind/unit mismatch, malformed label schemas, and missing/invalid owner;
  - compares against baseline `quality/host-metrics.tsv` (git ref or
    `--baseline`): removal or change of kind/unit/source/labels/status for an
    existing metric requires a higher `catalog_version`, else fails naming
    metric and both versions; additions are allowed (new rows default
    `experimental` unless promoted);
  - reads the `host-metric-catalog` row in `quality/platform-contracts.tsv`
    and requires its version and source marker (`catalog_version N`) to match
    the catalog's version/source.
- **Register the catalog as a platform contract.** Add
  `host-metric-catalog` row to `quality/platform-contracts.tsv`
  (`tools/nexigen-metrics-bridge`, kind `metric-catalog`, version 1,
  `quality/host-metrics.tsv`, marker `catalog_version 1`, ADR
  `0105-host-metric-catalog.md`); extend
  `cmake/check_contract_compatibility.py` allowed kinds with
  `metric-catalog`; update `docs/agents/platform-contracts.md`.
- **Spec, tests and traceability.** Add new capability
  `observe/host-metric-catalog` with one requirement body <=500 chars and 7
  scenarios; add fixture test `tests/quality/host_metric_catalog_gate_test.py`;
  register `nexigen_host_metric_catalog_gate` and
  `nexigen_host_metric_catalog_gate_selftest` in both Python branches of
  `tests/CMakeLists.txt`; add gate to `cmake/quality_gate_runner.py`; add
  traceability row (`nexigen_host_metric_catalog_gate`,
  `nexigen_host_metric_catalog_gate_selftest`) and risk row (`standard`, floor
  `100.0`). Regenerate map and run `gen_scenario_map.py --update-floors` at
  closeout per ADR 0099.
- **Rule, ADR and docs.** Extend rule 8.7 wording (or add 8.8) so host metric
  catalogs are a registered platform contract with version + ADR + source
  marker; add `docs/agents/host-metrics-catalog.md` (catalog schema, source
  extraction, stable/experimental lifecycle, breaking-change procedure, review
  checklist); add ADR **0105** (Accepted, 2026-12-25) recording initial
  metric inventory/counts, label/status policy, gate, rejected alternatives
  (keep literals in three places, generated code only without registry/gate,
  free-form metric names, auto-renaming), and verification; update
  `docs/agents/quality-gates.md`, `docs/metrics-bridge.md`,
  `docs/architecture.md`, `CHANGELOG.md`, facts, Russian `.doc` and
  append-only amendments.
- **No production behavior change:** no metric name/kind/unit/label change, no
  runtime hot-path change, no new public header/target/CLI, no threshold/floor
  lowering.

## Capabilities

### New Capabilities

- `observe/host-metric-catalog`: versioned registry and gate for host-observable
  metric names, kinds, units, labels, status, source coverage and platform
  contract version (7 scenarios).

### Modified Capabilities

_None._

## Impact

- **Performance, latency, memory:** tooling/governance only; zero runtime
  effect (0 ns, 0 bytes), no production binary/header/API change. Gate is a
  cold Python TSV/source parse without compiler/build tree.
- **Tooling/tests:** `quality/host-metrics.tsv`,
  `cmake/check_host_metrics_catalog.py`, fixture test
  `tests/quality/host_metric_catalog_gate_test.py`, two Python CTests,
  `cmake/quality_gate_runner.py`, `quality/platform-contracts.tsv` (+1 row),
  `cmake/check_contract_compatibility.py` (+allowed kind),
  `quality/traceability.tsv`, `quality/traceability-risk.tsv`, regenerated
  scenario map and raised floors.
- **Specs/docs/records:** new `observe/host-metric-catalog` spec; ADR 0105 +
  `docs/adr/README.md`; rule update + AGENTS pointer;
  `docs/agents/host-metrics-catalog.md`; `docs/agents/platform-contracts.md`
  kind list; `docs/agents/quality-gates.md`; `docs/metrics-bridge.md`;
  `docs/architecture.md`; `CHANGELOG.md`; generated facts/overview and
  append-only `amendment.md`.
- **Gates:** `openspec validate host-metric-catalog-contract --strict`;
  `openspec validate --specs --strict` (219/0 after archive);
  `python3 cmake/check_host_metrics_catalog.py --root . --report` (87 metrics)
  and fixture test; `python3 cmake/check_contract_compatibility.py --root .`
  (11 contracts); `check_ratchet`, `gen_scenario_map --check`,
  `check_traceability`, `check_architecture_docs`, `check_docs_links`,
  `scripts/run-quality-gates.sh`; targeted quality tests; canonical sequential
  eight-cell `scripts/run-test-matrix.sh -j 64` and both coverage tiers with
  `-j 64`.
- **Expected facts after archive:** modules 19; headers 633 (580 public + 53
  detail); `source_cpp` 273; CLI tools 22; capabilities **218 -> 219**;
  requirements **1 758 -> 1 759**; scenarios **5 189 -> 5 196**; ADRs
  **103 -> 104**; archived changes **394 -> 395**.
