# observe/live-data Specification

## Purpose

Defines the observer's live status and history model: published status subscriptions, separate liveness sources and derived liveness, PHM checkpoint freshness, infrastructure degradations, the bounded live ring, durable read-through and offline history, and desired-versus-actual placement. All visualization is native to the observer; no Prometheus/OpenMetrics exporter exists.

## Requirements

### Requirement: Published status snapshot collection

The observer SHALL consume published `Nexigen/<run_id>/EM/Status` (`SuiteStatusSnapshot`), `PHM/Status` (`PhmStatusSnapshot`), `SM/Status` (`SmStatusSnapshot`), and `RecorderStatus` fields plus companion events, and read `chronod` time base through `TimeBaseReader`. It SHALL apply each source's freshness TTL (EM/PHM/SM 1 Hz with 3 s TTL, recorder 500 ms with 2 s TTL) and surface stale or absent sources explicitly instead of presenting the last value as current.

#### Scenario: Late subscriber gets the latest snapshot

- **WHEN** the observer opens a status field after the producer has published a value
- **THEN** it immediately reads that latest value before waiting for the next update

#### Scenario: Companion event updates status without polling

- **WHEN** an EM, PHM, SM, or recorder producer updates its status field
- **THEN** the companion event wakes the observer and the updated snapshot replaces the previous one

#### Scenario: Stale status is explicit

- **WHEN** no fresh EM, PHM, SM, or recorder status arrives within its TTL
- **THEN** the source is marked stale with its age and the last value is not presented as current

#### Scenario: Absent status is unavailable or unknown

- **WHEN** a published status field is not present
- **THEN** the affected source renders unavailable or unknown rather than fabricating a state

### Requirement: Read-only bridge metric frames

The observer SHALL subscribe read-only to run-scoped `Nexigen/<run_id>/Metrics` (+ `MetricsEvent`), decode `MetricFrame` identity, bounded labels, validity/gap and payloads, and update live series/ring. `DescriptiveStatistics` maps `last_value` to `values` with optional min/max/stddev/count arrays; gap frames create `SeriesGap`. Freshness TTL is `max(3 × suite.json metrics_bridge.publish_interval_ms, 5 s)` (fallback 15 s); no publisher/notifier is created and stale producers render explicitly.

#### Scenario: Bridge metric frame updates a live series

- **WHEN** a bridge publishes a labeled `MetricFrame` on `Nexigen/<run_id>/Metrics`
- **THEN** the live series reflects its `last_value`/scalar value and bounded labels with the frame timestamp and marks the producer source available

#### Scenario: Window statistics remain aligned

- **WHEN** a DescriptiveStatistics `MetricFrame` carries count/min/max/mean/stddev/last_value
- **THEN** `values` carries `last_value` and the optional min/max/stddev/count arrays have the same length as `t_mono_ns` and `t_utc_ns`

#### Scenario: Gap frame creates an explicit series gap

- **WHEN** a bridge publishes a gap/unavailable `MetricFrame` with reason, bounds, and lost count
- **THEN** the affected series records a `SeriesGap` with mapped reason/bounds and does not update the current value from the gap payload

#### Scenario: Metrics producer loss is explicit

- **WHEN** no frames arrive from a bridge metric producer within its freshness TTL derived from suite publish interval
- **THEN** affected series render stale or unavailable instead of presenting the last value as current

#### Scenario: Observer never publishes metrics

- **WHEN** the observer runs in live mode
- **THEN** it creates a read-only `MetricFrame` subscriber and event listener on `Metrics` and no publisher or notifier on that service or any control service

### Requirement: Optional recorder liveness and degradation

Recorder liveness SHALL use `RecorderStatus`, `/proc`, `recorder.jsonl`, and session state. An absent or stale recorder SHALL be reported as `recorder: unavailable (optional)` without marking the suite, RootFG, or applications failed. Non-`Recording` state, `io_errors`, `gaps_written`, session-tail gaps, and spool overflow SHALL appear as recorder health causes, and durable logs and metrics SHALL remain readable when the recorder is unavailable.

#### Scenario: Fresh Recording recorder is alive

- **WHEN** `RecorderStatus` reports `Recording` with a heartbeat fresher than 2 s and its process is present
- **THEN** recorder liveness is derived as alive with the recorder state and freshness shown

#### Scenario: Missing recorder is optional

- **WHEN** no recorder status heartbeat exists within the TTL
- **THEN** the recorder renders `unavailable (optional)`, no suite or application is marked failed because of it, and durable logs remain readable

