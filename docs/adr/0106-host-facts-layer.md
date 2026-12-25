# ADR 0106: Host facts layer — shared read-only procfs/sysfs collection and canonical registry

- **Status:** Accepted
- **Date:** 2026-12-26
- **Change:** `host-facts-layer`
- **Specs:** `tools/host-facts`
- **Decision:** Host and hardware L1 collection for `nexigen-metrics-bridge`
  and `nexigen-observe` lives in one build-tree-only static layer
  `tools/host-facts/` (`nexigen_host_facts`, namespace
  `nexigen::tools::host`), with one explicit read-only source registry
  (`kHostSources`), one bounded parser/cache/warning model and one shared
  fixture corpus. The canonical fact inventory is `quality/host-facts.tsv`
  (`# facts_version 1`, 71 facts: 37 bridge mappings and 46 observe mappings
  including 34 observe-only facts) enforced by the compiler-free gate
  `cmake/check_host_facts.py`. The registry is registered as the `host-facts`
  platform contract in `quality/platform-contracts.tsv` (`host-fact-model`,
  version 1, source `quality/host-facts.tsv`, marker `facts_version 1`,
  ADR `0106-host-facts-layer.md`). No metric name/kind/unit/label, catalog
  version, `HostSnapshot`/HTTP/UI schema, public header, CLI or module rank
  changes.
- **Gates:** `openspec validate host-facts-layer --strict`,
  `openspec validate --specs --strict`,
  `openspec validate --archived --strict`,
  `python3 cmake/check_host_facts.py --root . --report`,
  `python3 tests/quality/host_facts_gate_test.py`,
  `python3 cmake/check_contract_compatibility.py --root . --report`,
  `python3 cmake/check_host_metrics_catalog.py --root . --report`,
  `scripts/run-quality-gates.sh`, sequential `scripts/validate.sh --tier ci
  --j 64`, both coverage tiers and the eight-cell test matrix.
- **Follows:** ADR 0015, ADR 0044, ADR 0099, ADR 0104, ADR 0105

## Context

Before this change, host/hardware observability had two independent read-only
L1 stacks:

- `tools/nexigen-metrics-bridge/src/l1_collector.cpp` parsed `/proc` and
  `/sys` into 37 `l1` metrics registered in `quality/host-metrics.tsv` for
  `metricsd`/recorder/history;
- `tools/nexigen-observe/src/host/host_collector.cpp` parsed overlapping
  files into the `HostSnapshot` `cpu`, `interrupts`, `sensors` and `inventory`
  JSON sections for the observer HTTP/SSE/Web UI contract.

They duplicated file reads, parsers, availability/error classification,
caching, warning evaluation, vocabulary and fixtures, and nothing tied a
quantity collected by both tools to one canonical name, unit or degradation
semantics. Baseline on clean `HEAD 7329b8bc`: 19 modules, 633 headers (580
public + 53 detail), 273 `src/` `.cpp`, 23 CLI tools, 224 capabilities,
1 813 requirements, 5 422 scenarios, 104 ADRs, 396 archived changes;
`quality/platform-contracts.tsv` had 11 rows and `quality/host-metrics.tsv`
had 87 metrics at `catalog_version 1` (`l1=37`, `l2=29`, `self=19`,
`probe=2`).

## Decision

### D1. Shared tool-only layer

`tools/host-facts/` is a build-tree-only STATIC target `nexigen_host_facts`
(alias `nexigen::tools::host`) with headers under
`tools/host-facts/include/nexigen/tools/host/` (`host_fact_types.hpp`,
`host_source_registry.hpp`, `host_facts_collector.hpp`,
`host_facts_warnings.hpp`) and sources under `tools/host-facts/src/`
(`host_source_registry.cpp`, `host_facts_collector.cpp`,
`host_parsers_proc.cpp`, `host_parsers_sys.cpp`, `host_facts_warnings.cpp`).
It links only `nexigen_core` and `nexigen_runtime`; it has no JSON, metrics,
COM, hub, probe-protocol or binary dependency, installs no headers and gains
no `cmake/layering.tsv` row. The top-level CMake adds it before `tools`/`tests`
only when tools and at least one of `NEXIGEN_BUILD_BRIDGE`,
`NEXIGEN_BUILD_OBSERVE` or `NEXIGEN_BUILD_TESTS` are enabled, so COM-free
test trees still compile and expose `nexigen_host_facts_tests` while
tools-off trees omit the target. Rule 3.7 names it as the single read-only
procfs/sysfs owner for host/hardware tools.

