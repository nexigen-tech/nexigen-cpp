# observe/host-hardware Specification

## Purpose

Defines the read-only L1 host and hardware collector over `/proc` and `/sys`: CPU, interrupt, IRQ, sensor, power, reliability, and inventory sources, explicit source availability, hardware warnings, and the L2-probe and L3 boundaries.

## Requirements

### Requirement: L1 host collection is read-only

The L1 host collector SHALL read only from `/proc` and `/sys` using read-only file access, without root privileges, capability elevation, or writes to `/proc`, `/sys`, `/proc/irq`, or device sysfs. Missing, unreadable, permission-denied, or malformed files SHALL degrade only the affected source, preserve the rest of the snapshot, and report the source unavailable with its path and error class.

#### Scenario: Only read-only opens occur

- **WHEN** the collector gathers host sources
- **THEN** every host file is opened read-only and no write, chmod, ioctl-mutating, or sysfs store operation is attempted

#### Scenario: Unreadable source degrades partially

- **WHEN** one `/proc` or `/sys` file is absent, permission-denied, or malformed
- **THEN** that source is marked unavailable with its path and error while other host sections still populate

#### Scenario: L1 needs no elevated privileges

- **WHEN** the observer runs as an unprivileged user
- **THEN** readable L1 sources are collected and the observer does not request or raise capabilities

#### Scenario: Source recovery clears unavailable

- **WHEN** an unreadable source becomes readable on a later sample
- **THEN** the source becomes available and its previous unavailable state is replaced

### Requirement: CPU topology, caches, frequency, idle, and security data

The collector SHALL report CPU topology, per-CPU caches from `/sys/devices/system/cpu/cpu*/cache`, cpufreq, cpuidle, microcode, CPU vulnerability entries, and NUMA topology as structured host sections, including which files were unavailable. It SHALL parse absent or partial kernel attributes without failing the snapshot or fabricating zero values.

#### Scenario: Cache and CPU attribute sections are collected

- **WHEN** `/sys/devices/system/cpu/cpu*/cache` and cpufreq/cpuidle attributes are readable
- **THEN** the host snapshot reports cache levels, frequency policies, idle states, and CPU topology per CPU

#### Scenario: Microcode and vulnerabilities are reported

- **WHEN** microcode and vulnerability sysfs entries exist
- **THEN** the snapshot lists microcode revision and each vulnerability with its status

#### Scenario: NUMA topology is reported

- **WHEN** NUMA node entries exist under `/sys/devices/system/node`
- **THEN** the snapshot lists nodes and their CPU membership

#### Scenario: Partial CPU sysfs does not fabricate values

- **WHEN** some cpufreq or cpuidle entries are absent or malformed
- **THEN** those fields render unavailable and no placeholder zero value is substituted

### Requirement: Interrupts, softirqs, affinity, and hardware warnings

The collector SHALL parse `/proc/interrupts`, `/proc/softirqs`, `/proc/irq/*/smp_affinity_list`, `effective_affinity_list`, `affinity_hint`, PCIe link, and IRQ mapping, and SHALL emit `HostWarning` entries for high IRQ/softirq rates, CPU imbalance, and overlap of IRQs with RT-pinned CPUs, without writing to `/proc/irq` or changing affinity.

#### Scenario: Per-CPU interrupt rows are parsed

- **WHEN** `/proc/interrupts` and `/proc/softirqs` contain per-CPU counters
- **THEN** the snapshot reports per-CPU deltas and rates for interrupts and softirqs with controller and device names

#### Scenario: IRQ affinity lists are parsed

- **WHEN** `/proc/irq/*/smp_affinity_list`, `effective_affinity_list`, and `affinity_hint` are readable
- **THEN** the IRQ table reports all three affinity views per IRQ

#### Scenario: High interrupt rate warning is emitted

- **WHEN** an interrupt or softirq rate exceeds the collector threshold over a sample interval
- **THEN** a `HostWarning` of the matching rate kind names the IRQ/softirq and CPU or total rate

#### Scenario: IRQ imbalance warning is emitted

- **WHEN** one CPU carries a disproportionate share of interrupt/softirq work across the sampled interval
- **THEN** a `HostWarning` of the imbalance kind names the busiest and least-loaded CPUs

#### Scenario: RT-core IRQ overlap warning is emitted

- **WHEN** an IRQ affinity or effective affinity intersects a CPU identified as RT-pinned by the suite or by `/proc` task policy
- **THEN** a `HostWarning` of the overlap kind names the IRQ and overlapping CPUs without changing affinity

#### Scenario: No /proc/irq write occurs

- **WHEN** the collector parses IRQ affinity data
- **THEN** `/proc/irq` files and sysfs IRQ entries remain unmodified

