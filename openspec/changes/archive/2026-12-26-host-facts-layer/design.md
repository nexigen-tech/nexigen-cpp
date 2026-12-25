# Design

## Context

See `proposal.md` — Why. Baseline on clean `HEAD 7329b8bc` (after
`nexigen-observe`): 19 modules, 633 headers (580 public + 53 detail), 273
`src/` `.cpp`, 23 CLI tools, 224 capabilities, 1 813 requirements, 5 422
scenarios, 104 ADRs, 396 archived changes; scenario map 2 584 / 5 422 =
47.66 % (70 ratchet gates + 224 risk floors); `quality/platform-contracts.tsv`
has 11 rows; `quality/host-metrics.tsv` has 87 metrics at `catalog_version 1`.

Current duplicated host collection:

- `tools/nexigen-metrics-bridge/include/nexigen/tools/bridge/l1_collector.hpp`
  and `src/l1_collector.cpp`: `L1Collector` over injectable `proc_root`/
  `sys_root`, bounded `L1SampleBatch` (`kMaxSamples = 768`, detail caps 64/16/
  16/16/16), masks `available_mask`/`missing_mask`/`malformed_mask`, errors;
  emits 37 `l1` metrics (`cpu`, `memory`, `disk`, `net`, `thermal`, `power`,
  `irq`, `softirq`, `inventory`) from `/proc/stat`, `/proc/loadavg`,
  `/proc/meminfo`, `/proc/diskstats`, `/proc/net/dev`, `/proc/interrupts`,
  `/proc/softirqs`, `/sys/class/thermal`, `/sys/class/power_supply`,
  `/sys/class/hwmon`, `/sys/class/powercap`;
- `tools/nexigen-observe/include/nexigen/observe/{host_collector,
  host_collector_options,host_snapshot,host_source_status,host_warning,
  host_warning_kind}.hpp` and `src/host/host_collector.cpp`: `HostCollector`
  with injectable roots, options (IRQ/softirq thresholds, imbalance factor,
  `rt_cpus`), cached slow sources, `HostSnapshot` JSON sections `cpu`,
  `interrupts`, `sensors`, `inventory`, per-source statuses (`none`,
  `missing`, `permission`, `malformed`, `transient`) and `HostWarning` kinds
  (IRQ rate, softirq rate, imbalance, RT overlap, thermal, hwmon, EDAC, AER).

Tool-support precedent: `tools/can-support/` (build-tree-only STATIC
`nexigen_can_tool_support`, added from top-level CMake before tests, not
installed, no module rank) and `tools/viewer-common/`; rule 3.7 governs these
shared layers. Platform contract policy is rule 8.7 / ADR 0104 with allowed
kinds in `cmake/check_contract_compatibility.py`; host metric catalog policy is
ADR 0105 and `cmake/check_host_metrics_catalog.py`.

## Goals / Non-Goals

**Goals:**

- One shared build-tree-only read-only host-fact layer for both
  `nexigen-metrics-bridge` and `nexigen-observe`, with one source registry,
  parser set, availability/degradation model, warning evaluator, cache and
  fixture corpus.
- One versioned canonical host-fact registry `quality/host-facts.tsv` that
  maps every canonical fact to its bridge metric and/or observe snapshot path,
  registered as platform contract `host-facts` and guarded by
  `cmake/check_host_facts.py`.
- Byte-for-byte contract preservation for bridge L1 metrics/masks/caps and
  observe `HostSnapshot`/API/UI/offline output; zero public-surface or runtime
  behavior change.

**Non-Goals:**

- No new metric, metric rename/kind/unit/label, `host-metrics.tsv` version
  bump, HostSnapshot field rename or HTTP/SSE/UI schema change.
- No new ranked module, public `include/nexigen/` headers, installed target or
  CLI; no move of `nexigen-probe` L2 collection (stays in `nexigen-probe`) and
  no runtime dependency between bridge and observe (neither calls the other).
- No observation of traces, L3 BMC/Redfish/DCGM or new host sources beyond
  consolidating existing bridge and observe sources; no generated code from the
  registry in this change (gate verifies code/registry consistency instead).
- No lowering of gates, floors, budgets or thresholds.

## Decisions

### D1. Shared layer layout, target and ownership