`kHostSources` declares 28 explicit source descriptors (`id`, `root`,
root-relative `path`, `read_only=true`) covering `proc.stat`, `proc.loadavg`,
`proc.meminfo`, `proc.diskstats`, `proc.net_dev`, `proc.interrupts`,
`proc.softirqs`, `proc.irq`, `proc.cpuinfo`, `sys.cpu_cache`, `sys.cpufreq`,
`sys.cpuidle`, `sys.numa`, `sys.thermal`, `sys.power_supply`, `sys.hwmon`,
`sys.powercap`, `sys.edac`, `sys.pci`, `sys.pci_aer`, `sys.dmi`, `sys.usb`,
`sys.block`, `sys.net`, `sys.nvme`, `sys.iommu`, `sys.iio` and `sys.ptp`.

### D2. Shared model, caching and warnings

`HostFactsSnapshot` is bounded and allocation-free on the sample path; fixed
caps cover the union of bridge `DetailFamilyCaps` and observe bounds. Parsers
perform only `O_RDONLY | O_CLOEXEC` opens through one shared reader and never
write, unlink, chmod, mkdir or pwrite. Per-source status records id, root
path, availability and error class (`none`, `missing`, `permission`,
`malformed`, `transient`); one failing source degrades only itself.
`HostFactsCollector` caches slow observe sources in the collector itself using
the existing observe intervals (CPU 1 s, sensors 5 s, inventory 60 s), while
fast proc/sys sources refresh every sample. Shared warning thresholds and
evaluator preserve the existing IRQ/softirq rate, imbalance, RT-core overlap,
thermal/hwmon, EDAC and PCIe AER warning kinds, subjects, values and
thresholds in their original order. Bridge options disable rich observe
sources and warning evaluation, keeping its existing read paths, detail caps,
ordering and zero-allocation sample delivery.

### D3. Adapters preserve contracts

- `nexigen::tools::bridge::L1Collector` keeps its public header/API,
  `L1SampleBatch`/`L1MetricSample` layout, 37 metric names/kinds/units/labels,
  detail caps (64 CPUs, 16 disks/interfaces/thermal/power), `kMaxSamples=768`
  and availability/missing/malformed masks/errors while delegating all
  parsing and delta computation to `nexigen_host_facts`.
- `nexigen::observe::HostCollector` keeps `HostCollectorOptions`,
  `HostCollector` API, `HostSnapshot` JSON sections/fields, source ids/status
  order, warning JSON, HTTP/SSE/UI/offline output while delegating parsing,
  caching and warnings to `nexigen_host_facts`.
- Neither adapter contains direct procfs/sysfs opens or path construction;
  both link `nexigen_host_facts` and include a shared header.

### D4. Canonical registry, gate and platform contract

`quality/host-facts.tsv` starts with `# facts_version 1` and exact header
`# fact<TAB>kind<TAB>unit<TAB>source<TAB>bridge_metric<TAB>observe_path<TAB>status<TAB>owner`.
Initial measured inventory: **71 facts** = 37 one-to-one bridge mappings
(every `l1` metric exactly once) + 34 observe-only facts (CPU
model/processors/topology/caches/frequency/idle/microcode/vulnerabilities and
direct CPU attributes/NUMA, interrupt/softirq counters and rates, IRQ
affinity, PCIe, sensors thermal/hwmon/RAPL/power supply/EDAC/AER, inventory
DMI/PCI/USB/block/NIC/NVMe/IOMMU/IIO/PTP, source statuses and warnings).
46 rows carry an observe path (12 bridge-mapped quantities shared with observe
plus the 34 observe-only facts); all rows are owned by `tools/host-facts` and
`stable`.

`cmake/check_host_facts.py` (`--root`, `--registry`, `--baseline`,
`--git-ref`, `--report`; exit 0/1/2) validates the schema, exact one-to-one
`l1` coverage and kind equality, `kHostSources` descriptors and references,
observe-path roots/leaves, adapter includes/links/no-direct-open rules,
read-only shared sources, unregistered emitted bridge metrics, baseline
version bumps for removed/changed rows, and synchronization with the
`host-facts` platform-contract row. The platform-contracts gate allows the
new `host-fact-model` kind (contracts 11 → 12).