#### Scenario: Recorder degradation causes are visible

- **WHEN** the recorder reports a non-`Recording` state or non-zero `io_errors`, `gaps_written`, session gaps, or spool overflow
- **THEN** each cause appears in recorder health and session diagnostics

#### Scenario: Recorder loss does not gate other sources

- **WHEN** the recorder disappears while status and log sources remain available
- **THEN** suites, applications, and host views continue updating from their other sources

### Requirement: Application phase observed through EM only

Application phase (`Created`, `Initializing`, `Initialized`, `Running`, `Terminating`, `Terminated`, `Failed`) SHALL be derived only from the EM `SuiteStatusSnapshot` and EM durable/live logs. The observer SHALL NOT subscribe to `Nexigen/<run_id>/EM/State/<app>` or invent a phase when EM is stale or absent; a missing EM phase SHALL render as unknown and SHALL NOT replace PHM `ProcessLifecycleState`.

#### Scenario: Phase is shown from the EM snapshot

- **WHEN** the EM snapshot reports an application phase for a running instance
- **THEN** the application view shows that phase with the EM snapshot source and freshness

#### Scenario: Phase changes arrive through EM

- **WHEN** an application transitions phase and the EM snapshot or EM log records it
- **THEN** the observer updates the observed phase without subscribing to the application-to-EM channel

#### Scenario: EM absence does not invent a phase

- **WHEN** EM status and logs are stale or unavailable for an application
- **THEN** the observed phase renders unknown while `/proc` and PHM liveness sources remain visible separately

#### Scenario: PHM lifecycle remains distinct

- **WHEN** PHM reports a `ProcessLifecycleState` that differs from the observed application phase
- **THEN** both are displayed in their own sources rather than overwriting each other

### Requirement: Separate liveness sources and derived liveness

For every application and infrastructure daemon the observer SHALL expose three liveness sources separately: EM state with snapshot freshness, OS `/proc` identity matching `pid` and `start_ticks`, and PHM supervision/health with checkpoint freshness. It SHALL compute derived `LivenessState` (`Alive`, `Stale`, `Absent`, `Unknown`, `Conflict`), SHALL NOT define a `stalled` threshold or application heartbeat, and SHALL treat `exited`, `stopped`, and `failed` as not running.

#### Scenario: Sources agree on a running process

- **WHEN** `/proc` matches the published `pid` and `start_ticks`, the EM snapshot is fresh with state `starting` or `running`, and PHM does not contradict it
- **THEN** the derived liveness is `Alive` and each source is still shown separately

#### Scenario: Terminal state is not alive

- **WHEN** the EM snapshot reports `exited`, `stopped`, or `failed`
- **THEN** the derived liveness reports not running even if a stale `/proc` entry or past snapshot exists

#### Scenario: Conflicting sources are a conflict

- **WHEN** fresh EM state says starting/running while `/proc` has no matching `pid`/`start_ticks`, or PHM reports an expired/dead supervision while the other sources say alive
- **THEN** the derived liveness is `Conflict` with the disagreeing sources named

#### Scenario: Single stale or absent source is honest

- **WHEN** only a stale snapshot or only `/proc` evidence exists
- **THEN** the derived liveness is `Stale` or `Unknown` according to the source age and no invented `stalled` state is emitted

#### Scenario: No separate application heartbeat exists

- **WHEN** an application runs without sending any observer-specific heartbeat
- **THEN** liveness is computed only from EM, `/proc`, and PHM sources and checkpoint age is shown instead of a manufactured stall flag

### Requirement: PHM checkpoint freshness rendering

PHM status rendering SHALL expose `has_checkpoint`, `suspended`, `checkpoints_accepted_total`, `last_checkpoint_id`, and `last_checkpoint_mono_ns` on `CLOCK_MONOTONIC_RAW`. `last_checkpoint_age_ms` SHALL be computed only when a checkpoint exists and supervision is active; `suspended` SHALL suppress hang implications, unverified claims SHALL not enter freshness, and missing supervision SHALL report `not_supervised` rather than `dead`.

#### Scenario: Checkpoint age uses monotonic-raw time

- **WHEN** a supervised process has an accepted checkpoint with `last_checkpoint_mono_ns`
- **THEN** `last_checkpoint_age_ms` is computed against the observer's `CLOCK_MONOTONIC_RAW` now point and shown with `checkpoints_accepted_total`

#### Scenario: Suspended process is not shown as stalled

- **WHEN** EM is terminating or terminated and PHM sets `suspended` true
- **THEN** checkpoint age is de-emphasized and not treated as a hang indication

