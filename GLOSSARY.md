# nexigen

Hard-real-time C++ platform for simulators and control systems. This language describes suite execution (how applications are grouped, launched, supervised and reported), the platform processes that supply time, health, state, telemetry and observability, and the vocabulary those processes share with applications.

## Language

One canonical name per concept; competing names are listed under `_Avoid_`. `_Contested_` marks a name that carries more than one meaning in this codebase or in the specs — read the note before relying on it.

### Suite execution

**Suite**:
A set of Applications and Function Groups described by one manifest, launched and supervised as a unit.
_Avoid_: run, job

**Supervisor**:
The detached process that launches a Suite's Applications and Function Groups and tracks them until the Suite stops.
_Avoid_: runner, orchestrator
_Contested_: `phm::Supervisor` is a different thing — a per-process health state machine inside the PHM daemon, not the suite process.

**Execution Manager (EM)**:
The front-end process of suite execution (`nexigen-exec` / `nexigen-em`) whose supervisor owns the Suite, its instances and its state.
_Contested_: "EM" names both that process and the child-process component inside it that launches and reaps Applications; the PHM "EM lifecycle" and "PHM→EM channel" refer to the process.

**Application**:
A declared executable together with the startup configurations it may be launched under.
_Avoid_: binary, program

**App ID**:
The manifest-driven 16-byte code stamped into every telemetry frame (`CN_LOOP_1`), unique within its suite, defaulting to the application name, and delivered to the child as `--app-id`. It is an attribution label, not an authentication credential.
_Avoid_: tag, app tag, app name

**Application Runtime**:
The `app::Application<Policy>` facade that owns settings bootstrap, time-base mode, the `TelemetryCore` lifecycle, optional PHM/SM/EM supervision, metric handles, one event input, its optional output, and shutdown for a minimal application.
_Avoid_: app class, application framework

**Instance**:
The run-scoped identity of one Application, owning its directory, generated settings, and resource and exit metadata.
_Avoid_: process, copy

**Attempt**:
One launch attempt of an Instance, with its own artifact directory and stream identities; a restart starts the next attempt rather than appending to the previous one.
_Contested_: the suite supervisor counts attempts against the restart budget while artifact directories preserve each attempt; both refer to the same launch.

**Function Group**:
A named subset of Applications that share one state vocabulary; the group's state selects which startup configuration each bound Application runs under.
_Avoid_: group, mode

**RootFG**:
The reserved Function Group whose states describe the Suite as a whole rather than a subset of Applications.
_Avoid_: root group

**RootFG daemon runtime placement**:
The uniform cold-path placement contract of the four RootFG daemons (`chronod`, `recd`, `sm`, `phmd`): `main_thread`, `bg_thread`, and `lock_memory` fields, background-first startup ordering, `ThreadApplyReport` inspection with `required`/`best_effort` semantics, and structured placement outcome logs (`event=thread_spec_warning`, `event=thread_spec_failed`, `event=mlockall_failed`, `event=runtime_placement`).
_Avoid_: RT config, thread tuning

**Background CPU pool** (`NEXIGEN_BACKGROUND_CPUS`):
The resolved `background_cpu_affinity` of a RootFG application exported by the Execution Manager as a canonical sorted `CpuSet` JSON array (for example `[0,2,3]`) and applied by RootFG daemons to telemetry, spool, schema, audit, and storage workers after `bg_thread.cpus` and before the inherited baseline.
_Avoid_: background mask, worker env

**Resting state**:
The inactive state a Function Group returns to after a reset: always `Off`.
_Avoid_: initial state, idle state
_Contested_: the SM starts each group in its first declared state, which need not be `Off`; "resting" is the EM-side notion of the inactive state, not every group's initial state.

**Suite-start state**:
The state requested for a Function Group when the Suite starts: its declared initial state, otherwise the first non-`Off` state, and `Startup` for `RootFG`.
_Avoid_: initial state

**Off**:
The canonical inactive state of a Function Group, in which its bound Applications are not started. Every group can rest in `Off` whether or not it declares `Off`.
_Avoid_: stopped, disabled
_Contested_: the EM also treats `Stopped`, `Shutdown` and `Update` as off-like, so `Off` is the canonical inactive state, not the only one.

**SetState**:
A request to move a Function Group to a named state, identified by a request id and answered with an acknowledgement.
_Avoid_: command, transition (the transition is what happens, not the request)

**Restart budget**:
The number of restart attempts an Application is allowed before the Suite reports it as failed.
_Avoid_: retry limit

**Impact on Suite operability**:
The manifest declaration of what one Application's abnormal termination does to the Suite: `failure` relaunches the whole Suite, `degrade` retries only that Application and degrades the Suite, `not_impact` retries it and leaves the Suite state unchanged.
_Avoid_: criticality, priority

**`SuiteState`**:
The Suite's aggregate lifecycle as recorded in suite state: `Running`, `Degraded`, `Failed`, `Stopped`, `Unknown`.
_Avoid_: suite status (that names the projection, not the vocabulary)

**Unrecoverable state**:
The terminal condition in which the Execution Manager stops every managed process and runs its project hook; later entries are ignored.
_Avoid_: fatal error

**Trusted executable**:
An Application admitted to launch only after its declared SHA-256 digest matches the executable, when the platform policy requires digests.
_Avoid_: verified binary

**Resource group**:
The named cgroup whose limits and budget an Application joins at launch.
_Avoid_: pool, partition

**Execution-time budget violation**:
A supervisor tick in which a budgeted resource group's `cpu.stat` throttled counters advanced, so the kernel throttled the group for exceeding its `cpu_quota_us`; reported as the monotonic `exec.cpu.throttled_usec.<group>` counter and one edge-triggered `execution_time_budget_violation` log record.
_Avoid_: CPU overrun (that names the cause, not the observed throttling)

### Application state

**`AppState`**:
What the Suite reports about an Application: `Running`, `Restarting`, `Exited`, `Stopped`, `Failed`, `Unknown`.
_Avoid_: process state, status

**`ProcessState`**:
The Execution Manager's own lifecycle bookkeeping for a process: `Idle`, `Starting`, `Running`, `Terminating`, `Terminated`.
_Avoid_: app state

**Process type**:
The declared termination contract of an Application: `daemon` runs for the whole bound phase and must report readiness, `oneshot` self-terminates and exit code 0 is success.
_Avoid_: process kind

**Readiness**:
An Application's report that it reached `Running` on its own terms; dependency-ordered startup gates on it instead of polling artifacts.
_Avoid_: health, heartbeat

### Application runtime

**TelemetryCore**:
The application-side telemetry and time kernel that owns the logger, metric provider, tracer provider, time-base attachment and signal handling, and shuts them down in a fixed order.
_Avoid_: infrastructure, runtime, context

**Bootstrap**:
The pre-logger diagnostics buffer that collects initialization warnings until a logger exists, then hands them over.
_Avoid_: startup log

**Stop reason**:
The first recorded cause of an application shutdown — requested, SIGINT, SIGTERM, or time-base lost; later causes never replace it.
_Avoid_: exit code

**Run scope**:
The validated suite run identity (`com::RunScope`) that owns one `Nexigen/<run_id>` service-name prefix; every suite-owned control, status, telemetry, event, schema, and recorder channel derives from it, and explicit overrides outside that prefix fail with `InvalidArgument`. Standalone tools without a suite run scope may keep explicit/unscoped names.
_Avoid_: global prefix, namespace without run id

**Run identity**:
The identity an application receives from its environment: run id, run directory, instance id and instance directory.
_Avoid_: instance identity
_Contested_: "run" here is the suite execution the application belongs to, not the artifacts root directory.

**Telemetry layout**:
The rule that resolves where each telemetry stream lands from explicit settings or from run identity, so an observatory can attribute every stream.
_Avoid_: paths, naming

**Deterministic client**:
The allocation-free cycle clock and seeded pseudo-random sequence a simulator application uses instead of wall time and system entropy.
_Avoid_: mock clock

### Configuration language

**Settings**:
The persisted, merged user configuration an application or daemon reads at startup (JSON under a settings path), including values injected by the suite.
_Avoid_: config, options
_Contested_: `Settings` and `Config` both appear for the same subsystem; the code consistently reserves `Settings` for the persisted document.

**Config**:
The resolved, construction-time parameters derived from Settings (timeouts, capacities, service names) that a component receives as a plain value.
_Avoid_: settings
_Contested_: some components call their resolved parameters `Options`, others `Config`; the distinction from Settings is consistent, the choice between the two names is not.

**Options**:
A set of tunable knobs passed to one constructor or command line (`PublishSubscribeOptions`, `LoggerOptions`, `CommandLineOptions`).
_Avoid_: settings, config
_Contested_: overlaps with Config; prefer `Options` for knobs of one component and `Config` for the resolved configuration of a subsystem.

**Release bar**:
The ten named quality gates (coverage, measurement, flake, static depth, fuzzing, mutation, traceability, safety, maintainability, supply chain) that a release must pass; every threshold is read from `quality/ratchet.tsv`.
_Avoid_: quality score, quality number

**Host capacity**:
The online CPU count and physical memory of the physical host that runs a Suite; `HostCapacity::query()` resolves it and a Machine Manifest may override either field per deployment target.
_Avoid_: machine capacity, machine_capacity, MachineCapacity

**Deployment manifest**:
The agreed target name for the Machine Manifest (P3-38(b)); the code still uses `machine_manifest` until the separate rename lands.
_Avoid_: machine manifest, machine_manifest
_Contested_: AUTOSAR calls the document the Machine Manifest; the code keeps that spelling while the rename is pending.

**Manifest**:
A declarative JSON document read once at startup that configures a subsystem's topology.
_Contested_: four different documents are called a manifest — the Suite manifest (Applications, Function Groups, states), the Machine manifest (deployment machines and their processes), the SM manifest (state machines, transitions, priorities) and the PHM health manifest (supervised processes, checkpoints, recovery rules). Always qualify which one.

**Immutable policy value**:
One of the seven private-storage policy classes (`LoggerPolicyConfig`, `FileLogPolicy`, `RotationConfig`, `ThrottleConfig`, `SpamProtectionConfig`, `MetricCapacityConfig`, `HardwareDomainConfig`) configured through a nested `Builder`/`with_*` helper and exposed only through read-only accessors; no public fields or setters remain (ADR 0121).
_Avoid_: mutable policy struct, policy option DTO