### D5. Fixtures, tests, traceability and docs

`tools/host-facts/tests/fixtures/` is the single procfs/sysfs fixture corpus
(`full`, `missing`, `malformed`, `permission`, `cpu_partial`, `rt_overlap`)
consumed by `nexigen_host_facts_tests`, `nexigen_metrics_bridge_l1_tests` and
`nexigen_observe_host_tests` through `fixture_paths.hpp`.
`nexigen_host_facts_tests` covers parsing, degradation/isolation, read-only
access, warning thresholds/kinds, caching and recovery;
`tests/quality/host_facts_gate_test.py` (CTest
`nexigen_host_facts_gate_selftest`) covers the gate fixture scenarios;
`nexigen_host_facts_gate` runs the gate on the real tree. Traceability binds
`tools/host-facts` to these existing tests with a `critical`/`100.0` risk
floor (24/24 scenarios). `docs/agents/host-facts.md` documents the registry
and workflow; rule 3.7, `AGENTS.md`, host-metrics-catalog,
platform-contracts, quality-gates, architecture, observe, metrics-bridge,
glossaries, CHANGELOG and generated facts are updated.

## Rejected alternatives

- **Keep duplicate collectors with a consistency test only.** Two parsers
  still drift in options, caps, caching and warning semantics; the registry
  would become a third copy without one implementation.
- **Promote collection to a ranked public `hw` module.** The code is
  tool-only and must not expand the installed public surface, module rank or
  build budget for tests/probes; `tools/can-support` and `tools/viewer-common`
  establish the build-tree tool-support precedent (rule 3.7).
- **Generate observe snapshots from bridge `MetricFrame`s.** Metrics are
  aggregated/labeled for `metricsd` and omit JSON inventory/topology/affinity
  detail, and it would create a runtime coupling between two independent
  processes.
- **Runtime coupling between bridge and observe.** Neither tool may depend on
  the other process, socket or lifetime; the shared layer is linked statically
  into each tool instead.
- **Code generator only without registry/gate.** A generator eases table
  maintenance but cannot prove bridge/observe code, source registry, observe
  paths and platform contract stay synchronized; the compiler-free gate does.
- **Move probe L2 collection into the layer.** Probe L2 remains privileged in
  `nexigen-probe`; this layer owns read-only L1 host/hardware facts only.

## Verification

- `python3 cmake/check_host_facts.py --root . --report` reports 71 facts,
  37 bridge mappings, 46 observe mappings, 28 sources and `facts_version 1`.
- `python3 tests/quality/host_facts_gate_test.py` passes fixture scenarios
  for schema/uniqueness, one-to-one mapping, breaking version bump, platform
  sync, orphan/unregistered mappings, observe-path validation, read-only
  sources, adapter direct parsing/duplicate-parser regression, linkage,
  tool-local layout, docs/traceability and valid baselines.
- `nexigen_host_facts_tests`, `nexigen_metrics_bridge_l1_tests` and
  `nexigen_observe_host_tests` pass on the shared fixture corpus with
  unchanged golden assertions; `nexigen_observe_host_tests` still keeps the
  L1-only target free of `nexigen_probe_protocol`/`nexigen_hub`.
- `python3 cmake/check_contract_compatibility.py --root . --report` reports
  12 contracts including `host-facts`;
  `python3 cmake/check_host_metrics_catalog.py --root . --report` still
  reports 87 metrics at `catalog_version 1`; `check_public_surface.py`,
  `check_build_budget.py`, `check_layering.py` and
  `scripts/run-quality-gates.sh` pass.
- After archive and closeout: 19 modules, 633 headers (580 public + 53
  detail), 273 `source_cpp`, 23 CLI tools, 225 capabilities, 1 818
  requirements, 5 446 scenarios, 105 ADRs, 397 archived changes; scenario map
  regenerated with floors raised and tools/host-facts bound 24/24; all
  eight test-matrix cells, both coverage tiers and sequential `validate.sh
  --tier ci --j 64` pass.