#### Scenario: Unverified claim does not enter freshness

- **WHEN** PHM reports `claim_verified` false and a rising `checkpoint_rejections_total`
- **THEN** rejected checkpoints do not update `last_checkpoint_mono_ns` or `checkpoints_accepted_total` shown as freshness

#### Scenario: No supervision is not dead

- **WHEN** a process is not present in PHM supervision
- **THEN** PHM shows `not_supervised` or unavailable rather than `dead`

### Requirement: PHM process health rendering

PHM status rendering SHALL expose per-process `HealthState` with a reported/not-reported distinction, `claim_verified`, and `checkpoint_rejections_total`, keeping them separate from checkpoint freshness and liveness. An unverified claim SHALL remain visible with the rejected checkpoint count without marking the process expired or dead when supervision has not expired it.

#### Scenario: Health reported flag is distinct

- **WHEN** PHM forwards a process `HealthState`
- **THEN** the observer shows the health value with whether it was reported by the process or is a default

#### Scenario: Rejected claim remains visible

- **WHEN** a process's claim is not verified
- **THEN** the observer shows `claim_verified` false and `checkpoint_rejections_total` separately from liveness and checkpoint freshness

### Requirement: Daemon infrastructure health and degradations

EM, `recd`, `chronod`, SM, and PHM SHALL each show process presence, status source and freshness, optional PHM supervision, health reasons, and derived liveness without collapsing causes. The observer SHALL emit `ObserveDegradation` causes including `TimeBaseLost`, `UtcUnresolved`, `SmUnavailable`, `SmStale`, `PhmUnavailable`, `RecorderUnavailable`, `EmUnavailable`, `EmStale`, and `ProbeUnavailable`, and SHALL mark UTC times unresolved while the time base is lost or stale.

#### Scenario: Time-base loss marks UTC unresolved

- **WHEN** `chronod` is lost, degraded, or its `TimeBaseBlock` is stale
- **THEN** the observer emits `TimeBaseLost` and `UtcUnresolved` where appropriate, shows affected applications' `time_base_lost` cause, and marks UTC series unresolved while preserving `mono_ns`

#### Scenario: SM unavailable makes group states stale

- **WHEN** `SM/Status` is absent or older than its TTL
- **THEN** group states show stale or unavailable and last known values are not presented as current

#### Scenario: PHM unavailable is not healthy

- **WHEN** `PHM/Status` is absent or stale
- **THEN** supervision, health, and checkpoint-freshness sources show unavailable and are never rendered as `Ok`

#### Scenario: EM unavailable keeps `/proc` and PHM truth

- **WHEN** `EM/Status` and EM logs are unavailable
- **THEN** suite and attempt state show stale, application liveness still comes from `/proc` and PHM where available, and no lifecycle phase is invented

#### Scenario: Recorder degradation is reported separately

- **WHEN** recorder status is stale or absent
- **THEN** `RecorderUnavailable` is reported on the recorder source without failing the suite or applications

### Requirement: Bounded live ring and sampling

The observer SHALL sample host/status state at a default 1 s cadence and append Metrics-frame points on arrival into a bounded preallocated 60-minute ring with configured max series and no TSDB. Overflow SHALL evict oldest samples and record gap markers; live history SHALL NOT persist across restarts while durable histories remain read-through. `LiveRingConfig` SHALL provide the standard conversion set.

#### Scenario: Default cadence and window are enforced

- **WHEN** the observer runs with default configuration for a full window
- **THEN** host/status samples are produced at 1 s cadence, Metrics points carry their frame timestamps, and the live ring retains at most 60 minutes of samples

#### Scenario: Series budget overflow records gaps

- **WHEN** configured series or ring capacity is exceeded
- **THEN** oldest samples or excess series are evicted, a gap marker is recorded for affected series, and memory stays within the fixed budget

#### Scenario: Restart does not resurrect live history

- **WHEN** the observer process is restarted
- **THEN** the live ring starts empty and no persistent time-series database files were created

#### Scenario: Live ring configuration converts safely

- **WHEN** `LiveRingConfig` passes through `to_string() const`, free `to_string`, `std::format`, JSON round-trip, and hostile JSON
- **THEN** defaults and limits round-trip, diagnostic and formatter output match, and invalid or wrong-typed input is rejected without throwing

### Requirement: Read-through durable history and offline sources