**Loader snapshot**:
One of the immutable best-effort loader result classes (`logging::Settings`/`Sinks`/`LoggerOptions`, `metrics::Settings`/`Options`/`Sinks`, `tracing::Settings`/`Options`/`Sinks`, `chrono::Settings`/`Options`, `app::Settings`/`SupervisionSettings`/`Claim`) populated through module-private staging or module-owned builders and read through accessors/`with_*` updates (ADR 0121).
_Avoid_: loader DTO, mutable Settings

**Private config staging**:
A module-private mutable merge buffer (`src/<module>/settings_staging.hpp`, `detail::*SettingsStaging`) friended by the owning immutable policy/loader classes so best-effort loaders preserve partial values and diagnostics without exposing public fields (ADR 0121).

**Policy**:
A named rule that decides one behavioural choice, either as a compile-time template argument or as a startup setting.
_Contested_: metrics policies (`access`, `concurrency`, `reset`) are compile-time instrument properties; synchronization policies (`start`, `late event`, `past target`) are runtime strategies; and `TelemetryCore`'s `Policy` is a stateless type list of the telemetry components. Three unrelated uses of the word.

### Time

**Time base**:
The platform's single published time authority: one canonical monotonic scale plus a table of domain maps, published by `nexigen-chronod` into shared memory and consumed read-only.
_Avoid_: clock, timer

**Published base**:
The shared-memory block a time-base daemon maintains; "attached" means a consumer is bound to it, "lost" means a required domain or its heartbeat could not be honoured.
_Avoid_: segment (that is the storage artifact, not the contract)

**Heartbeat**:
The canonical instant of the last successful publication; a consumer that sees it older than its staleness window treats the base as lost even though the memory is still readable.
_Avoid_: keepalive

**Canonical**:
The hub scale of the time base: monotonic-raw nanoseconds that every other domain maps into. It is an adjective, never a type.
_Avoid_: canonical domain, hub
_Contested_: the wire format calls the same concept "canonical", while ADR 0001 forbids reintroducing a `Canonical` class or a user-visible "canonical" domain name.

**Time domain**:
One clock source mapped into the canonical scale — for example monotonic raw, TAI, realtime, or a hardware counter.
_Avoid_: clock, source
_Contested_: "domain" also appears as a generic DDS-style partition and as `timestamp_domain` on transport messages; in chrono it is always a clock domain.

**Domain class**:
What kind of source a time domain is: `system_clock`, `cycle_counter`, or `device_clock`.
_Avoid_: domain type

**Declared domain**:
A time domain an application or daemon requires by name; a declared domain that is absent or unlocked degrades the base instead of silently disappearing.
_Avoid_: required clock

**Domain coefficient row**:
One row of the published table: the anchor pair, forward and reverse Q32 scales, uncertainty, lock state, and validity limits that map a domain to and from canonical time.
_Avoid_: coefficient, map entry

**Lock state**:
How well a domain is tracking the canonical scale: `locked`, `holdover`, `free_run`, or `unsupported`.
_Avoid_: sync state

**Holdover**:
The period during which a previously synchronized domain keeps extrapolating after it lost its reference, bounded by a holdover window.
_Avoid_: fallback, drift

**Uncertainty**:
The published bound, in nanoseconds, on how far a domain's map may be from the canonical scale.
_Avoid_: error, accuracy

**Generation**:
The seqlock word that advances on every publication of the base; consumers reread the domain table only when it moves.
_Avoid_: version
_Contested_: "generation" also numbers time-base history entries and recorder segments; only the seqlock word is read on the consumer path.

**Time-base history**:
The append-only stream of published changes the daemon writes next to the base, used after the fact to resolve stored instants to UTC.
_Avoid_: log, journal

**Boot token**:
The 64-bit prefix of the kernel boot identity that a published base carries, so a consumer can tell a daemon restart from a reboot.
_Avoid_: boot id, boot uuid

**Service flags**:
The set of observed platform capabilities published with a base (PHC present, TAI available, host counter synchronized, RT scheduling applied, memory locked, declared domains complete, and similar).
_Avoid_: capabilities

**Sync mode**:
The base's declared synchronization posture: `standalone`, `ptp_synced`, or `holdover`.
_Avoid_: clock state

**`TimeBaseStatus`**:
The readiness of the published base: `NotReady` (initializing or calibrating), `Ready` (every declared domain locked), `Degraded` (canonical scale usable but a declared domain is absent, free-running or in holdover), `Lost` (no usable base).
_Avoid_: base state, clock status

**Time-base client**:
The application-side read-only attachment to a published base; it caches required rows, refreshes on generation changes, and applies the holdover and fail-fast policy.
_Avoid_: clock reader

**Stamp source / Stamper**:
A per-producer object that converts the fastest available clock into canonical nanoseconds; the chrono provider issues a fixed bank of them.
_Avoid_: clock, sampler

**Provider**:
In chrono, the UTC authority of one process: it issues stampers, samples the wall-clock offset against canonical time, and delivers offset snapshots to a bound sink.
_Contested_: the name is reused for unrelated factories — `MetricProvider` (owns meters) and `TracerProvider` (owns tracers). Never assume "provider" means the same role across modules.

**Service snapshot**:
In chrono, the 1 Hz value the base publishes for consumers that need the current stamp and wall-clock offset in one read.
_Avoid_: snapshot
_Contested_: three other artifacts are called a snapshot; see Snapshot under telemetry delivery. The service snapshot is the only one that is part of the published base.

**Time-sync monitor**:
The cold-path detector of realtime-clock violations — steps, backwards jumps and excessive slew relative to the monotonic scale.
_Avoid_: clock watchdog

**PHC**:
A PTP hardware clock owned by a network interface; when present it is published as an ordinary device domain with its own measured map.
_Avoid_: hardware clock

### Transport

**Node**:
A process's membership in the transport; every port (publisher, subscriber, client, server, event and field endpoint) is created through one.
_Avoid_: context, participant

**Service**:
A named transport endpoint identified by a `ServiceName`; producers and consumers meet by name, not by address.
_Avoid_: topic, channel
_Contested_: "service" also names a daemon ("log service") and a recovery endpoint; on the transport it is always a `ServiceName`.

**Publisher / Subscriber**:
The two ends of publish-subscribe: a publisher writes a payload in place into shared memory, a subscriber reads the same bytes as a read-only view.
_Avoid_: writer, reader
_Contested_: "publisher" is also used for the time-base publisher, the claim publisher and the state Field writer.

**Sample**:
A subscriber-side read-only view of one published payload; the producer's counterpart, a mutable loan, is written before sending.
_Avoid_: message, packet
_Contested_: "sample" also names a measurement in chrono and metrics; on the transport it is a zero-copy view.

**Field**:
A one-entry shared-memory cell that always holds the latest value, so a late reader sees the current state without a request-response round trip.
_Avoid_: variable, blackboard
_Contested_: recorder datasets and metrics snapshots also talk about fields, meaning named members of a value.

**Event**:
A transport notification with an id, delivered 1:N, that wakes consumers without carrying the payload; hardware-originated events may carry extra metadata.
_Avoid_: signal, notification
_Contested_: `DiagnosticEvent`, `SecurityEvent` and process-lifecycle events are structured reports, not transport events.

**Event channel**:
A configured event service pairing a producer with its consumers, including notification options; it creates no transport service until a port is opened.
_Avoid_: topic

**Waitset**:
The mux that waits on several transport endpoints at once and reports which became ready.
_Avoid_: poller, selector

**Request-response**:
The correlated call pattern: a client sends a request and receives one response from a server, with at most one pending response per client.
_Avoid_: RPC, command

**Loss**:
A detected gap in a transport sequence, reported with a reason instead of silently skipped.
_Avoid_: drop

**Publish outcome**:
The finer result of a successful send: delivered with a wake-up versus accepted without one.
_Avoid_: status

**Message contract**:
The fixed-size payload path: a payload is trivially copyable and pointer-free, which is what makes zero-copy transport possible.
_Avoid_: serializable payload, POD

**Variable-size payload**:
A bounded publish-subscribe sample whose byte length travels with it: the publisher declares `max_payload_bytes` and the subscriber receives exactly the sample bytes. Used for large or compressed streams such as video frames.
_Avoid_: dynamic payload, resizable message

**Video drain**:
The recorder path that subscribes to configured video topics as `com` variable-size payloads, parses each frame header, and writes the bitstream into `.nxvid`.
_Avoid_: video push, encoder callback

**Named video stream**:
A video stream with a producer-declared `safe_id` name (`[A-Za-z0-9._-]`, non-empty, no `..`, bounded) that is published on its own `Nexigen/<run_id>/Video/<stream_name>` service and repeated in the per-epoch `VideoStreamConfig` descriptor.
_Avoid_: video channel, camera id

**Stream registry**:
The viewer's ordered live+offline inventory: live entries expire after the announcement TTL, offline entries persist for the opened session, and display aliases resolve to wire names.
_Avoid_: stream cache, camera list

**Latest-frame hand-off**:
The wait-free single-producer/single-consumer path that carries only the newest decoded frame slot from capture/decode to render; overwritten frames are counted as drops, so a slow consumer is visible rather than blocking the source.
_Avoid_: frame queue, double buffer

**ECO mode**:
The viewer's reduced render rate (15 fps by default) entered when sampled CPU or incoming rate exceeds the configured limit and left with hysteresis when pressure drops.
_Avoid_: throttle, low-power mode

**Schema announcer**:
The producer-owned component that opens the run-scoped `Nexigen/<run_id>/Schema` service and periodically re-announces one payload type's descriptor, so a late recorder learns the layout without a handshake. It is payload-type-agnostic: it takes a descriptor, not a payload type.
_Avoid_: schema publisher (the periodic re-announce worker it owns), schema registry

### Wire vocabulary

**Wire**:
The rank-1 module (`nexigen::wire`, target `nexigen_wire`) that owns plain wire-format values shared by a protocol module, its transport adapters and tools — starting with the CAN frame vocabulary (`nexigen::wire::can`: `CanMessage`, `CanMessageBatch`, `CanChannelStatus`, enums, flags and event codes). It depends only on `core`, is telemetry-free and keeps the binary layout and historical `IOX2_TYPE_NAME` strings. Boundary: `com` carries the transport, `wire` carries the bus-format vocabulary, and `hw` carries drivers, channel configuration, rings/filters and transport adapters.
_Avoid_: communication module, hw can model