```
tools/host-facts/
  CMakeLists.txt                  # STATIC nexigen_host_facts, tool-local tests
  include/nexigen/tools/host/
    host_fact_types.hpp           # bounded fact/source/warning/snapshot types
    host_source_registry.hpp      # kHostSources descriptors (id, root, path, cache)
    host_facts_collector.hpp      # HostFactsOptions + HostFactsCollector
    host_facts_warnings.hpp       # warning thresholds + evaluator
  src/
    host_source_registry.cpp
    host_facts_collector.cpp
    host_parsers_proc.cpp
    host_parsers_sys.cpp
    host_facts_warnings.cpp
  tests/
    host_facts_test.cpp           # CTest nexigen_host_facts_tests
    fixtures/                     # single procfs/sysfs fixture corpus
```

- Namespace `nexigen::tools::host`; headers are tool-local and never installed,
  no `include/nexigen/` source, no `cmake/layering.tsv` row, registered in
  `cmake/check_layering_review_rules.py` as a tool-support directory (not a
  `tools/nexigen-*` daemon; no `DAEMON_MODULES` entry) and in rule 3.7.
- Target links only `nexigen_core` and `nexigen_runtime` (for `runtime::CpuSet`
  in warning options); no `nlohmann_json`, `nexigen_com`, `nexigen_metrics`,
  `nexigen_hub`, `nexigen_probe_protocol`, probe/bridge/observe targets. JSON
  rendering stays in adapters (`observe`) and metric conversion stays in
  `bridge`.
- Top-level `CMakeLists.txt` adds `tools/host-facts` before `tools`/`tests` when
  `NEXIGEN_BUILD_TOOLS` is enabled together with `NEXIGEN_BUILD_BRIDGE`,
  `NEXIGEN_BUILD_OBSERVE` or `NEXIGEN_BUILD_TESTS`; target is available in both
  COM and COM-free configurations (no COM dependency), and COM-free test trees
  still expose `nexigen_host_facts_tests`. `NEXIGEN_BUILD_TOOLS=OFF` does not
  compile it.

### D2. Canonical registry `quality/host-facts.tsv` and gate

`quality/host-facts.tsv`:

```tsv
# facts_version 1
# fact	kind	unit	source	bridge_metric	observe_path	status	owner
cpu.usage	statistics	percent	proc.stat	cpu.usage_percent	cpu.aggregate	stable	tools/host-facts
memory.total_bytes	statistics	bytes	proc.meminfo	memory.total_bytes	memory.total_bytes	stable	tools/host-facts
cpu.caches	inventory	bytes	sys.cpu_cache	-	cpu.caches	stable	tools/host-facts
```

Rules:

- first non-empty line `# facts_version N` (`N` positive integer, marker
  `facts_version 1`), followed by exact 8-column header; blank/full-line `#`
  comments after header ignored; no surrounding whitespace;
- `fact`: unique, `^[a-z][a-z0-9_]*(?:\.[a-z0-9_]+)+$`;
- `kind`: `statistics | observable-counter-u64 | observable-counter-double |
  state | text | inventory`;
- `unit`: non-empty, no whitespace (e.g. `percent`, `bytes`, `count`, `C`, `W`,
  `1`, `text`, `bytes` for inventory sizes);
- `source`: one or more comma-separated ids from the shared `kHostSources`
  table in `tools/host-facts/src/host_source_registry.cpp`; each descriptor has
  id (e.g. `proc.stat`, `proc.meminfo`, `proc.diskstats`, `proc.net_dev`,
  `proc.interrupts`, `proc.softirqs`, `proc.irq`, `proc.cpuinfo`, `proc.numa`,
  `sys.cpu_cache`, `sys.cpufreq`, `sys.cpuidle`, `sys.thermal`,
  `sys.power_supply`, `sys.hwmon`, `sys.powercap`, `sys.edac`, `sys.pci`,
  `sys.pci_aer`, `sys.dmi`, `sys.usb`, `sys.block`, `sys.net`, `sys.nvme`,
  `sys.iommu`, `sys.iio`, `sys.ptp`), root `proc|sys`, root-relative path
  (no `..`, no leading `/`) and `read_only=true`;
- `bridge_metric`: `-` or an exact metric id from `quality/host-metrics.tsv`
  with `source=l1`; when non-`-`, registry `kind` must equal the catalog kind
  (e.g. `statistics`, `observable-counter-u64`, `observable-counter-double`);
  each of the 37 `l1` metrics appears in exactly one row;
- `observe_path`: `-` or a dotted key path present in the observe
  `HostSnapshot` contract (sections `cpu`, `interrupts`, `sensors`, `inventory`
  or top-level `sources`/`warnings`); both bridge and observe mappings are
  allowed on one fact when the same quantity is exposed by both;
