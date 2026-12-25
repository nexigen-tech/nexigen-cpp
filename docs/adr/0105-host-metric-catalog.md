# ADR 0105: Host metric catalog — versioned registry, source extraction and compatibility gate

- **Status:** Accepted
- **Date:** 2026-12-25
- **Change:** `host-metric-catalog-contract`
- **Specs:** `observe/host-metric-catalog`
- **Decision:** Host-observable metric names, kinds, units, sources, label
  schemas, status and owners are registered in one versioned catalog
  `quality/host-metrics.tsv` and enforced by the deterministic, compiler-free
  gate `cmake/check_host_metrics_catalog.py` (rule 8.7, capability
  `observe/host-metric-catalog`). The catalog is registered as the
  `host-metric-catalog` platform contract in `quality/platform-contracts.tsv`
  (`metric-catalog`, version 1, source `quality/host-metrics.tsv`, marker
  `catalog_version 1`). Breaking row changes require a higher
  `catalog_version`; emitted descriptors/names from `nexigen-metrics-bridge`
  and `nexigen-probe` must match the registry two-way and by kind/unit. No
  metric rename/kind/unit/label change, production behavior, header, target or
  threshold change.
- **Gates:** `openspec validate host-metric-catalog-contract --strict`,
  `openspec validate --specs --strict`,
  `openspec validate --archived --strict`,
  `python3 cmake/check_host_metrics_catalog.py --root . --report`,
  `python3 tests/quality/host_metric_catalog_gate_test.py`,
  `python3 cmake/check_contract_compatibility.py --root . --report`,
  `scripts/run-quality-gates.sh`.
- **Follows:** ADR 0015, ADR 0099, ADR 0101, ADR 0104

## Context

Host observability spans `nexigen-probe` (L2 collection and probe catalog),
`nexigen-metrics-bridge` (L1 `/proc`/`/sys` collection, L1/L2 conversion into
`nexigen::metrics`, self counters and probe-state mapping), the
recorder/`metricsd` storage pipeline and the observer. Metric names, instrument
kinds, units, label sets (`source`/`entity`/`cgroup`/`device`), status and gap
semantics are an external contract, but they are duplicated as literals in the
producing tools. A rename, kind/unit change or label drift would silently break
dashboards, history and `.nxrec` continuity, and nothing checked that bridge,
probe, registry and future consumers agree.

Baseline at `HEAD b48d19ab`: 19 modules, 633 headers (580 public + 53 detail),
273 `src/` `.cpp`, 22 CLI tools, 218 capabilities, 1 758 requirements, 5 189
scenarios, 103 ADRs, 394 archived changes; `quality/platform-contracts.tsv`
had 10 rows and allowed kinds `service-name`, `pod-wire`, `binary-format`,
`ipc-protocol`, `json-schema`.

## Decision

### D1. Catalog registry schema and initial inventory

`quality/host-metrics.tsv` starts with `# catalog_version 1` and the exact
header:

```tsv
# metric	kind	unit	source	labels	status	owner
```

The initial catalog has **87** rows:

| Source | Count | Origin | Owner | Labels |
|---|---:|---|---|---|
| `l1` | 37 | `kL1Catalog` in `tools/nexigen-metrics-bridge/src/metric_catalog.cpp` (21 base + 16 optional detail descriptors) | `tools/nexigen-metrics-bridge` | `source,entity`; device-backed rows add `device` |
| `self` | 19 | `kSelfNames`/`kSelfSuffixes` in the same file (`bridge.*` observable `u64` counters, unit `1`) | `tools/nexigen-metrics-bridge` | `source,entity` |
| `probe` | 2 | probe-health state mapping (`probe.lifecycle`, `probe.source.state`, unit `state`) | `tools/nexigen-metrics-bridge` | `source,entity` |
| `l2` | 29 | string literals in `tools/nexigen-probe/src` (8 `pmu.*`, 3 `resctrl.*`, 5 `ebpf.*`, 8 `nvme.*`, 5 `gpu.*`) | `tools/nexigen-probe` | `source,entity,cgroup,device` for PMU, `source,entity,cgroup` for eBPF, `source,entity,device` for resctrl/NVMe/GPU |

Row rules:

- `metric`: unique name matching `^[a-z][a-z0-9_]*(?:\.[a-z0-9_]+)+$`.
- `kind`: `statistics`, `observable-counter-u64`,
  `observable-counter-double` or `state`, mapped from `BridgeMetricKind`
  for L1 descriptors; L2 counters are observable doubles (resctrl occupancy,
  nvme temperature/percentage/critical warning and GPU gauges are
  statistics).
- `unit`: non-empty, no whitespace; L1/L2 units match the emitting
  descriptor/table.
- `source`: `l1`, `l2`, `self` or `probe`.
- `labels`: unique, ordered comma-separated subset of
  `source,entity,cgroup,device` in that order, always including `source` and
  `entity`; device/cgroup labels are recorded for rows whose emission path can
  attach them.
- `status`: `stable` or `experimental`; all initial rows are `stable`, and
  newly introduced metrics start `experimental` in future changes until
  promoted.
- `owner`: existing module (`include/nexigen/<owner>`) or `tools/<tool>`.