### CANopen

**PDO configuration tracker**:
The core object that interprets successful SDO writes to the PDO mapping and communication objects and keeps one node's active mappings, COB-IDs, and epoch.
_Avoid_: runtime, decoder, remapper
_Contested_: "runtime" also names the decode layer's per-node decode state (`CoNodeRuntime`), a ring of past configurations rather than the tracker itself.

**Configuration epoch**:
A monotonic counter incremented by every successful PDO configuration write, so a recorded frame names the configuration that was active when it was captured.
_Avoid_: version, generation

**Passive monitor**:
The core object that consumes CAN frames in arrival order, resolves routes, assembles SDO, applies completed writes to the PDO configuration, and returns one structured result per frame without owning a transport, thread, or telemetry.
_Avoid_: decoder, parser, runtime

**Decode layer**:
The canopen module's reusable composition layer (`nexigen::canopen::decode`, target `nexigen_canopen_decode`): the decoded-frame model (`CoDecoded`), the SDO/PDO/NMT/EMCY decoders, the node registry, the COB-ID router rebuild and the EDS cache. It depends only on `canopen`, `wire` and `core`, so a CLI or daemon decodes frames without a viewer.
_Avoid_: viewer decoder, canview canopen

**Decode binding**:
One `--eds <channel>:<node>:<path>` pair that binds a monitor channel and CANopen node to one EDS dictionary; the monitor resolves and validates it before the bus opens.
_Avoid_: EDS config, node config

### Telemetry delivery

**Telemetry**:
The four streams an application emits — logs, metrics, traces and recorded transport events — as opposed to diagnostics, which report the state of the telemetry machinery itself.
_Avoid_: observability
_Contested_: "diagnostics" is not a synonym for telemetry in this platform.

**Record**:
An immutable, fixed-size value produced at the source and held in an in-process buffer.
_Avoid_: event, entry
_Contested_: also the recorder's stored row; the qualifier (`LogRecord`, `MetricRecord`, `SpanRecord`, recorder record) decides which.

**Frame**:
The cross-process mirror of a Record: encoded, pointer-free, and sent through the transport to a daemon or a recorder.
_Avoid_: packet, message

**Snapshot**:
An immutable copy of state taken at one instant.
_Contested_: the word names three unrelated artifacts — the chrono 1 Hz service snapshot inside the published base, a metric snapshot (one instrument at harvest), and the trace daemon's persisted trace artifact (also called a dump). Always qualify which.

**Sink**:
A consumer of finished telemetry that lives in the emitting process (console, file, transport, or a composite of several).
_Avoid_: target, output
_Contested_: four unrelated contract families use the name — log sinks, metric sinks, trace sinks and the chrono offset sink; they share the lifecycle shape, not the payload.

**Batch boundary**:
The optional `on_batch_end()` point the logging worker signals after a non-empty bounded drain and after the shutdown drain, so a sink can amortize complete-line writes or event notifications.
_Avoid_: flush point, checkpoint

**Binding**:
A non-owning, type-erased reference that connects a producer to a sink or logger and must not outlive it.
_Avoid_: hook, callback
_Contested_: the SM also binds Function Groups to applications, and the time base publishes binding coefficients; those are different relationships.

**Session**:
One bounded period of work that owns a resource for its duration.
_Contested_: a recorder session is an artifact (one file set holding a correlated timeline); a trace-daemon session is the daemon's process lifetime. Never assume which one.

**Worker**:
The background thread a component owns to drain or publish on a cadence.
_Contested_: the generic `WorkerThread`, the chrono `ChronoWorker`, the logging worker, the metrics harvester and the tracing consumer are all "workers" with different duties.

**Harvester**:
The metrics-side worker that periodically converts instrument state into a batch and hands it to the sinks.
_Avoid_: collector, aggregator

**Quiescence**:
The logging contract that a logger stops accepting records, drains what producers already enqueued, and only then reports shutdown complete.
_Avoid_: flush, drain (both are steps inside quiescence)

**Dropped stats**:
The counted, reported losses of a telemetry stream (full rings, discarded batches, suppressed lines), so a gap is never silent.
_Avoid_: drops, errors

**Overflow policy**:
What a bounded logging buffer sacrifices when it is full — the incoming record or the oldest unread one.
_Avoid_: drop policy
_Contested_: transport overflow is non-blocking by design and reports loss instead of choosing a victim; the named `OverflowPolicy` belongs to logging.

### Logging

**Logger**:
The application-facing sink of `LogRecord`s: console, file, transport (COM), composite, or a no-op.
_Avoid_: log, output

**`LogRecord`**:
One structured log event at the source: level, source location, format string and its typed arguments, stored without allocation.
_Avoid_: log line, message

**Log frame**:
The fixed-size wire envelope that carries a `LogRecord` to the log daemon; the daemon renders the final line.
_Avoid_: packet

**Log level**:
The severity vocabulary shared by records, filters and settings.
_Avoid_: verbosity

**Rotation schedule**:
The policy that closes a log file and opens the next one: by elapsed period, by size, or both.
_Avoid_: rollover

**Spam protection**:
The per-caller suppression of repeated identical records, with a token budget and a counted summary instead of a flood.
_Avoid_: rate limit, dedup

**Log daemon**:
`nexigen-logd`, the central process that subscribes to log frames, renders the final JSON line and owns rotation and disk I/O.
_Avoid_: log server

**Flush diagnostic**:
The last-attempt reason `flush_diagnostic()` reports on the async loggers — not initialized, busy, timed out, or the sink `ErrorCode` — cleared by the next successful flush.
_Avoid_: flush error, flush status

**Logger policy config** (`LoggerPolicyConfig`):
The shared nested immutable construction policy (`initial_level()`, `worker_poll_interval_us()`, `spam_protection()`) composed by every async logger configuration through its nested `Builder`, static `from_json`/`to_json` and `with_*` helpers.
_Avoid_: flat logger fields

**File log policy** (`FileLogPolicy`):
The nested file-logger policy grouping `rotation`, `max_file_size_bytes`, `max_files` and `max_total_bytes`, exposed by `ValidatedFileLoggerConfig::file()` and configured through its nested `Builder`.
_Avoid_: retention members

**Config API registry**:
`quality/config-api.tsv` (`# config_api 3`) is the unified strict public construction-config registry naming validated configs/builders, immutable policy values, immutable loader result snapshots and exact builder methods with module, owning header, role and ADR, enforced by `cmake/check_config_api.py` (`MODULE_RULES`, qualified nested builder extraction, immutability checks and old-member-row/raw/shims rejection, ADR 0120/0121).

**Metric capacity policy** (`MetricCapacityConfig`): the immutable grouped eight-capacity value with read-only `max_meters()` … `max_observable_counters()` accessors, nested `Builder`, static `from_json`/`to_json` and `with_*` helpers, configured on `ValidatedMetricProviderConfig::Builder` and exposed as `capacity()`; flat `max_*` JSON keys remain compatible (ADR 0115/0121).

**Validated metrics configs** (`ValidatedMetricProviderConfig`, `ValidatedMetricDaemonConfig`, `ValidatedComMetricSinkConfig`): immutable private-storage metrics values created through nested `Builder`s, validated `from_json` or the `make_validated_metric_provider_config` settings factory backed by `src/metrics/metric_config_validation.hpp`; consumed by `MetricProvider`, `ComMetricSink` and `nexigen-metricsd`. The former raw DTOs and overloads are removed (ADR 0115/0120).

**Metrics config schemas**: registered `metric-provider-config`, `metric-daemon-config` and `iceoryx2-metric-sink-config` JSON dialects with golden examples, `partial` profiles, generated validators in `src/metrics/generated/json_schema_validation.hpp`, field coverage and conformance/parity tests (ADR 0115).

**Validated tracing configs** (`ValidatedTracerProviderConfig`, `ValidatedTraceDaemonConfig`, `ValidatedComTraceSinkConfig`): immutable private-storage tracing values created through nested `Builder`s, validated `from_json` or the `make_validated_tracer_provider_config` settings factory backed by `src/tracing/tracing_config_validation.hpp`; consumed by `TracerProvider`, `ComTraceSink` and `nexigen-traced`. The former raw DTOs and overloads are removed (ADR 0116/0120).

**Validated chrono configs** (`ValidatedProviderConfig`, `ValidatedTimeBaseDaemonConfig`): immutable private-storage chrono values created through nested `Builder`s, validated `from_json`, `load_validated_time_base_daemon_config` or the `make_validated_provider_config` settings factory backed by `src/chrono/chrono_config_validation.hpp`; nested `HardwareDomainConfig` is validated and copied with its parent daemon config; consumed by `Provider`, `TimeBasePublisher` and `nexigen-chronod`. The former raw DTOs and overloads are removed (ADR 0117/0120).

**Validated app and supervision settings** (`ValidatedAppSettings`, `ValidatedSupervisionSettings`): immutable private-storage application/supervision values created through nested `Builder`s, validated `from_json` or `make_validated_app_settings`/`make_validated_supervision_settings` and strict `load_validated_app_settings`/`load_validated_supervision_settings` wrappers layered over the preserved best-effort loaders; consumed at `resolve_supervision_channels` and `Application`/`ApplicationSupervision`/`TelemetryCore` startup while the best-effort loader DTOs remain, documented `initialize(const Settings&)` convenience overloads validate internally, and `suite_telemetry_profile` keeps its best-effort exception (ADR 0119/0120).

**Validated spool config** (`ValidatedTelemetrySpoolConfig`): immutable private-storage COM spool value created through its nested `Builder` or validated `from_json` backed by `src/com/telemetry_spool_config_validation.hpp`; consumed by `TelemetrySpool::open` and spool callers. The former raw `TelemetrySpoolConfig` DTO and raw open overload are removed (ADR 0118/0120). `telemetry-spool-config` is its registered structural JSON schema (ADR 0118).