History beyond the live ring SHALL be read through on demand from `.nxrec` via `recorder::SessionTail` (rotation, CRC, incomplete tail, schema decoding, gap markers) or `SessionReader` offline, from durable logs (`execution_manager.jsonl`, `chrono.jsonl`, `sm-audit.log`, `phmd-faults.log`), and from `metricsd`/`logd`/`traced` durable artifacts. Offline mode SHALL use the same model and API over these durable sources without live subscriptions or shared-memory attach.

#### Scenario: Session tail follows rotation and partial tails

- **WHEN** a live `.nxrec` session rotates segments or ends with an incomplete trailing record
- **THEN** the observer follows the new segment, decodes complete records, and reports the incomplete tail without corrupting data

#### Scenario: Session CRC failure and gaps are visible

- **WHEN** a session record fails CRC or contains a recorder gap marker
- **THEN** the read-through result exposes a gap or discarded record rather than returning corrupt values

#### Scenario: Durable logs are tailed read-only

- **WHEN** the observer requests logs for an application or daemon
- **THEN** it reads the durable log files plus recorded live log batches without modifying them

#### Scenario: Durable metrics and log artifacts are read through

- **WHEN** `metricsd`, `logd`, or `traced` has durable artifacts for a run
- **THEN** their supported history is exposed through read-through pages without importing a second database

#### Scenario: Offline mode reuses the same model

- **WHEN** the observer runs offline against a session directory
- **THEN** the same suites, applications, metrics, logs, events, scheduling, attempts, manifest, and session views use the same API envelopes as live mode and mark live-only sources unavailable

### Requirement: Desired versus actual scheduling and limits

For scheduled processes the observer SHALL display desired placement and limits from `suite.json`, daemon configs, and session metadata versus actual values from `/proc` (`Cpus_allowed_list`, policy/priority/nice, `RLIMIT_AS`, `VmLck`), cgroup (`cpu.max`, `memory.max`, `cpu.stat`), and published `ThreadApplyReport`/service flags. Missing actual sources SHALL render unavailable, not as a match; `cpu.max` SHALL remain labeled CFS-only with RT accounted separately.

#### Scenario: Affinity mismatch is explicit

- **WHEN** desired CPU affinity differs from a task's actual `Cpus_allowed_list`
- **THEN** the scheduling view shows both values with their sources and marks the mismatch

#### Scenario: RT policy and priority mismatch is explicit

- **WHEN** desired `main_thread`/`bg_thread` policy or priority differs from `/proc` or a failed `ThreadApplyReport`
- **THEN** both desired and actual are shown with the apply report or service flag status

#### Scenario: Resource limits compare declared and applied values

- **WHEN** `RLIMIT_AS`, `VmLck`, cgroup `memory.max`, `cpu.max`, or `cpu.stat` values are readable
- **THEN** each declared limit is compared with its actual value and mismatches are highlighted

#### Scenario: Missing actual source is unavailable

- **WHEN** `/proc`, cgroup, or report data cannot be read for a process
- **THEN** the actual value renders unavailable rather than matching the desired value

#### Scenario: CFS-only quota is labeled

- **WHEN** the process runs with a real-time policy
- **THEN** `cpu.max` is labeled CFS-only and RT CPU accounting is shown from `cpu.stat` and `/proc` instead of claiming the quota throttles RT

### Requirement: Observe live vocabulary serialization

`observe/live-data` SHALL define `LivenessState`, `ObserveDegradation`, `LivenessAssessment`, and `LiveRingConfig` with `to_string`, free `to_string`, `std::formatter`, and non-throwing `to_json`/`from_json` under `JSON_NOEXCEPTION=1`; enums SHALL also provide `from_string`. Hostile JSON SHALL leave targets unchanged.

#### Scenario: Liveness state round-trips

- **WHEN** every `LivenessState` value passes through `to_string`, `from_string`, JSON, and `std::format`
- **THEN** every canonical value round-trips and the formatter renders the same text

#### Scenario: Degradation round-trips

- **WHEN** every `ObserveDegradation` value passes through `to_string`, `from_string`, JSON, and `std::format`
- **THEN** every canonical value round-trips and hostile JSON leaves the enum unchanged

#### Scenario: Liveness assessment round-trips and renders

- **WHEN** a populated `LivenessAssessment` passes through JSON, `to_string() const`, free `to_string`, and `std::format`
- **THEN** every source field and derived value is recovered and both diagnostic outputs equal the formatter output

#### Scenario: Hostile live JSON is ignored

- **WHEN** `from_json` receives an array or wrong-typed fields for `LivenessAssessment` or `LiveRingConfig`
- **THEN** the destination keeps its previous values without throwing