- `status`: `stable | experimental`; `owner`: exactly `tools/host-facts`;
- initial inventory: 37 bridge-mapped facts (one per `l1` metric) plus
  observe-only facts covering each existing observe host section/source, with
  exact final count recorded in ADR 0106.

`cmake/check_host_facts.py` (`--root`, `--registry`, `--baseline`, `--git-ref`,
`--report`; exit 0 clean / 1 violation / 2 usage/read error):

1. Parse/validate registry per D2 and synchronize with
   `quality/platform-contracts.tsv` row `host-facts` (kind `host-fact-model`,
   source `quality/host-facts.tsv`, version equal `facts_version`, marker equal
   `facts_version N`).
2. Parse `quality/host-metrics.tsv` (reuse parser logic or subprocess the
   catalog gate invariants) and require exact one-to-one coverage of all `l1`
   metrics in both directions; reject mapping to non-`l1`/unknown metric,
   kind mismatch, duplicate mapping, stale row; check `observe_path` roots are
   valid section names and each declared path leaf appears in observe host
   contract sources (`tools/nexigen-observe/src/host` or
   `include/nexigen/observe/host_snapshot.hpp`).
3. Extract `kHostSources` from `tools/host-facts/src/host_source_registry.cpp`
   and reject unknown/duplicate/malformed source ids, absolute/parent paths or
   `read_only=false`.
4. Structural ownership: both `tools/nexigen-metrics-bridge/src/l1_collector.cpp`
   and `tools/nexigen-observe/src/host/host_collector.cpp` include a
   `nexigen/tools/host/...` header, their tool CMake links `nexigen_host_facts`,
   and neither adapter source contains direct procfs/sysfs open/parse
   primitives (`::open(`, `fopen(`, `std::ifstream`, direct `"/proc` or
   `"/sys` path construction); shared parser sources contain no mutation
   primitives (`O_WRONLY`, `O_RDWR`, `O_CREAT`, `unlink(`, `chmod(`,
   `mkdir(`, `pwrite(`, `write(`) and declare read-only opens.
5. Baseline comparison (`--baseline PATH` or git show `<git-ref>:
   quality/host-facts.tsv`): removed fact or change of kind/unit/source/
   bridge_metric/observe_path/status for an existing fact requires
   `facts_version > baseline facts_version`, else fail naming fact and both
   versions; additions allowed; unchanged rows pass.
6. `--report` prints fact count, bridge/observe mapping counts, source count and
   `facts_version`.

### D3. Shared model semantics

- `HostSourceStatus`/`HostFactsSourceStatus` with `id`, `root`, `path`,
  `available`, error class `none | missing | permission | malformed |
  transient`, bounded `detail` (fixed buffer or short string on cold path) and
  `last_update_mono_ns`; one failing source degrades only itself and never
  aborts the sample.
- `HostFactsSnapshot`: bounded sections matching the union of bridge and
  observe needs — CPU (topology/cache/freq/idle/vulns/NUMA/stat counters),
  memory, disk, net, interrupts/softirqs/IRQ affinity, thermal/hwmon/power/
  powercap, EDAC/AER, inventory (DMI/PCI/USB/block/NIC/NVMe/IOMMU/IIO/PTP) —
  with fixed caps equivalent to bridge `DetailFamilyCaps` and observe's current
  bounds; parsers read with `O_RDONLY | O_CLOEXEC` only and never write,
  unlink, chmod or store to `/proc`/`/sys`.
- Caching: slow sources (CPU cache/freq/idle/vulns, IRQ affinity, sensors,
  inventory) are collected through a shared cache keyed by `HostFactsOptions`
  roots with the same refresh interval observe uses today; fast sources
  (`proc.stat`, `meminfo`, `diskstats`, `net/dev`, `interrupts`, `softirqs`,
  `thermal/hwmon` where appropriate) refresh every sample. Cache state lives
  in `HostFactsCollector`, not in adapters.
- Warnings: shared `HostWarningThresholds` (IRQ/softirq per-CPU and total
  rates, imbalance factor/min rate, RT CPU set) and typed warning evaluation
  for rate/imbalance/RT overlap/thermal/hwmon/EDAC/AER; bridge ignores warning
  output, observe maps it to `observe::HostWarning`/`HostWarningKind`.
- Explicit `HostFactsOptions`: `proc_root`, `sys_root`, cache interval,
  thresholds and `runtime::CpuSet rt_cpus`; defaults equal current observe
  options and bridge collector defaults.

### D4. Adapter mapping and contract preservation