**Tracing config schemas**: registered `tracer-provider-config`, `trace-daemon-config` and `iceoryx2-trace-sink-config` JSON dialects with golden examples, `partial` profiles, generated validators in `src/tracing/generated/json_schema_validation.hpp`, field coverage and conformance/parity tests (ADR 0116).

**Validated logger config**: `ValidatedFileLoggerConfig`, `ValidatedConsoleLoggerConfig`, `ValidatedComLoggerConfig` and `ValidatedLogDaemonConfig` — immutable private-storage values created through nested `Builder`s, validated `from_json` or `make_validated_*_config` settings factories from the single private `src/logging/logger_config_validation.hpp` invariant unit; consumed by logger/daemon `initialize(const Validated*Config&)` overloads (the retained `initialize(const Settings&)` convenience overloads validate internally through the factories). The former raw DTOs and overloads are removed (ADR 0113/0120).
_Avoid_: config allowlist

### Metrics

**Meter**:
The per-component handle that creates instruments and carries the producer identity used in every metric it reports.
_Avoid_: registry, factory

**Instrument**:
One measurable object owned by a meter — counter, gauge, state gauge, observable counter, explicit or exponential histogram, descriptive statistics.
_Avoid_: metric
_Contested_: a metric is the reported identity plus value; the instrument is the thing being written to.

**Metric identity**:
The stable key of a reported metric: owning meter (application), name, unit, and bounded canonical labels; uniqueness is `(meter_name, metric_name, labels)`.
_Avoid_: key, label set (labels are the bounded dimensions inside the identity)

**Metric labels**:
`contracts::MetricLabels`: up to 8 sorted unique key/value pairs (key ≤ 15, value ≤ 127 bytes), rejecting reserved canonical keys `app`, `meter`, `metric`, `version`, `pid`, `unit`.
_Avoid_: tags, Prometheus labels

**ObservableCounter**:
An absolute-observation instrument for `uint64_t` or `double` samplers/probes; `observe(value)` replaces the current value and reports `MetricKind::ObservableCounter` with cumulative reset semantics.

**Metric gap metadata**:
`MetricValidity` (`Valid`/`Gap`/`Unavailable`) and `MetricGapReason` plus `gap_start_ns`, `gap_end_ns`, `lost_count` on `MetricRecord`; gap records keep identity/labels and never fabricate zero values.

**Statistics last value**:
`StatisticsSnapshot::last_value`, the last accepted finite sample: retained by `Cumulative`, cleared with the window by `ResetOnRead`, approximate by slot order under `MultiThreaded`.

**Metric snapshot**:
One instrument's value at harvest time, with kind-specific payload and the policies the instrument was created with.
_Avoid_: sample, reading

**Metric batch**:
The set of metric snapshots produced by one harvest, handed to the sinks as a single bounded view.
_Avoid_: buffer, chunk

**Supervisor tick jitter**:
The supervisor-tick service duration in microseconds, reported as `exec.supervisor.tick_jitter_us` — a `MultiThreaded`/`Readable`/`Cumulative` `ExplicitBucketHistogram` (p99.9, unit `us`) owned solely by `exec`/`nexigen_exec_supervision` on meter `exec`/`1.0.0` — recorded wait-free on every tick and never duplicated by `com` or `logging`.
_Avoid_: tick counter, duplicate exec tick metric

**Access / concurrency / reset policy**:
The compile-time instrument properties: whether readers may observe it, whether several threads write it, and whether reading resets the accumulated window.
_Avoid_: mode, flags

**Metrics daemon**:
`nexigen-metricsd`, the central process that subscribes to `MetricFrame` traffic and writes a quota-bounded JSON-lines history for the platform observer.
_Avoid_: aggregator

### Tracing

**Trace**:
One causally related tree of spans, identified by a trace id that travels with outgoing messages.
_Avoid_: transaction

**Span**:
One timed operation inside a trace, with a kind, status, attributes and parent; it is recorded once at start and ended once.
_Avoid_: segment, operation

**Scoped span**:
The RAII guard that owns an active span and ends it exactly once on scope exit unless ended explicitly.
_Avoid_: span guard

**Trace header**:
The fixed-size value attached to an outgoing message that links it to the current trace and active span and carries the publisher sequence.
_Avoid_: context header

**Sampling decision**:
The per-span choice to drop it or to record and sample it, made once at span start.
_Avoid_: filter
_Contested_: "sampling" also names clock sampling in chrono and metric harvesting in metrics; only tracing decides a sampling decision.

**Span frame**:
The cross-process mirror of a span record: the same data with hashes instead of source pointers, plus publisher identity and format version.
_Avoid_: span record (that one is the in-process value)

**Trace daemon**:
`nexigen-traced`, the central flight recorder that drains span traffic into a bounded in-memory ring and persists a snapshot only when the health layer reports an incident.
_Avoid_: collector

**Dump**:
The persisted trace artifact written when the daemon is triggered.
_Avoid_: snapshot
_Contested_: the same artifact is called a "snapshot" in the trace-daemon spec and a "dump" in the daemon's configuration and failure counters; they are the same file.

### Health management (PHM)

**PHM**:
Platform Health Management — `nexigen-phmd`, the daemon that supervises process liveness and applies recovery.
_Avoid_: health monitor, watchdog

**Supervised entity**:
The application-side client through which an application emits checkpoints, health faults and its identity claim.
_Avoid_: client, agent

**Checkpoint**:
A signal an application emits to prove a specific progress or ordering property; it is an activation, not a saved state.
_Avoid_: marker, save point

**Alive / logical / deadline supervision**:
The three liveness contracts: enough checkpoints per window, a legal order of checkpoints including fork/join branches, and completion within a deadline.
_Avoid_: watchdog, heartbeat

**Supervision status**:
The aggregated verdict of one supervised process after a cycle: `Ok`, `Failed` (within tolerance), `Expired` (beyond tolerance) or `Exhausted` (recovery attempts used up).
_Avoid_: health

**Health state**:
The level an application publishes about itself: `Ok`, `Warning`, `Error`, `Critical`.
_Avoid_: supervision status

**Health channel**:
The event endpoint on which an application publishes a health-state transition.
_Avoid_: alert channel

**Claim**:
The identity an application publishes about itself (name, process id, user id) so the daemon can verify it against the manifest without a handshake.
_Avoid_: registration, handshake

**Fault kind**:
The label on a recorded fault that names which check failed, so an operator can separate an aliveness gap from a determinism violation.
_Avoid_: error type

**Security event**:
The daemon's report that a claim was rejected, carrying what was observed and what was claimed.
_Avoid_: alarm

**Watchdog**:
The hardware timer the daemon feeds while every supervised process is healthy; feeding stops on expiry, or on demand, so the device reset is the last-resort safe action.
_Avoid_: health check

**Babbling idiot**:
A process that keeps communicating after it has lost the right to, which supervision must detect rather than interpret as health.
_Avoid_: spammer

**Recovery**:
The escalation applied after a supervision failure: restart the process, switch a Function Group state, or trigger the watchdog reset.
_Avoid_: remediation
_Contested_: the SM also has error recovery inside its state machines, and the EM exposes a recovery handler to PHM; those are the receiving hops of the same escalation, not separate concepts.

**Recovery action / reason / outcome**:
The requested escalation (`restart process`, `switch state`, `trigger watchdog reset`), why it was requested, and whether the addressee accepted, is still working, or rejected it.
_Avoid_: result, reply

**SafeState**:
The reserved emergency state a Function Group is switched to when local restart cannot restore health.
_Avoid_: emergency mode, fallback

**EM lifecycle**:
The PHM's view of whether the Execution Manager is running, so supervision can be suspended during a deliberate stop instead of reporting a fault.
_Avoid_: EM state

**PHM status snapshot** (`PhmStatusSnapshot` / `PhmProcessStatus`):
The cache-line-aligned fixed POD published by `nexigen-phmd` on `Nexigen/<run_id>/PHM/Status` with heartbeat/time, watchdog state/feeds, per-process supervision, health, claim, suspension, checkpoint-freshness, fault/recovery and watchdog fields; expired after 3 s TTL.
_Avoid_: PHM health file, process heartbeat

### State management (SM)

**State Manager (SM)**:
`nexigen-sm`, the process that owns the Function Group state graphs, arbitrates SetState requests and drives transitions through the EM.
_Contested_: the acronym collides with "state machine" — SM is the process, an LSM is a state machine inside it.

**Arbitration**:
The rule that resolves conflicting SetState requests by requester priority; a request that loses is rejected, not queued.
_Avoid_: conflict resolution

**Requester priority**:
The configured rank of a requester that decides arbitration; PHM fault events outrank hardware power signals, and diagnostics outrank user applications.
_Avoid_: authority level

**Transition**:
The execution of one allowed move between two Function Group states, including its ordered actions.
_Avoid_: switch, change

**`TransitionResult`**:
The outcome of a transition attempt: success, rejected by priority, rejected by an update in progress, invalid graph edge, timeout, or a failed action.
_Avoid_: status

**Transition watchdog**:
The timeout that aborts a transition which does not complete within its budget and reports the timeout instead of hanging.
_Avoid_: timer

**Trigger (TriggerIn)**:
An external request to start a transition with a requester identity and priority, distinct from a SetState command path.
_Avoid_: command
_Contested_: tracing also has a recovery trigger that dumps spans; only the SM one is a TriggerIn request.

**LSM (Lightweight State Machine)**:
A declarative, single-threaded interpreter over a transition table with ordered actions and an error-recovery table, one per Function Group.
_Avoid_: state machine, SM

**LSM action**:
One side effect in a transition: request a Function Group state through the EM, or publish a state on the state channel.
_Avoid_: step

**Error recovery (LSM)**:
The per-state rule that names a fallback state and the actions to run when an action fails; it is local to one group.
_Avoid_: recovery (reserved for the PHM escalation)

**State client**:
The EM-side endpoint that answers SetState requests, runs the requested transition, and reports the result back to the SM.
_Avoid_: state server

**UCM**:
The single-update coordination path: it holds one active update at a time, captures the previous group state, and drives `start`, `complete` and `cancel` through the EM.
_Avoid_: update manager

**Update**:
One coordinated change of a Function Group's software or state, identified by an update id and either active or absent.
_Avoid_: upgrade, deployment