### Requirement: Sensors, power, reliability, and inventory sources

The collector SHALL report thermal zones, hwmon, RAPL, `power_supply`, EDAC, PCI/AER, IOMMU, NVMe, IIO, PTP, USB/block/NIC inventory, DMI, and PCIe link data where exposed by `/sys` and `/proc`, and SHALL warn on sensor threshold violations and error counters. Each source SHALL include availability and read errors.

#### Scenario: Thermal and hwmon thresholds are evaluated

- **WHEN** a temperature or fan sensor exposes limit attributes and its value violates a threshold
- **THEN** the snapshot reports the sensor value and a sensor-threshold warning

#### Scenario: RAPL and power supply data are reported

- **WHEN** RAPL energy/power attributes and `power_supply` entries exist
- **THEN** the snapshot reports energy, power, and battery/AC status where available

#### Scenario: EDAC and PCIe error counters are reported

- **WHEN** EDAC memory error counters or PCI/AER error registers are readable
- **THEN** the snapshot reports the counters and raises warnings for non-zero error counters

#### Scenario: NVMe, IOMMU, IIO, and PTP sources are reported

- **WHEN** NVMe sysfs attributes, IOMMU groups, IIO devices, or PTP clocks are present
- **THEN** their inventory and status fields appear in the corresponding host sections

#### Scenario: Inventory includes USB, block, NIC, and DMI

- **WHEN** sysfs exposes USB devices, block devices, network interfaces, and DMI identity
- **THEN** the inventory section lists them with stable identifiers and no writes

#### Scenario: Missing sensor subsystem is graceful

- **WHEN** the host has no hwmon, RAPL, EDAC, or IIO entries
- **THEN** the snapshot marks those sections unavailable or empty without failing collection

### Requirement: Host snapshot and warning serialization

`observe/host-hardware` SHALL define `HostWarningKind` (`IrqRate`, `IrqImbalance`, `SoftirqRate`, `RtCoreOverlap`, `SensorThreshold`), `HostWarning`, `HostSourceStatus`, and `HostSnapshot` with `to_string`, free `to_string`, `std::formatter`, and non-throwing `to_json`/`from_json` under `JSON_NOEXCEPTION=1`; `HostWarningKind` SHALL also provide `from_string`. Hostile JSON SHALL leave targets unchanged.

#### Scenario: Host warning kind round-trips

- **WHEN** every `HostWarningKind` value passes through `to_string`, `from_string`, JSON, and `std::format`
- **THEN** every canonical value round-trips and hostile JSON leaves the enum unchanged

#### Scenario: Host warning round-trips and renders

- **WHEN** a populated `HostWarning` passes through JSON, `to_string() const`, free `to_string`, and `std::format`
- **THEN** every field is recovered, both diagnostic strings are equal, and the formatter output matches

#### Scenario: Host source status round-trips and renders

- **WHEN** available and unavailable `HostSourceStatus` values pass through JSON, `to_string() const`, free `to_string`, and `std::format`
- **THEN** the path, availability, and error class round-trip and both diagnostic outputs match the formatter output

#### Scenario: Host snapshot round-trips and rejects hostile JSON

- **WHEN** a populated `HostSnapshot` passes through JSON round-trip, `to_string() const`, free `to_string`, and `std::format`, or receives array or wrong-typed JSON
- **THEN** valid conversion preserves all sections and warnings with matching diagnostic output, while hostile input leaves the previous snapshot unchanged without throwing

### Requirement: Bridge-delivered L2 and deferred L3 scope

L2 hardware counters (PMU, eBPF, resctrl, SMART, GPU) SHALL be collected by optional `nexigen-probe` and delivered by `nexigen-metrics-bridge` as labeled `MetricFrame`/`StateGauge` data through `Metrics`; the observer associates them by labels and reports sources unavailable when absent/stale. Observer L1 remains for local host detail/inventory/warnings. L3 Redfish/IPMI/BMC/DCGM is a Phase 2 non-goal with no v1 collector or API route.

#### Scenario: Without bridge L1 remains complete

- **WHEN** no `nexigen-metrics-bridge` or probe frames are available
- **THEN** every local L1 host section works and bridge-backed L2 sections are marked unavailable

#### Scenario: Bridge series are associated with identity

- **WHEN** a bridge supplies labeled L2/probe-health frames with cgroup, process, source, or device identity
- **THEN** the observer exposes them under the matching labels and probe/bridge origin without connecting to the probe socket

#### Scenario: L3 has no v1 surface

- **WHEN** a client requests Redfish, IPMI, BMC, or DCGM data or a client configures an L3 endpoint
- **THEN** no L3 collector or route exists and the configuration is rejected or reported unsupported