`bridge::L1Collector` (`include/nexigen/tools/bridge/l1_collector.hpp`) keeps
its exact public interface and `L1SampleBatch`/`L1MetricSample` layout:

- constructor stores roots/detail and constructs shared `HostFactsCollector`;
- `sample()` converts shared snapshot facts to bounded samples with the same
  names, labels (`source`, `entity`, `device`), unit conversions (`kB` ->
  bytes, `C`, `W`, `percent`, `seconds`), counters/statistics, detail opt-in
  caps (64 CPUs, 16 disks/net/thermal/power), ordering, `kMaxSamples = 768`,
  and `available_mask`/`missing_mask`/`malformed_mask`/`errors` computed from
  shared source statuses;
- no direct `/proc`/`/sys` open or parser code remains in
  `src/l1_collector.cpp`; `metric_catalog.cpp` and all 37 `l1` metric rows stay
  byte-identical.

`observe::HostCollector` keeps `HostCollectorOptions`, `HostCollector` public
API, `HostSnapshot`/`HostSourceStatus`/`HostWarning` types and JSON/`to_json`/
`from_json`/`formatter` output:

- `HostCollector` constructs shared collector from `HostCollectorOptions` and
  maps facts/warnings/statuses to the same `HostSnapshot` sections and JSON
  field names (including timestamps, source paths, error classes and detail);
- `HostSnapshot` JSON, HTTP endpoints, SSE, UI rendering, snapshot/offline
  modes remain unchanged; tool-local header names/types stay as they are
  (observe value types can wrap shared facts or be populated from them).

### D5. Contract integration, fixtures, tests, traceability and docs

- `quality/platform-contracts.tsv` row:
  `host-facts	tools/host-facts	host-fact-model	1	quality/host-facts.tsv	facts_version 1	0106-host-facts-layer.md`.
  Extend `cmake/check_contract_compatibility.py` `ALLOWED_KINDS` with
  `host-fact-model`; update `docs/agents/platform-contracts.md` kind list.
  ADR 0106 must mention `platform-contracts` and `host-facts` (contract gate
  enforces).
- Shared fixture corpus `tools/host-facts/tests/fixtures/` contains full and
  degraded fixture trees (missing/permission/malformed/recovery) consumed by
  `nexigen_host_facts_tests`, `nexigen_metrics_bridge_l1_tests` and
  `nexigen_observe_host_tests` via fixture path helper; existing bridge/observe
  golden expectations must pass unchanged.
- New tests: `tools/host-facts/tests/host_facts_test.cpp`
  (`nexigen_host_facts_tests`), `tests/quality/host_facts_gate_test.py`
  (fixture trees, never mutates repository; both
  `nexigen_host_facts_gate` on real root and
  `nexigen_host_facts_gate_selftest` in both Python branches of
  `tests/CMakeLists.txt`); add `check_host_facts` to
  `cmake/quality_gate_runner.py` near `check_host_metrics_catalog`; annotate
  tests with `@scenario tools/host-facts#...` for the 24 scenarios.
- Traceability/risk: add `tools/host-facts` row to
  `quality/traceability.tsv` naming existing tests (shared, bridge L1, observe
  host, gate/selftest) and `quality/traceability-risk.tsv` row (`critical`,
  floor `100.0`, reason shared read-only host-fact layer and contract; measured
  24/24 bound); regenerate scenario map and run `--update-floors` at closeout
  per ADR 0099.
- Docs/records: new `tools/host-facts` spec; ADR 0106 (Accepted, 2026-12-26)
  with inventory/counts, schema, adapter preservation, contract row, rejected
  alternatives (keep duplicate collectors, promote to ranked public `hw`
  module, generate observe from bridge `MetricFrame`s, runtime coupling between
  tools, code generator only without registry/gate) and verification; rule 3.7
  extended for `tools/host-facts/` + AGENTS pointer;
  `docs/agents/host-facts.md`; update host-metrics-catalog, platform-contracts,
  quality-gates, architecture, observe, metrics-bridge docs, glossaries,
  CHANGELOG, generated facts/overviews, Russian `.doc`, append-only
  `amendment.md` entries.
- Expected facts after archive: 19 modules, 633 headers (580 public + 53
  detail), 273 `source_cpp`, 23 CLI tools, capabilities 224 -> **225**,
  requirements 1 813 -> **1 818**, scenarios 5 422 -> **5 446**, ADRs 104 ->
  **105**, archived changes 396 -> **397**; scenario map measured and floors
  updated; contracts 11 -> **12**; host metrics remain 87 at catalog_version 1.