**State publication**:
`sm::StatePublication`: the single `com::Field<SmStatusSnapshot>` writer on `Nexigen/<run_id>/SM/Status` (standalone `Nexigen/SM/Status`) that publishes seeded group states on changes and a 1 Hz heartbeat. Legacy per-group `Nexigen/SM/State/<group>` Fields are removed.
_Avoid_: per-group state field, state broadcast

**SM status snapshot** (`SmStatusSnapshot` / `SmGroupStatus`):
The cache-line-aligned fixed POD carrying bounded owner id, heartbeat sequence, monotonic-raw timestamp, and up to 256 group rows of bounded name, current state, and last change time; consumers treat snapshots older than 3 s as stale.
_Avoid_: state message, state fields

**Suite status snapshot** (`SuiteStatusSnapshot` / `SuiteStatusApp`):
The cache-line-aligned fixed POD published by the EM on run-scoped `Nexigen/<run_id>/EM/Status` with suite identity, state, heartbeat/time, and up to 256 application rows (lifecycle, state, reported phase, pid/start ticks, attempt/restarts).
_Avoid_: EM state file, app status list

**Application phase** (`ApplicationPhase` / `ApplicationLifecycleEvent`):
The explicit application lifecycle vocabulary `Created`/`Initializing`/`Initialized`/`Running`/`Terminating`/`Terminated`/`Failed` and its fixed 192-byte event published by `ApplicationLifecycleReporter` on `Nexigen/<run_id>/EM/State/<app>`; the EM remains the owner of final lifecycle, exit and restart decisions.
_Avoid_: application heartbeat, phase heartbeat

**Root lifecycle**:
The SM's own startup and shutdown sequence against RootFG, including its readiness report and the initial-transition query.
_Avoid_: bootstrap

### Recording and observability

**Recorder**:
`nexigen-recd`, the process that records the suite's log, metric, trace and event streams into one session.
_Avoid_: logger, collector

**Session tail** (`SessionTail`):
The bounded live read-only `.nxrec` reader/incremental poller with `SessionTailConfig` limits, partial-tail buffering, rotation discovery, CRC-32C validation, explicit `TailGap` reporting and embedded-schema decoding; separate from offline `SessionReader` and `nexigen-export`.
_Avoid_: live converter, follow export

**Accounting cgroup**:
The run-scoped cgroup v2 leaf `<cgroup_root>/nexigen/<run_id>/<suite_id>/groups/<group>/apps/<app>/<instance>` (or `.../apps/<app>/<instance>`) created for every suite application for CPU/memory/I/O/PSI accounting; declared resource-group limits remain fatal on failure, accounting-only failure degrades observably, and cleanup removes only the suite tree deepest-first.
_Avoid_: resource limit cgroup, global cgroup

**Recorder session**:
One recording artifact: a set of segments, a manifest and embedded channel/schema declarations, closable cleanly or not.
_Avoid_: file, capture

**Record shard**:
The per-producer ring of framed records that a producer hands to the session writer.
_Avoid_: buffer

**Channel declaration / schema declaration**:
The session metadata that names a recorded stream and describes its payload schema, so a reader can decode the session without the producer's SDK.
_Avoid_: stream, schema
_Contested_: transport services and events are also called channels; a recorder channel is a stored stream, not a live endpoint.

**Time-base resolver**:
The export-side lookup that turns a stored hub instant into UTC from the recorded time-base history.
_Avoid_: converter

**Export**:
`nexigen-export`, the on-demand conversion of a recorded session into requested outputs; it has no daemon and no follow mode.
_Avoid_: dump, replay

**Telemetry spool**:
The bounded file-backed raw-frame ring in `com` that buffers `LogFrame`/`MetricFrame` records with their original `TransportHeader` while the recorder is unavailable and replays them in `spool_seq` order once a fresh `Recording` heartbeat appears.
_Avoid_: recorder session, buffer file
_Contested_: not the recorder's `.nxrec` session; the spool is an emitter-side fail-open queue that is drained and overwritten in a ring.

**Recorder status**:
The fixed POD `RecorderStatus` heartbeat published by `nexigen-recd` on run-scoped `RecorderStatus`/`RecorderStatusEvent` services every 500 ms (2 s TTL) with `RecorderState`, session id, stream mask and counters.
_Avoid_: readiness, health event
_Contested_: EM application readiness remains on `ApplicationStateReporter`; recorder status is telemetry availability, not process readiness.

**SecurityEvent schema**:
The `nexigen.pod.v1` layout descriptor (`nexigen.phm.SecurityEvent`) announced on the run-scoped `Schema` channel before `phmd` publishes typed `SecurityEvent` payloads on the run-scoped `Events` channel.
_Avoid_: legacy security service, PHM security channel

### Observability embedding

**Observability embedding**:
The pattern by which a runtime/service layer owns the logger and meter while data-plane modules stay telemetry-free and return structured results.
_Avoid_: instrumentation, telemetry layer

**Observability scenario (`OBS-*`)**:
A named, reusable telemetry embedding pattern defined in `docs/observability-embedding.md`; reviews cite the name instead of restating the pattern.
_Avoid_: recipe, profile

**Error episode**:
The open interval for one `(domain, node, code)` error key: from the first occurrence until `recovery_hold_ms` of quiet, with one first-error record, bounded repeats, and one recovery record reporting the suppressed count.
_Avoid_: error storm, error window

**Windowed summary**:
The periodic per-domain cold-path record that aggregates errors, suppressed occurrences, and recoveries since the previous summary; it is emitted only after activity and then resets the window.
_Avoid_: error rollup, periodic log

**`OBS-BOOT`**:
Pre-logger bootstrap diagnostics: bounded `stderr` lines plus a structured error before a logger exists.
_Avoid_: early logging

**`OBS-COLD`**:
Detailed lifecycle, configuration, and EDS/DCF loading journal, with parser diagnostics capped by `max_cold_diagnostics` and an omitted-count trailer.
_Avoid_: verbose logging

**`OBS-EDGE`**:
One record per meaningful edge: a state transition, the first error of an episode, an error-code change, or a recovery. Never one record per observation.
_Avoid_: event logging

**`OBS-HOT-ERR`**:
Bounded hot-path error event: the metric is recorded first, then the logger threshold and the fixed-size error gate decide whether a record is emitted.
_Avoid_: error log, hot logging

**`OBS-HOT-MET`**:
Metrics-first hot path: cached `MultiThreaded` instrument pointers updated per frame with no name lookup, allocation, formatting, or locking.
_Avoid_: counters, stats

**`OBS-SUM`**:
Windowed cold-path summary: one periodic record per active domain/scope that aggregates what the hot path suppressed.
_Avoid_: rollup, report

**`OBS-SNAP`**:
Pull-based diagnostic snapshot: an on-demand cold-path value or harvest call that captures current state for a diagnostic endpoint or test.
_Avoid_: dump, probe

**`OBS-SPAN`**:
Low-frequency transaction span: one `ScopedSpan` around a transaction (EDS load, SDO transaction, sampled PDO cycle), never one per frame.
_Avoid_: per-frame trace

### Diagnostics

**Stopwatch**:
A cold-path measurement handle that records named laps and derives count, min/max/mean and the current run state.
_Avoid_: timer, profiler

**Lap**:
One named interval recorded by a stopwatch, with its start, duration and description.
_Avoid_: split, mark

**Scoped stopwatch**:
The RAII form of a stopwatch that measures exactly one scope.
_Avoid_: timer guard

**Diagnostic event**:
A structured, pointer-free report from a telemetry subsystem about its own lifecycle or runtime state (initialized, degraded, conflict), delivered through a diagnostic binding.
_Avoid_: log record, telemetry event

**Diagnostic binding**:
The type-erased logger reference a provider binds once in configuration mode to receive diagnostic events.
_Avoid_: callback, hook

**Diagnostic source / kind**:
Which subsystem produced a diagnostic event and which class of event it is.
_Avoid_: origin, category

### Synchronization (synchro)

**Sync generator / consumer**:
The two endpoints of phase-aligned periodic activation: the generator publishes one event per grid cycle without cumulative drift, the consumer validates and dispatches it.
_Avoid_: publisher, subscriber
_Contested_: "sync" here means schedule synchronization, not a mutex or an atomic.

**Schedule (grid)**:
The deterministic cycle layout — period, phase and alignment — that defines when each activation is due.
_Avoid_: timer, clock

**Start mode**:
How the first cycle is chosen: `NextCycle` waits for the next grid boundary, `AtTarget` honours an explicit target subject to the past-target policy.
_Avoid_: start policy

**Past-target policy**:
What to do when an explicit start target lies in the past: reject the start or silently realign to the next cycle.
_Avoid_: catch-up

**Late-event policy**:
What a consumer does with an event that arrived after its deadline: drop and count it, or deliver it flagged as late.
_Avoid_: drop policy

**`SyncState`**:
The endpoint lifecycle: `Stopped`, `WaitingForStart`, `Running`, `Faulted`.
_Avoid_: status

### Module layering

**Contracts module**:
The header-only rank-3 module `nexigen::contracts` (`include/nexigen/contracts/`) that owns the plain state, recovery, group and trigger payloads exchanged by more than one of `exec`, `sm`, `phm`, `app` and `tracing`.
_Avoid_: shared types, common module

**Runtime module**:
The rank-1 STATIC module `nexigen::runtime` (`include/nexigen/runtime/`, `src/runtime/`) that owns the thread, worker, shard-pool, SPSC-ring and affinity primitives. Every type is declared in `nexigen::runtime` (sub-namespaces `affinity`, `thread_management_detail`, `settings_io`); only the `EnumTraits` tables stay in `nexigen::core`. It depends only on `core`; a runtime header is JSON-free, so its JSON and `std::formatter` surfaces live in `_json`/`_format` companion headers, and its non-template definitions are compiled (ADR 0024, ADR 0026).
_Avoid_: core primitives, threading module

**JSON-free runtime header**:
A header of `runtime` that a consumer can include without parsing `nlohmann/json` (`runtime/worker_thread.hpp`, `runtime/thread_management.hpp`, `runtime/spsc_ring_buffer.hpp`, `runtime/shard_pool.hpp`, `runtime/worker_tuning.hpp`). The JSON form of a runtime type is in the matching `_json` header.
_Avoid_: runtime JSON header, plain header