### D2. Gate semantics

`cmake/check_host_metrics_catalog.py` is a deterministic, compiler- and
build-tree-free gate with `--root`, `--registry`, `--baseline`, `--git-ref`
and `--report`; exit 0 clean, 1 violation, 2 usage/read error.

1. **Schema and registry:** validate version line, exact seven-column header,
   row shape, metric regex/uniqueness, kind/unit/source/labels/status/owner,
   required labels and owner path existence.
2. **Source extraction:** statically extract emitted metrics from
   `tools/nexigen-metrics-bridge/src/metric_catalog.cpp` (`kL1Catalog`
   name/unit/kind, `kSelfNames`/`kSelfSuffixes`, `probe.*` state literals) and
   from C++ string literals in `tools/nexigen-probe/src` matching
   `(pmu|resctrl|ebpf|nvme|gpu)\.[a-z0-9_]+`. Compare two-way: emitted names
   without a row fail naming metric, source file and owner; registered rows
   with no emitted descriptor/name fail as stale; source mismatches fail; L1
   kind/unit mismatches fail naming metric, registered and emitted values.
3. **Baseline compatibility:** compare with `quality/host-metrics.tsv` from
   `--baseline PATH` or `git show <git-ref>:<registry>` (default `HEAD`). A
   removed metric or a changed kind, unit, source, labels or status requires
   `catalog_version` greater than the baseline version, otherwise the gate
   fails naming the metric and both versions; additions are allowed and
   unchanged rows pass. An explicitly supplied unreadable/malformed baseline
   exits 2.
4. **Platform-contract synchronization:** read the `host-metric-catalog` row
   in `quality/platform-contracts.tsv` and require kind `metric-catalog`,
   source `quality/host-metrics.tsv`, version equal to `catalog_version`, and
   marker equal to `catalog_version N`; mismatches fail naming both values and
   the row. `--report` prints every metric row plus metric and per-source
   counts.

### D3. Platform contract and governance wiring

- `quality/platform-contracts.tsv` gains the row
  `host-metric-catalog	tools/nexigen-metrics-bridge	metric-catalog	1	quality/host-metrics.tsv	catalog_version 1	0105-host-metric-catalog.md`;
  `check_contract_compatibility.py` allows kind `metric-catalog`, and
  `docs/agents/platform-contracts.md` documents it. Any future catalog
  version bump must also update this row and reference a new accepted ADR per
  ADR 0104/rule 8.7.
- `cmake/quality_gate_runner.py` runs `check_host_metrics_catalog`; CTest
  registers `nexigen_host_metric_catalog_gate` (real tree) and
  `nexigen_host_metric_catalog_gate_selftest`
  (`tests/quality/host_metric_catalog_gate_test.py`, fixture trees only) in
  both Python branches with `SKIP_RETURN_CODE 77`.
- Capability `observe/host-metric-catalog` binds 7 scenarios with a
  `standard`/`100.0` risk floor and `quality/traceability.tsv` row.
- Rule 8.7 names host metric catalogs as registered platform contracts;
  `docs/agents/host-metrics-catalog.md` carries schema, extraction, lifecycle,
  version procedure and review checklist; `AGENTS.md` points to it.

## Rejected alternatives

- **Keep literals in bridge, probe and registry without a catalog.** The
  proposed values would still be copied into a registry; without one
  authoritative file and source extraction, a rename or unit change in code
  would silently diverge from dashboards.
- **Keep only a generator or typed header without a gate.** A generator makes
  the catalog convenient but cannot prove probe/bridge literals match it;
  generated tables without a check still allow drift when a source literal is
  edited.
- **Free-form metric names.** Unbounded names make label/name vocabulary and
  history queries unstable; the dotted snake_case regex plus label schema
  keeps names machine-checkable.
- **Auto-renaming metrics on collision or drift.** Silent renaming breaks
  persisted history and dashboards; breaking changes must be explicit,
  versioned and ADR-backed instead.
- **Catalog endpoint or HTTP exposition now.** The observer and Prometheus
  exposition are separate concerns; the contract is the registry and gate,
  not a new runtime surface.
- **Build-time generated code / compiler-dependent scanner.** The gate stays
  compiler- and build-tree-free so it runs in fast static gates and
  pre-commit hooks; semantic providers and runtime behavior remain unchanged.

## Verification

- `python3 cmake/check_host_metrics_catalog.py --root . --report` reports
  87 metrics (`l1=37`, `l2=29`, `self=19`, `probe=2`) and exits zero;
  `python3 tests/quality/host_metric_catalog_gate_test.py` binds all seven
  scenarios with fixture trees and baselines (including fail-closed
  unregistered/stale/kind/unit/labels/version/contract cases).
- `python3 cmake/check_contract_compatibility.py --root . --report` reports
  11 contracts including `host-metric-catalog` and exits zero.
- `openspec validate host-metric-catalog-contract --strict`,
  `openspec validate --specs --strict` and `openspec validate --archived
  --strict` pass; `scripts/run-quality-gates.sh` and the sequential test matrix
  pass with expected facts `219` capabilities, `1759` requirements, `5196`
  scenarios, `104` ADRs and `395` archived changes.