**Rank**:
The integer module position declared in `cmake/layering.tsv`. A source file under `include/` or `src/` may include only its own module and strictly lower ranks; a same-rank include is a violation.
_Avoid_: layer level, tier

**Shim header**:
A header left at a pre-move path whose whole content is the marker `// nexigen-shim: forwards to <header>`, the forwarding include, and `using` aliases. A shim is a recorded, dated compatibility measure: it exists only for a path a tagged release exposed, needs a row in `quality/shim-budget.tsv`, and is removed after the next release. The repository currently has none; repository code uses the new paths.
_Avoid_: forwarding header, alias header

**Shim budget**:
`quality/shim-budget.tsv`, the per-module count of marked shim headers with a deadline and a reason. The count only shrinks: a module above its row, an unlowered row after a removal, or a non-zero row past its deadline fails the layering gate.
_Avoid_: shim allowlist, compatibility quota

**Tidy baseline**:
`cmake/tidy-baseline.tsv`, the dated, shrink-only record of accepted clang-tidy findings, one counted `(path, check)` row each. `count` is the number of distinct `(path, line, check)` sites in that file; a header finding reported by many translation units counts once. More findings than accepted, fewer findings than accepted, a row with no finding, and a row past its deadline all fail the tidy gate. The analyzer version is pinned in `cmake/tidy-toolchain.txt`.
_Avoid_: tidy ignore list, warning suppression

**Tidy pin**:
The single `clang-tidy` package and `--version` string recorded in `cmake/tidy-toolchain.txt` (`clang-tidy 19.1.0.1`, `LLVM version 19.1.0`). `cmake/check_tidy.py` fails before analyzing when the running binary differs, and prints the install command. A precompiled header built by a distro compiler is unreadable by the pinned vanilla build, so the gate analyzes CMake's PCH source instead of its binary.
_Avoid_: analyzer version hint, toolchain suggestion

**Layering baseline**:
`cmake/layering-baseline.tsv`, the dated, shrink-only record of pre-existing rank and foreign-`detail` violations plus per-module `core/detail` ceilings. A new violation, a stale row, or a row past its deadline fails the layering gate.
_Avoid_: ignore list, exceptions file

**Link graph**:
The declared CMake edges between module targets, mapped by `cmake/link-targets.tsv` and checked against the include graph by `cmake/check_link_graph.py`. A cross-module include must be reachable through a declared link of the right visibility, and no link may point up or sideways in rank.
_Avoid_: dependency list, import graph

**Header ownership**:
The single target and file set that own a header under `include/nexigen/`: a public header is in one target's `FILE_SET HEADERS`, a `detail/` header is a private file set or an internal source of the same target. `cmake/check_link_graph.py` rejects an unowned, doubly-owned or wrong-module header, and resolves an include against the owning target.
_Avoid_: header table, header map

**Viewer layer**:
`tools/viewer-common/`, the shared code of the desktop viewers: `nexigen_viewer_common` (GUI-free: ECO trigger, resource guard, resource mode, the `PaneSpec` pane descriptor and `process_cpu_ns()`), and `nexigen_viewer_common_ui` (theme, splash image and `draw_splash`, built only under a viewer GUI gate). A viewer links the layer instead of carrying a copy; `cmake/check_viewer_duplication.py` fails a re-fork (ADR 0027, ADR 0056).
_Avoid_: viewer framework, common viewer

**Pane table**:
A viewer-local private `ui/pane_table.{hpp,cpp}` that lists the viewer's fixed workspace panes in draw order over the shared GUI-free `nexigen::viewer::PaneSpec` and exposes `pane_specs()`/`pane_label()` for fixed window titles and default dock names. Dynamic per-view windows, modal/popup windows and conditional auxiliary panels stay outside the table.
_Avoid_: shared pane list, global pane registry

**Golden pane list**:
A headless viewer test that pins the exact labels, ids and draw order of the viewer's `pane_specs()` and checks `pane_label()` round-trip for every id plus an empty result for an unknown id.
_Avoid_: UI snapshot test, pane screenshot

**Module build file**:
`src/<module>/CMakeLists.txt`, which defines that module's targets, sources, header file sets, include directories, definitions, links and PCH. The root `CMakeLists.txt` only configures options, the shared options target, dependency discovery, the package export and `add_subdirectory` calls.
_Avoid_: root build, monolithic CMake

**Primary target**:
The target of a module that carries its main library and through which other modules' reachability continues (`nexigen_recorder`, `nexigen_logging`). **Secondary target**:
another target of the same module — a COM adapter, `state_client` or `exec_control` — whose links count for the module but which other modules cannot traverse.
_Avoid_: main target, extra target

**Adapter target**:
A secondary target that adds an optional dependency for a subset of a module's headers, such as `nexigen_recorder_com` (recorder + com) or `nexigen_logging_com` (logging + com). It keeps the primary target free of the optional dependency.
_Avoid_: wrapper target, bridge target

**Public header**:
A header under `include/nexigen/<module>/` that is not under a `detail/` directory. It lives in one target's public `FILE_SET HEADERS`, is installed with the package, and may not include its own module's `detail/` headers (`cmake/check_detail_privacy.py`). A COM-facing header of `app`, `contracts` or `exec` is public only in a COM build.
_Avoid_: exposed header, API file

**Detail header**:
A header under a `detail/` directory of a module. It is private to the module and to the package: it belongs to a private file set (or an internal source) and only its own module's code and the module's tests include it. It is not installed; the only exception is the six documented `app/detail/` definitions-support headers (see **Definitions support**).
_Avoid_: internal header, private include

**Definitions support**:
The six installed-but-not-public `app/detail/` headers: `application_impl_definitions.hpp`, `application_impl_state.hpp`, `application_instruments_definitions.hpp`, `telemetry_core_impl.hpp`, `policies_impl.hpp` and `com_policy_impl.hpp`. `application_impl_state.hpp` carries `ApplicationImpl<Policy>`, `ApplicationImplState<Policy>` and `ApplicationSupervision`. A custom-policy translation unit includes `application_impl_definitions.hpp` (plus `application_instruments_definitions.hpp`/`application_events.hpp` only for the optional features it uses), and policy consumers calling hooks or serializing include `policies_impl.hpp`/`com_policy_impl.hpp`; all six are excluded from the public header set and its budget.
_Avoid_: definitions unit, definitions library

**Package surface**:
The header tree a release installs under `<prefix>/include/nexigen/` — exactly the public headers of the modules the configuration builds, plus the ten documented definitions-support headers (three `both` in both COM modes, seven `com_only` only with COM; six of them are the `app/detail/` headers above). Every installed public header compiles on its own; `tests/packaging/public_headers` and `tests/packaging/smoke_test.sh` check it per header and per build configuration.
_Avoid_: installed tree, exported headers

**Demotion**:
Moving a public-path helper back to `include/nexigen/<module>/detail/` (or merging it into its owner) because its type is not needed by a public signature. The installed header count falls; a hot-path or template header that cannot move out of line is listed in `cmake/public-surface.tsv` instead.
_Avoid_: hiding a header, unexporting

**Public surface budget**:
The shrink-only ceilings in `quality/build-budget.tsv` for installed public headers (`public_headers`), the header-to-`.cpp` ratio (`header_ratio`, a reference with no dated target), the share of public headers reaching `nlohmann/json.hpp` (`json_reach_share`), the count of public headers that include the parser directly (`json_direct_carriers`) and the count of public headers whose project-include closure exceeds 50 (`header_closure_over_50`), enforced by `cmake/check_build_budget.py`. `cmake/measure_header_cost.py` records the sampled include cost in `quality/header-cost.tsv` for the release bar. `cmake/public-surface.tsv` records the dated accepted exceptions. Current ceilings are 480 public headers (ADR 0133), 0 `header_closure_over_50` (ADR 0132) and 42 rows in `cmake/header-closure-budget.tsv`.
_Avoid_: header cap, API budget

### JSON-free vocabulary

**JSON-free vocabulary**:
The headers a hot-path or JSON-agnostic translation unit can include without parsing `nlohmann/json`: `core/error_code.hpp` (`ErrorCode`, `Result`, `Status`, name parsing) and `core/enum_engine.hpp` (`EnumTraits`, `enum_name`, `enum_value`).
_Avoid_: JSON-less API, plain vocabulary

**Umbrella header**:
`core/result.hpp`, which includes the JSON-free vocabulary, declares the `ErrorCode` JSON pair and includes the serialization-mandate machinery. The pair's definition is compiled in `nexigen_core`; a unit that formats or serialises `ErrorCode` includes the umbrella and links the module.
_Avoid_: main header, aggregate header

**Out-of-line JSON pair**:
A `to_json`/`from_json` pair for a non-template type declared in its public header with `<nlohmann/json_fwd.hpp>` and defined in a compiled unit of the module — beside the header (`src/<module>/<type>_json.cpp`) or in a grouping unit (`src/<module>/vocabulary_json.cpp`). The pattern was introduced for `core` by ADR 0031 and generalised to every module by ADR 0032. The definition is **never** moved into a companion `*_json.hpp` header a consumer must include. A consumer that serialises includes the header and links the module; including the header never pulls the parser. A template pair stays inline and includes the parser explicitly.
_Avoid_: companion header, split JSON header

**JSON direct carrier**:
A public header that includes `nlohmann/json.hpp` directly. `json_direct_carriers` counts them; a conversion drops the count by one, while `json_reach_share` (closure) steps per wave. A header that must keep the parser — a parser helper, a settings loader, `Result<json>` or a template pair — is part of the non-convertible floor (ADR 0032).
_Avoid_: json header, parser user

**Out-of-line JSON wave**:
A group of modules converted together under ADR 0032, ordered by convertible pair count and measured carrier delta: wave 1 `exec`, `chrono`, `canopen`; wave 2 `tracing`, `metrics`, `synchro`, `app`; wave 3 `hw`, `recorder`, `logging`, `phm`, `contracts`; wave 4 `core`, `sm`, `runtime`, `diagnostics`. Each wave lowers both JSON ceilings in the same change; `cmake/audit_json_carriers.py` reproduces its numbers.
_Avoid_: batch, sweep

**Light header**:
A header on `cmake/json-free-headers.txt` whose transitive project-include closure never reaches the `nlohmann/json.hpp` parser (a `json_fwd` forward declaration is allowed). A hot-path header includes `error_code.hpp` / `enum_engine.hpp`, not the umbrella.
_Avoid_: thin header, minimal header

**Header closure budget**:
The reviewed ceiling on the transitive project-include closure of a public facade, listed in `cmake/header-closure-budget.tsv` and enforced by `cmake/check_header_closure.py`. The header itself is not counted.
_Avoid_: include limit, fan-in budget

**Vocabulary group**:
The `com` headers that carry value vocabulary (identifiers, outcomes, errors, timestamps, headers) and may not reach `iox2/iceoryx2.hpp` or `nlohmann/json.hpp`. Their JSON pair is declared with `<nlohmann/json_fwd.hpp>` and defined in a compiled unit under `src/com/`; `to_string` and the `std::formatter` stay inline. The group is listed in `cmake/com-groups.tsv` and enforced by `cmake/check_com_dependencies.py`.
_Avoid_: plain-header set, DTO layer

**Transport group**:
The `com` headers that name the transport (publisher, subscriber, event, field, client, server, node, waitset, e2e, video transport), may include it, keep their template bodies inline, and have a recorded closure ceiling in `cmake/header-closure-budget.tsv`. Their cost is the transport itself.
_Avoid_: heavy-header set, IO layer

**Compiled unit**:
A definition under `src/<module>/` for a non-template body declared in a header; for `com` vocabulary it holds the JSON pair, diagnostics and free helpers, so consumer translation units no longer parse them.
_Avoid_: source blob, implementation file

**Declaration surface**:
A public facade header that declares the type and its members and does not define the runtime body or state; the definitions live in `detail/` and compiled units under `src/<module>/`.
_Avoid_: interface header, pimpl header

### Error and status vocabulary

**Result**:
The platform's fallible return value: either a value or an `ErrorCode`, always checked by branching, never by calling `value()`.
_Avoid_: exception, error

**Status**:
A `Result` that carries no value — success or an `ErrorCode`.
_Avoid_: state
_Contested_: "status" is also a reported state (`TimeBaseStatus`, `SupervisionStatus`, suite status, application status); the unqualified `core::Status` is always an error result.

**Error code**:
The fixed vocabulary of failure reasons shared by every module; values are append-only for ABI compatibility.
_Avoid_: error kind, error type

### Host L2 probe and protocol

**L2 probe**:
The optional privileged read-only host tool `nexigen-probe` collecting L2 hardware/OS signals (PMU, resctrl, bounded eBPF accounting, NVMe SMART/admin, supported GPU attributes) and streaming bounded series/gaps to unprivileged clients over a local Unix socket.
_Avoid_: hardware daemon, privileged collector

**Probe protocol**:
The versioned, authenticated, query-only binary local IPC contract (`tools/probe-protocol`) between `nexigen-probe` and unprivileged clients: fixed little-endian framing, bounded payloads/batches, gap/resync/health messages, and read-only introspection queries.
_Avoid_: probe API, sensor RPC

**PMU/resctrl/eBPF accounting**:
The bounded L2 collection paths of `nexigen-probe`: `perf_event_open` counter groups scaled by enabled/running time, read-only resctrl occupancy/MBM reads, and opt-in preallocated per-cgroup eBPF network/block/off-CPU counters.
_Avoid_: hardware metrics, OS counters

**Offline probe snapshot**:
The bounded versioned file format written atomically by `nexigen-probe --offline-capture` and validated by `--offline-inspect`, reusing the exact protocol series/gap/health payload codecs with CRC-protected 64-byte header and 16-byte record headers.
_Avoid_: probe dump file, offline scrape

**Probe introspection / latest-values cache**:
The read-only terminal query surface (`--status`, `--clients`, `--metrics`, `--values`, `--watch`) backed by the dispatcher-owned bounded latest-values table and query-only protocol requests, with cursor pagination, validity/gap flags, and `self_query` session marking.
_Avoid_: control console, live editor

### Metrics bridge

**Metrics bridge**:
The suite-managed, unprivileged `nexigen-metrics-bridge` process that reads bounded `/proc`/`/sys` L1 facts and optional probe L2 batches, converts them into typed `MetricFrame`s (with window statistics, explicit gaps and fixed `bridge.*` self-metrics) and publishes them on the run-scoped `Metrics` service without spawning or elevating `nexigen-probe`.
_Avoid_: metrics sidecar, prometheus exporter

**Metrics bridge manifest section**:
The optional `metrics_bridge` object in `SuiteManifest` (`MetricsBridgeConfig`) naming the RootFG bridge application, probe endpoint/token path, `max_series`/cadence bounds, detail/lifetime flags and per-role `runtime::ThreadSpec` placement; absence disables the bridge.
_Avoid_: bridge config file, probes section

**Bridge fixed inventory (`F_kind`)**:
The single constexpr table of always-admitted bridge/logger instruments (`meters=2`, `counters=6`, `gauges=0`, `statistics=0`, `observable_counters=19`, `states=1`) that drives `ValidatedMetricProviderConfig` capacities together with a shared `max_series` headroom.
_Avoid_: static metrics list, fixed capacity

**Bridge lifecycle phases**:
The explicit `ApplicationLifecycleEvent` sequence published by the bridge's `ApplicationLifecycleReporter` on `Nexigen/<run_id>/EM/State/<app>` (`Created`, `Initializing`, `Initialized`, `Running`, `Terminating`, best-effort `Terminated`, `Failed`); drained by EM into the suite status snapshot without gating RootFG and without periodic heartbeats.
_Avoid_: bridge heartbeat, app phase polling

**Bridge PHM health and checkpoint**:
The bridge's `phm::SupervisedEntity` channels (`Nexigen/<run_id>/PHM/<app_id>` for checkpoint id `1` at a fixed 1 Hz timer and `<checkpoint>/health` for `Ok`/`Warning`/`Error` transitions and publish-tick refreshes), informational only with no default identity claim and no `Critical` state in v1.
_Avoid_: PHM safety loop, health heartbeat

**Bridge recorder gating**:
The EM rule that an optional, non-gating RootFG metrics bridge starts only after a fresh `RecorderStatus::Recording` heartbeat (2 s TTL), stays visibly awaiting otherwise and never fails RootFG after bridge failure or restart.
_Avoid_: bridge readiness, mandatory recorder gate

### Observe

**Host facts**:
The bounded read-only host/hardware values (CPU, memory, disk, network, interrupts,
thermal/hwmon/power, EDAC/PCIe AER and inventory) collected from `/proc` and `/sys`
by the shared build-tree-only `tools/host-facts/` layer (`nexigen_host_facts`) and
mapped to bridge metrics and observe snapshot paths.
_Avoid_: hardware collector, second host collector

**Host-fact registry**:
The versioned canonical TSV `quality/host-facts.tsv` registering every host fact's
kind, unit, source, bridge-metric mapping, observe-path mapping, status and owner;
registered as the `host-facts` platform contract and enforced by
`cmake/check_host_facts.py` (ADR 0106).
_Avoid_: host metric catalog, host-fact list

**nexigen-observe**:
The read-only Linux/COM-only observability application under `tools/nexigen-observe/` that serves host L1 facts, platform/suite status, scheduling, logs, bounded live series, own-log console records, and offline snapshots through HTTP/JSON/SSE and an embedded Web UI without control handles or writes outside its configured log directory.
_Avoid_: web console, second TSDB, Prometheus exporter

**Liveness source**:
One of the independent inputs to derived liveness: EM lifecycle/state with snapshot freshness, OS `/proc` identity `(pid, start_ticks)`, and PHM supervision/health with checkpoint freshness; sources are always displayed separately.
_Avoid_: application heartbeat, stalled flag

**Derived liveness**:
The precedence result (`alive`, `stale`, `absent`, `unknown`, `conflict`) over the separate EM, `/proc`, and PHM liveness sources, with terminal EM states not running and source contradictions reported as `conflict`.
_Avoid_: healthy status, connected state

**Live ring**:
The bounded, preallocated single-writer in-memory sample/gap/event ring (default 128 series × 3600 samples, 60 min window) that restarts empty and records explicit `LiveRingOverflow` gaps instead of persisting a time-series database.
_Avoid_: time-series database, persistent metrics store

**Snapshot JSON**:
The single versioned `observe.v1` document emitted by `--snapshot-json` to stdout or an explicit `--snapshot-out` path outside monitored run/session directories, containing time base, overview, host, suites, apps, and sessions with no listener.
_Avoid_: dump file, export archive

**UTC unresolved**:
The time-display policy used when the server time base is lost, degraded, stale, or unavailable: UI labels time as `UTC unresolved` and shows monotonic `mono_ns`/ages without using the browser wall clock.
_Avoid_: local time fallback, fabricated UTC

**Observe console ring**:
The fixed 2 MiB `ObserveConsoleRing` of 8 shards × 256 slots × 1024 bytes with wait-free per-role publication and seqlock reads that backs `/api/v1/observe/logs` and `observe_log` SSE events with bounded UTF-8 truncation and explicit gaps.
_Avoid_: log file tailer, clearable log buffer

## JSON schema catalog

The versioned external JSON contract registry `quality/json-schemas.tsv`
(`# schemas_version 1`, 15 schemas after ADR 0109) with draft 2020-12 schema
files under `schemas/observe/` and `schemas/config/`, golden valid/invalid
examples under `schemas/examples/`, and the compiler-free compatibility gate
`cmake/check_json_schema_compatibility.py`. Breaking schema changes require a
higher schema version and a new accepted ADR naming the schema and
`json-schema-contracts`; the catalog is synchronized with the
`json-schema-catalog` platform contract (ADR 0107, rule 8.7).

**JSON schema conformance**:
The executable schema contract workflow of ADR 0109: deterministic
build-tree-only C++ descriptors and an inventory manifest generated from the
catalog under `tools/json-contracts/`, one shared stdlib-only Python validation
engine (`cmake/json_schema_engine.py`), shared Python/C++ parity fixtures and
test-only conformance probes that call real production emitters and parsers.
The drift gate is `cmake/check_json_contract_generated.py`; production code has
no runtime schema dependency. The `metrics-bridge-config` platform contract is
migrated to schema source at version 2 (`"x-nexigen-schema":
"metrics-bridge-config@2"`).
_Avoid_: runtime schema library, hand-written per-schema validator

**Production JSON schema validator**:
A private, owner-local, generated pair under
`src/<module>/generated/json_schema_validation.{hpp,cpp}` or
`tools/<tool>/src/generated/json_schema_validation.{hpp,cpp}` that validates
raw inbound JSON against its registered `config` schema with a bounded
non-throwing `validate_<schema>` function before the owner parser projects
fields; the declaration-only header and compiled unit are never public,
installed or included across modules (ADR 0110, ADR 0126).
_Avoid_: runtime schema loader, public schema header

**Declaration-only generated header**:
The private `src/<owner>/generated/json_schema_validation.hpp` owner output carrying only
the shared-runtime include/alias, per-schema markers and `validate_*`/
`normalize_*` declarations (no descriptor tables, `constexpr`, function bodies
or engine tokens), paired with its compiled unit and bounded at 800 lines
(ADR 0126).
_Avoid_: table header, inline wrapper header

**Compiled generated schema unit**:
The private owner-local `src/<owner>/generated/json_schema_validation.cpp` carrying the
`constexpr` descriptor tables and out-of-line validator/normalizer definitions
delegating to `nexigen::core::json_schema`; it compiles into the
existing owner target and manifest `# production_descriptors 3` records its
`source` path, bounded at 8 000 total lines (ADR 0126).
_Avoid_: per-schema executable, runtime schema object

**Field-coverage manifest**:
`quality/json-schema-field-coverage.tsv` (`# field_coverage 1`) mapping every
property path of every registered schema to `emitter`, `parser` and/or
`parser-partial` probe ids registered in
`tests/contracts/fixtures/field-coverage-probes.tsv`; config schemas require
all three directions and outbound schemas require emitter coverage, enforced
by `cmake/check_json_schema_field_coverage.py` (ADR 0110, ADR 0111).
_Avoid_: handwritten probe list, schema coverage spreadsheet

**Validation profile**:
A named entry in `quality/json-schema-profiles.tsv`
(`# schema_profiles 1`) declaring whether a config schema's `required` checks
are `enforced` or `relaxed`, which paths allow empty strings and which paths
are lowercased by a generated normalizer; profiles generate
`validate_<schema>_<profile>`/`normalize_<schema>_<profile>` helpers and are
enforced by `cmake/check_json_schema_enforcement.py`
(`json-schema-enforcement`, ADR 0111).
_Avoid_: parser special-case allow-list, hand-written partial validator

**Structured validation diagnostic**:
A bounded `SettingsDiagnostic` recorded by a best-effort settings loader when
its generated profile validator rejects a document, carrying source,
`failure.path` and a `"schema: " + failure.keyword` message without
duplicating a same-path legacy diagnostic (ADR 0111).
_Avoid_: discarded validation result, duplicate per-field diagnostic

**Shared JSON-schema runtime**:
The single hand-written private C++ validation engine declared as
`nexigen::core::json_schema` in existing
`include/nexigen/core/json_field.hpp` and compiled once in
`src/core/json_field.cpp`; generated owner declaration headers and their paired
compiled `json_schema_validation.cpp` units delegate all checks and
`validate_*`/`normalize_*` definitions to it (ADR 0123, ADR 0126).
_Avoid_: inline engine copy in generated outputs, per-module schema runtime

**JSON schema profile contract**:
The versioned `json-schema-profiles` platform-contract row for
`quality/json-schema-profiles.tsv` (`# schema_profiles N`, marker
`schema_profiles N`, accepted ADR); semantic profile changes require a higher
version plus a new ADR-backed row and pass the baseline-aware enforcement
ratchet, while version decreases, removals, marker drift and malformed headers
fail closed (ADR 0123).
_Avoid_: unversioned profile registry, silent profile semantics change

**Public-surface compression.** Reducing the installed public header count without adding a new public header (ADR 0122: 577 -> 500 headers, 77 removals) by consolidating helpers/umbrellas/frozen value records/concepts into existing owning headers and lowering the shrink-only budget in the same change.

**Test-source size retirement**:
The terminal shrink-only test-budget wave (ADR 0124): the final nine
over-threshold C++ test sources are split along existing suite seams into files
at or below 1 500 lines, preserving CTest names, assertions and `@scenario`
bindings, and `cmake/test-size-budget.tsv` is retired to `# ceiling 0` with no
rows while `cmake/check_test_size.py` remains fail-closed for future
over-threshold sources or budget-row drift (ADR 0095, ADR 0096, ADR 0124).
_Avoid_: raising the 1 500-line threshold, keeping stale budget rows, deleting
or skipping tests to fit the limit

**Archive-fact corrections ledger**:
The append-only `quality/archive-fact-corrections.tsv` registry
(`# archive_fact_corrections 1`, 16 columns
`archive/date/status/successor/reason` plus the 11 canonical facts) that
qualifies archived `expected-facts.tsv` drift as an alternative to legacy
per-archive `amendment.md`; the latest row per archive wins and must match
every mismatched actual fact, malformed/stale/missing rows fail closed, every
`successor` resolves to an active change directory or archived change
name/suffix (unknown/preflight successors fail closed naming path/line/
successor), and historical archive files stay byte-identical except the
ADR 0134/0135 one-time baseline repairs (ADR 0127, ADR 0134, ADR 0135). The
ADR 0134 cleanup removed 92 superseded `retire-nexigen-hub-preflight` rows
(894 → 802 rows) and restored the archived `retire-nexigen-hub`
`expected-facts.tsv` `before` column to its creation-commit baseline; ADR
0135 restored the archived `docs-record-integrity` `before` column and left
989 data rows (`895 + 94`, zero preflight); ADR 0136 added 95
`com-transport-backend-seam` snapshots, ADR 0137 added 96
`refresh-release-bar-evidence` snapshots and ADR 0138 added 97
`test-cycle-budget-triage` snapshots plus 196 `com-telemetry-neutral-names` successor snapshots for the final 1 473 data rows.
_Avoid_: editing archived `amendment.md` files during closeout, unresolved
preflight successors, JSON ledger

**Closeout correction row**:
One full current-fact snapshot row appended by
`cmake/record_archive_fact_corrections.py --write --successor SLUG --date
YYYY-MM-DD` per unresolved archived change, sorted by archive name, with
`status=accepted`; the helper is idempotent (second run appends zero rows) and
never touches `openspec/changes/archive/` (ADR 0127).
_Avoid_: partial fact rows, per-archive edits, non-deterministic closeout

**JSON-contract tooling modules**:
The bounded private `cmake/json_contract_model.py`, `json_contract_compiler.py`,
`json_contract_render.py` and `json_contract_guard.py` modules behind the
`cmake/generate_json_schema_contracts.py` CLI facade (helper <=600, facade
<=200, acyclic DAG); compiled-data acceptance tests are split into <=500-line
support/surface/ownership modules (ADR 0127).
_Avoid_: monolithic generator, single broad compiled-data test file

**Quick architecture hygiene**:
Small cross-cutting cleanup recorded by ADR 0129: one `_ident` owner in
`cmake/json_contract_model.py`, shared `Chrono_clock_gettime` fault injection
in `Timestamp::now()` with no public test-only global, current positive-floor
risk reasons measured from the scenario map, and factual ADR/TODO corrections.
_Avoid_: duplicate generator helpers, public test-only fault flags, stale
`measured 0/` reasons on positive floors

**Low-risk public-surface retirement**:
Removal of three structural detail-namespace exceptions recorded by ADR 0130:
`com/event_time_source.hpp` declarations fold into
`com/event/event_header.hpp`, `com/event_sequence_tracker.hpp` declarations
fold into `com/event/event_consumer.hpp`, and `synchro/sync_faults.hpp` moves
to COM-only `synchro/detail/sync_faults.hpp` definitions support, lowering
`public_headers` to 497 (497 public + 54 detail = 551 total), `header_ratio`
to 497/522 = 0.9521072796934866, `public-surface.tsv` to three rows and
`com-groups.tsv` to 65 rows.
_Avoid_: keeping declaration-only helper headers public, new detail headers,
raising public-surface or closure ceilings

**Public-surface exception closure**:
Retirement of the three structural detail-namespace exceptions recorded by
ADR 0131: `com/error_mapping.hpp` declarations fold into
`com/pubsub/error.hpp`, `core/int128.hpp`/`chrono/domain_map.hpp` consolidate
into `chrono/domain_coefficient.hpp`, and `core/json_field.hpp` promotes named
`nexigen::core::json_field`/`nexigen::core::json_schema` namespaces, lowering
`public_headers` to 494 (494 public + 54 detail = 548 total), `header_ratio`
to 494/522 = 0.946360153256705, `public-surface.tsv` to zero rows and
`com-groups.tsv` to 64 rows.
_Avoid_: leaving declaration-only detail headers public, adding surface rows or
raising public/closure ceilings

**Wide header closure wave**:
The ADR 0132 decomposition that closed the last two public headers above
transitive closure 50: `app/application_events.hpp` (63 → 49) and
`logging/com_logger.hpp` (61 → 49), with `app/application.hpp` at 24, by
extending existing app forward-declaration blocks, making
`application_templates.hpp`/`core/settings_diagnostic.hpp` explicit consumer
includes, and moving the iceoryx2 validated config/builder storage and cold
helpers behind compiled `Impl`/`State` pointers in existing units. It lowers
`header_closure_over_50` to 0/0 and registers both facades at 49 in
`cmake/header-closure-budget.tsv` (42 rows) without adding a public/detail
header, source unit, target, module edge or namespace exception.
_Avoid_: raising closure budgets, adding facade support headers, keeping
transitive convenience includes

**COM transport backend seam**:
The ADR 0136 boundary that makes the installed `nexigen::com` headers a
transport-free facade over opaque handles and raw byte views while a private
compile-time-selected backend (default `iceoryx2`, explicit non-production
`stub` via `NEXIGEN_COM_BACKEND`) owns transport mechanics under
`src/com/backend/`; `variable_payload_type.hpp` retires for
`com/transport_backend.hpp`, 64 `com-groups.tsv` rows are vocabulary, 11
namespace exceptions remain and the current facts are
18/534/480/54/276/22/249/1916/5889/138/430 (1473 ledger rows).
_Avoid_: installing transport headers, public native handles, runtime backend
plugins, treating stub as production IPC
