# Graph Report - nexigen-cpp  (2026-12-21)

## Corpus Check
- 4188 files · ~2,954,778 words
- Verdict: corpus is large enough that graph structure adds value.
- Unclassified: 126 file(s) not represented in the graph (top: .tsv 51, (none) 26, .cmake 21)

## Summary
- 61685 nodes · 105832 edges · 4594 communities (2442 shown, 2152 thin omitted)
- Extraction: 88% EXTRACTED · 12% INFERRED · 0% AMBIGUOUS · INFERRED: 12443 edges (avg confidence: 0.92)
- Token cost: 0 input · 0 output

## Graph Freshness
- Built from commit: `b976b2e7`
- Run `git rev-parse HEAD` and compare to check if the graph is stale.
- Run `graphify update .` after code changes (no API cost).

## Community Hubs (Navigation)
- CoDecoded
- SdoAssembler
- string_view
- WorkerThread
- EdsDictionary
- logview_model_test.cpp
- Impact
- ResetPolicy
- Requirement: Startup and shutdown sequencing
- Decisions
- execution_manager.cpp
- UpdateRequest
- HttpServer::Impl
- CoService
- SuiteManifest
- NullTraceSink
- LoggerOptions
- SupervisionSettings
- MetricBatchSnapshot
- 4.12 `sm` — управление состояниями (gate)
- Supervisor
- Application
- LogRecord
- ExplicitBucketHistogram
- VendorCanDriver
- Tasks
- CanView
- layout_bytes
- TimeBasePayload
- FieldDescriptor
- LogLevel
- EdsLibrary
- SettingsSource
- HubSuite
- main
- SettingsSource
- Monitor
- Requirement: Virtual hardware is exposed through the driver contract
- MetricProviderImpl
- ADDED Requirements
- audit_json_carriers.py
- NullMetricSink
- LightweightStateMachineConfig
- RecoveryReason
- FilterIndex
- ProviderConfig
- ImportResult
- logview_window.cpp
- Design
- TimeBasePublisher
- TracerProvider
- instance_lifecycle.cpp
- recorder/main.cpp
- ViewerController
- Harness
- ADDED Requirements
- Session
- Settings
- Requirement: Every channel has three data-plane services
- FaultStorage
- Requirements
- ADDED Requirements
- ErrorCode
- HubSuite
- TimeBaseClient
- VideoStreamConfig
- ADDED Requirements
- Decisions
- ExecutionStateTracker
- Requirements
- Requirements
- Requirements
- execution_manager_test.cpp
- CanChannelStatus
- Requirements
- tracer_concept_test.cpp
- ADDED Requirements
- SupervisedProcess
- Requirements
- RuntimeMetrics
- Requirements
- Requirements
- FileLoggerConfig
- UiState
- SessionManifest
- canview_session.cpp
- export_cli_test.cpp
- Requirements
- TimeSnapshot
- Requirements
- StartPolicy
- ADDED Requirements
- Design
- span
- JsonFileTraceSink
- Requirements
- Requirements
- RecoveryHandler
- recorder_test.cpp
- ADDED Requirements
- ADDED Requirements
- Requirements
- Requirements
- Requirements
- Requirements
- CanReceiver
- ADDED Requirements
- ApplicationImplState
- payload_decoder.cpp
- ServiceName
- Requirement: Suite manifest is validated before launch
- SyncPayload
- ADDED Requirements
- ADDED Requirements
- HistoryWriter
- Requirements
- Proposal
- ComControlHost
- MODIFIED Requirements
- ADDED Requirements
- ADDED Requirements
- tracing/sinks_test.cpp
- Requirements
- Requirements
- execution_manager_logging.cpp
- CanOpenDecoder
- ExponentialHistogram
- metric_provider_test.cpp
- CanViewChannel
- CustomRecWriter
- CaptureThread
- ADDED Requirements
- Requirements
- AppSettingsPaths
- TelemetryCoreImpl
- LogFrame
- Requirements
- ADDED Requirements
- ADDED Requirements
- path
- Requirements
- Requirements
- VariablePublisher
- ADDED Requirements
- Tasks
- Requirement: Configurable subscriber buffer depth
- ChronoWorker
- TimeBaseBlock
- Session
- Requirements
- trace_daemon_test.cpp
- nexigen-cpp — project analysis
- CobIdRoute
- ServiceName
- ADDED Requirements
- StateClient
- Requirements
- Requirements
- TimeBaseResolver
- JsonFileMetricSinkConfig
- ConsoleMetricSink
- VideoViewConfig
- CpuSet
- ADDED Requirements
- Requirements
- Proposal
- capture_test.cpp
- 2. README.md sync
- arena_used
- Requirements
- ADDED Requirements
- Спецификация программы `nexigen-logview`
- http_router.cpp
- ReplayThread
- .initialize
- ADDED Requirements
- Requirements
- DiagnosticEvent
- ADDED Requirements
- Requirement: Infrastructure exposes logger, metric and tracer factories
- CoSignal
- PdoConfig
- ADDED Requirements
- Requirements
- Hub_options
- TimeBaseDaemonConfig
- command_line.cpp
- VariableSubscriber
- TraceDaemonSession
- AnchorEstimator
- metrics/latency_test.cpp
- .start_span
- ADDED Requirements
- ADDED Requirements
- Requirement: Endpoint counters from the meter
- VideoViewWindow
- int128.hpp
- Requirement: Time-base serialization
- RecordingSink
- ErrorGate
- from_json
- ADDED Requirements
- Requirements
- bench_types.cpp
- CanErrorFlags
- canview_views_ui.cpp
- ADDED Requirements
- MODIFIED Requirements
- ADDED Requirements
- FrameHandoff
- StatusSnapshot
- Requirement: Affinity failures are non-fatal warnings
- Requirements
- Requirements
- VisibleIndex
- test_scoped_span
- EdsObject
- VirtualChannel
- ADDED Requirements
- PaneSpec
- VariableSampleMut
- nexigen-export/main.cpp
- CanDriverCapabilities
- Requirements
- check_docs_links.py
- measure_header_cost.py
- CanRecordView
- BestMedians
- RecoveryOutcome
- Requirements
- Requirements
- StateManager
- ShardPool
- Measurement
- ServiceFlags
- CanViewConfig
- EmLifecycleState
- ProcessLifecycleEvent
- ADDED Requirements
- ADDED Requirements
- ADDED Requirements
- FixedWriter
- draw_splash
- metrics.cpp
- LogViewConfig
- Requirements
- Requirements
- RecoveryClient
- function_group_registry.cpp
- ex_app_cli_settings.cpp
- .ok
- GateTest
- recorder_format.cpp
- Requirement: Consumer waiting and multiplexing
- StartArgs
- Requirement: Event header and timestamp provenance
- MODIFIED Requirements
- Requirements
- Decisions
- ADDED Requirements
- ADDED Requirements
- nexigen::metrics Guide
- Requirement: Malformed requests are rejected consistently
- Requirements
- Requirements
- suite_control.cpp
- iceoryx2_logger_test.cpp
- Appender
- Requirement: Long and short option forms are supported
- com_e2e_test.cpp
- ADR 0059: Compile surface wave 3 — out-of-line inline diagnostic JSON delegation
- EmcyEvent
- Proposal
- Requirements
- Requirements
- canview_modals_ui.cpp
- CoSummaryRing
- Requirements
- main
- app_runtime_test.cpp
- ADDED Requirements
- opsx-onboard.md
- openspec-onboard/SKILL.md
- MODIFIED Requirements
- ex_suite_app.cpp
- Requirements
- ScopedSpan
- Requirements
- CanClient
- DomainCoefficient
- ex_spsc_ring_buffer.cpp
- StateManager
- Deferred: отложенные работы платформы (не забыть доделать)
- ADDED Requirements
- from_json
- hub_test_support.hpp
- DescriptiveStatistics
- MetricFrame
- Field
- ADDED Requirements
- VideoStreamConfigDescriptor
- ADDED Requirements
- string_view
- ADDED Requirements
- Requirement: Suite manifest is validated before launch
- state_client.cpp
- Requirement: Affinity failures are non-fatal warnings
- CustomRecWriter
- Provider
- NullLogger
- Техническое задание: Модуль `nexigen::canopen` (Редакция 1.1)
- ADDED Requirements
- CanOpenLogPolicy
- SmManifest
- ADDED Requirements
- ADDED Requirements
- SuiteState
- nexigen-logview/main.cpp
- Requirement: A passive monitor advances protocol state in frame order
- Decisions
- ADDED Requirements
- Requirements
- ADDED Requirements
- Requirement: EM publishes process lifecycle
- Requirements
- ADDED Requirements
- Requirements
- logview_controls.cpp
- ADDED Requirements
- MODIFIED Requirements
- ADDED Requirements
- FilterCriteria
- ADDED Requirements
- application_state_service
- Requirement: Startup splash
- nexigen-metricsd/main.cpp
- can_bridge_test.cpp
- Requirements
- TimeBaseClock
- TimeBaseHistoryEntry
- suite_supervisor_control_test.cpp
- time_base_test.cpp
- diagnostics_test.cpp
- Requirements
- Tasks
- ADDED Requirements
- .get_meter
- Requirement: Example runner and cleanup scripts
- ADDED Requirements
- Requirement: Environment overrides are documented and typed
- EmLifecycleState
- Requirement: Identity validation rejects unsafe values
- nexigen-canview/backend/capture_thread.cpp
- CommandLineOptions
- Requirements
- CanPublisher
- Requirements
- ADDED Requirements
- ThrottleConfig
- EventSequenceTracker
- canview_config_ui.cpp
- SyncGeneratorStats
- Requirement: Traceability matrix
- regenerate-rus-docs.py
- ADDED Requirements
- Tasks
- ADDED Requirements
- ADDED Requirements
- Requirement: Runnable command-line settings example
- Requirements
- ADDED Requirements
- Requirement: Metrics render structured by kind
- ThreadSpec
- Requirement: Drop summaries are synthesized by the worker
- measure_build_budget.py
- Design
- CliOptions
- Requirement: Error code catalogue
- CivilTime
- ADDED Requirements
- Iceoryx2TraceSink
- ChildProcess
- ADDED Requirements
- SyncRunner
- Requirements
- AdjtimexStatus
- Requirement: Process start and stop are delegated to the suite host
- Design
- Requirement: Asynchronous wait-free console output
- ADDED Requirements
- ADDED Requirements
- Requirement: Base clock-domain identifiers
- Requirement: Size-based file rotation
- TransitionAudit
- Design
- Requirement: Transport loss detection and callbacks
- Requirement: Child environment and CPU affinity are configurable
- Спецификация требований к дочернему процессу (Adaptive Application)
- Sink
- Requirements
- ScopedStopwatch
- Requirement: Dynamic quota updates are race-free
- Requirement: Nested and cross-thread spans example
- decode_raw_frame
- SpanKind
- Requirement: Invalid input degrades to best effort
- format_param_t
- AsyncWorker
- Requirement: SpanFrame is a fixed pointer-free wire record
- main
- ADDED Requirements
- time_base_test.cpp
- Requirement: Runnable command-line settings example
- Decisions
- Decisions
- Server
- Requirement: CPU core affinity
- MetricProviderConfig
- ADDED Requirements
- coverage_report.py
- Requirements
- OverwriteRow
- Requirement: Function Group configuration
- TimeBaseMode
- Requirements
- SecurityEvent
- ADDED Requirements
- ADDED Requirements
- VcanDriver
- ADDED Requirements
- name
- openspec-explore/SKILL.md
- ADDED Requirements
- Requirement: Conforming no-op logger
- Requirement: Fixed-width ISO-8601 nanosecond formatting
- Design
- ADDED Requirements
- Requirement: Coverage includes forked supervisors
- Requirement: Generated settings contain absolute sink paths
- ADDED Requirements
- Requirement: Suite-metadata read targets are run-root contained
- Requirement: Global logging settings supply operational fields
- check_latency.py
- Requirements
- ShardState
- Requirement: Function Group execution
- Requirements
- Requirement: Runtime level control
- Requirement: Conforming no-op logger
- RootFG
- Requirement: Coverage includes forked supervisors
- ADDED Requirements
- Iceoryx2TraceSinkConfig
- Requirement: Event header and timestamp provenance
- E2eProfile
- suite_supervisor_control_test.cpp
- BitActivity
- example_of_system_manifest.yaml
- prometheus_http
- phm_health_alerts
- scraping
- opsx-explore.md
- EdsObject
- ADDED Requirements
- Requirement: Runnable command-line settings example
- SettingsDiagnostic
- time_base_device.cpp
- Requirement: Portable Release mode
- ADDED Requirements
- Requirement: Documented example invocation
- E2eHeader
- DiagnosticBinding
- Requirement: Child environment and CPU affinity are configurable
- Requirement: Affinity failures are non-fatal warnings
- FunctionGroupRegistry
- run_test_matrix.py
- ADDED Requirements
- ADDED Requirements
- Requirements
- Requirement: Portable Release mode
- sink_pack_negative.cpp
- generator_test.cpp
- Requirements
- Requirements
- ci.yml
- Fanout
- 4. Функциональные требования
- check_link_graph.py
- SyncMode
- environment_variables
- Requirement: Error code catalogue
- Requirement: Conforming no-op logger
- Tasks
- Requirement: Sharded drop accounting without contention
- ADDED Requirements
- ADDED Requirements
- Proposal
- BatchCountingSink
- Requirement: Error code catalogue
- TransitionResult
- ADDED Requirements
- Tasks
- metric_mapping_test.cpp
- Requirement: Live updates use Server-Sent Events
- ADDED Requirements
- Requirements
- Design
- Requirement: HTTP listener is loopback by default
- UpdateCoordinator
- Requirement: Merged settings apply to provider configuration
- Counter
- ADDED Requirements
- ADDED Requirements
- ADDED Requirements
- ADDED Requirements
- LateEventPolicy
- Requirements
- Requirements
- Tasks
- Requirements
- ProbeSink
- monitor.cpp
- SyncConsumerConfig
- cstdio
- TransportHeader
- unique_service
- Snapshot
- ADDED Requirements
- EventChannel
- Requirement: Quiescable logger contract
- Requirements
- Requirement: Dependency-ordered startup
- Tasks
- provided_services
- phm_supervision
- processes
- storage
- crash_dump
- descriptive_statistics
- TraceDaemonConfig
- Высокоуровневые требования: Архитектура управления состояниями платформы Nexigen
- Requirement: Invalid input degrades to best effort
- Requirement: Runnable composite logger example
- Requirement: Runnable file logger example
- CaptureConfig
- MODIFIED Requirements
- Requirement: Suite manifest is validated before launch
- MODIFIED Requirements
- MODIFIED Requirements
- MODIFIED Requirements
- MODIFIED Requirements
- MODIFIED Requirements
- Tasks
- ADDED Requirements
- Requirement: Dynamic quota updates are race-free
- Requirement: Child environment and CPU affinity are configurable
- Requirement: Trace spans carry the application name
- Requirement: Initialization follows a fixed order
- Requirements
- WorkloadSpec
- GateTest
- CanRecordRing
- Decisions
- ADDED Requirements
- Requirement: Missing acknowledgement escalates to the watchdog
- E2eStatus
- exec/application-state Specification
- production_main.cpp
- GateTest
- Requirement: Dependency-ordered startup
- Requirements
- next_deadline
- Requirement: Daemon readiness is reported
- build-test
- ImportStats
- example_of_log_daemon_config.yaml
- network
- nexigen::phm — the Platform Health Manager
- example_of_metrics_daemon_config.yaml
- os_telemetry
- Спецификация требований к демону сбора метрик и мониторинга ресурсов (MetricsDaemon)
- Спецификация требований к демону трассировки (TraceDaemon)
- ADDED Requirements
- Requirement: Runnable console logger example
- Requirements
- Proposal
- CaptureThread
- Requirement: SpscShardRing overflow policies
- Proposal
- Proposal
- ExecutionTimeMonitor
- SyncConsumer
- Requirement: App bootstrap loads files or uses defaults
- Requirement: LogDaemon configuration
- Proposal
- Proposal
- Requirements
- Proposal
- Proposal
- Tasks
- Proposal
- Proposal
- Tasks
- Requirement: State write failures are reported
- Requirement: Documented example invocation
- CanDriver
- Proposal
- CliOptions
- Requirement: Settings sources merge per application
- Requirement: Suite manifest is validated before launch
- Proposal
- Tasks
- Proposal
- Proposal
- Requirement: Optional worker logger
- Requirement: Thread-local slot registration
- Requirement: Suite manifest has a fixed schema
- Proposal
- string
- RecordKind
- Proposal
- Tasks
- Tasks
- http_server_test.cpp
- Proposal
- ADDED Requirements
- Requirement: File writer placement comes from the application pool
- EventConsumerSet
- check_rtti_policy.py
- Proposal
- ADDED Requirements
- Proposal
- .window
- ADDED Requirements
- execution_manager_launch.cpp
- Tasks
- Proposal
- Proposal
- rules
- AppRegistry
- Requirement: Affinity failures are non-fatal warnings
- Requirements
- Requirement: HTTP listener is loopback by default
- Requirement: Malformed requests are rejected consistently
- MetricDaemonConfig
- Proposal
- SpanRing
- Requirements
- Proposal
- ADDED Requirements
- ExecutionManager
- custom_metric_rules
- disk_flight_recorder
- Event system (`com/event-system`)
- 3. Описание сущностей системы
- Tasks
- GateTest
- Requirement: Runnable simple settings example
- Tasks
- Requirement: CTest smoke coverage for every example
- Tasks
- Requirement: Manifest launch settings reach each child
- Requirement: Suite status reports aggregate and application state
- Proposal
- Requirement: Suite runner log path follows the runner layout
- Proposal
- Proposal
- Requirement: Embedded script parses and bootstraps
- .collect_now
- Requirement: Stateless infrastructure policy
- Requirement: Application name is app-level
- StateAck
- Tasks
- E2eConfig
- ADDED Requirements
- ADDED Requirements
- Requirement: Runtime level control
- ADDED Requirements
- Design
- Requirement: Background snapshot delivery and collection period
- DatasetInfo
- size_t
- start_mode.hpp
- Requirement: Feed policy
- Requirements
- Requirement: Live updates use Server-Sent Events
- Requirements
- validate.sh
- ADDED Requirements
- Requirement: Lifecycle-armed supervision
- sm_test.cpp
- Requirement: Shared sink binding
- Decisions
- resources
- resources
- ADDED Requirements
- ADDED Requirements
- Requirement: Civil time diagnostic string
- Requirement: Timestamp diagnostic string
- InitialMachineStateTransitionResultResponse
- 5. Oversized tests — split into focused sub-functions
- ADDED Requirements
- ADDED Requirements
- Decisions
- Requirements
- Tasks
- Tasks
- ADDED Requirements
- ExpositionBuffer
- Requirement: PHM fault-event interface
- state_manager.cpp
- Requirement: Effective log level applies to each application
- Requirement: Failure impact restarts the whole suite
- Requirement: Restarts follow abnormal termination only
- Requirement: Manifest configures runner thread affinity
- Requirement: Runner level follows manifest, then global settings
- Proposal
- Requirement: Meter publication is serialized with harvesting
- Design
- Proposal
- Proposal
- Proposal
- Proposal
- app
- Requirement: SafeState priority
- Requirements
- Requirements
- canopen_registry.cpp
- Requirement: ExecutionManager level follows the manifest, then the settings directory
- Requirement: Suite logging settings supply operational fields
- Requirement: Manifest configures execution_manager thread affinity
- Requirement: Read-only JSON endpoints
- Requirement: Request headers are matched case-insensitively
- McapOutput
- ExecutionManagerMetrics::Impl
- Requirement: Manifest and config deserialization uses a shared field vocabulary
- WaitOutcome
- ADDED Requirements
- ADDED Requirements
- Requirement: Function Group initial state
- Gauge
- Proposal
- security
- context_overrides
- Decisions
- Error
- FakeWatchdogDevice
- Requirements
- Requirements
- Requirement: Degrade and not-impact levels bound the damage
- Requirement: Affinity failures are non-fatal warnings
- Requirement: CLI commands record their outcome
- Requirement: Global logging settings supply operational fields
- Requirement: Log location follows the manifest and suite metadata
- Requirement: Suite supervisor records lifecycle and policy events
- Decisions
- Tasks
- Tasks
- Tasks
- `nexigen::metrics`: телеметрия, которая не заходит на горячий путь
- MODIFIED Requirements
- SupervisedEntity
- MODIFIED Requirements
- Design
- SpscRingBuffer
- PdoConfigTracker
- Requirement: CLI commands record their outcome
- Requirement: Log location follows the manifest and suite metadata
- Requirement: State write failures are reported
- Requirement: Suite supervisor records lifecycle and policy events
- Proposal
- Requirement: HTTP parsing and errors are bounded
- Requirement: Logger concept
- can_channel_status_schema
- TriggerResponse
- operator new
- operator new
- run_suite_demo.sh
- Design
- Requirement: ExecutionManager and hub coverage gates
- Requirement: Strict JSON record schema
- Producer
- Requirement: Logger concept
- lifecycle
- ipc_iceoryx2
- rotation
- StatePublication
- Design
- Design
- Design
- Requirement: Each attempt writes to a new artifact directory
- Requirement: Generated settings point at the attempt artifacts
- Requirement: Suite launch is detached
- Requirement: Suite manifest has a fixed schema
- Requirement: Suite metadata lives in a deterministic suite directory
- Requirement: Suite types follow the serialization contract
- Requirement: Logger lifecycle is fork-safe
- Requirement: Logging is best-effort
- Requirement: Runner diagnostics use the project file logger
- logging/spsc-shard-ring delta spec
- architecture.md
- Requirement: Function Group initial state
- EventConsumer
- ADDED Requirements
- LogViewModel
- Client
- Requirements
- Requirements
- Requirement: ExecutionManager diagnostics use the project file logger
- Requirement: Logger lifecycle is fork-safe
- Requirement: Logging is best-effort
- Requirement: Suite metadata preserves execution_manager affinity
- Requirement: Control-plane refresh failures are reported
- Requirement: Web assets are served by the binary
- PhcCrossTimestampClock
- Iceoryx2LoggerConfig
- Requirement: Dockable three-zone layout
- throttle_tracker.cpp
- run_ex_app_cli_settings.sh
- Watchdog
- Storage-format benchmark results
- Навык анализа C++ проектов
- ADDED Requirements
- ADDED Requirements
- ADDED Requirements
- Requirement: `HttpServer::Impl::start` is split into setup phases
- Requirement: The API is observation-only
- cli_test.sh
- hub_cli_test.sh
- smoke_test.sh
- AGENTS.md
- clean_ex_app_cli_settings.sh
- clean_suite_demo.sh
- run_suite_demo_deployed.sh
- 2026-11-08-refactor-app-file-per-entity/tasks.md
- 2026-11-08-refactor-diagnostics-file-per-entity/tasks.md
- 2026-11-08-refactor-hub-file-per-entity/tasks.md
- 2026-11-08-refactor-metrics-file-per-entity/tasks.md
- 2026-11-08-refactor-runner-file-per-entity/tasks.md
- 2026-11-08-refactor-tracing-file-per-entity/tasks.md
- ci-cyclomatic-complexity-gate/tasks.md
- negative_compile.sh
- DomainCoefficient
- exec/update-state Specification
- inject_loss
- RunResult
- Requirements
- Requirements
- Requirements
- HistogramSnapshot
- Requirement: Ring buffer diagnostic string
- MemoryPlan
- ConsoleSink
- build.sh
- Requirement: ExecutionManager level follows the manifest, then the settings directory
- FindState
- Proposal
- TimeDomainClass
- ADDED Requirements
- TimeContext
- hostile_config_test.sh
- ADDED Requirements
- Requirements
- GapMarker
- Requirements
- ADDED Requirements
- Requirements
- Status
- ADDED Requirements
- TelemetryIdentity
- Decision
- cstdint
- CallbackProgression
- log_daemon_test.cpp
- ADDED Requirements
- EventProducer
- Tasks
- Tasks
- Requirements
- Tasks
- nexigen-metricsd/smoke_test.sh
- StorageSettings
- Meter
- Requirement: Function Group execution
- ResourceGroupConfig
- StreamManager
- MODIFIED Requirements
- TimestampDomain
- E2eSubscriber
- Minimap
- Proposal
- Proposal
- Proposal
- Tasks
- Proposal
- Proposal
- Tasks
- Proposal
- Proposal
- Tasks
- ADDED Requirements
- canopen_registry.cpp
- SpanId
- nexigen-traced/smoke_test.sh
- ADDED Requirements
- SupervisionChannels
- Requirement: Initialization follows a fixed order
- ProviderKind
- Tasks
- settings_io.hpp
- TracerProviderConfig
- Requirements
- Requirement: Row text is copyable
- Requirement: Reported drop cells reset after synthesis
- Iceoryx2MetricSink
- Requirement: Startup and shutdown sequencing
- .initialize
- RecordShard
- .restart
- Requirement: Session manifest and segment triplet
- Requirements
- nexigen-logd/smoke_test.sh
- JsonFileSink
- RootLifecycleClient
- RecorderDaemonConfig
- SyncGeneratorImpl
- Design
- NullSink
- ADDED Requirements
- Requirement: Alive supervision
- ADDED Requirements
- Changelog
- PublishSubscribeOptions
- Requirement: Single-call publication of a caller-owned payload
- json_reach_share
- Proposal
- ADDED Requirements
- Residual `com` lines (70)
- GapReason
- MetricProvider
- Requirement: Shutdown is idempotent and flushes in order
- 3. Scenarios
- CaptureStats
- Requirement: Suite logging settings supply operational fields
- Requirements
- Примеры
- Requirements
- app_settings.cpp
- Requirement: Explicit provider quiescence
- ADR 0036 — Narrowing the wide header set: mechanical and structural cuts
- Requirement: Publish-subscribe service options
- DeterministicClient
- Requirement: Declarative health manifest
- Requirements
- RuntimeSuite
- SpanKind
- CanMessage
- FileSink
- query_service_shape
- WaitSetGuard
- Requirements
- nexigen-phmd/required_spec_test.sh
- nexigen-sm/required_spec_test.sh
- rotation.cpp
- identity_test.sh
- required_spec_test.sh
- StressResult
- Requirement: Time-base diagnostics binding
- Decisions
- metric_mapping.hpp
- Decisions
- ADDED Requirements
- Requirements
- crc32c
- Requirements
- ADDED Requirements
- Requirements
- Спецификация подсистемы единого времени (ChronoService)
- crc64
- telemetry_core.cpp
- Iceoryx2MetricSinkConfig
- LoggerCore
- HeatmapWindow
- LogView
- ADDED Requirements
- ADDED Requirements
- main
- Proposal
- Stopwatch
- Decisions
- ADDED Requirements
- Requirement: Child credentials are dropped before exec
- GateTest
- CaptureStats
- ADDED Requirements
- telemetry_core_test.cpp
- mcap_adapter.cpp
- Requirement: Execution cross-check
- nexigen-exec/main.cpp
- Pod
- .delivery_status
- run_suite_2_apps.sh
- EventListener
- ADDED Requirements
- Requirement: StateClient command reception
- Requirement: Provider control plane
- VectorSample
- .nanoseconds
- ADDED Requirements
- Requirement: Logger concept core surface
- ADDED Requirements
- Requirement: Pending transitions carry a request id
- ADDED Requirements
- ADDED Requirements
- Requirement: Optional machine cross-check before launch
- SuiteMetadata
- Requirement: Local process recovery
- Requirement: Dependency-ordered startup
- Requirement: LSM-bound TriggerIn execution
- clean_suite_2_apps.sh
- .emplace_logger
- ADDED Requirements
- SessionWriter::Impl
- ADDED Requirements
- ApplicationSupervision
- NmtState
- Requirement: LSM manifest validation
- Requirements
- Requirement: Child environment and CPU affinity are configurable
- CompositeTraceSink
- FakeMeter
- Полное руководство по Zero-Jitter и Real-Time программированию в Linux (Ядро, C++20/23 и Rust)
- ADDED Requirements
- mutation_score.py
- Design
- Requirement: Virtual-free fan-out composition
- ADR 0033 — Out-of-line JSON wave 2: tracing, metrics, synchro, app
- Requirements
- Decisions
- ADDED Requirements
- Requirements
- Design
- .create
- Decisions
- ADDED Requirements
- Requirement: Recovery acknowledgement timeout configuration
- SyncConsumerMetrics
- MatrixFixture
- ADDED Requirements
- Proposal
- CanOpenErrorDomain
- JsonFileSinkConfig
- Requirements
- ConsolePolicy
- Requirements
- ADDED Requirements
- registry_test.cpp
- Requirements
- to_string
- Requirement: Fault log record integrity
- ADDED Requirements
- Design
- Proposal
- Requirement: RT priority capability is opt-in
- Tasks
- Requirement: Adopted slots start from clean producer state
- Requirement: Readable metric concept
- state_client_test.cpp
- Proposal
- Requirement: Expected process identity
- SpanAttribute
- com_failures_test.cpp
- SchemaDescriptor
- Requirements
- Requirement: Invalid input degrades to best effort
- Requirements
- Requirements
- VideoDrainStats
- Requirements
- Requirements
- Requirement: Consumer waiting and multiplexing
- HealthState
- make_telemetry_core
- Requirement: Nanosecond UTC timestamps via calibrated clocks
- Requirement: Event channel capture
- Tasks
- json
- ADDED Requirements
- Requirement: Chrono sink concept
- Counter
- Requirement: Consumer sink contract
- Proposal
- Proposal
- Requirement: Settings files are digest-verified before launch
- Counter
- ADDED Requirements
- nexigen-recd/main.cpp
- ADDED Requirements
- Design
- Requirement: Restarts follow abnormal termination only
- Design
- .decode
- ADDED Requirements
- ADDED Requirements
- safety_loop_test.sh
- Requirement: A violation is reported as a metric and a log
- ADDED Requirements
- MODIFIED Requirements
- Design
- Design
- Requirement: Flush drains asynchronously-accepted records
- Realtime log viewer (`nexigen-logview`)
- validate_amendment
- viewer_mode.hpp
- Decisions
- MetricAggregator
- Requirement: Execution Manager health heartbeat
- validate_execution_against_machine
- Методическое пособие: Готовые решения и лучшие практики Zero-Jitter управления памятью и планирования в C++17 / C++20 / C++23 (Версия 4.0)
- Requirement: Flush synchronizes the file
- decode_test.cpp
- Machine
- can_transmitter.cpp
- ADDED Requirements
- Proposal
- Requirements
- Requirement: Blocking collection without polling
- ApplicationCreateError
- exponential_histogram_test.cpp
- Decisions
- ProcessSupervision
- safety_sections_test.sh
- ADDED Requirements
- ResourceGuard
- ADDED Requirements
- ServiceManifest
- Proposal
- proc_start_ticks
- LiveDiscovery
- ADR 0023 — The installed public surface is demoted by signature, with hot-path exceptions
- core/http_parse.hpp
- iceoryx2_trace_sink_test.cpp
- ADDED Requirements
- composite_logger_test.cpp
- CanMessageBatch
- Tasks
- Requirement: Worker logger binding
- can_tool_options_test.cpp
- Requirements
- Requirement: Trivially-copyable message contract
- Tasks
- Requirement: Meter and counter model the core concepts
- LogicalFork
- JsonFileMetricSink
- Domain Docs
- Issue tracker: Local Markdown
- run_simulation_suite.sh
- Decisions
- JsonFileTraceSinkConfig
- Requirements
- Requirement: Time-base manifest binding
- ADDED Requirements
- check_document
- ADDED Requirements
- Requirement: Span publication wakes waiting collectors
- Requirements
- Client
- Requirement: SpanFrame is a fixed pointer-free wire record
- RunIdentity
- Requirement: Stateless infrastructure policy
- check_architecture_docs.py
- VirtualCanDriver::Impl
- .name
- SessionCounters
- Snippets (canonical, trim on use)
- TimedFrame
- suppression_test.cpp
- app_spec
- Publisher
- string_view
- Requirements
- Requirement: Application identifier is app-level
- E2eClient
- Requirements
- check_safety_traceability.py
- Measurements
- sha256_file
- VariableSample
- chrono_test.cpp
- SequenceTracker
- machine_manifest.cpp
- Requirement: Snapshot UTC resolution requires the time base
- FakeCanHwRuntime
- Status
- ADDED Requirements
- Decisions
- Requirements
- Decisions
- clean_simulation_suite.sh
- CaptureSink
- Requirement: Perfetto gap objects
- ADDED Requirements
- CanOpenRuntimeState
- Requirement: WorkerThread accepts a configurable stack size
- ExecutionManagerMetrics
- run_matrix.sh
- EventHeader
- Requirement: Background core pool is declared per suite and per application
- nexigen-recd/main.cpp
- Iceoryx2Sink
- Decisions
- DroppedStats
- Requirement: Daemon subscribes and drains log frames
- SegmentFileHeader
- SinkBinding
- format_json_line
- ADDED Requirements
- Design
- HttpFront
- Requirements
- Requirement: CPU-pinned background consumer
- Requirement: App settings aggregate every subsystem
- Requirements
- ADDED Requirements
- GroupStatePayload
- ADDED Requirements
- read_verified
- ADDED Requirements
- jobs
- ADDED Requirements
- CanViewModel
- Examples
- .emplace_logger
- json_free_candidates.py
- ADDED Requirements
- Decisions
- explicit_histogram_test.cpp
- .emplace_logger
- Proposal
- StatisticsSnapshot
- Requirement: Daemon subscribes and drains frames without polling
- SdoCompletedWrite
- Requirements
- Tasks
- Requirements
- ADDED Requirements
- ExportFormat
- Requirements
- reset_path
- SpamProtection
- Decisions
- TimeSyncPolicy
- Decisions
- Requirements
- GapReason
- Requirement: Pre-allocated aligned metric registry
- Requirement: Another module's detail headers are not included
- WaitSet
- ADDED Requirements
- Requirement: Meter binding fans out to every member
- SdoEventKind
- recd_smoke.sh
- Decisions
- ADDED Requirements
- usage_test.sh
- Requirement: Executable digest verification
- VideoFrameHeader
- ConsoleSink
- VisitState
- CompositeLogger
- Requirement: Initialization follows a fixed order
- Requirement: Traceability matrix
- Requirement: Repeat suppression collapses identical messages
- Design
- nexigen-chronod/smoke_test.sh
- SchemaAnnouncer
- CanToolOptions
- NullDiagnosticLogger
- Decisions
- main
- DataSample
- string
- CanMessageKind
- check_ratchet.py
- Requirements
- check_module_namespace.py
- Decisions
- Decisions
- nexigen-canview/cli.cpp
- `nexigen::metrics`: telemetry that stays out of the hot path
- CanFrameFlags
- datetime
- Decisions
- ADDED Requirements
- Requirement: CPU budgets are admitted per CPU
- Requirement: CPU budgets are admitted per CPU
- Requirement: Exponential histogram reset windows
- Requirements
- Requirements
- Requirement: Wait-set consumers consume fired listener activations
- http_sse_hub_test.cpp
- Design
- Requirements
- Requirement: A user-defined policy is supported through a documented definitions unit
- NullMeter
- logging/latency_test.cpp
- MODIFIED Requirements
- ADDED Requirements
- Requirements
- TODO.md
- SupervisionStatus
- Proposal
- Requirement: View indexes and snapshots fit explicit budgets
- Requirement: Infrastructure exposes logger, metric and tracer factories
- RecordHeader
- resource_mode.hpp
- analyzer-nightly
- ADDED Requirements
- re
- vocabulary_test.cpp
- composite_logger_test.cpp
- hw/can/can_vocabulary_test.cpp
- CountingMeter
- ExportWriter
- Decisions
- IceMeter
- Rgba
- Requirement: Flush synchronizes the file
- eco_trigger.hpp
- Requirement: Factory hierarchy and passkey construction
- path_utils.hpp
- Proposal
- RawSubscriber
- .prepare
- Requirement: Canonical and legacy worker settings merge deterministically
- PdoSignal
- Requirement: Quiescence is terminal and idempotent
- Tasks
- Decision
- observability_test_support.cpp
- Decisions
- Quality gates
- Логирование в nexigen: бюджет, запись и контракт
- can_virtual_e2e.sh
- Requirements
- DeltaMode
- Design
- Requirement: Documented ranks come from the rank table
- Tasks
- nexigen-videoview/cli.cpp
- Requirement: Event header and timestamp provenance
- CanIngressRecord
- Proposal
- Requirement: Archived fact mismatches require a valid amendment
- Requirement: App settings are serializable
- color_mode.hpp
- instance_io_test.cpp
- TransitionPreparation
- prometheus_render_test.cpp
- map_error
- 4.5 Представление (`LV-PRS`)
- Settings
- Requirement: UI scales for high-DPI displays
- TidyGateTest
- ADDED Requirements
- ADDED Requirements
- Tasks
- Requirement: Worker publishes frames off the hot path
- Requirement: Flush drains asynchronously-accepted records
- Requirements
- Decisions
- 2026-11-21-daemon-waitset-drain/tasks.md
- Requirement: Gauge recording surface
- Проработать локальное логирование и сбор метрик в canview и logview
- Requirement: JSON-lines file sink
- size_t
- raw_subscriber.cpp
- Requirements
- Decisions
- Decisions
- ADDED Requirements
- Options
- Decisions
- Approach
- Спецификация требований к модулю Execution Manager (EM)
- Tasks
- CompileCommandModeTest
- SpanFrame
- ADDED Requirements
- worker_thread_test.cpp
- Requirement: Multi-publisher sequence tracking
- Requirements
- Proposal
- Tasks
- Status
- manifest_accessor.cpp
- Requirements
- ADDED Requirements
- can_heartbeat_smoke.sh
- Tasks
- MODIFIED Requirements
- DrainWindow
- ChannelConfig
- Decisions
- 2026-11-22-fix-tsc-probe-jitter/README.md
- Args
- ADDED Requirements
- Requirement: Function-Group-port authorization
- Requirement: Installable header and library tree
- ui_splash_test.sh
- ADDED Requirements
- can_fault_seed_smoke.sh
- Design
- Requirement: TracerProviderConfig reads the background pool safely
- Proposal
- Proposal
- resolve_config
- CanTimestampSource
- Requirements
- Requirement: SpanRecord deserialization delegates to substructure helpers
- TelemetryCore
- stream_entry.cpp
- Requirement: Composite exposes aggregated diagnostics
- SignalWatcher::start_erased
- SequenceOutcome
- ADDED Requirements
- SourceScanTest
- Requirement: Hardware tool glue is scored separately from tools
- ADDED Requirements
- Requirement: Startup splash
- Requirement: PHM fault-event interface
- Proposal
- quickstart_recorder_smoke.sh
- Decisions
- manifest_accessor_test.cpp
- Requirements
- Requirement: Runnable minimal infrastructure example
- architecture_facts_integration_test.py
- Proposal
- Requirement: Daemon opens the log service with the shared capacity options
- Requirement: Drop reporting moves to snapshots
- Proposal
- Requirement: Function-Group-port authorization
- Requirement: Composite aggregates diagnostic snapshots
- Requirement: Per-shard token-bucket rate limiter
- Proposal
- mcap_output_test.cpp
- Requirement: Active documentation is checked for link and path drift
- can_vcan_smoke.sh
- execution_time_budgets_test.cpp
- CliOptions
- Requirements
- .emplace_logger
- ADDED Requirements
- sys
- Requirements
- Design
- Requirement: Calibration gates issuance
- Tasks
- ui_actions_test.sh
- ADDED Requirements
- Requirement: SpanRecord deserialization delegates to substructure helpers
- ui_input_test.sh
- Proposal
- ADR 0034 — Out-of-line JSON wave 3: hw, recorder, logging, hub, phm, contracts
- Decisions
- image
- Requirement: Auto-scroll follows latest by default
- Requirement: First and last message navigation
- Requirement: UI scales for high-DPI displays
- ui_scale_cli_test.sh
- Requirement: Shutdown drain and flush barrier
- `can_fault_seed_smoke` падает по таймауту в конфигурации TSan
- ADDED Requirements
- quickstart_contract.sh
- ui_view_test.sh
- Decisions
- Requirement: SpanRecord deserialization delegates to substructure helpers
- E2eServer
- Decision
- Requirement: Legacy affinity does not implicitly pin the file writer
- LongLineConsoleSink
- Design
- Decision
- Requirement: CPU-pinned background consumer
- Proposal
- Requirement: Checkpoint claim channel
- Proposal
- Proposal
- Requirement: Worker publishes frames off the hot path
- .emplace_logger
- Sha256
- DeltaMode
- build
- parse_expected_facts
- ADDED Requirements
- Спецификация требований к демону Platform Health Management (PHM)
- regenerate-rus-docs.py
- Requirement: Application configures its background threads from the pool
- VideoFrameRef
- Requirement: Flush failures are bounded and diagnosable
- with
- Design
- Design
- Counter
- Requirement: Dockable three-zone layout
- Requirement: Inspector shows one record
- SyncError
- Requirement: Row text is copyable
- Tasks
- Tasks
- Design
- load_logging_settings
- Decisions
- ADDED Requirements
- clean.sh
- Proposal
- ADDED Requirements
- Requirement: View tabs have editable titles
- Requirement: Level and application colors
- Requirement: Minimap marks severity and bookmarks
- Requirement: Toolbar reports state
- Proposal
- D1. Truthful wave-2 bindings
- Requirement: Table rows have unique interaction identity
- Requirement: The table is virtualized
- ADR 0011 — `com` branch coverage starts at the measured baseline
- ADDED Requirements
- StreamKind
- LossReason
- Requirement: A passive monitor advances protocol state in frame order
- Proposal
- ADDED Requirements
- LevelStyle
- check_detail_privacy.py
- SettingsPath
- schedule_tracker_test.cpp
- check_capacity
- ui_focus_test.sh
- Requirements
- Requirement: NullLogger exposes empty diagnostic snapshots
- Requirement: JsonFileTraceSink rotation and rate limiting
- Decisions
- Requirement: Trace daemon configuration diagnostics
- ExecutionDependency
- Requirements
- Requirement: The transmit queue holds whole packets
- Requirement: Aggregation capacity is explicit
- Design
- GateTest
- Design
- Requirements
- Design
- acceptance_test.sh
- HardwareEvent
- graceful_shutdown_test.sh
- ClaimRegistry
- StopReason
- ADR 0064: Scenario traceability wave 1 — truthful annotations and staged module floors
- Decisions
- Requirement: One or more event inputs and an optional event output
- Requirement: Archived fact mismatches require a valid amendment
- Design
- Requirement: Runnable minimal infrastructure example
- Tasks
- span
- Requirement: Session manifest records the run identity
- format
- Decisions
- Tasks
- Requirement: Budget validation
- Sample
- ADDED Requirements
- Requirement: Background writer CPU core affinity
- Design
- Decisions
- Requirement: Async loggers expose flush failure diagnostics
- exit_code_test.sh
- Requirement: Daemon reports storage failures
- Requirement: Pinning the calling thread by core mask
- BusMeterRegistry
- Tasks
- Requirement: NMT, heartbeat, and EMCY frames decode into structured events
- Requirement: PDO configuration follows successful OD writes
- Requirement: SDO frames decode and segmented transfers assemble
- StdoutToDevNull
- Proposal
- Tasks
- SignalingDrainConsumer
- Proposal
- EmbeddedTimeBaseGuard
- SlotBitset
- GateTest
- Requirement: Machine declares capacity
- 4. Модули
- Proposal
- Requirement: The JSON-free property is listed and checked
- Proposal
- Proposal
- Использование nexigen::app::Application
- Proposal
- RecordingMeterFixture
- ApplicationStateReporter
- What Changes
- Requirement: Consumer sink contract
- OutRefSink
- RecordingMetricSink
- runtime_metrics_test.cpp
- discovery_test.cpp
- GateTest
- Decisions
- Decisions
- SignalWatcher
- Requirements
- Decisions
- ADDED Requirements
- formatter<std::string_view>
- Decision
- MeterHolder
- Iceoryx2Policy
- Decisions
- Requirement: Long and short option forms are supported
- NullSink
- Proposal
- TimeBaseHistoryWriter
- NullExecutionManagerMetricSink
- MeterHolder
- Requirement: Live-pool registration is unbounded
- ADR 0068: Test-cycle performance and report-only wall-time budgets
- Requirement: Realtime viewer tooling is measured
- Tasks
- Design
- Requirement: COB-ID routes follow the predefined set and EDS overrides
- ADR 0051 — Single definitions-support registry
- http_routes_test.cpp
- TimestampMode
- Tasks
- 2026-11-27-add-canview-view-titles/README.md
- 2026-11-27-fix-com-multi-publisher-sequence/README.md
- Proposal
- Requirement: EDS and DCF files produce immutable dictionaries
- ADDED Requirements
- logger_core_test.cpp
- CaptureSink
- Proposal
- ViewKind
- Proposal
- Requirements
- Requirement: EMCY and SDO abort codes have canonical names
- Requirement: Records distinguish frames, bus silence, and synthetic losses
- Design
- Proposal
- Design
- Requirement: New protocol values are canonical and serializable
- Requirement: PDO payloads unpack bit-exactly
- CanMessageOrigin
- Tasks
- Proposal
- LogServiceShape
- ADDED Requirements
- Requirement: Diagnostic strings expose startup and skips
- color_manager.cpp
- Requirement: Installable header and library tree
- BestMedians
- FrameSource
- Design
- SegmentFooter
- Tasks
- Design
- 2026-11-25-split-complexity-hotspots/README.md
- to_string
- CobIdConflict
- Fuzz targets
- Requirement: Suite manifest is validated before launch
- operator new
- MODIFIED Requirements
- check_viewer_duplication.py
- ExecutionTimeMonitor::Impl
- SpamProtectionConfig
- SyncFaults
- video_stream_service
- explicit_histogram_test.cpp
- ADDED Requirements
- Requirement: Full test matrix runs sequentially and records complete results
- nexigen-cpp — анализ кода
- StreamEntry
- Requirement: Full-write failure observer
- Tasks
- Design
- Snippets (canonical)
- CompositeMetricSink
- Requirement: Long and short option forms are supported
- StateStorage<ConcurrencyPolicy::MultiThreaded, Reset>
- LogDaemonConfig
- Requirement: Expected change facts are checked against computed facts
- Language
- LossInfo
- Decisions
- Proposal
- Tasks
- 2026-11-27-extract-canopen-core/README.md
- CanMonitorFilter
- ADR 0035 — Out-of-line JSON wave 4: core, sm, runtime, diagnostics
- Tasks
- Tasks
- Tasks
- Requirement: Channel configuration and limits
- Decisions
- Tasks
- GapMarkerPayload
- Requirement: Console truncation preserves UTF-8 boundaries
- Proposal
- Requirement: CANopen vocabulary is canonical and serializable
- Спецификация требований к модулю State Management (SM) — Часть 1
- Tasks
- argparse
- Requirement: Console truncation is counted and reported
- Requirement: Find searches visible order without filtering
- Proposal
- WorkerTuning
- Entry
- Requirement: Meter binding fans out to every member
- 2026-12-04-add-tracing-p1-branch-tests/README.md
- Decisions
- Requirement: Named video stream services
- .emplace_logger
- Tasks
- CommandLineOptions
- Decision
- ADR 0002 — Telemetry handle lifetime spans the Infrastructure object
- PublishResult
- Документация компонента — рецепт
- ADDED Requirements
- .has_requests
- Proposal
- Requirement: EM publishes process lifecycle
- Design
- ADDED Requirements
- CaptureSink
- app_suite_test.cpp
- Requirement: Log daemon configuration JSON is strict
- Decisions
- Requirements
- Requirement: History is bounded and absolutely numbered
- Decisions
- Requirement: CPU core affinity
- Tasks
- RecordingSink
- Design
- MODIFIED Requirements
- Decision
- Proposal
- Proposal
- nexigen-cpp — обзор проекта и инфраструктуры
- nexigen-exec application suites
- Design
- Requirement: Invalid input degrades to best effort
- Decisions
- Tasks
- .emplace_logger
- ADR 0050 — Metrics meter/provider declaration surfaces and installed `metrics/detail/meter_impl.hpp`
- StartReport
- EventGapTracker
- Requirement: Meter counters for accepted and dropped records
- Tasks
- StateDependentStartupConfig
- Decisions
- ThrottleTracker
- storage_exit_test.sh
- Design
- DroppedStats
- Requirements
- Requirement: Endpoint counters from the meter
- LapSnapshot
- Requirement: Filters compose per view
- com_vocabulary_test.cpp
- ADR 0010 — Honest coverage baseline and the one sanctioned floor decrease
- read_status
- SseHub
- RecordingMetricSink
- Decisions
- .emplace_logger
- .emplace_logger
- Design
- Design
- .emplace_logger
- Design
- Decisions
- ADR 0013 — The remaining module floors and their dated targets
- RecordingMeterFixture
- ResourceGuardConfig
- ConsoleTraceSink
- Requirement: Daemon subscribes and drains log frames
- .emplace_logger
- .emplace_logger
- Requirement: Nanosecond UTC timestamps via calibrated clocks
- Requirement: Monotonic nanosecond stamping
- SharedNodeProvider
- DatasetInfo
- Proposal
- ViewerTelemetry
- PdoDecodeResult
- ADR 0066: Scenario traceability wave 2 — four capabilities bound truthfully and staged module floors raised
- CanChannelConfig
- Requirement: Spec emptiness and fallback are explicit
- StateGauge
- Design
- Decisions
- ADR 0031 — Out-of-line JSON for the core vocabulary
- ADDED Requirements
- GroupProbe
- Минимальные задержки: пошаговое руководство
- Tasks
- HttpServer
- Requirement: Variable-size payload publication
- Tasks
- TelemetryCoreRuntime
- Decisions
- Requirement: Suite manifest source format
- Requirement: The JSON-share ceiling follows the measured split
- Design
- Decision
- Tasks
- Requirement: JSON-lines file sink
- RecordingLsmSink
- run_suite
- RecordType
- ADDED Requirements
- Tasks
- ADDED Requirements
- Proposal
- Proposal
- Decisions
- combine
- Tasks
- Requirement: Overwrite presents one row per CAN key
- Design: Extract ChildProcess Class
- Requirement: Subscriber receive
- Design
- resolve_start
- Proposal
- Proposal: Strengthen the JSON Field-Extraction Vocabulary Rule
- Proposal
- Proposal
- UnrecoverableState
- uint64_t
- Tasks
- NamedFlag
- Requirement: The JSON-free property is listed and checked
- Requirement: Merge precedence is file then environment
- NamedFlag
- Requirement: Installable header and library tree
- publish_test_time_base
- Tasks
- Decisions
- Proposal
- ADDED Requirements
- Tasks
- Proposal
- Requirement: Installable header and library tree
- Proposal
- Decisions
- quality/docs-export Specification
- SpanRecord
- can_open_log_policy.cpp
- bus_meter_registry.cpp
- Tasks
- Requirement: The heatmap is derived from bounded history
- Design
- Design
- Proposal
- Proposal
- Requirement: Quickstart application stays within the line budget
- Tasks
- CPU binding, schedulers, and thread priorities in nexigen::exec
- Proposal
- Proposal
- ADR 0049 — Baseline-backed build-budget governance
- Tasks
- Requirement: COM builds use one documented RTTI mode and production code stays RTTI-free
- Tasks
- Decisions
- Proposal
- Design
- ADDED Requirements
- ADDED Requirements
- execution_manager_logging_test.cpp
- Tasks
- Requirement: Producer-announced payload schema
- .emplace_logger
- Proposal
- Proposal
- json_format_test.cpp
- Design
- PodPayload
- .intern
- Decision
- Спецификация требований к демону логирования (LogDaemon)
- Design
- Tasks
- recd_schema_smoke.sh
- Tasks
- nexigen-videoview/main.cpp
- .harvest_status
- Proposal
- Proposal
- Tasks
- Proposal
- Tasks
- resource_guard.cpp
- Tasks
- 2. Where does a type go
- Requirement: Coverage denominator is the built source set
- Proposal
- Requirement: Installable header and library tree
- Tasks
- Tasks
- Requirement: Find searches visible order without filtering
- Meter instrument ownership
- Proposal
- Decision
- Tasks
- 2026-12-04-fix-tracing-p2-audit-findings/README.md
- Proposal
- Requirement: The viewer captures read-only CAN channels
- Design
- Tasks
- Tasks
- Requirement: Installable header and library tree
- Requirement: Payload type name identity
- Requirement: Manifest launch settings reach each child
- Proposal
- Tasks
- Requirement: Machine declares capacity
- Спецификация требований к модулю Communication Management (nexigen::com) на базе iceoryx2
- Вынести `recorder/schema_layout.hpp` в будущий `wire::schema`
- Proposal
- Перенести `can_client`, `can_tool_options` и `eds_binding` в `tools`
- Requirement: The viewer captures read-only CAN channels
- Requirement: Installable header and library tree
- MetricRecord
- Requirement: UTC is an explicitly estimated presentation
- ADR 0057: Canonical viewer-enabled COM coverage tier and coverage tiers
- Tasks
- Requirement: probe_thread_spec checks a spec on a throwaway thread
- TelemetryCoreRuntime::Impl
- run-quality-gates.sh
- Requirement: Every loss is visible and classified
- Using nexigen::app::TelemetryCore
- tracing_settings.cpp
- install-git-hooks.sh
- Proposal
- Requirement: Recovery acknowledgement channel
- Requirement: Suite status reports aggregate and application state
- Tasks
- ParserTest
- Proposal
- Proposal
- MODIFIED Requirements
- VideoWriter
- cli_contract_test.sh
- Tasks
- Design
- Proposal
- VideoDrain
- Design
- Requirement: AccessDenied transition result
- Tasks
- Tasks
- ExecutionManagerMetricSink
- .validate
- SyncConsumerImpl
- Requirement: PHM manifest carries background thread specs
- Requirement: Position snapshots for barrier targeting
- Tasks
- RunConfig
- Requirement: The application header declares the facade and does not define the runtime
- honest-tidy-baseline — measurements (task 1.1–1.3)
- check_consumer
- check_layering.py
- Tasks
- Decisions
- Requirement: Capabilities are bound to tests and scenario binding ratchets
- src/recorder/crc32c_fast.hpp
- Requirement: Meter counters for started and dropped spans
- Requirement: CANopen vocabulary is diagnosable and serializable
- recd_cli_test.sh
- Proposal
- Tasks
- Requirement: COB-ID routing is per channel
- Design
- Decisions
- Requirement: Dynamic PDO remapping is passive and bounded
- Tasks
- Requirement: EDS and DCF files are loaded into shared dictionaries
- TimelineSink
- Design
- Requirement: Capabilities are bound to tests and scenario binding ratchets
- Proposal
- Tasks
- abi
- Requirement: MetricsDaemon HTTP thread is configurable
- Requirement: NMT state is tracked
- Requirement: PDO payloads are unpacked from mapping
- Design
- Requirement: SDO transfers are decoded
- Decisions
- MODIFIED Requirements
- Requirement: Quickstart application stays within the line budget
- Tasks
- Техническая спецификация: Компонент генерации синхронизирующих событий (SyncGenerator)
- 4.6 Независимые представления (`LV-VIEW`)
- Proposal
- Proposal
- recovery_test.sh
- root_lifecycle_test.sh
- RecordingSink
- Requirement: Security error code
- Proposal
- MODIFIED Requirements
- MODIFIED Requirements
- Proposal
- Proposal
- Proposal
- Proposal
- ADDED Requirements
- Requirement: Message capacity explicit presence is tracked
- checkpoint_test.sh
- Proposal
- Requirement: The link check uses the owning target
- Requirement: Binding changes reindex history
- Tasks
- Proposal
- Proposal
- Requirement: CANopen presentation is explicit
- Tasks
- Requirement: EDS bindings are keyed by channel and node
- ADR 0022 — Custom policies are delivered as a definitions-support header
- Requirement: Offline CANopen decoding is reproducible
- nexigen-metricsd/cli_test.sh
- lifecycle_test.sh
- trigger_test.sh
- em_ack_test.sh
- run-flake-report.sh
- Proposal
- Requirements
- run-abi-check.sh
- run-fuzz-matrix.sh
- run-mutation.sh
- run-release-artifacts.sh
- Tasks
- REMOVED Requirements
- frames_test.sh
- Requirement: Meter and provider headers are declaration surfaces with installed definitions support
- Proposal
- can_tool_cli_test.sh
- nexigen-chronod/cli_test.sh
- nexigen-em/cli_test.sh
- cli_errors_test.sh
- nexigen-logd/cli_test.sh
- nexigen-phmd/cli_test.sh
- nexigen-traced/cli_test.sh
- Proposal
- Requirement: Single implementation behind module shims
- Proposal
- Requirements
- ColorManager
- check_build_budget.py
- Requirement: Consumer sink contract
- Requirement: Event header and timestamp provenance
- check_traceability.py
- Proposal
- Requirement: Inline diagnostic JSON delegates to compiled definitions
- Requirement: Export is asynchronous and atomic
- ADR 0032 — Out-of-line JSON for the module vocabulary
- Requirement: Effective log level applies to each application
- EmptyPayload
- REMOVED Requirements
- Requirement: resource.json captures start-time metadata
- logging_test_support.hpp
- Spec Delta
- Design
- Design
- Tasks
- Requirement: Channel configuration and limits
- Requirement: Event production and publish outcome
- Requirement: Transport loss detection and callbacks
- Design
- Decisions
- Спецификация требований к клиентской библиотеке трассировки (nexigen::trace SDK)
- Requirement: Records distinguish frames, bus silence, and synthetic losses
- Tasks: Extract ChildProcess Class
- Proposal
- ApplicationImpl
- Tasks
- Tasks
- Tasks
- Tasks
- Requirement: Machine Manifest loading
- Tasks
- Requirement: Event production and publish outcome
- com_services_test.cpp
- Tasks
- Design
- TimeBaseSessionBridge::TimeBaseSessionBridge
- Requirement: Hardware gateway ingress
- Requirement: Multi-publisher sequence tracking
- Requirement: Wait-set consumers consume fired listener activations
- Requirement: Bit activity is bounded
- Proposal
- EventProducerFaults
- Tasks
- Requirement: Channel configuration and limits
- Requirement: Event channel factory
- Requirement: Event header and timestamp provenance
- Requirement: Hardware gateway ingress
- Requirement: Producer epoch and source restart
- Tasks
- Tasks
- Tasks
- Tasks
- Requirement: Event channel factory
- Requirement: Producer epoch and source restart
- Requirement: Cross-channel timebase is configurable
- Design
- Decisions
- Requirement: Single configurable suite application executable
- VideoCodecTag
- Requirement: Failure impact restarts the whole suite
- Requirement: Event-system diagnostics and serialization
- Requirement: Event payload contract
- Design
- Requirement: Time-base manifest binding
- core_test.cpp
- Decisions
- SignalWatcher::Impl
- Proposal
- 2026-11-15-quality-tail-cleanup/tasks.md
- MachineFunctionGroup
- Requirement: CANopen state is bounded
- Design
- Tasks
- Decisions
- Decisions
- Requirement: Supervisor tick latency is reported as a p99.9 histogram
- Proposal
- Kalman2
- recd_video_smoke.sh
- Requirement: Export is asynchronous and atomic
- Proposal
- Tasks
- Requirement: Memory is preallocated and bounded
- check_fuzz_status.py
- D1. `exec` stays rank 6 with ordered sub-area targets and an INTERFACE umbrella
- EnumTraits<nexigen::contracts::StateResult>
- .send
- Decisions
- cstddef
- Proposal
- UiState
- Proposal
- Design
- nexigen-logview/cli.cpp
- KindInfo
- event_time_source.cpp
- TracerProvider<ShardCapacity, MaxThreads>::consume_loop
- mutation-nightly
- Requirement: LSM configuration names its Function Group
- 🧪 Runnable Examples
- Proposal
- Requirement: Shutdown is graceful
- Requirement: HTTP server separates routing, SSE hub and transport seams
- ADR 0037 — `diagnostics` stays a leaf public module
- Tasks
- is_root_function_group
- Requirement: ex_stopwatch_histogram records measured scopes into a histogram
- Requirement: Logger self-metrics are bound after the metric provider starts
- Requirement: JSON-file records carry the complete metric payload
- Requirement: Meter instrument creation
- Requirement: Installable header and library tree
- Proposal
- Requirement: Build-budget ceilings are shrink-only against the committed baseline
- Requirement: CANopen vocabulary is diagnosable and serializable
- Requirement: COB-ID routing is per channel
- Requirement: Dynamic PDO remapping is passive and bounded
- Requirement: EDS and DCF files are loaded into shared dictionaries
- Requirement: NMT state is tracked
- Requirement: PDO payloads are unpacked from mapping
- Requirement: SDO transfers are decoded
- Requirement: The heatmap is derived from bounded history
- real-cgroup
- StreamKind
- CpuStat
- check_active_changes
- ADDED Requirements
- Requirement: Cross-channel timebase is configurable
- Requirement: Binding changes reindex history
- Requirement: CANopen presentation is explicit
- Requirement: EDS bindings are keyed by channel and node
- Requirement: Offline CANopen decoding is reproducible
- serialization_test.cpp
- Proposal
- Spec Delta
- Requirement: Overwrite selection and export are key-based
- Requirement: Quarantine re-admission requires a clean 1,000-run loop
- viewers
- Requirement: Filters compose per view
- Requirement: UTC is an explicitly estimated presentation
- ADDED Requirements
- Requirement: History is bounded and absolutely numbered
- coverage
- Requirement: Views have independent scopes and state
- Tasks
- latency-nightly
- Requirement: JsonFileTraceSink JSONL output
- ScenarioArgs
- metric_frame_test.cpp
- release-bar
- Requirement: Constexpr policy names
- Design
- tidy
- Proposal
- Requirement: Log frame is a fixed zero-copy frame
- Requirement: Import is bounded and fault-tolerant
- Requirement: Background core pool is declared per suite and per application
- Requirement: Degrade and not-impact levels bound the damage
- Proposal
- Proposal
- supply-chain
- Decisions
- SchedulingPolicy
- Requirement: Settings files are digest-verified before launch
- Decisions
- can_decode_smoke.sh
- Tasks
- Design
- Tasks
- Requirement: A user-defined policy is supported through a documented definitions unit
- MODIFIED Requirements
- Tasks
- MODIFIED Requirements
- CliLogTarget
- Requirement: Import is bounded and fault-tolerant
- Tasks
- Proposal
- .emplace_logger
- Requirement: A user-defined policy is supported through a documented definitions unit
- D3. Exec: monitor declaration surface and runtime-state include trim
- .emplace_logger
- Design
- Requirement: Three self-contained application executables
- Requirement: Two self-contained application executables
- Requirements
- run_id_from_env
- Proposal
- Proposal
- Proposal
- Proposal
- run-latency.sh
- Requirement: Consumer and runner headers are declaration surfaces with installed definitions support
- Requirement: The generator header is a declaration surface with installed definitions support
- Tasks
- Tasks: Consolidate the JSON Field-Extraction Vocabulary
- Proposal
- Tasks
- Requirement: Manifest and config deserialization uses a shared field vocabulary
- MODIFIED Requirements
- Design
- Requirement: COM builds use one documented RTTI mode and production code stays RTTI-free
- com
- coverage-com
- 4. Функциональные требования
- Tasks
- Tasks
- Requirement: Meter counters for provider failures
- Requirement: Log service capacity is a shared contract
- Проработать логирование и сбор метрик в компонентах CANopen
- Requirement: Canonical JSONL starts with a session header
- Proposal
- Requirement: CSV and TXT are export-only tabular formats
- Requirement: HTTP server separates routing, SSE hub and transport seams
- Requirement: Full test matrix runs sequentially and records complete results
- Decisions
- Requirement: Every loss is visible and classified
- Requirement: Compile-cost decisions separate graph metrics from timing
- SpanContext
- Design
- D1. Add `char app_id[4]` at offset 64
- Requirement: Export selection is explicit
- Requirement: Harvest change-detection publishing
- Tasks
- SigpipeGuard
- Requirement: Hardware time is authoritative
- Requirement: RT priority capability is opt-in
- Requirement: Legacy CLI output is importable
- Design
- Tasks
- Requirement: Archived changes with expected-facts are verified in static gates
- Requirement: Active prose documentation is checked for link and path drift
- Amendment
- Requirement: Quickstart application stays within the line budget
- Requirement: CLI and configuration are explicit and safe
- Requirement: CLI and configuration are explicit and safe
- Proposal
- Requirement: View tabs have editable titles
- VideoSubscription
- Design
- Requirement: Reusable schema announcer
- Tasks
- Requirement: Definitions-support headers are declared in one registry
- Requirement: Records are typed
- message_non_pod_negative.cpp
- Decision
- Header compilation audit — compiled-module JSON pairs
- Proposal
- PayloadView
- Requirement: Channels have a stable name and numeric identity
- Tasks
- Proposal
- OtherPayload
- TestHeader
- Requirement: Contracts depend only on core and payload concepts
- Requirement: A module may expose ordered sub-area targets inside its rank
- Proposal
- Tasks
- Design
- Proposal
- Tasks
- Proposal
- Requirement: Build-budget ceilings are shrink-only against the committed baseline
- ConsoleLoggerConfig
- Requirement: Simulation suite declares manifest application identifiers
- views_test.cpp
- Requirement: Report application state
- Proposal
- CollectedEvents
- Requirement: Capabilities are bound to tests and scenario binding ratchets
- OfflineFrameSource
- Proposal
- Proposal
- Requirement: Meter counters for started and dropped spans
- Tasks
- Requirement: Maintainability and vocabulary budgets are enforced
- runner_payload
- Requirement: Status exposes capture and model health
- Requirement: Restarts follow abnormal termination only
- Proposal
- Requirement: The UI routes actions to the focused view
- Design
- Tasks
- ex_stopwatch.cpp
- application_ports.hpp
- Requirement: Each attempt writes to a new artifact directory
- ExecutionManagerMetricSinkFactory
- run-test-matrix.sh
- Proposal
- Requirement: Flaky tests are quarantined, not retried
- Requirement: Fuzzing covers parser and wire-format surfaces
- Requirement: Local heavy validation runs sequentially and fails on missing trees
- Requirement: Static analysis covers the maintained tree
- Requirement: Supply chain artifacts are gated
- canview_core.cpp
- MODIFIED Requirements
- Proposal
- Requirement: Trace presents chronological records
- Requirement: Local and CI verdicts agree
- Proposal
- Requirement: Quarantine re-admission requires a clean 1,000-run loop
- Requirement: Definitions-support headers are declared in one registry
- operator new
- Requirement: Capture failures are isolated
- Proposal
- Tasks
- Tasks
- Tasks
- Requirement: Channels have a stable name and numeric identity
- Requirement: Memory is preallocated and bounded
- Requirement: Suite metadata lives in a deterministic suite directory
- Tasks
- Requirement: Record and batch snapshot serialization
- Requirement: Resource guard protects the host
- Requirement: Shutdown is graceful
- Requirement: Time presentation keeps hardware time authoritative
- Requirement: Test-cycle wall-time budgets are documented and report-only
- 4.1 Захват (`LV-CAP`)
- Proposal
- 4.8 Ресурсы и ECO (`LV-RES`)
- Requirement: Suite types follow the serialization contract
- Proposal
- Proposal
- Tasks
- Tasks
- Requirement: Canonical JSONL starts with a session header
- CloneOptions
- Design
- Proposal
- Tasks
- publish_ready
- CounterBlock
- Requirement: Log level accepts canonical enumerator names
- Tasks
- Proposal
- Requirement: CSV and TXT are export-only tabular formats
- Requirement: Export selection is explicit
- DiagnosticForwarder
- snapshot_format.cpp
- Design: Consolidate the JSON Field-Extraction Vocabulary
- Proposal
- Tasks
- Requirement: Hardware time is authoritative
- Requirement: Offline replay reconstructs derived views
- Design
- Requirement: Records are typed
- Proposal
- Design
- run_daemon
- check_invalid_settings.sh
- Decision
- REMOVED Requirements
- Requirement: Wrappers require a protection profile
- Requirement: The canonical payload form is hexadecimal
- EventPayload
- Requirement: CLI contract
- Requirement: Logger policies check compile-time capacities
- Proposal
- Proposal
- Tasks
- Proposal
- Requirement: CPU core affinity
- Requirement: Harvest change-detection publishing
- Requirement: Meter instrument creation
- Requirement: Provider diagnostics binding
- operator new
- .format
- Requirement: CLI contract
- loss_count
- 4.2 История (`LV-HIS`)
- 4.3 Фильтрация, поиск, выделение (`LV-FLT`)
- has_from_json
- 4.4 Время и дельты (`LV-TIM`)
- LapSnapshot
- has_from_json<
    T, std::void_t<decltype(from_json(std::declval<const nlohmann::json&>(), std::declval<T&>()))>>
- Requirements
- Requirement: The release bar is ten named gates
- Покрыть тестом пустое состояние toolbar в nexigen-canview
- Design
- phm_test.cpp
- test_rt_capability
- Design
- Proposal
- Proposal
- RootLifecycleClient::request_state
- event_system_vocabulary_test.cpp
- FakeClock
- Entry
- Tasks
- Requirement: Descriptors are generated from the type definition
- Entry
- Tasks
- Tasks
- .tick_jitter_record
- Requirement: Hot-path error logging follows episode policy
- Tasks
- Design
- OverrunWarnings
- 2026-12-20-disambiguate-scenario-headings/README.md
- Tasks
- Proposal
- LogFrame256
- Tasks
- Requirement: Offline replay reconstructs derived views
- Requirement: The canonical payload form is hexadecimal
- Requirement: Overwrite presents one row per CAN key
- Requirement: Runnable composite logger example
- Requirement: Event channel capture
- Requirement: Legacy CLI output is importable
- Requirement: Pre-allocated aligned metric registry
- ApplicationConsumerSet::Impl
- Requirement: Gates are not lowered without a decision record
- Requirement: Mutation score is measured on the critical modules
- Requirement: Time-base history persistence
- Requirement: Meter counters for started and dropped spans
- gen_scenario_map.py
- Spec Delta
- Amendment
- Amendment
- Amendment
- Amendment
- nexigen-cpp ⚡
- Requirement: Import renumbers records locally
- CommittedManifestTest
- Requirement: Video extraction to elementary streams
- Requirement: Views have independent scopes and state
- Requirement: Background harvesting and collection period
- Requirement: Meter and provider headers are declaration surfaces with installed definitions support
- Requirement: Provider diagnostic transitions
- Requirement: Perfetto gap objects
- Requirement: Video extraction to elementary streams
- Requirement: Embedded schema and channel registry
- Requirement: Session manifest and segment triplet
- Requirement: Time and sequence mapping
- Requirement: Blocking collection without polling
- Requirement: Instrumentation counters are recorded as metrics
- Requirement: Loss becomes a gap record
- 🧪 Runnable Examples
- time_base_gate.cpp
- find_threads_named
- Requirement: Integrity verification
- Requirement: JSONL and Perfetto output
- Requirement: MCAP output
- Requirement: On-demand conversion only
- Requirement: Per-dataset information
- Requirement: Schema-driven decoding
- Requirement: Self-contained decoding
- Requirement: Time-range and channel selection
- Requirement: Capture failures are isolated
- Requirement: Resource guard protects the host
- Requirement: Time presentation keeps hardware time authoritative
- Tasks
- Requirement: Execution Manager health heartbeat
- Requirement: Bit activity is bounded
- Requirement: Status exposes capture and model health
- Requirement: The UI routes actions to the focused view
- Requirement: Trace presents chronological records
- Requirement: Meter and counter model the core concepts
- Requirement: Provider configuration serialization
- Requirement: Provider shutdown
- Requirement: Integrity verification
- Requirement: JSONL and Perfetto output
- Requirement: MCAP output
- Requirement: On-demand conversion only
- Requirement: Per-dataset information
- Requirement: Schema-driven decoding
- Requirement: Self-contained decoding
- Requirement: Time-range and channel selection
- Requirement: Crash recovery
- Requirement: Preallocated allocation-free write path
- Requirement: Record framing and CRC-32C
- Requirement: Rotation and retention
- Requirement: Self-contained session portability
- Requirement: Session manifest records the run identity
- Requirement: Sparse timestamp index
- Requirement: TimeSnapshot record
- Requirement: No fabricated loss coverage
- Requirement: Per-application channel identity
- Requirement: Schema-carrying event capture
- Requirement: Session lifecycle and clean shutdown
- Requirement: Suite-scoped capture
- Requirement: Suite-wide single-writer capture
- operator new
- Spec Delta
- Requirement: Session inspection
- Requirement: View counts are bounded
- Requirement: Provider configuration is validated before allocation
- Requirement: Dataset selection and extraction
- Requirement: Session inspection
- Requirement: COM-free storage boundary
- Requirement: Byte-verbatim frame storage
- Requirement: Collector configuration serialization
- Requirement: Opt-in configuration without changing existing defaults
- Requirement: Session time binding and calibration
- std::formatter<nexigen::logview::ColorManager>
- run_suite

## God Nodes (most connected - your core abstractions)
1. `LogViewModel` - 289 edges
2. `LogLevel` - 218 edges
3. `CanView` - 191 edges
4. `LogView` - 180 edges
5. `CanMessage` - 180 edges
6. `json_reach_share()` - 169 edges
7. `LoggerOptions` - 160 edges
8. `TelemetryIdentity` - 154 edges
9. `LogFrame` - 152 edges
10. `SpanFrame` - 146 edges

## Surprising Connections (you probably didn't know these)
- `Unreleased — test-cycle-performance` --references--> `stop_logd()`  [INFERRED]
  CHANGELOG.md → tests/logging/log_daemon_test.cpp
- `Unreleased — synchro-header-compile-surface` --references--> `json_reach_share()`  [INFERRED]
  CHANGELOG.md → cmake/check_build_budget.py
- `Unreleased — definitions-support-registry` --references--> `_selftest()`  [INFERRED]
  CHANGELOG.md → cmake/check_architecture_docs.py
- `The build budget measures header cost, not a file-count ratio` --references--> `json_reach_share()`  [INFERRED]
  CHANGELOG.md → cmake/check_build_budget.py
- ``LoggerOptions` and anti-spam configuration` --references--> `LoggerOptions`  [INFERRED]
  README.md → include/nexigen/logging/logger_options.hpp

## Import Cycles
- None detected.

## Communities (4594 total, 2152 thin omitted)

### Community 0 - "CoDecoded"
Cohesion: 0.02
Nodes (79): The CLI monitor decodes CANopen frames, Unreleased — canmon-decode, CoDecoded, abort_code, error, index, map_epoch, mapping_stale (+71 more)

### Community 1 - "SdoAssembler"
Cohesion: 0.03
Nodes (65): Assembly, active, data, expected, index, length, request, started (+57 more)

### Community 2 - "string_view"
Cohesion: 0.10
Nodes (14): CountingMetricSink, batches, CountingPolicy, FailChronoPolicy, FailingFlushMetricSink, FailingMetricSinkPolicy, FailLoggerPolicy, FailMetricsPolicy (+6 more)

### Community 3 - "WorkerThread"
Cohesion: 0.06
Nodes (13): std::formatter<nexigen::runtime::WorkerThread<Body>>, to_json(), StartCell, code, mask, ready, report, to_string() (+5 more)

### Community 4 - "EdsDictionary"
Cohesion: 0.04
Nodes (47): ADR 0048 — Build-mode-wide RTTI policy for COM builds, Consequences, Context, Decision, Rejected alternatives, Verification references, EdsDictionary, max_names (+39 more)

### Community 5 - "logview_model_test.cpp"
Cohesion: 0.04
Nodes (81): D6 — Test suites share scenario builders, 3. Log viewer tests, capture_eviction(), LogViewModel::begin_filter_rebuild(), LogViewModel::cancel_export(), LogViewModel::choose_focus(), LogViewModel::clear_selection(), LogViewModel::create_default_all() (+73 more)

### Community 6 - "Impact"
Cohesion: 0.14
Nodes (13): Affected Files, Breaking Changes, Capabilities, Dependencies, Impact, Modified Capabilities, Modified Capabilities, New Capabilities (+5 more)

### Community 7 - "ResetPolicy"
Cohesion: 0.02
Nodes (154): D1. `meter.hpp` is a declaration surface; `detail/meter_impl.hpp` is the ninth support header, Модель инструментов, 4.1 `MultiThreaded` is 33 cells, not a mutex, 4.2 `SingleThreaded` means one writer, including the harvester, 4.3 `ResetOnRead` is a window, not a running total, 4.4 Choosing, 4. Policies choose the storage, at compile time, 3. The shape of the system (+146 more)

### Community 8 - "Requirement: Startup and shutdown sequencing"
Cohesion: 0.17
Nodes (11): MODIFIED Requirements, Requirement: Startup and shutdown sequencing, Requirement: State machines execution, Scenario: Application groups wait for PlatformFG Run, Scenario: Invalid transition is rejected, Scenario: PlatformFG has the mandatory state vocabulary, Scenario: Restart re-enters startup without power-off, Scenario: Shutdown sequences the groups (+3 more)

### Community 9 - "Decisions"
Cohesion: 0.13
Nodes (14): Context, D1. Module structure: `nexigen::runner` library + `nexigen-run` binary, D2b. Detached supervisor, D3. Settings generation reuses `app/telemetry-layout` resolution, D4. resource.json and exit.json are plain structs with the serialisation trio, D5. `Runner::stop` uses SIGTERM → grace → SIGKILL, D6. `Runner::status` checks /proc, D7. Cold-path and concurrency impact (+6 more)

### Community 10 - "execution_manager.cpp"
Cohesion: 0.02
Nodes (163): Code map, Карта кода, Code map, ExecutionManager in depth, Key invariants and gotchas, Phase 1 — validate, Phase 2 — working directory and layout, Phase 3 — launch (+155 more)

### Community 11 - "UpdateRequest"
Cohesion: 0.03
Nodes (82): D1. Units by area, not by header, D2. Declare with `json_fwd`, compile in the module, D5. Packaging proves the link surface, D6. One working-tree change, not four commits, Decision, Entry, name, value (+74 more)

### Community 12 - "HttpServer::Impl"
Cohesion: 0.06
Nodes (29): DiagnosticSink, Impact, Proposal, What Changes, Why, Client, close_after_write, fd (+21 more)

### Community 13 - "CoService"
Cohesion: 0.03
Nodes (63): CoService, Emcy, Heartbeat, Nmt, Rpdo, SdoRequest, SdoResponse, Sync (+55 more)

### Community 14 - "SuiteManifest"
Cohesion: 0.03
Nodes (118): AppSpec, allow_rt_priority, app, app_id, background_cpu_affinity, command, cpus, executable_digest (+110 more)

### Community 16 - "NullTraceSink"
Cohesion: 0.03
Nodes (68): Bounds, Drop causes (DroppedStats), Inventory, Lifecycle, nexigen::tracing — implementation fragments (guide edition), Rate policy (provider config), Record layout pins (span_record.hpp:493-493), Settings (tracing_settings.hpp) (+60 more)

### Community 17 - "LoggerOptions"
Cohesion: 0.01
Nodes (153): LoggerOptions, initial_log_level, log_root_directory, max_file_size_bytes, max_producer_threads, spam_protection, spsc_ring_buffer_capacity, worker_poll_interval_us (+145 more)

### Community 18 - "SupervisionSettings"
Cohesion: 0.06
Nodes (47): D3. App settings, logging config and exec include trim, Claim, channel, event, interval, std::formatter<nexigen::app::SupervisionSettings>, std::formatter<nexigen::app::SupervisionSettings::Claim>, SupervisionSettings (+39 more)

### Community 19 - "MetricBatchSnapshot"
Cohesion: 0.02
Nodes (99): MetricBatchSnapshot, omitted_count, record_capacity, record_count, records, stamp, utc_ns, utc_resolved (+91 more)

### Community 20 - "4.12 `sm` — управление состояниями (gate)"
Cohesion: 0.03
Nodes (72): 10. Recorder: формат и конвертация, 12. Источники, 1. Назначение и принципы, 3. Слои и зависимости, 4.12 `sm` — управление состояниями (gate), 5.1 Карта процессов и каналов, 5.1a CAN data path, 5.1c Просмотр CAN/CAN-FD (`nexigen-canview`) (+64 more)

### Community 21 - "Supervisor"
Cohesion: 0.04
Nodes (53): Decision, matched, watchdog_reaction, Entry, active, deadline, group, request_id (+45 more)

### Community 22 - "Application"
Cohesion: 0.03
Nodes (40): Application, impl_, max_subscriptions, ApplicationImpl, Application<Policy>::add_input(), Application<Policy>::publish(), Application<Policy>::subscribe(), Application<Policy>::subscribe_with_config() (+32 more)

### Community 23 - "LogRecord"
Cohesion: 0.02
Nodes (89): nexigen — глоссарий (русская версия), Runtime приложения, Wire-словарь, Время, Встраивание наблюдаемости, Диагностика, Доставка телеметрии, Запись и наблюдаемость (+81 more)

### Community 24 - "ExplicitBucketHistogram"
Cohesion: 0.04
Nodes (45): ExplicitBucketHistogram, bound_count_, bounds_, cell_, fallback_, fallback_generation_, ignored_, slots_ (+37 more)

### Community 26 - "VendorCanDriver"
Cohesion: 0.03
Nodes (62): Unreleased — coverage-debt-wave2, module_of(), ADR 0014 — The `tools-hw` bucket, its measured floor and dated target, Consequences, Context, Decision, VendorCanDriver, Context (+54 more)

### Community 27 - "Tasks"
Cohesion: 0.03
Nodes (56): FileLogger, to_string(), Iceoryx2Logger, diagnostic_, node_, worker_stack_size, to_string(), 1. Shared core scaffold (+48 more)

### Community 28 - "CanView"
Cohesion: 0.02
Nodes (89): CanView, bookmarks_, export_selection_, max_table_columns, overwrite_width_count_, overwrite_widths_, pause_tail_, selection_ (+81 more)

### Community 29 - "layout_bytes"
Cohesion: 0.11
Nodes (13): layout_bytes(), registry_block_bytes(), align_up(), std::formatter<nexigen::metrics::MetricProviderConfig>, Context, D1. Header-only `detail::kind_registry`, D2. `src/metrics/metric_provider_config.cpp`, D3. `provider.cpp` uses the shared table (+5 more)

### Community 30 - "TimeBasePayload"
Cohesion: 0.03
Nodes (55): GapMarkerPayload, first_lost_sequence, lost_count, reason, reserved0, reserved1, IndexEntry, channel_mask (+47 more)

### Community 31 - "FieldDescriptor"
Cohesion: 0.04
Nodes (84): POD schema-layout vocabulary moved to rank-1 `wire::schema`, Unreleased — wire-schema, ADR 0043 — POD schema-layout vocabulary in `wire::schema`, Consequences, Context, D1. `wire::schema` sub-namespace of the existing rank-1 `wire` module, D2. Descriptor contract is preserved; only the namespace changes, D3. Link edges mirror the new include graph (+76 more)

### Community 32 - "LogLevel"
Cohesion: 0.02
Nodes (75): Entry, name, value, LogLevel, Debug, Error, Fatal, Info (+67 more)

### Community 33 - "EdsLibrary"
Cohesion: 0.05
Nodes (29): D6. Tests, EdsLibrary, cache_, default_budget_bytes, limits_, max_files, EdsLoadResult, diagnostics (+21 more)

### Community 34 - "SettingsSource"
Cohesion: 0.06
Nodes (61): Context, 1. One helper per field in `sanitize_document`, 2. Templated/parameterized field readers for `from_json`, 3. Environment helpers mirror sanitized-field helpers, 4. Internal, TU-local helpers, Context, Decisions, Design (+53 more)

### Community 35 - "HubSuite"
Cohesion: 0.06
Nodes (44): Discovery, tree_signature_, RunRoot, key, path, to_string(), HubTree, runs (+36 more)

### Community 36 - "main"
Cohesion: 0.05
Nodes (52): suite_counter(), test_counter(), suite_statistics(), suite_exponential_histogram(), suite_exponential_histogram_mt(), suite_gauge(), suite_iceoryx2_metric_sink_config(), main() (+44 more)

### Community 37 - "SettingsSource"
Cohesion: 0.07
Nodes (52): SettingsSource, Computed, Environment, Local, ADDED Requirements, Purpose, Requirement: Settings diagnostic records a finding, Requirement: Settings paths carry an explicit global/local pair (+44 more)

### Community 38 - "Monitor"
Cohesion: 0.03
Nodes (52): CobIdRouter, channels, max_cob_ids, routes_, Slot, route, used, Monitor (+44 more)

### Community 39 - "Requirement: Virtual hardware is exposed through the driver contract"
Cohesion: 0.11
Nodes (18): ADDED Requirements, MODIFIED Requirements, Requirement: Batch is internal to virtual driver links, Requirement: Batched virtual transport is per-message equivalent, Requirement: Virtual hardware is exposed through the driver contract, Scenario: Application-side model is unchanged, Scenario: Batch endpoint is negotiated, Scenario: Batch loopback preserves messages (+10 more)

### Community 40 - "MetricProviderImpl"
Cohesion: 0.03
Nodes (55): 1. Quick start, 2. Choosing the policies, 3. Thread capacity and windows, 4. Harvesting, 5. Sinks, 6. Sizing the registry, 8. Troubleshooting, nexigen::metrics Guide (+47 more)

### Community 41 - "ADDED Requirements"
Cohesion: 0.14
Nodes (13): ADDED Requirements, Requirement: Newer request cancels the older transition, Requirement: Per-group request ordering, Requirement: Request-id allocation is requester-local, Requirement: Request identity in StateCommand, Scenario: Legacy zero id is accepted, Scenario: Newer target wins, Scenario: Non-zero id travels with the command (+5 more)

### Community 42 - "audit_json_carriers.py"
Cohesion: 0.08
Nodes (24): analyse(), classify(), is_shim(), main(), mask_comments(), match_paren(), module_of(), pair_spans() (+16 more)

### Community 43 - "NullMetricSink"
Cohesion: 0.02
Nodes (92): NullMetricSink, std::formatter<nexigen::metrics::NullMetricSink>, to_string(), D13 — Sinks and binding, ADDED Requirements, Purpose, Requirement: Composite metric sink fan-out, Requirement: Console metric sink (+84 more)

### Community 44 - "LightweightStateMachineConfig"
Cohesion: 0.03
Nodes (77): Entry, name, value, EnumTraits<nexigen::sm::LsmActionType>, entries, from_string(), LightweightStateMachine, config_ (+69 more)

### Community 45 - "RecoveryReason"
Cohesion: 0.04
Nodes (37): RecoveryAck, outcome, reason, request_id, std::formatter<nexigen::contracts::RecoveryAck>, Entry, name, value (+29 more)

### Community 46 - "FilterIndex"
Cohesion: 0.02
Nodes (76): D2. Decouple the visible index from `RecordRing`, append_live_catch_up(), FilterCriteria::to_string(), FilterIndex::progress(), FilterIndex::to_string(), FilterCriteria, app_filter_active, apps (+68 more)

### Community 47 - "ProviderConfig"
Cohesion: 0.04
Nodes (56): ProviderConfig, collect_interval, kind, worker_thread, std::formatter<nexigen::chrono::ProviderConfig>, Capabilities, Modified Capabilities, New Capabilities (+48 more)

### Community 48 - "ImportResult"
Cohesion: 0.02
Nodes (130): Requirement: Session vocabulary is diagnosable and serializable, Scenario: Frame record, Scenario: Gap record, Scenario: Record-type enum, Scenario: Session header, 1. Baseline and model decomposition, 2. UI decomposition, 4. Verification (+122 more)

### Community 49 - "logview_window.cpp"
Cohesion: 0.03
Nodes (94): D5. Scripted UI harness boundary, D2. Per-viewer pane tables and golden pane-list tests, 7.1 Phase orchestrator, 7.2 Descriptor or step table, 7.3 Per-group builder, 7.4 Tail effect — budget, not one-off, 7. Step 5 — Decomposition recipes (use before merge), 5.1b Log viewer data path (+86 more)

### Community 50 - "Design"
Cohesion: 0.20
Nodes (9): Context, D1 — Route `FileLoggerConfig::apply_to` through the canonical helper, D2 — Execution_manager is unaffected, D3 — Spec delta documents the contract, Decisions, Design, Goals / Non-Goals, Migration Plan (+1 more)

### Community 51 - "TimeBasePublisher"
Cohesion: 0.03
Nodes (73): Time, HostDomainResult, rows, status, HistorySink, self, Kalman2, TimeBasePublisher (+65 more)

### Community 52 - "TracerProvider"
Cohesion: 0.03
Nodes (46): Runtime control (single relaxed byte), ControlCell, pad_, state, FlushCell, drained, pad_, requested (+38 more)

### Community 53 - "instance_lifecycle.cpp"
Cohesion: 0.07
Nodes (33): ExitMetadata, exit_code, signal, terminated_by, uptime_s, to_string(), ResourceMetadata, app_name (+25 more)

### Community 54 - "recorder/main.cpp"
Cohesion: 0.06
Nodes (49): mode_spec(), WorkloadSpec, id, name, payload_bytes, rate_hz, video, all_aligned() (+41 more)

### Community 55 - "ViewerController"
Cohesion: 0.04
Nodes (35): ViewerController::apply_aliases(), ViewerController::first_capture_ns(), ViewerController::initialize(), ViewerController::last_capture_ns(), ViewerController::load_offline_entries(), ViewerController::pause(), ViewerController::play(), ViewerController::playing() (+27 more)

### Community 56 - "Harness"
Cohesion: 0.10
Nodes (36): answer(), Counters, ack_sent, em_requests, sm_notifications, drain(), drain_sm(), emit_then_stop() (+28 more)

### Community 57 - "ADDED Requirements"
Cohesion: 0.29
Nodes (7): ADDED Requirements, Requirement: Dataset inventory, Requirement: Dataset selection and extraction, Scenario: All datasets are listed, Scenario: Extract one dataset, Scenario: JSON inventory is machine-readable, Scenario: Unknown dataset is rejected

### Community 58 - "Session"
Cohesion: 0.04
Nodes (63): 1. MachineFG vocabulary and manifest, 2. EM-owned lifecycle and query, 3. State Manager gating, 4. Verification and docs, Tasks, 1. Command identity, 2. State Manager propagation, 3. Verification and docs (+55 more)

### Community 59 - "Settings"
Cohesion: 0.04
Nodes (52): Settings, diagnostics, holdover, loaded, options, required_domains, segment_name, stale_after (+44 more)

### Community 60 - "Requirement: Every channel has three data-plane services"
Cohesion: 0.08
Nodes (24): ADDED Requirements, MODIFIED Requirements, Requirement: Channel binding is validated on both sides, Requirement: Every channel has three data-plane services, Requirement: Packet boundaries and ordering are explicit, Requirement: The receive stream carries all driver event kinds, Requirement: The transmit stream accepts only transmittable messages, Scenario: Adapter does not reinterpret the kind (+16 more)

### Community 61 - "FaultStorage"
Cohesion: 0.07
Nodes (16): Body, self, FaultRecord, checkpoint_id, kind, process_index, timestamp_ns, FaultStorage (+8 more)

### Community 62 - "Requirements"
Cohesion: 0.04
Nodes (54): logging/file-logger Specification, Purpose, Requirement: Asynchronous wait-free JSON-lines file output, Requirement: Automatic dropped-record summary, Requirement: File writer placement comes from the application pool, Requirement: Flush synchronizes the file, Requirement: Hitch-free scheduled directory rotation, Requirement: Hot-path rate limiting (+46 more)

### Community 63 - "ADDED Requirements"
Cohesion: 0.29
Nodes (7): ADDED Requirements, Requirement: Import renumbers records locally, Requirement: Mixed sessions are detectable, Scenario: Mixed boot tokens, Scenario: Repeated import, Scenario: Single boot token, Scenario: Single file

### Community 64 - "ErrorCode"
Cohesion: 0.02
Nodes (118): Split the enum engine from the JSON glue, Non-convertible direct carriers, The six keepers and why, Capabilities, `core`: фундамент платформы, Горячий и холодный путь, Ключевые типы, Контракты и границы (+110 more)

### Community 65 - "HubSuite"
Cohesion: 0.03
Nodes (71): 4.10 `hub` — наблюдаемость, Capabilities, Discovery, HTTP/SSE, `hub`: наблюдаемость без управления, Streaming, Ключевые типы, Контракты и границы (+63 more)

### Community 66 - "TimeBaseClient"
Cohesion: 0.03
Nodes (59): contains_canonical(), contains_native(), ClientState, Attached, Holdover, Lost, DomainInstant, domain_id (+51 more)

### Community 67 - "VideoStreamConfig"
Cohesion: 0.02
Nodes (116): 4.13 `recorder` — сырые сессии и конвертер, `.nxrec`: записи, `.nxvid`: видео, `session.json`, Видео: байты, а не декодер, Каталог сессии, Формат на диске, Футер и версия (+108 more)

### Community 68 - "ADDED Requirements"
Cohesion: 0.06
Nodes (34): ADDED Requirements, Purpose, Requirement: Application identity is mandatory on the data plane, Requirement: Channel binding is validated on both sides, Requirement: Every channel has three data-plane services, Requirement: Queues and loss are bounded and observable, Requirement: Status carries channel health, Requirement: The event header preserves CAN provenance (+26 more)

### Community 69 - "Decisions"
Cohesion: 0.12
Nodes (15): Context, D1 — `WorkerThread<Body>`: шаблон, тело inline, без type erasure, D2 — Двухфазный контракт тела, D4 — `start()`: Required ждёт, BestEffort — нет, D5 — Lifecycle, D6 — Диагностика, D7 — `ThreadSpec::has_requests` и `effective_thread_spec`, D8 — Миграция провайдеров (+7 more)

### Community 70 - "ExecutionStateTracker"
Cohesion: 0.07
Nodes (13): ExecutionStateTracker, processes_, 1. `exec` sub-area targets inside the same module, 2. Split `app/telemetry_core.hpp` along the `application.hpp` pattern, 3. Finish the `application.hpp` split at its runtime body, 4. Mechanical, docs and test updates, Capabilities, Impact (+5 more)

### Community 71 - "Requirements"
Cohesion: 0.29
Nodes (6): hw/can/viewer-session Specification, Purpose, Requirement: Mixed sessions are detectable, Requirements, Scenario: Mixed boot tokens, Scenario: Single boot token

### Community 72 - "Requirements"
Cohesion: 0.29
Nodes (6): Purpose, recorder/export Specification, Requirement: Dataset inventory, Requirements, Scenario: All datasets are listed, Scenario: JSON inventory is machine-readable

### Community 73 - "Requirements"
Cohesion: 0.13
Nodes (14): exec/state-request-ids Specification, Purpose, Requirement: Newer request cancels the older transition, Requirement: Per-group request ordering, Requirement: Request-id allocation is requester-local, Requirement: Request identity in StateCommand, Requirements, Scenario: Legacy zero id is accepted (+6 more)

### Community 74 - "execution_manager_test.cpp"
Cohesion: 0.15
Nodes (45): contains(), failed_with(), first_allowed_cpu(), has_temporary_files(), identity_for(), lower_memory_hard_limit(), main(), open_fd_count() (+37 more)

### Community 75 - "CanChannelStatus"
Cohesion: 0.02
Nodes (93): CAN wire vocabulary moved to the rank-1 `wire` module, Unreleased — extract-wire-module, `hw::can`: CAN ISO-11898 через iceoryx2, Аппаратный адаптер, Виртуальное железо, Границы, Запуск, Модель `CanMessage` (+85 more)

### Community 76 - "Requirements"
Cohesion: 0.02
Nodes (98): execution_manager/process-supervision Specification, Purpose, Requirement: A failed exec fails the start visibly, Requirement: A failed start reaps the supervisor child, Requirement: Child credentials are dropped before exec, Requirement: Child environment and CPU affinity are configurable, Requirement: Child is launched under a new process group, Requirement: Complexity of decomposed functions stays within the project target (+90 more)

### Community 77 - "tracer_concept_test.cpp"
Cohesion: 0.07
Nodes (13): suite_trace_propagation(), FullSinkModel, FullTracerModel, Guard, GuardWithoutEndModel, NoStartSpanModel, SinkWithoutFlushModel, SinkWithoutStopModel (+5 more)

### Community 78 - "ADDED Requirements"
Cohesion: 0.04
Nodes (50): ADDED Requirements, Purpose, Requirement: CANopen core remains telemetry-free, Requirement: Cold-path logging is detailed and bounded, Requirement: Each event has one owner, Requirement: Error tracking is fixed-size, Requirement: Hot-path errors always increment a metric, Requirement: Hot-path metric recording is wait-free and allocation-free (+42 more)

### Community 79 - "SupervisedProcess"
Cohesion: 0.04
Nodes (74): CheckpointTransition, from_id, to_id, DeadlinePair, max_ms, min_ms, source_id, target_id (+66 more)

### Community 80 - "Requirements"
Cohesion: 0.05
Nodes (43): hub/discovery Specification, Purpose, Requirement: Discovery is cold path only, Requirement: Discovery is read-only, Requirement: Discovery types follow the serialization contract, Requirement: Initial scan builds the run tree, Requirement: Inotify keeps the tree live, Requirement: Non-contained suite metadata degrades gracefully (+35 more)

### Community 81 - "RuntimeMetrics"
Cohesion: 0.04
Nodes (45): MultiThreadedCounter, MultiThreadedGauge, MultiThreadedHistogram, MultiThreadedStateGauge, RuntimeMetrics, bus_off_total, counter_count, cycle_overruns_total (+37 more)

### Community 82 - "Requirements"
Cohesion: 0.04
Nodes (52): canopen/observability Specification, Purpose, Requirement: CANopen core remains telemetry-free, Requirement: Cold-path logging is detailed and bounded, Requirement: Each event has one owner, Requirement: Error tracking is fixed-size, Requirement: Hot-path error logging follows episode policy, Requirement: Hot-path errors always increment a metric (+44 more)

### Community 83 - "Requirements"
Cohesion: 0.04
Nodes (49): app/command-line Specification, Purpose, Requirement: CLI log level overrides loaded settings, Requirement: Command-line contract is documented, Requirement: Command-line types are serializable, Requirement: Fixed file names produce the four settings locations, Requirement: Help short-circuits with success, Requirement: Long and short option forms are supported (+41 more)

### Community 84 - "FileLoggerConfig"
Cohesion: 0.02
Nodes (115): FileLoggerConfig, app_name, background_cpus, base_dir, file_name, initial_level, max_file_size_bytes, rotation (+107 more)

### Community 86 - "UiState"
Cohesion: 0.02
Nodes (111): CloneMode, Live, Paused, UiState, auto_open_sources_popup, capture, capture_copy_rect, capture_menu_rects (+103 more)

### Community 87 - "SessionManifest"
Cohesion: 0.02
Nodes (89): ChannelDeclare, access_mode, domain_class, domain_epoch, domain_id, id, kind, message_encoding (+81 more)

### Community 88 - "canview_session.cpp"
Cohesion: 0.04
Nodes (65): RingRecordSource, ring_, apply_header(), assign_local(), ensure_channel(), has_channel(), ImportResult, cancelled (+57 more)

### Community 89 - "export_cli_test.cpp"
Cohesion: 0.11
Nodes (50): append_records(), append_video_frames(), copy_tree(), declare_channels(), declare_schemas(), file_size(), find_entry(), FixtureChannels (+42 more)

### Community 90 - "Requirements"
Cohesion: 0.07
Nodes (28): com/e2e Specification, Purpose, Requirement: E2E envelope and checksum, Requirement: E2E service configuration, Requirement: Method protection, Requirement: Receiver supervision, Requirement: Sender counter progression, Requirement: Wrappers require a protection profile (+20 more)

### Community 91 - "TimeSnapshot"
Cohesion: 0.03
Nodes (56): Capabilities, `chrono`: время как платформенный сервис, Горячий и холодный путь, Ключевые типы, Контракты и границы, Ответственность, Раскладка time base, Связи (+48 more)

### Community 92 - "Requirements"
Cohesion: 0.04
Nodes (44): `ThreadSpec`, core/thread-management Specification, Purpose, Requirement: `apply_thread_spec_self` delegates to single-attribute applicators, Requirement: Best-effort application exposes partial success, Requirement: Complexity of decomposed functions stays within the project target, Requirement: CpuSet has canonical diagnostics and JSON, Requirement: CpuSet represents CPUs without the 64-bit mask limit (+36 more)

### Community 93 - "StartPolicy"
Cohesion: 0.04
Nodes (50): Entry, name, value, EnumTraits<nexigen::synchro::PastTargetPolicy>, entries, from_string(), PastTargetPolicy, RealignToNextCycle (+42 more)

### Community 94 - "ADDED Requirements"
Cohesion: 0.04
Nodes (46): ADDED Requirements, Purpose, Requirement: All and source views have distinct scopes, Requirement: Clone dialog selects copied state, Requirement: Export selection is per view with one writer, Requirement: Focus routes keyboard and inspector actions, Requirement: LIVE clone follows the shared tail, Requirement: PAUSED clone uses a bounded frozen snapshot (+38 more)

### Community 96 - "Design"
Cohesion: 0.17
Nodes (11): Context, D1 — `request_id` is a 64-bit field on `StateCommand`, D2 — Per-group ordering and cancellation, D3 — SM keeps a stable id per pending transition, D4 — No new synchronization, Decisions, Design, Goals / Non-Goals (+3 more)

### Community 97 - "span"
Cohesion: 0.13
Nodes (22): Решение (2026-12-16), CanOpenDecoder::CanOpenDecoder(), channel_name(), DecodePipeline, decoder, library, registry, find_channel() (+14 more)

### Community 98 - "JsonFileTraceSink"
Cohesion: 0.05
Nodes (28): JsonFileTraceSink, app_, app_len_, boot_text_, boot_token_, discarded_lines_, dropped_in_window_, fd_ (+20 more)

### Community 99 - "Requirements"
Cohesion: 0.04
Nodes (47): com/publish-subscribe Specification, Purpose, Requirement: Compile-time sizing and pool allocation, Requirement: Event notification on publish, Requirement: Named video stream services, Requirement: Non-blocking overflow, Requirement: Per-suite service naming, Requirement: Port diagnostics (+39 more)

### Community 100 - "Requirements"
Cohesion: 0.05
Nodes (38): hub/web-ui Specification, Purpose, Requirement: Connection and error states are visible, Requirement: Embedded script parses and bootstraps, Requirement: Metrics render structured by kind, Requirement: Run tree reflects discovery, Requirement: State panels show execution_manager-derived details, Requirement: Stream viewer supports replay and live modes (+30 more)

### Community 101 - "RecoveryHandler"
Cohesion: 0.05
Nodes (21): PendingRestart, app, RecoveryHandler, k_pending_capacity, manifest_, pending_count_, restart_, server_ (+13 more)

### Community 102 - "recorder_test.cpp"
Cohesion: 0.10
Nodes (50): check_dataset_serialization(), check_declaration_and_manifest_serialization(), check_recorder_enum_vocabulary(), check_wire_struct_serialization(), json_bytes(), main(), run_writer_move_and_retention_paths(), run_writer_video_paths() (+42 more)

### Community 103 - "ADDED Requirements"
Cohesion: 0.05
Nodes (37): ADDED Requirements, Purpose, Requirement: File replacement and new attempts are followed, Requirement: Lines are framed safely, Requirement: Rings are bounded per stream, Requirement: Slow subscribers are disconnected, Requirement: Streaming is cold path only, Requirement: Streaming types follow the serialization contract (+29 more)

### Community 104 - "ADDED Requirements"
Cohesion: 0.05
Nodes (37): ADDED Requirements, Purpose, Requirement: Best-effort application exposes partial success, Requirement: CpuSet has canonical diagnostics and JSON, Requirement: CpuSet represents CPUs without the 64-bit mask limit, Requirement: Required application reports failure and rolls back, Requirement: Thread enums and specs follow the serialization mandates, Requirement: ThreadApplyReport is a serializable startup snapshot (+29 more)

### Community 105 - "Requirements"
Cohesion: 0.03
Nodes (58): app/application Specification, Purpose, Requirement: Command-line options initialize the telemetry core, Requirement: Heap-only telemetry core factory, Requirement: Help is rejected as an initialization input, Requirement: Initialization follows a fixed order, Requirement: Logger self-metrics are bound after the metric provider starts, Requirement: Run loop observes the stop request (+50 more)

### Community 106 - "Requirements"
Cohesion: 0.03
Nodes (68): execution_manager/app-suite Specification, Purpose, Requirement: Application settings directory merges over the suite directory, Requirement: Background core pool is validated against the application CPUs, Requirement: Complexity of decomposed functions stays within the project target, Requirement: Function Group configuration, Requirement: Function Group diagnostics, Requirement: Generated settings point at the attempt artifacts (+60 more)

### Community 107 - "Requirements"
Cohesion: 0.05
Nodes (37): hub/streaming Specification, Purpose, Requirement: File replacement and new attempts are followed, Requirement: Lines are framed safely, Requirement: Rings are bounded per stream, Requirement: Slow subscribers are disconnected, Requirement: Streaming is cold path only, Requirement: Streaming types follow the serialization contract (+29 more)

### Community 108 - "Requirements"
Cohesion: 0.05
Nodes (43): Purpose, Requirement: Complexity of decomposed functions stays within the project target, Requirement: Decomposed tracer start path preserves hot-path latency, Requirement: Drop visibility, Requirement: Dynamic runtime control, Requirement: Explicit provider quiescence, Requirement: Per-thread shard ownership, Requirement: Pre-allocated provider memory (+35 more)

### Community 109 - "CanReceiver"
Cohesion: 0.04
Nodes (48): CanMessageRing, CanReceiver, batch_schema_announcer_, channels_, driver_, published_, status_schema_announcer_, workers_ (+40 more)

### Community 110 - "ADDED Requirements"
Cohesion: 0.05
Nodes (36): ADDED Requirements, Purpose, Requirement: Artifact roots come from suite metadata, Requirement: Discovery is cold path only, Requirement: Discovery is read-only, Requirement: Discovery types follow the serialization contract, Requirement: Initial scan builds the run tree, Requirement: Inotify keeps the tree live (+28 more)

### Community 111 - "ApplicationImplState"
Cohesion: 0.03
Nodes (34): ApplicationConsumerSet, impl_, ApplicationImpl<Policy>::ApplicationImpl(), ApplicationImpl<Policy>::channel_config(), ApplicationImpl<Policy>::drain_inputs(), ApplicationImpl<Policy>::has_diagnostics(), ApplicationImpl<Policy>::help_requested(), ApplicationImpl<Policy>::initialized() (+26 more)

### Community 112 - "payload_decoder.cpp"
Cohesion: 0.26
Nodes (13): base64(), decode_field(), decode_json(), decode_payload(), decode_pod_fields(), decode_scalar(), encoding_supported(), integer_size_ok() (+5 more)

### Community 113 - "ServiceName"
Cohesion: 0.04
Nodes (31): ServiceName, inner_, std::formatter<nexigen::com::ServiceName>, to_string(), make_subscriber(), PublisherCursor, last_sequence, publisher_id (+23 more)

### Community 114 - "Requirement: Suite manifest is validated before launch"
Cohesion: 0.06
Nodes (32): ADDED Requirements, MODIFIED Requirements, Requirement: Identifier uniqueness is scoped to the suite, Requirement: Manifest launch settings reach each child, Requirement: Suite manifest has a fixed schema, Requirement: Suite manifest is validated before launch, Scenario: Another suite may reuse the identifier, Scenario: Arguments are passed exactly (+24 more)

### Community 115 - "SyncPayload"
Cohesion: 0.03
Nodes (56): EventCallback, owner, Timing, e2e_latency_ns, ipc_latency_ns, late, max_latency_ns, SyncChannelConfig (+48 more)

### Community 117 - "ADDED Requirements"
Cohesion: 0.06
Nodes (35): ADDED Requirements, Purpose, Requirement: HTTP listener is loopback by default, Requirement: HTTP parsing and errors are bounded, Requirement: HTTP serving is cold path only, Requirement: Live updates use Server-Sent Events, Requirement: Read-only JSON endpoints, Requirement: The API is observation-only (+27 more)

### Community 118 - "ADDED Requirements"
Cohesion: 0.06
Nodes (34): ADDED Requirements, Purpose, Requirement: CPU-pinned background consumer, Requirement: Drop visibility, Requirement: Dynamic runtime control, Requirement: Per-thread shard ownership, Requirement: Pre-allocated provider memory, Requirement: Provider and tracer factory hierarchy (+26 more)

### Community 119 - "HistoryWriter"
Cohesion: 0.09
Nodes (11): build_history_line(), HistoryWriter, bytes_, fd_, max_bytes_, path_, drain_frames(), flush_interval_of() (+3 more)

### Community 120 - "Requirements"
Cohesion: 0.05
Nodes (40): logging/log-daemon Specification, Purpose, Requirement: Daemon formats a final JSON line, Requirement: Daemon opens the log service with the shared capacity options, Requirement: Daemon reports storage failures, Requirement: Daemon subscribes and drains log frames, Requirement: Daemon writes to disk with rotation, Requirement: LogDaemon configuration (+32 more)

### Community 121 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 122 - "ComControlHost"
Cohesion: 0.05
Nodes (28): RecoveryAdmissionFn, ComControlHost, client_, has_machine_group_, health_event_, identity_, initial_machine_result_, initial_machine_settled_ (+20 more)

### Community 124 - "MODIFIED Requirements"
Cohesion: 0.04
Nodes (47): ADDED Requirements, MODIFIED Requirements, REMOVED Requirements, Requirement: App exposes logger, metric and tracer factories, Requirement: App owns infrastructure through a CRTP contract, Requirement: App stop reason is serializable, Requirement: Current accessor is non-owning, Requirement: Heap-only infrastructure factory (+39 more)

### Community 125 - "ADDED Requirements"
Cohesion: 0.06
Nodes (33): ADDED Requirements, Purpose, Requirement: Driver and cleanup scripts run and reset the scenario, Requirement: Impact policy produces the documented timeline, Requirement: Roles and failure modes are environment-driven, Requirement: Settings drive launch through the command line, Requirement: Single configurable suite application executable, Requirement: Suite manifest exercises all three impact levels (+25 more)

### Community 126 - "ADDED Requirements"
Cohesion: 0.04
Nodes (46): ADDED Requirements, Purpose, Requirement: COM-free storage boundary, Requirement: Crash recovery, Requirement: Embedded schema and channel registry, Requirement: Preallocated allocation-free write path, Requirement: Record framing and CRC-32C, Requirement: Rotation and retention (+38 more)

### Community 127 - "tracing/sinks_test.cpp"
Cohesion: 0.10
Nodes (31): 1. Decomposition pattern (all files), D1 — Use existing public fault surfaces, not production seams, D2 — Test helper refactors stay under `tests/tracing/`, D3 — Keep cases deterministic and Linux-scoped, Decisions, read_file(), test_trace_writer_escape_matrix(), capture_console() (+23 more)

### Community 128 - "Requirements"
Cohesion: 0.05
Nodes (40): core/spsc-ring-buffer Specification, Purpose, Requirement: Allocation-free and lock-free operation, Requirement: Cross-thread visibility of transferred elements, Requirement: Example diagnostic formatting, Requirement: First-in/first-out ordering and element integrity, Requirement: Fixed-capacity queue declared at compile time, Requirement: Full capacity is usable and empty is distinguishable from full (+32 more)

### Community 129 - "Requirements"
Cohesion: 0.06
Nodes (33): examples/suite-demo Specification, Purpose, Requirement: Driver and cleanup scripts run and reset the scenario, Requirement: Impact policy produces the documented timeline, Requirement: Roles and failure modes are environment-driven, Requirement: Settings drive launch through the command line, Requirement: Single configurable suite application executable, Requirement: Suite manifest exercises all three impact levels (+25 more)

### Community 130 - "execution_manager_logging.cpp"
Cohesion: 0.05
Nodes (61): Unreleased — docs-desync-sync, Pilot classification: `metrics` (9 headers), Ключевые типы, Диагностика, 15. Failure model, 5. Concurrency: 33 shards instead of a mutex, 15. Модель ошибок, 5. Конкурентность: 33 шарда вместо мьютекса (+53 more)

### Community 131 - "CanOpenDecoder"
Cohesion: 0.04
Nodes (39): CanOpenDecoder, dictionaries_, registry_, runtimes_, CompletedWrite, index, size, subindex (+31 more)

### Community 132 - "ExponentialHistogram"
Cohesion: 0.04
Nodes (57): bucket_lower_edge(), exponential_index(), ExponentialBank, base_index, buckets, count, effective_scale, maximum (+49 more)

### Community 133 - "metric_provider_test.cpp"
Cohesion: 0.06
Nodes (51): `metrics/metric-provider`, 5. tests/metrics/metrics_test.cpp, failed_with(), metrics_fail_affinity(), read_repo_file(), repo_source_path(), same_cpu_set(), test_capacity_limits() (+43 more)

### Community 134 - "CanViewChannel"
Cohesion: 0.03
Nodes (68): Requirement: Viewer vocabulary is diagnosable and serializable, Scenario: Channel configuration, Scenario: Overwrite key, Scenario: Record and gap enums, Scenario: View and time enums, Requirement: Viewer vocabulary is diagnosable and serializable, Scenario: Channel configuration, Scenario: Overwrite key (+60 more)

### Community 135 - "CustomRecWriter"
Cohesion: 0.11
Nodes (16): CountingSink, bytes_, FileSink::file_size(), FileSink::flush(), FileSink, bytes_, fd_, main() (+8 more)

### Community 136 - "CaptureThread"
Cohesion: 0.04
Nodes (30): CaptureThread, active_channels_, bus_idle_, channels_, driver_drops_, duplicates_, failed_channels_, hardware_gaps_ (+22 more)

### Community 137 - "ADDED Requirements"
Cohesion: 0.06
Nodes (32): ADDED Requirements, Purpose, Requirement: Deferred worker start, Requirement: Periodic snapshot delivery and collection period, Requirement: Worker diagnostics, Requirement: Worker logger binding, Requirement: Worker logger rebinding contract, Requirement: Worker shutdown (+24 more)

### Community 138 - "Requirements"
Cohesion: 0.06
Nodes (33): chrono/worker Specification, Purpose, Requirement: Deferred worker start, Requirement: Periodic snapshot delivery and collection period, Requirement: Worker diagnostics, Requirement: Worker logger binding, Requirement: Worker logger rebinding contract, Requirement: Worker shutdown (+25 more)

### Community 139 - "AppSettingsPaths"
Cohesion: 0.02
Nodes (92): AppSettingsPaths, application, chrono, logging, metrics, supervision, tracing, to_string() (+84 more)

### Community 141 - "TelemetryCoreImpl"
Cohesion: 0.10
Nodes (13): CommandLineOptions, TelemetryCore<Policy, TracerCapacity, TracerThreads>::initialize(), TelemetryCore<Policy, TracerCapacity, TracerThreads>::TelemetryCore(), TelemetryCoreImpl, diagnostics_, logger_ready_, metrics_sink_, owner_ (+5 more)

### Community 142 - "LogFrame"
Cohesion: 0.02
Nodes (107): Composite и Null, Shared memory: LogFrame, Консоль, Куда уходят записи, Файл, Инструменты, Как читать дальше, Карта модулей (+99 more)

### Community 143 - "Requirements"
Cohesion: 0.29
Nodes (6): Purpose, recorder/raw-storage Specification, Requirement: Safe session identifiers and paths, Requirements, Scenario: Traversal is rejected, Scenario: Valid nested layout is created

### Community 144 - "ADDED Requirements"
Cohesion: 0.06
Nodes (31): ADDED Requirements, Purpose, Requirement: Chrono sink concept, Requirement: Composite chrono sink fan-out, Requirement: Console chrono sink, Requirement: File sink configuration serialization, Requirement: JSON-file chrono sink, Requirement: Null chrono sink (+23 more)

### Community 145 - "ADDED Requirements"
Cohesion: 0.06
Nodes (31): ADDED Requirements, Purpose, Requirement: Identity and resolved paths are serializable, Requirement: Identity validation rejects unsafe values, Requirement: Instance directory is derived when not supplied, Requirement: Invalid identity fails path resolution, Requirement: Run identity is read from a fixed environment contract, Requirement: Sink paths resolve from settings, then instance identity (+23 more)

### Community 146 - "path"
Cohesion: 0.06
Nodes (39): _artifact_rows(), check_com(), check_injection(), check_pin_failure(), main(), run(), _write_injection_fixture(), check_analyzer() (+31 more)

### Community 147 - "Requirements"
Cohesion: 0.06
Nodes (32): chrono/chrono-sink Specification, Purpose, Requirement: Chrono sink concept, Requirement: Composite chrono sink fan-out, Requirement: Console chrono sink, Requirement: File sink configuration serialization, Requirement: JSON-file chrono sink, Requirement: Null chrono sink (+24 more)

### Community 148 - "Requirements"
Cohesion: 0.10
Nodes (20): diagnostics/scoped-stopwatch Specification, Purpose, Requirement: Budget-overrun check, Requirement: Construction overloads and default-clock fallback, Requirement: Hot-path and layout guarantees, Requirement: RAII scope measurement, Requirement: ScopedStopwatch diagnostic rendering, Requirements (+12 more)

### Community 149 - "VariablePublisher"
Cohesion: 0.08
Nodes (18): make_variable_publisher(), std::formatter<nexigen::com::VariablePublisher<T, M>>, Telemetry, lost_samples_, peak_recipients_, queued_samples_, send_count_, to_string() (+10 more)

### Community 150 - "ADDED Requirements"
Cohesion: 0.06
Nodes (30): ADDED Requirements, Purpose, Requirement: ChromeTraceSink Perfetto-compatible output, Requirement: CompositeTraceSink fan-out, Requirement: ConsoleTraceSink, Requirement: JsonFileTraceSink JSONL output, Requirement: JsonFileTraceSink rotation and rate limiting, Requirement: Live sink serialization surfaces (+22 more)

### Community 151 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Collapse the enum serialization boilerplate, 2. Decompose the 14–15 CCN functions (execution_manager), 3. Decompose the manifest cluster, 4. Decompose the remaining 14s, 5. Verification, Tasks, Workflow follow-up

### Community 152 - "Requirement: Configurable subscriber buffer depth"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: Configurable subscriber buffer depth, Scenario: A full publish burst survives, Scenario: Existing zero-argument callers are unaffected, Scenario: Zero preserves the transport default, Spec Delta

### Community 154 - "ChronoWorker"
Cohesion: 0.07
Nodes (12): Body, self, ChronoWorker, config_, log_binding_, wake_cv_, wake_mutex_, worker_ (+4 more)

### Community 155 - "TimeBaseBlock"
Cohesion: 0.03
Nodes (54): ADR 0006 — Time base publication substrate and canonical scale, Alternatives considered, Consequences, Context, Decision, References, TimeBaseBlock, boot_token (+46 more)

### Community 156 - "Session"
Cohesion: 0.04
Nodes (52): attach_alive_tick(), attach_processes(), configure_realtime(), drain_claims(), is_string_option(), load_manifest(), main(), open_ack() (+44 more)

### Community 157 - "Requirements"
Cohesion: 0.04
Nodes (46): logview/views Specification, Purpose, Requirement: All and source views have distinct scopes, Requirement: Clone dialog selects copied state, Requirement: Export selection is per view with one writer, Requirement: Focus routes keyboard and inspector actions, Requirement: LIVE clone follows the shared tail, Requirement: PAUSED clone uses a bounded frozen snapshot (+38 more)

### Community 158 - "trace_daemon_test.cpp"
Cohesion: 0.09
Nodes (31): cached_thread_id(), IdGenerator, state_, next_id(), seed_input(), splitmix64(), Context, count_dumps() (+23 more)

### Community 159 - "nexigen-cpp — project analysis"
Cohesion: 0.09
Nodes (22): 0. Refresh snapshot (2026-11-04), 10. P2 completion notes (2026-11-01), 12. P4 completion notes (2026-11-01), 13. P5 completion notes (2026-11-01), 1. Metrics (2026-11-01 audit), 2. Architecture, 3. Tests and coverage, 4. Specifications and process (+14 more)

### Community 160 - "CobIdRoute"
Cohesion: 0.05
Nodes (30): D2. What moves and what stays, CobIdBinding, channel_id, dictionary, node_id, slot, CobIdRoute, broadcast (+22 more)

### Community 161 - "ServiceName"
Cohesion: 0.15
Nodes (17): EventNotifier, inner_, service_name_, std::formatter<nexigen::com::EventListener>, std::formatter<nexigen::com::EventNotifier>, create_publisher(), drain_until(), frame_for() (+9 more)

### Community 162 - "ADDED Requirements"
Cohesion: 0.08
Nodes (25): ADDED Requirements, Purpose, Requirement: Cold-path serialization of compiled modules is built once, Requirement: Complexity ceiling is enforced across the maintained source tree, Requirement: Complexity refactors preserve observable behavior and public surface, Requirement: Test suites stay within the ceiling without losing coverage, Requirement: The complexity check runs with the test suite, Scenario: A violating function fails the check (+17 more)

### Community 163 - "StateClient"
Cohesion: 0.03
Nodes (33): GroupTransition, active, attempts, deadline_ns, pending_start, request_id, requested, target_apps (+25 more)

### Community 164 - "Requirements"
Cohesion: 0.06
Nodes (33): chrono/provider Specification, Purpose, Requirement: Calibration gates issuance, Requirement: Concurrent manual triggers never interleave, Requirement: Fixed stamper bank capacity, Requirement: Manual snapshot delivery, Requirement: Provider diagnostics, Requirement: Provider shutdown (+25 more)

### Community 165 - "Requirements"
Cohesion: 0.03
Nodes (61): logging/multi-producer Specification, Purpose, Requirement: Adopted slots start from clean producer state, Requirement: Concurrent flush callers own their status, Requirement: Consumer drains every active shard, Requirement: Drop summaries are synthesized by the worker, Requirement: Flush barrier targets the accepted sequence, Requirement: Flush failures are bounded and diagnosable (+53 more)

### Community 166 - "TimeBaseResolver"
Cohesion: 0.03
Nodes (35): 5.1d Просмотр именованных видео-потоков (`nexigen-videoview`), `.nxidx`: разреженный индекс, Время как данные, Журнал, который переживает падение, Полный пример: сессия за один `main`, Сессия, которую можно открыть через год, Читатель, инвентарь и проверка, Converter (+27 more)

### Community 167 - "JsonFileMetricSinkConfig"
Cohesion: 0.07
Nodes (26): JsonFileMetricSinkConfig, app_name, append, path, std::formatter<nexigen::metrics::JsonFileMetricSinkConfig>, to_string(), ADDED Requirements, MODIFIED Requirements (+18 more)

### Community 168 - "ConsoleMetricSink"
Cohesion: 0.10
Nodes (9): ConsoleMetricSink, fd_, len_, line_, line_capacity, std::formatter<nexigen::metrics::ConsoleMetricSink>, to_string(), from_json() (+1 more)

### Community 169 - "VideoViewConfig"
Cohesion: 0.04
Nodes (45): Capabilities, Modified Capabilities, Proposal, What Changes, Why, AliasEntry, label, name (+37 more)

### Community 170 - "CpuSet"
Cohesion: 0.04
Nodes (43): Последовательность применения, The apply sequence, `CpuSet`, `ThreadApplyReport`, Types, effective_app_cpus(), background_thread_spec(), CpuSet (+35 more)

### Community 171 - "ADDED Requirements"
Cohesion: 0.07
Nodes (28): ADDED Requirements, Purpose, Requirement: Connection and error states are visible, Requirement: Run tree reflects discovery, Requirement: State panels show runner-derived details, Requirement: Stream viewer supports replay and live modes, Requirement: UI is a single embedded application, Requirement: UI is read-only (+20 more)

### Community 172 - "Requirements"
Cohesion: 0.07
Nodes (29): examples Specification, Purpose, Requirement: CTest smoke coverage for every example, Requirement: Documented example invocation, Requirement: Example execution_manager and cleanup scripts, Requirement: Example exit status reports success, Requirement: Examples pass in every supported build mode, Requirement: Optional example build (+21 more)

### Community 173 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 174 - "capture_test.cpp"
Cohesion: 0.15
Nodes (24): BusCounters, driver_drops, fallback_gaps, frames, statuses, drain_bus(), make_channel(), make_frame() (+16 more)

### Community 175 - "2. README.md sync"
Cohesion: 0.06
Nodes (50): utc_from_mono_ns(), Context, D1 — Module shape: one STATIC target `nexigen_chrono` (alias `nexigen::chrono`), D2 — Header/namespace layout: three public headers, `detail` level dropped, D3 — `std::chrono` shadowing discipline, D4 — Concurrency & memory layout of `Stamp_source` (unchanged, restated as module contract), D5 — Logging becomes a consumer of chrono, D6 — Tests: dedicated chrono suite, suites moved not duplicated (+42 more)

### Community 176 - "arena_used"
Cohesion: 0.14
Nodes (12): same_attribute(), suite_attributes(), test_attributes(), test_latency(), test_latency_calibration(), test_latency_measured_pass(), test_latency_non_x86(), test_latency_report() (+4 more)

### Community 178 - "Requirements"
Cohesion: 0.08
Nodes (25): Purpose, quality/code-structure Specification, Requirement: Cold-path serialization of compiled modules is built once, Requirement: Complexity ceiling is enforced across the maintained source tree, Requirement: Complexity refactors preserve observable behavior and public surface, Requirement: Test suites stay within the ceiling without losing coverage, Requirement: The complexity check runs with the test suite, Requirements (+17 more)

### Community 179 - "ADDED Requirements"
Cohesion: 0.09
Nodes (22): ADDED Requirements, Purpose, Requirement: Multi-threaded last-writer-wins, Requirement: Single-threaded state storage, Requirement: State read surface, Requirement: State recording surface, Requirement: State reset windows, Requirement: State serialization contract (+14 more)

### Community 180 - "Спецификация программы `nexigen-logview`"
Cohesion: 0.03
Nodes (53): 1.1 Назначение, 1.2 Область действия, 1.3 Связь с монитором CAN, 1.4 Термины, 1. Назначение и область, 3.1 `LogFrame` (входной кадр), 3.2 `IngressRecord` (передача в UI), 3.3 Виды записей (+45 more)

### Community 181 - "http_router.cpp"
Cohesion: 0.08
Nodes (46): Unreleased — hub-http-server-decompose, D1. Socket-free routing seam `src/hub/http_router.{hpp,cpp}`, D1. Routing seam `src/hub/http_router.{hpp,cpp}`, append_response(), asset_response(), Discovery, dispatch_route(), error_response() (+38 more)

### Community 182 - "ReplayThread"
Cohesion: 0.07
Nodes (14): ReplayThread::ReplayThread(), ReplayThread::stats(), ReplayThread, first_capture_, last_capture_, paused_, position_, published_ (+6 more)

### Community 183 - ".initialize"
Cohesion: 0.03
Nodes (46): Config, ConsoleLogger, to_string(), Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal (+38 more)

### Community 184 - "ADDED Requirements"
Cohesion: 0.06
Nodes (30): ADDED Requirements, Purpose, Requirement: Asynchronous wait-free JSON-lines file output, Requirement: Automatic dropped-record summary, Requirement: Background writer CPU core affinity, Requirement: Flush synchronizes the file, Requirement: Hitch-free scheduled directory rotation, Requirement: Hot-path rate limiting (+22 more)

### Community 185 - "Requirements"
Cohesion: 0.04
Nodes (44): Purpose, Requirement: A recovery notification triggers one snapshot, Requirement: A snapshot is a versioned binary record, Requirement: Complexity of decomposed functions stays within the project target, Requirement: Daemon drains spans through a blocking wait set, Requirement: Lifecycle and steady-state I/O, Requirement: Snapshot retention is bounded, Requirement: Snapshot UTC resolution requires the time base (+36 more)

### Community 186 - "DiagnosticEvent"
Cohesion: 0.04
Nodes (57): ADR 0003 — Telemetry diagnostics channel, Alternatives considered, Consequences, Context, Decision, References, Диагностика переходов, DiagnosticEvent (+49 more)

### Community 187 - "ADDED Requirements"
Cohesion: 0.05
Nodes (36): ADDED Requirements, Purpose, Requirement: App exposes logger, metric and tracer factories, Requirement: App owns infrastructure through a CRTP contract, Requirement: App stop reason is serializable, Requirement: Current accessor is non-owning, Requirement: Initialization follows a fixed order, Requirement: Run loop observes the stop request (+28 more)

### Community 188 - "Requirement: Infrastructure exposes logger, metric and tracer factories"
Cohesion: 0.10
Nodes (20): MODIFIED Requirements, Requirement: Infrastructure exposes logger, metric and tracer factories, Requirement: Shutdown is idempotent and flushes in order, Scenario: Chrono access exposes the clock service, Scenario: Chrono access requires successful initialization, Scenario: Control plane is closed after shutdown, Scenario: Double shutdown is harmless, Scenario: Every accepted record is flushed (+12 more)

### Community 189 - "CoSignal"
Cohesion: 0.04
Nodes (50): CoSignal, bits, kind, name, name_storage, raw, real, signed_value (+42 more)

### Community 190 - "PdoConfig"
Cohesion: 0.05
Nodes (32): CoNodeRuntime, count_, head_, snapshot_count, snapshots_, EdsPdoMapping, count, entries (+24 more)

### Community 191 - "ADDED Requirements"
Cohesion: 0.07
Nodes (26): ADDED Requirements, Purpose, Requirement: Automatic intra-thread parent tracking, Requirement: Cache-line-aligned span record, Requirement: Propagable span context, Requirement: Span attribute capacity bounds, Requirement: Span attribute string storage, Requirement: Trace and span identifier generation (+18 more)

### Community 192 - "Requirements"
Cohesion: 0.15
Nodes (12): metrics/metric-provider Specification, Purpose, Requirement: Harvest delivery does not hold the registry lock, Requirement: Lookup instrument by name, Requirement: Meter publication is serialized with harvesting, Requirements, Scenario: Concurrent identical get_meter hands out one meter, Scenario: Creation proceeds during sink delivery (+4 more)

### Community 193 - "Hub_options"
Cohesion: 0.07
Nodes (28): 5. nexigen-hub CLI, 6. Test decomposition, 7. Verification, Tasks, Workflow follow-up, 2. Hub CLI rename, 3. Tracing test renames and result-value finding, 4. Verification (+20 more)

### Community 194 - "TimeBaseDaemonConfig"
Cohesion: 0.02
Nodes (81): DaemonRuntimeReport, memory_locked, thread, HardwareDomainConfig, access, mode, name, nominal_hz (+73 more)

### Community 195 - "command_line.cpp"
Cohesion: 0.08
Nodes (41): 4.8 `app` — прикладной слой, CommandLineResult, CommandLineDiagnostic, message, option, to_string(), Command-line settings, add_diagnostic() (+33 more)

### Community 196 - "VariableSubscriber"
Cohesion: 0.07
Nodes (16): std::formatter<nexigen::com::VariablePayloadOptions>, to_string(), VariablePayloadOptions, max_payload_bytes, type_name, make_variable_subscriber(), std::formatter<nexigen::com::VariableSubscriber<T, M>>, Telemetry (+8 more)

### Community 197 - "TraceDaemonSession"
Cohesion: 0.07
Nodes (12): snapshot_file_name(), TraceDaemonSession, config_, interval_guard_, mlock_applied_, node_, recovery_guard_, recovery_listener_ (+4 more)

### Community 198 - "AnchorEstimator"
Cohesion: 0.06
Nodes (23): AnchorEstimator, channel_id_, context_, first_hw_ns_, first_offset_ns_, last_publish_hw_ns_, lookup_, material_jump_ns (+15 more)

### Community 199 - "metrics/latency_test.cpp"
Cohesion: 0.16
Nodes (21): Readable, Cumulative, median_ns_per_op(), now_ns(), ScopedLatencyAffinity, active_, saved_, test_latency() (+13 more)

### Community 201 - ".start_span"
Cohesion: 0.04
Nodes (39): SpanPasskey, std::formatter<nexigen::tracing::SpanPasskey>, std::formatter<nexigen::tracing::Tracer<SC, MT>>, to_json(), to_string(), Tracer, name_, provider_ (+31 more)

### Community 202 - "ADDED Requirements"
Cohesion: 0.10
Nodes (20): ADDED Requirements, Purpose, Requirement: Failed transition leaves the group Undefined, Requirement: Function Group state selects its process set, Requirement: State transition terminates, restarts, and starts processes, Requirement: Transition is single-flight and cancellable, Requirement: Transition waits are bounded per startup configuration, Scenario: Cross-group state is rejected (+12 more)

### Community 203 - "ADDED Requirements"
Cohesion: 0.08
Nodes (25): ADDED Requirements, Purpose, Requirement: Environment overrides are documented and typed, Requirement: Invalid input degrades to best effort, Requirement: Merge precedence is deterministic, Requirement: Merged settings apply to provider configuration, Requirement: Settings diagnostics are serializable, Requirement: Settings loading is cold path only (+17 more)

### Community 204 - "Requirement: Endpoint counters from the meter"
Cohesion: 0.07
Nodes (27): ADDED Requirements, Requirement: Endpoint counters from the meter, Requirement: Raw introspection subscriber, Requirement: Transport header serialization, Requirement: Transport sequence header, Scenario: Counter concurrency follows the meter, Scenario: Counters leave through the metric sink, Scenario: Counters track endpoint activity (+19 more)

### Community 205 - "VideoViewWindow"
Cohesion: 0.05
Nodes (31): test_pane_list(), pane_label(), pane_specs(), aspect_fit(), FitRect, height, width, x (+23 more)

### Community 206 - "int128.hpp"
Cohesion: 0.10
Nodes (34): UTC — это не вещь, База времени: один счётчик — все часы, Блок и seqlock, Домены и карты, Идентичность: эпоха и токен загрузки, Как измеряют масштаб, Кто имеет право писать, Почему хаб никогда не плывёт (+26 more)

### Community 207 - "Requirement: Time-base serialization"
Cohesion: 0.05
Nodes (42): ADDED Requirements, MODIFIED Requirements, Requirement: 1 Hz service snapshot, Requirement: Canonical monotonic scale, Requirement: Client attach and required domains, Requirement: Daemon configuration, Requirement: Domain coefficient row, Requirement: Hardware domain access modes (+34 more)

### Community 208 - "RecordingSink"
Cohesion: 0.09
Nodes (11): FailingFlushSink, read_file(), RecordingSink, base, count, deliverer_mask, deliverer_tid, flush_calls (+3 more)

### Community 209 - "ErrorGate"
Cohesion: 0.05
Nodes (33): `OBS-SUM` — windowed cold-path summary, EpisodeGate, active, episode_start_ns, last_code, last_error_ns, last_log_ns, logged (+25 more)

### Community 210 - "from_json"
Cohesion: 0.04
Nodes (91): `chrono` (`+74` kills, baseline 185/304 → 259/304 = 85.2), device_domain_id(), load_chrono_settings(), test_policy_diagnostics(), read_all(), RecordingClockLogger, messages, test_chrono_worker_thread_settings() (+83 more)

### Community 211 - "ADDED Requirements"
Cohesion: 0.05
Nodes (39): ADDED Requirements, Purpose, Requirement: Every nexigen target maps to exactly one module, Requirement: Existing mismatches are recorded in a dated, shrink-only baseline, Requirement: Included modules must be linked, Requirement: Links respect the rank table, Requirement: Reachability starts from all of a module's targets and continues through primary targets, Requirement: The check models the all-options-enabled configuration (+31 more)

### Community 212 - "Requirements"
Cohesion: 0.10
Nodes (20): exec/function-group-state Specification, Purpose, Requirement: Failed transition leaves the group Undefined, Requirement: Function Group state selects its process set, Requirement: State transition terminates, restarts, and starts processes, Requirement: Transition is single-flight and cancellable, Requirement: Transition waits are bounded per startup configuration, Requirements (+12 more)

### Community 213 - "bench_types.cpp"
Cohesion: 0.13
Nodes (29): apply_help(), apply_iterations(), apply_keep(), apply_mode(), apply_no_chunk_crc(), apply_out(), apply_seconds(), apply_sink() (+21 more)

### Community 214 - "CanErrorFlags"
Cohesion: 0.03
Nodes (54): ADR 0040 — CAN wire vocabulary in a rank-1 `wire` module, Baseline (2026-12-14), Consequences, Context, D1. `wire`, rank 1, namespace `nexigen::wire::can`, D2. Membership criterion: plain wire vocabulary only, D3. Binary layout and historical wire identity are contracts, D4. No alias, no shim (+46 more)

### Community 215 - "canview_views_ui.cpp"
Cohesion: 0.05
Nodes (68): Unreleased — canview-window-decompose, ADR 0054 — Canview GUI window decomposition into private UI modules, Context and baseline, D1. Private shared state and declarations, D2. Domain module map and measurements, D3. `load_decoded` complexity split, D5. Shared UI extraction remains deferred, Decision (+60 more)

### Community 216 - "ADDED Requirements"
Cohesion: 0.08
Nodes (24): ADDED Requirements, Purpose, Requirement: Allocation-free and lock-free operation, Requirement: Cross-thread visibility of transferred elements, Requirement: First-in/first-out ordering and element integrity, Requirement: Fixed-capacity queue declared at compile time, Requirement: Full capacity is usable and empty is distinguishable from full, Requirement: Non-blocking push and pop with classified outcomes (+16 more)

### Community 217 - "MODIFIED Requirements"
Cohesion: 0.08
Nodes (24): ADDED Requirements, MODIFIED Requirements, Requirement: Asynchronous wait-free JSON-lines file output, Requirement: Automatic dropped-record summary, Requirement: File logger vocabulary diagnostic strings, Requirement: Hot-path rate limiting, Requirement: Rotation schedule vocabulary, Requirement: Strict JSON record schema (+16 more)

### Community 218 - "ADDED Requirements"
Cohesion: 0.08
Nodes (24): ADDED Requirements, Purpose, Requirement: Counter and gauge example, Requirement: Descriptive statistics example, Requirement: Histogram example, Requirement: Metrics example targets, Requirement: Provider and sink pipeline example, Scenario: Background harvesting honors interval and affinity (+16 more)

### Community 219 - "FrameHandoff"
Cohesion: 0.03
Nodes (43): LiveCaptureThread::stats(), LiveCaptureThread, config_, config_codec_, config_height_, config_width_, decode_rejections_, frames_decoded_ (+35 more)

### Community 220 - "StatusSnapshot"
Cohesion: 0.05
Nodes (35): StatusSnapshot::to_string(), StatusSnapshot, active_channels, bus_idle, driver_drops, duplicates, eco, eco_reason (+27 more)

### Community 221 - "Requirement: Affinity failures are non-fatal warnings"
Cohesion: 0.08
Nodes (24): MODIFIED Requirements, Requirement: Affinity failures are non-fatal warnings, Requirement: Global logging settings supply operational fields, Requirement: Manifest configures runner thread affinity, Requirement: Suite metadata preserves runner affinity, Scenario: Applications are not affected by a failed pin, Scenario: Applications keep their own affinity, Scenario: Control thread is pinned (+16 more)

### Community 222 - "Requirements"
Cohesion: 0.06
Nodes (32): logging/log-record Specification, Purpose, Requirement: Cached thread identity, Requirement: Consumer-side rendering of packed records, Requirement: Deferred type-erased argument formatting, Requirement: Fixed-size trivially-copyable record, Requirement: Hot-path latency budget, Requirement: LogRecord diagnostic string (+24 more)

### Community 223 - "Requirements"
Cohesion: 0.08
Nodes (24): metrics/examples Specification, Purpose, Requirement: Counter and gauge example, Requirement: Descriptive statistics example, Requirement: Histogram example, Requirement: Metrics example targets, Requirement: Provider and sink pipeline example, Requirements (+16 more)

### Community 224 - "VisibleIndex"
Cohesion: 0.04
Nodes (32): RecordSource, SnapshotSource::head(), SnapshotSource::tail(), SnapshotRecord, co_map_epoch, co_node_index, delta_same_id_ns, message (+24 more)

### Community 225 - "test_scoped_span"
Cohesion: 0.34
Nodes (18): test_scoped_span(), test_scoped_span_alloc_free(), test_scoped_span_attribute_bounds(), test_scoped_span_context(), test_scoped_span_control_flips(), test_scoped_span_cross_thread(), test_scoped_span_depth_overflow(), test_scoped_span_disabled_short_circuit() (+10 more)

### Community 227 - "EdsObject"
Cohesion: 0.08
Nodes (38): 1. Injection model, 2. Hot and cold rules, 4. Deferred CANopen span and PHM correlation points, 5. Checklist for a new module, 6. References, Observability embedding, EdsDiagnostic, line (+30 more)

### Community 228 - "VirtualChannel"
Cohesion: 0.12
Nodes (22): append_message(), ChannelList, heartbeat_loop(), loopback(), main(), now_ns(), Policy, publish() (+14 more)

### Community 230 - "ADDED Requirements"
Cohesion: 0.11
Nodes (17): ADDED Requirements, Purpose, Requirement: Asynchronous wait-free console output, Requirement: Bounded single-producer contract, Requirement: Console line content, Requirement: Flush drains asynchronously-accepted records, Requirement: Stream routing by severity, Scenario: Contract is stated on the type (+9 more)

### Community 232 - "PaneSpec"
Cohesion: 0.03
Nodes (78): D1. Shared GUI-free pane descriptor, D3. Shared process CPU-time sampling, D4. Viewer UI inventory decisions, Decision, 10. Reuse map, 11. Unification checkpoint (after both monitors are stable), 1. Non-negotiables, 2. Step 0 — OpenSpec change with a function inventory (+70 more)

### Community 233 - "VariableSampleMut"
Cohesion: 0.05
Nodes (22): Форма лог-сервиса — общий контракт, Ipc, Node, inner_, std::formatter<nexigen::com::Node>, to_string(), SampleMut, inner_ (+14 more)

### Community 234 - "nexigen-export/main.cpp"
Cohesion: 0.04
Nodes (84): SessionReader, VideoCheck, ok, reader, apply_time_base(), apply_value_option(), copy_typed(), declared_domain_id() (+76 more)

### Community 235 - "CanDriverCapabilities"
Cohesion: 0.03
Nodes (49): CanDriverCapabilities, batch_submission, error_frames, hardware_sequence, hardware_timestamps, heartbeats, max_channels, overload_frames (+41 more)

### Community 236 - "Requirements"
Cohesion: 0.06
Nodes (35): phm/recovery Specification, Purpose, Requirement: Fault log record integrity, Requirement: Fault storage, Requirement: Local process recovery, Requirement: Missing acknowledgement escalates to the watchdog, Requirement: Recovery action vocabulary, Requirement: Recovery diagnostics (+27 more)

### Community 237 - "check_docs_links.py"
Cohesion: 0.04
Nodes (48): Unreleased — docs-drift-recursive-safety, _canonical_value(), _is_ignored(), main(), read(), active_documents(), Allowlist, clean_path_token() (+40 more)

### Community 238 - "measure_header_cost.py"
Cohesion: 0.06
Nodes (38): main(), run(), _semantic_flags(), build_rows(), choose_entry(), collect_measurements(), compile_flags(), compile_once() (+30 more)

### Community 239 - "CanRecordView"
Cohesion: 0.06
Nodes (32): CanRecordView, co_map_epoch, co_node_index, delta_same_id_ns, message, meta, no_node, seq (+24 more)

### Community 240 - "BestMedians"
Cohesion: 0.12
Nodes (20): heap_in_use(), LogFrame256, bytes, main(), measure_direct_pass(), measure_worker_path(), place_benchmark_threads(), Placement (+12 more)

### Community 241 - "RecoveryOutcome"
Cohesion: 0.18
Nodes (11): Entry, name, value, EnumTraits<nexigen::contracts::RecoveryOutcome>, entries, from_string(), RecoveryOutcome, Accepted (+3 more)

### Community 242 - "Requirements"
Cohesion: 0.05
Nodes (36): metrics/metrics-daemon Specification, Purpose, Requirement: Aggregation capacity is explicit, Requirement: Daemon aggregates the latest record per metric, Requirement: Daemon renders Prometheus text exposition, Requirement: Daemon serves GET /metrics over HTTP, Requirement: Daemon subscribes and drains frames without polling, Requirement: Daemon writes a quota-bounded JSON-lines history (+28 more)

### Community 243 - "Requirements"
Cohesion: 0.05
Nodes (36): logging/composite-logger Specification, Purpose, Requirement: Composite aggregates diagnostic snapshots, Requirement: Composite exposes aggregated diagnostics, Requirement: Composite logger diagnostic string, Requirement: Level control propagation, Requirement: Meter binding fans out to every member, Requirement: Meter binding keeps the first member failure (+28 more)

### Community 244 - "StateManager"
Cohesion: 0.04
Nodes (41): Binding, group_index, machine, LsmRuntime, bindings_, manager_, sink_, std::formatter<nexigen::sm::LsmRuntime> (+33 more)

### Community 245 - "ShardPool"
Cohesion: 0.03
Nodes (52): ExhaustedCell, pad_, slot_exhausted, slot_exhausted_pending, RegistrationCell, active, pad_, RegistryGuard (+44 more)

### Community 246 - "Measurement"
Cohesion: 0.09
Nodes (23): finalize_result(), heap_in_use(), init_result(), measure(), Measurement, cpu_process_ns, cpu_thread_ns, heap_bytes (+15 more)

### Community 247 - "ServiceFlags"
Cohesion: 0.03
Nodes (50): Entry, name, value, EnumTraits<nexigen::chrono::ServiceFlag>, entries, from_string(), operator|(), ServiceFlag (+42 more)

### Community 248 - "CanViewConfig"
Cohesion: 0.05
Nodes (36): Context, D1 — Split everything to <= 12, no allowlist, D3 — Apply the three logview-proven patterns, in area order, D4 — Mean close-out beyond the D2 inventory, D5 — No new concurrent or atomic state, Decisions, Design, Goals / Non-Goals (+28 more)

### Community 249 - "EmLifecycleState"
Cohesion: 0.04
Nodes (47): Capabilities, `phm`: здоровье и восстановление, Recovery, Идентичность, Ключевые типы, Контракты и границы, Ответственность, Отказы (+39 more)

### Community 250 - "ProcessLifecycleEvent"
Cohesion: 0.05
Nodes (37): Entry, name, value, EnumTraits<nexigen::exec::ProcessLifecycleState>, entries, from_string(), ProcessLifecycleEvent, app (+29 more)

### Community 251 - "ADDED Requirements"
Cohesion: 0.09
Nodes (21): ADDED Requirements, Purpose, Requirement: Invalid sink configuration degrades to best effort, Requirement: Metrics and tracing settings carry a sink member, Requirement: Sink configuration is part of settings serialization, Requirement: Sink fields merge with documented precedence, Requirement: Sink objects read the existing file-sink keys, Scenario: Absent local sink field inherits global (+13 more)

### Community 252 - "ADDED Requirements"
Cohesion: 0.09
Nodes (21): ADDED Requirements, Purpose, Requirement: exit.json captures exit metadata, Requirement: Generated settings contain absolute sink paths, Requirement: Instance directory layout is deterministic, Requirement: Lifecycle is cold path only, Requirement: resource.json and exit.json are serializable, Requirement: resource.json captures start-time metadata (+13 more)

### Community 253 - "ADDED Requirements"
Cohesion: 0.09
Nodes (21): ADDED Requirements, Purpose, Requirement: Child is launched under a new process group, Requirement: Idle timeout terminates the child, Requirement: Process supervision is I/O-only on cold paths, Requirement: Status reports lifecycle state, Requirement: Stdout and stderr are captured to files, Requirement: Stop delivers SIGTERM then SIGKILL on timeout (+13 more)

### Community 254 - "FixedWriter"
Cohesion: 0.10
Nodes (15): FixedWriter, buf_, cap_, hex_digits, len_, append_attribute_value(), D3. Prometheus renderer switches integer formatting to `std::to_chars`, 4. Decompose `write_record_line` (+7 more)

### Community 255 - "draw_splash"
Cohesion: 0.05
Nodes (46): One shared layer for the desktop viewers, Unreleased — viewer-common, ADR 0027 — The shared viewer layer (`tools/viewer-common`), Alternatives considered, Baseline, Consequences, Context, D1. Location and targets (+38 more)

### Community 256 - "metrics.cpp"
Cohesion: 0.10
Nodes (27): main(), build_type(), collect_metadata(), compute_stats(), TscClock::calibrate(), TscClock::now(), filesystem_name(), kernel_name() (+19 more)

### Community 257 - "LogViewConfig"
Cohesion: 0.04
Nodes (61): 1. View model and shared history, 2. Clone and frozen snapshot, 3. Dock-window UI, 4. Persistence and export, 5. Verification, 6. Documentation and release gates, Tasks, Workflow follow-up (+53 more)

### Community 258 - "Requirements"
Cohesion: 0.05
Nodes (36): core/result Specification, Purpose, Requirement: Compile-time error code naming, Requirement: Error code catalogue, Requirement: ErrorCode JSON serialization, Requirement: ErrorCode name parsing, Requirement: Hot-path safety of the error model, Requirement: Result value-or-error type (+28 more)

### Community 259 - "Requirements"
Cohesion: 0.15
Nodes (12): hw/can/viewer Specification, Purpose, Requirement: CANopen nodes filter by channel and node, Requirement: Clones freeze a bounded snapshot, Requirement: View counts are bounded, Requirements, Scenario: Clone clipping, Scenario: Ninth LIVE view (+4 more)

### Community 260 - "RecoveryClient"
Cohesion: 0.03
Nodes (59): 4.11 `phm` — здоровье и восстановление (gate), 4.3c `contracts` — общая лексика состояний и recovery, Entry, name, value, EnumTraits<nexigen::contracts::RecoveryAction>, entries, from_string() (+51 more)

### Community 261 - "function_group_registry.cpp"
Cohesion: 0.15
Nodes (19): FunctionGroupRegistry::apps_in_state(), FunctionGroupRegistry::bound_apps(), FunctionGroupRegistry::command_of(), FunctionGroupRegistry::command_vector(), FunctionGroupRegistry::config_of(), FunctionGroupRegistry::find_group(), FunctionGroupRegistry::group_count(), FunctionGroupRegistry::group_name() (+11 more)

### Community 262 - "ex_app_cli_settings.cpp"
Cohesion: 0.10
Nodes (32): artifact_present(), ArtifactCounts, metric_batches, parent_edges, span_kinds, trace_ids, CliCounter, CliGauge (+24 more)

### Community 263 - ".ok"
Cohesion: 0.08
Nodes (21): D7 — One `FixedWriter`, one settings-io helper, metrics/metric-sinks delta spec, MODIFIED Requirements, Requirement: JSON-lines file sink, Scenario: Batch becomes one JSON line, Scenario: Flush persists pending data, Scenario: JSON strings are escaped, Scenario: Multiple batches append (+13 more)

### Community 265 - "recorder_format.cpp"
Cohesion: 0.07
Nodes (37): ChannelDeclare::to_string(), ChannelDeclare::validate(), DatasetField::to_string(), DatasetInfo::to_string(), DatasetSegmentInfo::to_string(), ExportSelection::to_string(), from_json(), GapMarkerPayload::to_string() (+29 more)

### Community 266 - "Requirement: Consumer waiting and multiplexing"
Cohesion: 0.25
Nodes (8): Requirement: Consumer waiting and multiplexing, Scenario: Capacity is fixed, Scenario: Consumer modes are exclusive, Scenario: Idle wait does not spin, Scenario: Set wakes on any consumer, Scenario: Single consumer waits without a timeout, Scenario: Timeout is a normal outcome, Scenario: Wake-up interrupts the wait

### Community 267 - "StartArgs"
Cohesion: 0.06
Nodes (35): Capabilities, Impact, Proposal, What Changes, Why, 1. Execution-manager CLI renames, scan_start_value(), StartArgs (+27 more)

### Community 268 - "Requirement: Event header and timestamp provenance"
Cohesion: 0.12
Nodes (16): MODIFIED Requirements, Requirement: Event header and timestamp provenance, Requirement: Event production and publish outcome, Scenario: Application code travels with the header, Scenario: Canonical projection is optional, Scenario: Empty payload is published, Scenario: Failed send does not consume a sequence, Scenario: Hardware metadata is preserved (+8 more)

### Community 269 - "MODIFIED Requirements"
Cohesion: 0.03
Nodes (58): MODIFIED Requirements, RENAMED Requirements, Requirement: Command-line options initialize the telemetry core, Requirement: Heap-only telemetry core factory, Requirement: Help is rejected as an initialization input, Requirement: Initialization follows a fixed order, Requirement: Logger self-metrics are bound after the metric provider starts, Requirement: Run loop observes the stop request (+50 more)

### Community 270 - "Requirements"
Cohesion: 0.05
Nodes (39): hw/can/transport Specification, Purpose, Requirement: Application identity is mandatory on the data plane, Requirement: Channel binding is validated on both sides, Requirement: Every channel has three data-plane services, Requirement: Packet boundaries and ordering are explicit, Requirement: Queues and loss are bounded and observable, Requirement: Status carries channel health (+31 more)

### Community 271 - "Decisions"
Cohesion: 0.18
Nodes (10): Context, D1. Scope each row with its absolute record number, D2. Hover tooltip and row context menu, D3. Ctrl+C priority, D4. Performance and allocation, D5. Verification, Decisions, Design (+2 more)

### Community 272 - "ADDED Requirements"
Cohesion: 0.10
Nodes (20): ADDED Requirements, Purpose, Requirement: CTest smoke coverage for every example, Requirement: Documented example invocation, Requirement: Example exit status reports success, Requirement: Examples pass in every supported build mode, Requirement: Optional example build, Requirement: Runnable example catalogue (+12 more)

### Community 273 - "ADDED Requirements"
Cohesion: 0.10
Nodes (20): ADDED Requirements, Purpose, Requirement: Chrono settings carry a sink configuration, Requirement: Invalid sink configuration degrades to best effort, Requirement: Sink configuration is part of chrono settings serialization, Requirement: Sink fields merge with documented precedence, Scenario: Absent local sink field inherits global, Scenario: Absent sink block leaves an unconfigured sink (+12 more)

### Community 274 - "nexigen::metrics Guide"
Cohesion: 0.10
Nodes (19): Порядок инициализации и остановки, Один такт, 7. Real-time checklist, Requirement: Shutdown is idempotent and flushes in order, Scenario: Double shutdown is harmless, Scenario: Every accepted record is flushed, Scenario: Logger is quiesced last, Scenario: Quiescence failures reach the log (+11 more)

### Community 275 - "Requirement: Malformed requests are rejected consistently"
Cohesion: 0.10
Nodes (20): ADDED Requirements, Requirement: Control-plane refresh failures are reported, Requirement: Malformed requests are rejected consistently, Requirement: Request headers are matched case-insensitively, Scenario: A failing refresh does not stop serving, Scenario: A similarly named header is not used, Scenario: Header whitespace is tolerated, Scenario: HTTP version is unsupported (+12 more)

### Community 276 - "Requirements"
Cohesion: 0.10
Nodes (20): chrono/stamp-source Specification, Purpose, Requirement: Calibrated monotonic stamp source, Requirement: Monotonic-to-UTC conversion, Requirement: Stamp source calibration contract, Requirement: Stamp source diagnostic string, Requirement: Stamp source dump content, Requirement: UTC offset snapshot calibration (+12 more)

### Community 277 - "Requirements"
Cohesion: 0.10
Nodes (20): chrono/timestamp Specification, Purpose, Requirement: Hot-path safety of timestamps, Requirement: Monotonic clock sourcing, Requirement: Nanosecond timestamp value type, Requirement: Timestamp arithmetic, Requirement: Timestamp diagnostic string, Requirements (+12 more)

### Community 278 - "suite_control.cpp"
Cohesion: 0.06
Nodes (41): read_json_into(), Context, Decisions, Design, Goals / Non-Goals, Migration Plan, Open Questions, Risks / Trade-offs (+33 more)

### Community 279 - "iceoryx2_logger_test.cpp"
Cohesion: 0.03
Nodes (67): D1 — Add a real-daemon e2e test before fixing, RegistrationFailure::to_string(), find_file(), NoBindLogger, policy_identity(), read_file(), test_console_policy_rejects_excess_capacity(), test_file_policy_rejects_invalid_settings() (+59 more)

### Community 280 - "Appender"
Cohesion: 0.19
Nodes (17): copy_name(), view_name(), Appender, cap, ok, out, used, emit_bucket() (+9 more)

### Community 281 - "Requirement: Long and short option forms are supported"
Cohesion: 0.05
Nodes (42): ADDED Requirements, MODIFIED Requirements, REMOVED Requirements, Requirement: At least one settings directory is required, Requirement: CLI log level overrides loaded settings, Requirement: Fixed file names produce the four settings locations, Requirement: Fixed file names produce the four settings pairs, Requirement: Global and local directory shapes are validated (+34 more)

### Community 283 - "com_e2e_test.cpp"
Cohesion: 0.07
Nodes (22): e2e_bytes(), E2eAck, value, E2eBlob256, bytes, E2eBlob64, bytes, E2eCommand (+14 more)

### Community 284 - "ADR 0059: Compile surface wave 3 — out-of-line inline diagnostic JSON delegation"
Cohesion: 0.18
Nodes (10): ADR 0059: Compile surface wave 3 — out-of-line inline diagnostic JSON delegation, Context, D2. Tracing — compiled enum and diagnostic-template helpers, Decision, Recorded evidence, Rejected alternatives, Residual exec/hub audit (task 3.4), Residual keepers and floor (+2 more)

### Community 285 - "EmcyEvent"
Cohesion: 0.06
Nodes (26): EdsParser, EmcyEvent, error_code, error_register, max_producer_data, node_id, producer_data, producer_size (+18 more)

### Community 286 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 287 - "Requirements"
Cohesion: 0.08
Nodes (25): metrics/policy-enums Specification, Purpose, Requirement: Constexpr policy names, Requirement: Non-throwing policy JSON serialization, Requirement: Policy enum formatting, Requirement: Public type diagnostic strings, Requirement: Public type formatting, Requirement: Public type JSON serialization (+17 more)

### Community 288 - "Requirements"
Cohesion: 0.05
Nodes (41): Purpose, Requirement: Consumer and runner headers are declaration surfaces with installed definitions support, Requirement: Consumer endpoint and set attachment, Requirement: Consumer limits and multi-channel operation, Requirement: Late-event classification, Requirement: Logical phase continuity, Requirement: Phase handler dispatch, Requirement: Synchronization watchdog (+33 more)

### Community 289 - "canview_modals_ui.cpp"
Cohesion: 0.04
Nodes (50): One-time layout migration, 2. View-tab UI, Capabilities, Impact, Proposal, What Changes, Why, apply_rename() (+42 more)

### Community 290 - "CoSummaryRing"
Cohesion: 0.04
Nodes (41): D3. The decoder takes frame primitives, not a viewer record view, ADR 0029 — `canmon` gains an opt-in CANopen decode mode, Baseline, Consequences, Context, D1. The options live in the shared parser behind a capability flag, D2. Startup is fail-fast and happens before the bus opens, D3. Live decode uses `decode()` after the filters (+33 more)

### Community 291 - "Requirements"
Cohesion: 0.04
Nodes (46): hw/can/bus Specification, Purpose, Requirement: Bus-idle heartbeats are first-class messages, Requirement: CAN batches preserve message identity, Requirement: CAN vocabulary is serializable, Requirement: Channel state and error counters are observable, Requirement: Channels have unique names and bounded configuration, Requirement: Every ISO-11898 frame kind is explicit (+38 more)

### Community 292 - "main"
Cohesion: 0.10
Nodes (56): `com/event-system`, main(), make_channel_pair(), make_name(), check_two_publisher_service(), test_allocation_free_hot_paths(), test_application_code_travels_with_header(), test_canonical_projection_optional() (+48 more)

### Community 293 - "app_runtime_test.cpp"
Cohesion: 0.05
Nodes (74): D1. COM `app` closes with existing app/COM tests, args(), capture_stdout(), group_payload(), main(), make_event_producer(), make_group_state_field(), observe_runtime_output() (+66 more)

### Community 294 - "ADDED Requirements"
Cohesion: 0.05
Nodes (37): ADDED Requirements, Purpose, Requirement: Generator epochs and restart, Requirement: Generator observability, Requirement: Generator operational limits, Requirement: Hybrid absolute wait, Requirement: Overrun handling, Requirement: Phase publication (+29 more)

### Community 295 - "opsx-onboard.md"
Cohesion: 0.10
Nodes (19): Codebase Analysis, Graceful Exit Handling, Guardrails, Phase 10: Archive, Phase 11: Recap & Next Steps, Phase 1: Welcome, Phase 2: Task Selection, Phase 3: Explore Demo (+11 more)

### Community 296 - "openspec-onboard/SKILL.md"
Cohesion: 0.10
Nodes (19): Codebase Analysis, Graceful Exit Handling, Guardrails, Phase 10: Archive, Phase 11: Recap & Next Steps, Phase 1: Welcome, Phase 2: Task Selection, Phase 3: Explore Demo (+11 more)

### Community 297 - "MODIFIED Requirements"
Cohesion: 0.10
Nodes (19): MODIFIED Requirements, Requirement: Consumer drains every active shard, Requirement: Pre-allocated per-thread shard array, Requirement: Sharded drop accounting without contention, Requirement: Slot exhaustion drops instead of blocking, Requirement: Thread-local slot registration, Scenario: All threads' records reach the sink, Scenario: Each shard keeps SPSC wait-free layout (+11 more)

### Community 298 - "ex_suite_app.cpp"
Cohesion: 0.08
Nodes (27): DemoConfig, abort_after_s, exit_after_s, role, run_forever, worker_seconds, DemoRole, Degrade (+19 more)

### Community 299 - "Requirements"
Cohesion: 0.05
Nodes (41): logging/logger-concept Specification, Purpose, Requirement: Async loggers expose flush failure diagnostics, Requirement: Concrete async loggers expose one config initializer, Requirement: Convenience methods carry call-site location, Requirement: Diagnostic strings expose startup and skips, Requirement: Drop reporting moves to snapshots, Requirement: Format arguments reach the sink verbatim (+33 more)

### Community 300 - "ScopedSpan"
Cohesion: 0.09
Nodes (11): ScopedSpan, ended_, owner_, sampled_, slot_, stack_index_, SpanPasskey, std::formatter<nexigen::tracing::ScopedSpan<SC, MT>> (+3 more)

### Community 301 - "Requirements"
Cohesion: 0.05
Nodes (38): Purpose, Requirement: Generator observability, Requirement: Generator operational limits, Requirement: Hybrid absolute wait, Requirement: Overrun handling, Requirement: Phase publication, Requirement: Start and stop transitions, Requirement: The generator header is a declaration surface with installed definitions support (+30 more)

### Community 302 - "CanClient"
Cohesion: 0.07
Nodes (21): CanClient, app_, counters_, publishers_, run_completed_, shutdown_done_, started_, CanClientChannelStats (+13 more)

### Community 303 - "DomainCoefficient"
Cohesion: 0.03
Nodes (88): 4.2 `chrono` — время и калиброванный TSC, Recorder raw format and converter, Records, Storage layout, Telemetry collector (`nexigen-recd`), canonical_from_native(), DomainCoefficient, canonical_anchor_ns (+80 more)

### Community 304 - "ex_spsc_ring_buffer.cpp"
Cohesion: 0.07
Nodes (28): await_first_full(), EndpointStats, last_error, retries, main(), print_line(), report(), run_consumer() (+20 more)

### Community 305 - "StateManager"
Cohesion: 0.03
Nodes (42): GroupRuntime, holder_priority, holder_requester, state_index, StateManager, groups_, manifest_, std::formatter<nexigen::sm::StateManager> (+34 more)

### Community 306 - "Deferred: отложенные работы платформы (не забыть доделать)"
Cohesion: 0.17
Nodes (7): Deferred: отложенные работы платформы (не забыть доделать), EM — продакшн-харденинг (отложено до этапа production hardening), SM — event-нотификация смены состояния (future), SM — интеграция с UCM (отложено до появления Update Manager), Контекст аудита EM (2026-11-10), Манифесты — YAML-вход (отложено из-за mandate 12), Переименование под SRS-номенклатуру (planned)

### Community 307 - "ADDED Requirements"
Cohesion: 0.05
Nodes (39): ADDED Requirements, Purpose, Requirement: Canonical monotonic scale, Requirement: Client attach and required domains, Requirement: Coefficient history, Requirement: Daemon configuration, Requirement: Domain coefficient row, Requirement: Holdover and fail-fast (+31 more)

### Community 308 - "from_json"
Cohesion: 0.08
Nodes (41): log_level_json(), read_canonical_thread(), read_cpu_array(), read_cpu_set(), read_env_object(), read_legacy_execution_manager_cpus(), read_log_level(), read_string_array() (+33 more)

### Community 309 - "hub_test_support.hpp"
Cohesion: 0.07
Nodes (34): 1. Fix the runner log stream path, 2. Verification, Tasks, Workflow follow-up, run_hub_discovery_suites(), test_discovery(), test_discovery_containment(), test_discovery_skips_malformed_suites() (+26 more)

### Community 310 - "DescriptiveStatistics"
Cohesion: 0.03
Nodes (52): DescriptiveStatistics, cell_, dropped_, ignored_, slots_, MeterPasskey, StatsBank, count (+44 more)

### Community 311 - "MetricFrame"
Cohesion: 0.02
Nodes (129): Capabilities, Harvester, `metrics`: инструменты, harvester и sinks, Горячий и холодный путь, Ключевые типы, Контракты и границы, Ответственность, Связи (+121 more)

### Community 312 - "Field"
Cohesion: 0.07
Nodes (18): Field, entry_, entry_id_, last_value_, notifier_, service_name_, update_count_, writer_ (+10 more)

### Community 314 - "ADDED Requirements"
Cohesion: 0.11
Nodes (18): ADDED Requirements, Purpose, Requirement: Compile-time error code naming, Requirement: Error code catalogue, Requirement: Hot-path safety of the error model, Requirement: Result value-or-error type, Requirement: Status type for operations with no value, Scenario: Constructing and reading a failure (+10 more)

### Community 315 - "VideoStreamConfigDescriptor"
Cohesion: 0.07
Nodes (18): std::formatter<nexigen::com::VideoStreamConfigDescriptor>, VideoStreamConfigDescriptor, bitstream, codec, config_epoch, extradata, extradata_size, height (+10 more)

### Community 316 - "ADDED Requirements"
Cohesion: 0.11
Nodes (18): ADDED Requirements, Purpose, Requirement: Consumer drains every active shard, Requirement: Pre-allocated per-thread shard array, Requirement: Sharded drop accounting without contention, Requirement: Slot exhaustion drops instead of blocking, Requirement: Thread-local slot registration, Scenario: All threads' records reach the sink (+10 more)

### Community 317 - "string_view"
Cohesion: 0.12
Nodes (14): env(), env_u64(), fail(), fail_status(), has_directory_option(), initialize_infrastructure(), main(), prepare_command_line() (+6 more)

### Community 318 - "ADDED Requirements"
Cohesion: 0.06
Nodes (35): ADDED Requirements, Purpose, Requirement: App name is a local-only setting, Requirement: Environment overrides are documented and typed, Requirement: Explicit compile-time capacity limits are checked, Requirement: Invalid input degrades to best effort, Requirement: Merge precedence is deterministic, Requirement: Merged settings apply to logger configuration (+27 more)

### Community 319 - "Requirement: Suite manifest is validated before launch"
Cohesion: 0.11
Nodes (18): MODIFIED Requirements, Requirement: Manifest launch settings reach each child, Requirement: Suite manifest is validated before launch, Scenario: Arguments are passed exactly, Scenario: CPU above 63 is not rejected merely for its width, Scenario: CPU affinity is restricted, Scenario: CPU index outside the online set is rejected, Scenario: Duplicate application identity is rejected (+10 more)

### Community 320 - "state_client.cpp"
Cohesion: 0.07
Nodes (36): StateResult, AccessDenied, InProgress, InvalidArgument, InvalidTransition, OperationCanceled, OperationFailed, Success (+28 more)

### Community 321 - "Requirement: Affinity failures are non-fatal warnings"
Cohesion: 0.07
Nodes (28): MODIFIED Requirements, Requirement: Affinity failures are non-fatal warnings, Requirement: Manifest configures execution_manager thread affinity, Requirement: Suite logging settings supply operational fields, Requirement: Suite metadata preserves execution_manager affinity, Scenario: Anti-spam settings do not become a file throttle, Scenario: Applications are not affected by a failed pin, Scenario: Applications keep their own affinity (+20 more)

### Community 322 - "CustomRecWriter"
Cohesion: 0.04
Nodes (48): crc32c_fast(), CustomRecWriter, buffer_, CustomRecWriter::CustomRecWriter(), index_bytes_, index_interval_ns_, index_stride_, interval_max_event_ (+40 more)

### Community 323 - "Provider"
Cohesion: 0.08
Nodes (14): Provider, acquire_exhausted_, bank_, binding_, calibration_failed_, calibration_failed_counter_, config_, max_sources (+6 more)

### Community 324 - "NullLogger"
Cohesion: 0.06
Nodes (17): NullLogger, levels_, to_string(), D8. Consumer loop and the flush handshake, 1. Composite diagnostics, Context, D1 — CRTP mixin `detail::LoggerConvenience<Derived>`, D2 — Apply the mixin to the three library types (+9 more)

### Community 325 - "Техническое задание: Модуль `nexigen::canopen` (Редакция 1.1)"
Cohesion: 0.14
Nodes (13): 1. Назначение и область применения, 2.1 Ограничения среды исполнения, 2.2 Зависимости модуля, 2. Архитектурные и нефункциональные требования, 3.1 Конфигурация и поведение при старте (Манифест), 3.2 Поддержка протокола CANopen, 3.3 Извлечение и преобразование физических сигналов, 3. Функциональные требования (+5 more)

### Community 326 - "ADDED Requirements"
Cohesion: 0.06
Nodes (32): ADDED Requirements, Purpose, Requirement: A recovery notification triggers one snapshot, Requirement: A snapshot is a versioned binary record, Requirement: Daemon drains spans through a blocking wait set, Requirement: Lifecycle and steady-state I/O, Requirement: Snapshot retention is bounded, Requirement: The ring overwrites the oldest frames (+24 more)

### Community 327 - "CanOpenLogPolicy"
Cohesion: 0.06
Nodes (36): CanOpenLogPolicy, hot_error_level, max_cold_diagnostics, max_cold_diagnostics_limit, max_hot_logs_per_second, max_hot_logs_per_second_limit, max_recovery_hold_ms, max_repeat_interval_ms (+28 more)

### Community 328 - "SmManifest"
Cohesion: 0.03
Nodes (67): AllowedTransition, from, to, FunctionGroup, allowed_transitions, application_group, name, preparation_timeout_ms (+59 more)

### Community 329 - "ADDED Requirements"
Cohesion: 0.11
Nodes (17): ADDED Requirements, Purpose, Requirement: Compile-time level naming, Requirement: Runtime level control, Requirement: Severity catalogue, Requirement: Sub-threshold calls short-circuit, Scenario: Enumerators are distinct and severity-ordered, Scenario: Filtered call performs no logging work (+9 more)

### Community 330 - "ADDED Requirements"
Cohesion: 0.04
Nodes (44): ADDED Requirements, Purpose, Requirement: Capabilities are bound to tests and scenario binding ratchets, Requirement: Flaky tests are quarantined, not retried, Requirement: Fuzzing covers parser and wire-format surfaces, Requirement: Gates are not lowered without a decision record, Requirement: Local and CI verdicts agree, Requirement: Maintainability and vocabulary budgets are enforced (+36 more)

### Community 331 - "SuiteState"
Cohesion: 0.02
Nodes (84): Application state, Исполнение suite, Состояние приложения, Suite execution, Entry, name, value, EnumTraits<nexigen::exec::ManifestFormat> (+76 more)

### Community 332 - "nexigen-logview/main.cpp"
Cohesion: 0.06
Nodes (26): Context, D1. Three navigation controls use the existing row-position state, D1a. Wireshark-like icon drawing, D3. Bundled image decoding and lifetime, D4. Splash duration and test modes, D5. Navigation test seams, Decisions, Design (+18 more)

### Community 333 - "Requirement: A passive monitor advances protocol state in frame order"
Cohesion: 0.06
Nodes (31): ADDED Requirements, Requirement: A passive monitor advances protocol state in frame order, Requirement: EMCY and SDO abort codes have canonical names, Requirement: New protocol values are canonical and serializable, Requirement: NMT, heartbeat, and EMCY frames decode into structured events, Requirement: PDO configuration follows successful OD writes, Scenario: Binding rebuild, Scenario: Boot-up (+23 more)

### Community 334 - "Decisions"
Cohesion: 0.11
Nodes (17): Context, D10. Build and tests, D1. Process and loop model, D2. Module layout, D3. Run keys, tree model, and stable identities, D4. Initial scan and inotify, D5. Tailers and rings, D6. Subscribers and replay (+9 more)

### Community 335 - "ADDED Requirements"
Cohesion: 0.08
Nodes (25): ADDED Requirements, Purpose, Requirement: E2E envelope and checksum, Requirement: E2E service configuration, Requirement: Method protection, Requirement: Receiver supervision, Requirement: Sender counter progression, Requirement: Zero-copy E2E ports (+17 more)

### Community 336 - "Requirements"
Cohesion: 0.05
Nodes (39): logging/console-logger Specification, Purpose, Requirement: Asynchronous wait-free console output, Requirement: Background writer uses the shared idle-backoff policy, Requirement: Console line content, Requirement: Console logger diagnostic strings, Requirement: Console truncation is counted and reported, Requirement: Console truncation preserves UTF-8 boundaries (+31 more)

### Community 337 - "ADDED Requirements"
Cohesion: 0.11
Nodes (17): ADDED Requirements, Purpose, Requirement: Managed startup, Requirement: Memory locking, Requirement: Scheduler priorities, Requirement: Self-health supervision, Requirement: Thread affinity, Requirement: Transition watchdog (+9 more)

### Community 339 - "Requirement: EM publishes process lifecycle"
Cohesion: 0.12
Nodes (16): exec/process-lifecycle-events Specification, Purpose, Requirement: EM publishes process lifecycle, Requirement: Lifecycle event performance, Requirement: Process lifecycle notification, Requirement: Process lifecycle vocabulary, Requirements, Scenario: Exhausted budget publishes Failed once (+8 more)

### Community 340 - "Requirements"
Cohesion: 0.11
Nodes (17): Purpose, Requirement: Managed startup, Requirement: Memory locking, Requirement: Scheduler priorities, Requirement: Self-health supervision, Requirement: Thread affinity, Requirement: Transition watchdog, Requirement: WaitSet event loop (+9 more)

### Community 341 - "ADDED Requirements"
Cohesion: 0.03
Nodes (62): SyncContext, cycle_number, cycle_period_ns, e2e_latency_ns, ipc_latency_ns, is_late, phase_index, phases_total (+54 more)

### Community 342 - "Requirements"
Cohesion: 0.06
Nodes (34): exec/state-client Specification, Purpose, Requirement: AccessDenied transition result, Requirement: Function Group execution, Requirement: In-flight transition cancellation, Requirement: Process start and stop are delegated to the suite host, Requirement: SafeState priority, Requirement: StateClient command reception (+26 more)

### Community 343 - "logview_controls.cpp"
Cohesion: 0.04
Nodes (106): Unreleased — logview-window-decompose, ADR 0055 — Logview GUI window decomposition into private UI modules, Context and baseline, D1. Private shared state and declarations, D2. Domain module map and measurements, D3. UI complexity splits, D4. Non-UI production complexity headroom, D7. Shared UI extraction remains deferred (+98 more)

### Community 344 - "ADDED Requirements"
Cohesion: 0.08
Nodes (25): ADDED Requirements, Purpose, Requirement: Declared programme boundary, Requirement: Pinned requirement catalog, Requirement: Static traceability gate, Requirement: Status vocabulary, Requirement: Traceability matrix, Scenario: Catalog covers the source document (+17 more)

### Community 345 - "MODIFIED Requirements"
Cohesion: 0.12
Nodes (16): ADDED Requirements, MODIFIED Requirements, Requirement: Composite logger diagnostic string, Requirement: Level control propagation, Requirement: Sub-logger access by index and by type, Requirement: Virtual-free fan-out composition, Scenario: Composite of composites works, Scenario: Composite short-circuit matches its own level (+8 more)

### Community 346 - "ADDED Requirements"
Cohesion: 0.12
Nodes (16): ADDED Requirements, MODIFIED Requirements, Requirement: LogLevel JSON serialization, Requirement: LogLevel name parsing, Requirement: std::formatter for LogLevel, Requirement: Sub-threshold calls short-circuit, Scenario: Every level name round-trips with to_string, Scenario: Filtered call performs no logging work (+8 more)

### Community 347 - "FilterCriteria"
Cohesion: 0.06
Nodes (30): ascii_lower(), contains_ci(), FilterCriteria::to_string(), data_text_contains(), FilterCriteria, channel_mask, errors_only, hex_ (+22 more)

### Community 348 - "ADDED Requirements"
Cohesion: 0.12
Nodes (16): ADDED Requirements, Purpose, Requirement: Calibrated monotonic stamp source, Requirement: Monotonic-to-UTC conversion, Requirement: Stamp source calibration contract, Requirement: UTC offset snapshot calibration, Scenario: Calibration failure is reported, not fatal, Scenario: Clock read failure during sampling (+8 more)

### Community 349 - "application_state_service"
Cohesion: 0.06
Nodes (33): `contracts` core-only (R1) and readiness reporter moved to COM-gated `sm`, Unreleased — contracts-com-split, D1. Make `contracts` core-only, unconditional and rank 1, D2. Move COM behavior to `nexigen::sm::ApplicationStateReporter`, D3. Tests, packaging, configure baselines and traceability, D4. Coverage ratchet adjustment, D5. Documentation, specs and generated facts, Decision (+25 more)

### Community 350 - "Requirement: Startup splash"
Cohesion: 0.08
Nodes (24): ADDED Requirements, Requirement: Auto-scroll follows latest by default, Requirement: First and last message navigation, Requirement: Startup splash, Requirement: Wireshark-like navigation controls, Scenario: Auto-scroll state is visible, Scenario: Capture is not delayed by the splash, Scenario: First message (+16 more)

### Community 351 - "nexigen-metricsd/main.cpp"
Cohesion: 0.03
Nodes (48): CommandLineError, code, diagnostics, to_string(), from_json(), to_json(), FaultHook, set_fault_hook() (+40 more)

### Community 352 - "can_bridge_test.cpp"
Cohesion: 0.16
Nodes (35): CapturedBatch, batch, header, CapturedStatus, header, status, channel(), check() (+27 more)

### Community 353 - "Requirements"
Cohesion: 0.12
Nodes (16): hub/http-api — internal structure (delta), Purpose, Requirement: Client read logic is layered, Requirement: Complexity of decomposed functions stays within the project target, Requirement: `HttpServer::Impl::start` is split into setup phases, Requirement: Refactored internals preserve all observable behavior, Requirement: The server run loop uses an explicit state stepper, Requirements (+8 more)

### Community 354 - "TimeBaseClock"
Cohesion: 0.02
Nodes (87): ADR 0001 — Time source policy for telemetry and recorded data, Alternatives considered, Consequences, Context, Decision, References, One clock to rule them: time-base implementation notes, A complete example (application) (+79 more)

### Community 356 - "TimeBaseHistoryEntry"
Cohesion: 0.04
Nodes (43): TimeBaseHistoryEntry, boot_uuid, coefficient, gap, generation, service_flags, status, sync_mode (+35 more)

### Community 358 - "suite_supervisor_control_test.cpp"
Cohesion: 0.23
Nodes (34): app_spec(), append_text(), base_manifest(), commands_of(), contains(), events_of(), fake_factory(), file_exists() (+26 more)

### Community 359 - "time_base_test.cpp"
Cohesion: 0.04
Nodes (91): The aggregate coverage target is met and the bookkeeping matches the tree, SegmentInfo, closed, end_commit_ns, gaps, idx_path, rec_bytes, rec_path (+83 more)

### Community 360 - "diagnostics_test.cpp"
Cohesion: 0.08
Nodes (29): 1. Build-system accelerators, 2. Test-cycle unlock, 3. Validation entrypoint, 4. Measurement and acceptance, 5. Wrap-up, Tasks, arena_exhausted(), main() (+21 more)

### Community 361 - "Requirements"
Cohesion: 0.20
Nodes (9): Purpose, quality/definition-of-done Specification, Requirement: Safety positions are honest and dated, Requirement: Test-cycle wall-time budgets are documented and report-only, Requirements, Scenario: Budget overrun is reported without failing, Scenario: Budget report self-test validates the contract without a build, Scenario: Safety gate green (+1 more)

### Community 362 - "Tasks"
Cohesion: 0.18
Nodes (10): 1. COM service options, 2. Event-system vocabulary, 3. Event producer, 4. Event consumer, 5. Consumer set and wake-up, 6. Application-facing channel, 7. Hardware gateway ingress, 8. Documentation and integration verification (+2 more)

### Community 363 - "ADDED Requirements"
Cohesion: 0.12
Nodes (15): ADDED Requirements, Purpose, Requirement: Hot-path safety of timestamps, Requirement: Monotonic clock sourcing, Requirement: Nanosecond timestamp value type, Requirement: Timestamp arithmetic, Scenario: Clock discipline, Scenario: Clock failure is non-fatal (+7 more)

### Community 364 - ".get_meter"
Cohesion: 0.02
Nodes (86): Unreleased — metrics-meter-compile-surface, 10. Histograms, 11. Harvesting, 12. Sinks and the wire format, 13. Across processes: the daemon and Prometheus, 14. Configuration, 16. Limits and trade-offs, 17. Where to go next (+78 more)

### Community 365 - "Requirement: Example runner and cleanup scripts"
Cohesion: 0.12
Nodes (15): ADDED Requirements, MODIFIED Requirements, Requirement: Documented example invocation, Requirement: Example runner and cleanup scripts, Requirement: Runnable example catalogue, Scenario: Cleanup is idempotent, Scenario: Cleanup removes generated directories, Scenario: Example executables exist after a default build (+7 more)

### Community 366 - "ADDED Requirements"
Cohesion: 0.12
Nodes (15): ADDED Requirements, Purpose, Requirement: Monotonic series key, Requirement: Signed UTC offset semantics, Requirement: Snapshot serialization, Requirement: Snapshot value type, Scenario: Copy preserves the value, Scenario: Negative offset is preserved (+7 more)

### Community 367 - "Requirement: Environment overrides are documented and typed"
Cohesion: 0.12
Nodes (15): ADDED Requirements, MODIFIED Requirements, Requirement: Environment overrides are documented and typed, Requirement: Explicit compile-time capacity limits are checked, Requirement: Message capacity explicit presence is tracked, Scenario: Affinity override accepts a core list, Scenario: Default message capacity is not flagged, Scenario: Excess explicit message capacity is rejected (+7 more)

### Community 368 - "EmLifecycleState"
Cohesion: 0.05
Nodes (38): EmLifecycleState, Failed, Running, Terminated, Terminating, Unknown, Entry, name (+30 more)

### Community 369 - "Requirement: Identity validation rejects unsafe values"
Cohesion: 0.12
Nodes (15): MODIFIED Requirements, Requirement: Identity validation rejects unsafe values, Requirement: Instance directory is derived when not supplied, Requirement: Run identity is read from a fixed environment contract, Scenario: Complete environment populates every field, Scenario: Derived instance directory, Scenario: Empty identity is valid, Scenario: Explicit instance directory wins (+7 more)

### Community 370 - "nexigen-canview/backend/capture_thread.cpp"
Cohesion: 0.12
Nodes (10): D2 — Function inventory & budget (the contract), affinity_is_allowed(), CaptureThread::CaptureThread(), CaptureThread::open_transport(), CaptureThread::start_all_channels(), CaptureThread::stop(), CaptureThread::validate_profiles(), CaptureThread::validate_start() (+2 more)

### Community 371 - "CommandLineOptions"
Cohesion: 0.08
Nodes (23): Context, D1. Public surface and file layout, D2. Grammar and parser algorithm, D4. Log-level precedence, D5. Missing-directory behavior, D6. Infrastructure integration, D7. Serialization and diagnostics, D8. Memory and concurrency (+15 more)

### Community 372 - "Requirements"
Cohesion: 0.12
Nodes (15): chrono/chrono-snapshot Specification, Purpose, Requirement: Monotonic series key, Requirement: Signed UTC offset semantics, Requirement: Snapshot serialization, Requirement: Snapshot value type, Requirements, Scenario: Copy preserves the value (+7 more)

### Community 373 - "CanPublisher"
Cohesion: 0.05
Nodes (23): OutputPort, channel_, SpscRing, buffer_, head_, tail_, CanPublisher, channel_id_ (+15 more)

### Community 374 - "Requirements"
Cohesion: 0.05
Nodes (39): Purpose, quality/link-graph Specification, Requirement: Every nexigen target maps to exactly one module, Requirement: Existing mismatches are recorded in a dated, shrink-only baseline, Requirement: Included modules must be linked, Requirement: Links respect the rank table, Requirement: Reachability starts from all of a module's targets and continues through primary targets, Requirement: The check models the all-options-enabled configuration (+31 more)

### Community 376 - "ADDED Requirements"
Cohesion: 0.11
Nodes (17): ADDED Requirements, Purpose, Requirement: Daemon readiness is reported, Requirement: Process termination behavior is declared, Requirement: State change is confirmed by readiness and completion, Requirement: Unexpected self-termination is a failure, Requirement: Unrecoverable State stops all activity, Scenario: All processes ready confirms the switch (+9 more)

### Community 378 - "ThrottleConfig"
Cohesion: 0.03
Nodes (79): from_json(), parse_rotation_json(), parse_spam_json(), parse_throttle_json(), read_optional_app_id(), read_optional_cpu_set(), read_optional_level(), read_optional_poll() (+71 more)

### Community 379 - "EventSequenceTracker"
Cohesion: 0.07
Nodes (22): EventSequenceTracker, max_tracked_publishers, overflow_, publisher_count_, publishers_, PublisherState, app_id, epoch (+14 more)

### Community 380 - "canview_config_ui.cpp"
Cohesion: 0.10
Nodes (36): Context, 3. Canview convergence, apply_binding(), apply_filter(), apply_find(), apply_overwrite_find(), apply_trace_find(), draw_bind_confirm() (+28 more)

### Community 381 - "SyncGeneratorStats"
Cohesion: 0.03
Nodes (75): Синхронизация (synchro), Synchronization (synchro), SyncConsumer<Logger>::state(), SyncConsumer<Logger>::stats(), SyncGenerator<Logger>::state(), SyncGenerator<Logger>::stats(), SyncRunner<Logger>::stats(), Entry (+67 more)

### Community 382 - "Requirement: Traceability matrix"
Cohesion: 0.06
Nodes (32): Purpose, quality/safety-traceability Specification, Requirement: Declared programme boundary, Requirement: Pinned requirement catalog, Requirement: Static traceability gate, Requirement: Status vocabulary, Requirement: Traceability matrix, Requirement: Unclosed rows carry an owner and a target date (+24 more)

### Community 383 - "regenerate-rus-docs.py"
Cohesion: 0.12
Nodes (23): _atomic_replace(), build_soffice_command(), _convert_one(), discover_pairs(), _escape_attr(), _escape_text(), _find_closing_delimiter(), inline_markdown() (+15 more)

### Community 384 - "ADDED Requirements"
Cohesion: 0.06
Nodes (31): ADDED Requirements, Purpose, Requirement: CPU affinity and thread placement, Requirement: Cross-process trace propagation, Requirement: Daemon configuration and debug level, Requirement: Data exchange over the com transport, Requirement: Driver and cleanup scripts, Requirement: Manifest drives launch order and configuration (+23 more)

### Community 385 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Baseline and go/no-go, 2. Break the cycle and add the light headers, 3. The gate, 4. Migrate the headers (only if group 1 decided "go"), 5. Re-measure, record, close, Tasks, Workflow follow-up

### Community 386 - "ADDED Requirements"
Cohesion: 0.13
Nodes (14): ADDED Requirements, Purpose, Requirement: Level control propagation, Requirement: Sub-logger access by index and by type, Requirement: Virtual-free fan-out composition, Scenario: Composite of composites works, Scenario: Composite short-circuit matches its own level, Scenario: Empty composite is valid (+6 more)

### Community 387 - "ADDED Requirements"
Cohesion: 0.13
Nodes (14): ADDED Requirements, Purpose, Requirement: Convenience methods carry call-site location, Requirement: Logger concept convenience methods, Requirement: Logger concept core surface, Requirement: Universal conformance assertion, Scenario: Conforming type satisfies the concept, Scenario: Convenience set is part of the contract (+6 more)

### Community 388 - "Requirement: Runnable command-line settings example"
Cohesion: 0.13
Nodes (14): MODIFIED Requirements, Requirement: Runnable command-line settings example, Scenario: All four artifact kinds are written, Scenario: Command-line options drive initialization, Scenario: Existing output directory is cleared, Scenario: Failure demo exercises a real failure path, Scenario: Failures are reported, Scenario: Help prints usage without initializing (+6 more)

### Community 389 - "Requirements"
Cohesion: 0.08
Nodes (23): exec/process-types Specification, Purpose, Requirement: Daemon readiness is reported, Requirement: Process lifecycle states, Requirement: Process termination behavior is declared, Requirement: State change is confirmed by readiness and completion, Requirement: Unexpected self-termination is a failure, Requirement: Unrecoverable State stops all activity (+15 more)

### Community 390 - "ADDED Requirements"
Cohesion: 0.07
Nodes (29): ADDED Requirements, Purpose, Requirement: Concurrent manual triggers never interleave, Requirement: Fixed stamper bank capacity, Requirement: Manual snapshot delivery, Requirement: Provider diagnostics, Requirement: Provider shutdown, Requirement: Snapshot content (+21 more)

### Community 391 - "Requirement: Metrics render structured by kind"
Cohesion: 0.13
Nodes (14): ADDED Requirements, MODIFIED Requirements, Requirement: Metrics render structured by kind, Requirement: Stream viewer supports replay and live modes, Scenario: Counter and gauge render as name and value, Scenario: Descriptive statistics render their summary, Scenario: Histogram renders its summary, Scenario: Malformed batch falls back to raw text (+6 more)

### Community 392 - "ThreadSpec"
Cohesion: 0.07
Nodes (29): Decision, Measured correction: the runtime classifier, DaemonRuntimeConfig, lock_memory, thread, effective_main_thread_spec(), ThreadSpec, mode_ (+21 more)

### Community 393 - "Requirement: Drop summaries are synthesized by the worker"
Cohesion: 0.13
Nodes (14): ADDED Requirements, logging/multi-producer delta spec, MODIFIED Requirements, Requirement: Drop summaries are synthesized by the worker, Requirement: Reported drop cells reset after synthesis, Requirement: Sharded drop accounting without contention, Scenario: Concurrent bump during consumer reset loses no increments, Scenario: Drops accumulating after a summary reach the next summary (+6 more)

### Community 394 - "measure_build_budget.py"
Cohesion: 0.13
Nodes (15): collect_measurements(), command_for(), compile_one(), _complete_measurement(), main(), MeasureError, percentile(), rotated_order() (+7 more)

### Community 395 - "Design"
Cohesion: 0.13
Nodes (14): Context, D1 — `.MandateToString<T>` concept + ONE generic formatter, D2 — ADL-reached JSON pairs: the empirical boundary, D2 — Enum JSON pair from the mandate header, D3 — CRTP base removed in favor of a constrained generic free, D3 — CRTP `MandateString<T>` base, D4 — Concept correction discovered during the sweep, D4 — Deliberate overload ambiguity and std-type risk (+6 more)

### Community 396 - "CliOptions"
Cohesion: 0.04
Nodes (41): CliOptions, channels, columns_given, config_given, config_path, delta_given, delta_mode, eds (+33 more)

### Community 397 - "Requirement: Error code catalogue"
Cohesion: 0.13
Nodes (14): MODIFIED Requirements, Requirement: Compile-time error code naming, Requirement: Error code catalogue, Scenario: Conflict formats by name, Scenario: Conflict has stable value and naming, Scenario: Conflict is distinguishable from NotInitialized, Scenario: Enumerators are available and distinct, Scenario: Name of a known code is resolvable at compile time (+6 more)

### Community 398 - "CivilTime"
Cohesion: 0.07
Nodes (28): CivilTime, day, hour, minute, month, nanosecond, second, year (+20 more)

### Community 399 - "ADDED Requirements"
Cohesion: 0.06
Nodes (32): ADDED Requirements, Purpose, Requirement: The virtual bus generates bus-idle heartbeats, Requirement: The virtual bus injects deterministic faults, Requirement: The virtual bus is a standalone console application, Requirement: The virtual bus is observable and controllable, Requirement: The virtual bus simulates loopback and external traffic, Requirement: Virtual hardware is exposed through the driver contract (+24 more)

### Community 400 - "Iceoryx2TraceSink"
Cohesion: 0.03
Nodes (51): 10.1 `NullTraceSink`, 10.2 `ConsoleTraceSink`, 10.3 `JsonFileTraceSink`, 10.4 `ChromeTraceSink`, 10.5 `CompositeTraceSink`, 10.6 `Iceoryx2TraceSink` (separate target `nexigen_tracing_com`), 10.7 Writing your own sink, 10. Sinks (+43 more)

### Community 401 - "ChildProcess"
Cohesion: 0.03
Nodes (37): ControlHost, ControlHostFactory, ChildProcess, active_state, artifact_dir, attempt, child_pid, dependencies_pending (+29 more)

### Community 402 - "ADDED Requirements"
Cohesion: 0.11
Nodes (17): ADDED Requirements, Purpose, Requirement: Cached thread identity, Requirement: Hot-path latency budget, Requirement: Monotonic nanosecond stamping, Requirement: Wait-free producer enqueue, Requirement: Zero runtime allocation in record handling, Scenario: Budget excludes background work (+9 more)

### Community 403 - "SyncRunner"
Cohesion: 0.04
Nodes (37): Ответственность, Сетка и непрерывность, std::formatter<nexigen::synchro::SyncRunner<Logger>>, SyncRunner, impl_, max_consumers, SyncRunnerImpl, SyncTracker (+29 more)

### Community 404 - "Requirements"
Cohesion: 0.05
Nodes (39): hw/can/virtual-bus Specification, Purpose, Requirement: Batched virtual transport is per-message equivalent, Requirement: The virtual bus generates bus-idle heartbeats, Requirement: The virtual bus injects deterministic faults, Requirement: The virtual bus is a standalone console application, Requirement: The virtual bus is observable and controllable, Requirement: The virtual bus simulates loopback and external traffic (+31 more)

### Community 405 - "AdjtimexStatus"
Cohesion: 0.06
Nodes (30): adjtimex_verdict(), AdjtimexStatus, estimated_error_ns, freq_ppb, kernel_status, max_error_ns, offset_ns, pll_engaged (+22 more)

### Community 406 - "Requirement: Process start and stop are delegated to the suite host"
Cohesion: 0.18
Nodes (10): ADDED Requirements, Requirement: Process start and stop are delegated to the suite host, Requirement: Suite supervisor hosts the StateClient control path, Scenario: Direct path remains for nexigen-em, Scenario: Gate-off suite exposes no StateClient, Scenario: Start handler launches the supervised process, Scenario: Stop handler uses the suite stop path, Scenario: Suite readiness gates confirmation (+2 more)

### Community 407 - "Design"
Cohesion: 0.20
Nodes (9): Context, D1 — Decompose `emit` into two non-dependent private helpers, D2 — Decompose `claim_slot` into five private helpers, D3 — No change to concurrency primitives or layout, Decisions, Design, Goals / Non-Goals, Migration Plan (+1 more)

### Community 408 - "Requirement: Asynchronous wait-free console output"
Cohesion: 0.14
Nodes (13): ADDED Requirements, MODIFIED Requirements, REMOVED Requirements, Requirement: Asynchronous wait-free console output, Requirement: Bounded single-producer contract, Requirement: Console line content, Requirement: Console logger diagnostic strings, Scenario: Config and logger render (+5 more)

### Community 409 - "ADDED Requirements"
Cohesion: 0.06
Nodes (31): ADDED Requirements, Purpose, Requirement: Every message kind is rendered distinctly, Requirement: Filters select useful traffic, Requirement: Human and machine output are available, Requirement: Rendering is real-time and bounded, Requirement: The monitor exits gracefully, Requirement: The monitor subscribes to a channel set (+23 more)

### Community 410 - "ADDED Requirements"
Cohesion: 0.14
Nodes (13): ADDED Requirements, Purpose, Requirement: Nested and cross-thread spans example, Requirement: Perfetto Chrome trace example, Requirement: Tracing examples pass in every build mode, Scenario: Full build-mode matrix is green, Scenario: The example guides the user, Scenario: The example is self-contained (+5 more)

### Community 411 - "Requirement: Base clock-domain identifiers"
Cohesion: 0.14
Nodes (13): ADDED Requirements, Purpose, Requirement: Base clock-domain identifiers, Requirement: Compile-time domain declaration, Scenario: Declaration is a constant expression, Scenario: Enum enumerates the base domains, Scenario: Formatter matches to_string, Scenario: JSON round-trip under no exceptions (+5 more)

### Community 412 - "Requirement: Size-based file rotation"
Cohesion: 0.14
Nodes (13): ADDED Requirements, MODIFIED Requirements, Requirement: File logger vocabulary diagnostic strings, Requirement: Size-based file rotation, Scenario: Config dump is complete, Scenario: Drop snapshot renders, Scenario: Flush covers the active segment, Scenario: Limit reached starts the next segment (+5 more)

### Community 413 - "TransitionAudit"
Cohesion: 0.09
Nodes (9): Body, self, std::formatter<nexigen::sm::TransitionAudit>, to_string(), TransitionAudit, file_, path_, queue_ (+1 more)

### Community 414 - "Design"
Cohesion: 0.17
Nodes (11): Context, D1: Bounded serialization with one deadline, D2: Last flush failure diagnostic, D3: Supersede an abandoned target, D4: Tests, Decisions, Design, Goals / Non-Goals (+3 more)

### Community 415 - "Requirement: Transport loss detection and callbacks"
Cohesion: 0.29
Nodes (7): Requirement: Transport loss detection and callbacks, Scenario: Duplicate is dropped, Scenario: First sample establishes the baseline, Scenario: Gap reports the exact loss, Scenario: Producer restart is reported, Scenario: Statistics reflect every outcome, Scenario: Unexpected sequence reset is recovered

### Community 416 - "Requirement: Child environment and CPU affinity are configurable"
Cohesion: 0.14
Nodes (13): ADDED Requirements, MODIFIED Requirements, Requirement: Child environment and CPU affinity are configurable, Requirement: Stdout and stderr are captured to files, Scenario: Child stderr goes to the instance log, Scenario: Child stdout goes to the instance log, Scenario: CPU affinity restricts the child, Scenario: Environment entries are visible to the child (+5 more)

### Community 417 - "Спецификация требований к дочернему процессу (Adaptive Application)"
Cohesion: 0.22
Nodes (8): 1. Введение и область применения, 2. Жизненный цикл и запуск (Lifecycle & Initialization), 3. Взаимодействие со средой выполнения и ОС (Runtime Environment), 4. Управление потоками и оркестрация ядер (Threading & CPU Affinity), 5. Корректное завершение работы (Termination & Signals), 6. Интеграция с Platform Health Management (PHM), 7. Требования к структурам данных связи (IPC Data Constraints), Спецификация требований к дочернему процессу (Adaptive Application)

### Community 418 - "Sink"
Cohesion: 0.07
Nodes (65): D2 — Root cause: the daemon never flushes the pending batch on its timer, D3 — Fix: time-based flush in the drain path, Decisions, 3. Fix, D8 — `run_session` splits setup from the loop, 4. Log daemon, D1: Reuse the shared JSON writer, Why (+57 more)

### Community 419 - "Requirements"
Cohesion: 0.06
Nodes (33): metrics/counter-gauge Specification, Purpose, Requirement: Counter multi-threaded sharding, Requirement: Counter recording surface, Requirement: Counter reset windows, Requirement: Counter serialization contract, Requirement: Gauge recording surface, Requirement: Gauge reset windows (+25 more)

### Community 421 - "ScopedStopwatch"
Cohesion: 0.10
Nodes (13): StampSource, calibrated_, last_ns_, mono_anchor_ns_, scale_, tsc_anchor_, to_string(), ScopedStopwatch (+5 more)

### Community 422 - "Requirement: Dynamic quota updates are race-free"
Cohesion: 0.11
Nodes (17): logging/spam-protection Specification, Purpose, Requirement: Dynamic quota updates are race-free, Requirement: Per-shard token-bucket rate limiter, Requirement: Repeat suppression collapses identical messages, Requirements, Scenario: Boundary mixture of fields is tolerated, Scenario: Config change takes effect without stopping producers (+9 more)

### Community 423 - "Requirement: Nested and cross-thread spans example"
Cohesion: 0.14
Nodes (13): Purpose, Requirement: Nested and cross-thread spans example, Requirement: Perfetto Chrome trace example, Requirement: Tracing examples pass in every build mode, Requirements, Scenario: Full build-mode matrix is green, Scenario: Perfetto example is self-contained, Scenario: The example guides the user (+5 more)

### Community 424 - "decode_raw_frame"
Cohesion: 0.08
Nodes (39): VideoCodec, Av1, H264, H265, JpegXs, RawBayer8, RawBgr24, RawNv12 (+31 more)

### Community 425 - "SpanKind"
Cohesion: 0.02
Nodes (100): Capabilities, Sinks и trace-демон, `tracing`: спаны и контекст, Горячий и холодный путь, Жизненный цикл спана, Контракты и границы, Связи, Читать дальше (+92 more)

### Community 426 - "Requirement: Invalid input degrades to best effort"
Cohesion: 0.10
Nodes (19): ADDED Requirements, MODIFIED Requirements, Requirement: File-size explicit presence is tracked, Requirement: Invalid input degrades to best effort, Requirement: Settings status does not gate merged fields, Scenario: Environment file size is flagged, Scenario: Environment-only fields apply with loaded false, Scenario: Explicit file size is flagged (+11 more)

### Community 427 - "format_param_t"
Cohesion: 0.07
Nodes (16): D1. Five scenarios, each calling the shipped path, D2. Raw monotonic, pinned inside the harness, D3. Warmup, samples, repeats and the median, D4. The artifact schema and freshness rule, D5. Report-only in the release bar, D6. The nightly job, D7. No budget until `latency-budget` has a series, Decision (+8 more)

### Community 428 - "AsyncWorker"
Cohesion: 0.05
Nodes (31): AsyncWorker, default_flush_timeout, flush_, flush_cv_, flush_failure_, flush_failure_code_, flush_mutex_, flush_timeout_ (+23 more)

### Community 429 - "Requirement: SpanFrame is a fixed pointer-free wire record"
Cohesion: 0.05
Nodes (41): Purpose, Requirement: Per-span formation stays within its budget, Requirement: Sequence numbers make gaps observable, Requirement: Sink publishes each span zero-copy from the worker, Requirement: Source hashes are memoized on the worker, Requirement: Source locations cross processes as hashes, Requirement: Span publication wakes waiting collectors, Requirement: SpanFrame is a fixed pointer-free wire record (+33 more)

### Community 430 - "main"
Cohesion: 0.04
Nodes (59): D4. Root-cause timing-sensitive suites, flush_request_count_for_test(), suite_affinity(), suite_barrier_ignores_late_records(), suite_batch_boundary(), suite_concurrent_flush_status(), suite_drop_visibility(), suite_event_failure_reporting() (+51 more)

### Community 431 - "ADDED Requirements"
Cohesion: 0.15
Nodes (12): ADDED Requirements, Requirement: Command-line options initialize the infrastructure, Requirement: Help is rejected as an initialization input, Requirement: Settings-loading failures are fail-fast, Scenario: Best-effort settings remain available, Scenario: Caller can opt into degraded startup, Scenario: Existing settings overload still works, Scenario: Help options are not initialized (+4 more)

### Community 432 - "time_base_test.cpp"
Cohesion: 0.01
Nodes (137): Module and branch floors rise to the measured tree, Unreleased — raise-coverage-floors, 10. The traps, in one place, 3.1 `Timestamp` — the direct read, 3.2 `StampSource` — the calibrated cycle counter, 3.3 The TAI deadline — absolute sleep, 3.4 `Provider` — the per-process clock authority, 3. The three ways to say "now" (+129 more)

### Community 433 - "Requirement: Runnable command-line settings example"
Cohesion: 0.15
Nodes (12): MODIFIED Requirements, Requirement: Runnable command-line settings example, Scenario: All four artifact kinds are written, Scenario: Command-line options drive initialization, Scenario: Existing output directory is cleared, Scenario: Failures are reported, Scenario: Help prints usage without initializing, Scenario: Inputs are prepared before parsing (+4 more)

### Community 434 - "Decisions"
Cohesion: 0.15
Nodes (12): Context, D1 — Standard GNU install layout, D2 — One export set, namespace `nexigen::`, D3 — Version compatibility is same-minor, D4 — Package config resolves dependencies explicitly, D5 — Tools install only when built, D6 — Clang CI pairs the compiler with libstdc++ 15, D7 — Example uses the mandated free `to_string` (+4 more)

### Community 435 - "Decisions"
Cohesion: 0.15
Nodes (12): Context, D1 — Keep the coverage target unit-test-only, D2 — Derive module names from gcov data, D3 — CI uses a GCC 15 container, D4 — Interim coverage gate, D5 — Workflow triggers and concurrency, D6 — Latency gates are opt-out for shared CI, D7 — Tests create their scratch root (+4 more)

### Community 436 - "Server"
Cohesion: 0.10
Nodes (13): Server, inner_, service_name_, telemetry_, ServerRequest, answered_, inner_, std::formatter<nexigen::com::Server<Req, Resp>> (+5 more)

### Community 437 - "Requirement: CPU core affinity"
Cohesion: 0.15
Nodes (12): MODIFIED Requirements, Requirement: CPU core affinity, Requirement: Provider configuration serialization, Scenario: Configuration JSON round-trip, Scenario: Configuration renders and formats, Scenario: CPU above 63 is supported, Scenario: Invalid mask is visible without stopping delivery, Scenario: Required failure prevents snapshot delivery (+4 more)

### Community 439 - "MetricProviderConfig"
Cohesion: 0.02
Nodes (132): MetricProviderConfig, background_cpus, collect_interval, max_counters, max_explicit_histograms, max_exponential_histograms, max_gauges, max_instruments_per_kind (+124 more)

### Community 440 - "ADDED Requirements"
Cohesion: 0.15
Nodes (12): ADDED Requirements, Purpose, Requirement: Field diagnostics, Requirement: Field get-set-notify, Requirement: Field is owned by one writer, Requirement: Last value on connect, Scenario: Field renders its state, Scenario: Late subscriber reads the current value (+4 more)

### Community 441 - "coverage_report.py"
Cohesion: 0.10
Nodes (24): clean_counters(), collect_line_counts(), evaluate(), excluded_paths(), is_test_source(), load_compile_commands(), main(), missing_compiled() (+16 more)

### Community 442 - "Requirements"
Cohesion: 0.15
Nodes (12): com/field Specification, Purpose, Requirement: Field diagnostics, Requirement: Field get-set-notify, Requirement: Field is owned by one writer, Requirement: Last value on connect, Requirements, Scenario: Field renders its state (+4 more)

### Community 443 - "OverwriteRow"
Cohesion: 0.03
Nodes (60): OverwriteKey::to_string(), from_json(), OverwriteKey, can_id, channel_id, extended, kind, std::hash<nexigen::canview::OverwriteKey> (+52 more)

### Community 444 - "Requirement: Function Group configuration"
Cohesion: 0.12
Nodes (16): ADDED Requirements, MODIFIED Requirements, Requirement: Function Group configuration, Requirement: Function Group initial state, Requirement: State-dependent startup configuration, Scenario: Cross-group state is rejected, Scenario: Default initial state is the first non-Off state, Scenario: Duplicate state is rejected (+8 more)

### Community 445 - "TimeBaseMode"
Cohesion: 0.08
Nodes (25): Unreleased — docs-residual-sync-rus-export, Entry, name, value, EnumTraits<nexigen::app::TimeBaseMode>, entries, from_string(), std::formatter<nexigen::app::TimeBaseMode> (+17 more)

### Community 446 - "Requirements"
Cohesion: 0.12
Nodes (15): hub/http-api Specification, Purpose, Requirement: Client read logic is layered, Requirement: Complexity of decomposed functions stays within the project target, Requirement: HTTP serving is cold path only, Requirement: Refactored internals preserve all observable behavior, Requirement: The server run loop uses an explicit state stepper, Requirements (+7 more)

### Community 447 - "SecurityEvent"
Cohesion: 0.04
Nodes (52): Транспорт, Transport, bounded_name(), CheckpointClaim, name, pid, uid, std::formatter<nexigen::phm::CheckpointClaim> (+44 more)

### Community 448 - "ADDED Requirements"
Cohesion: 0.10
Nodes (19): ADDED Requirements, Purpose, Requirement: Post-quiescence records are dropped without blocking, Requirement: Quiescable logger contract, Requirement: Quiescence is terminal and idempotent, Requirement: Quiescence stops the consumer and keeps the logger alive, Scenario: Composite quiesces every member, Scenario: Conforming logger satisfies the concept (+11 more)

### Community 449 - "ADDED Requirements"
Cohesion: 0.07
Nodes (28): ADDED Requirements, Purpose, Requirement: Dockable three-zone layout, Requirement: Inspector shows one record, Requirement: Level and application colors, Requirement: Minimap marks severity and bookmarks, Requirement: The table is virtualized, Requirement: Toolbar reports state (+20 more)

### Community 450 - "VcanDriver"
Cohesion: 0.11
Nodes (7): VcanDriver, channel_id_, fd_, sequence_, sink_, stop_, worker_

### Community 453 - "ADDED Requirements"
Cohesion: 0.08
Nodes (25): ADDED Requirements, Purpose, Requirement: Counter concept, Requirement: Descriptive statistics concept, Requirement: Gauge concept, Requirement: Histogram concept, Requirement: Instrument meter concept, Requirement: Meter concept (+17 more)

### Community 454 - "name"
Cohesion: 0.11
Nodes (27): steps, name, runs-on, steps, timeout-minutes, ASAN_OPTIONS, MUTATION_NO_CACHE, UBSAN_OPTIONS (+19 more)

### Community 455 - "openspec-explore/SKILL.md"
Cohesion: 0.17
Nodes (11): Check for context, Ending Discovery, Guardrails, Handling Different Entry Points, OpenSpec Awareness, Planning a Change, The Stance, What You Don't Have To Do (+3 more)

### Community 456 - "ADDED Requirements"
Cohesion: 0.06
Nodes (31): ADDED Requirements, Purpose, Requirement: Per-channel rings isolate overload, Requirement: Startup and shutdown are explicit, Requirement: Status reflects channel health, Requirement: The receiver accepts a channel list, Requirement: The receiver exposes operational telemetry, Requirement: The receiver preserves the driver stream (+23 more)

### Community 457 - "Requirement: Conforming no-op logger"
Cohesion: 0.17
Nodes (11): ADDED Requirements, MODIFIED Requirements, Requirement: Calls compile away, Requirement: Conforming no-op logger, Requirement: NullLogger diagnostic string, Scenario: Dump names the threshold, Scenario: Every call succeeds silently, Scenario: Level control is still honored (+3 more)

### Community 458 - "Requirement: Fixed-width ISO-8601 nanosecond formatting"
Cohesion: 0.17
Nodes (11): ADDED Requirements, Purpose, Requirement: Fixed-width ISO-8601 nanosecond formatting, Requirement: UTC civil-time decomposition, Scenario: Byte-exact rendering, Scenario: Formatting touches no shared state, Scenario: Known epoch decomposes exactly, Scenario: Leap day and year-end boundaries (+3 more)

### Community 459 - "Design"
Cohesion: 0.17
Nodes (11): Context, D1 — Extend `emit_summary_if_needed` to all causes, D2 — Always-on summary trigger, D3 — Flush-time summary, D4 — Retry safety, Decisions, Design, Goals / Non-Goals (+3 more)

### Community 460 - "ADDED Requirements"
Cohesion: 0.17
Nodes (11): ADDED Requirements, Purpose, Requirement: Dynamic quota updates are wait-free, Requirement: Per-shard token-bucket rate limiter, Requirement: Repeat suppression collapses identical messages, Scenario: Config change takes effect without stopping producers, Scenario: Identical consecutive messages are collapsed, Scenario: Messages at or above bypass_min_level always pass (+3 more)

### Community 461 - "Requirement: Coverage includes forked supervisors"
Cohesion: 0.17
Nodes (11): ADDED Requirements, Purpose, Requirement: Coverage includes forked supervisors, Requirement: Runner and hub coverage gates, Scenario: Application setup contributes coverage, Scenario: Coverage gate fails a regression, Scenario: Hub stays above the gate, Scenario: Non-coverage builds are unaffected (+3 more)

### Community 462 - "Requirement: Generated settings contain absolute sink paths"
Cohesion: 0.17
Nodes (11): MODIFIED Requirements, Requirement: Generated settings contain absolute sink paths, Requirement: Instance directory layout is deterministic, Scenario: Artifact root relocates sink paths, Scenario: Directory layout is created on start, Scenario: Every sink.path points under the instance directory, Scenario: Four settings files are written, Scenario: Logging settings use the correct root (+3 more)

### Community 463 - "ADDED Requirements"
Cohesion: 0.06
Nodes (31): ADDED Requirements, Purpose, Requirement: Driver errors are surfaced without hiding state, Requirement: Only transmittable messages reach the driver, Requirement: Startup, shutdown and telemetry are explicit, Requirement: The sender accepts a channel list, Requirement: Transmission is bounded and non-blocking, Requirement: Transmitted messages preserve application metadata (+23 more)

### Community 464 - "Requirement: Suite-metadata read targets are run-root contained"
Cohesion: 0.17
Nodes (11): ADDED Requirements, hub/discovery delta spec, REMOVED Requirements, Requirement: Artifact roots come from suite metadata, Requirement: Non-contained suite metadata degrades gracefully, Requirement: Suite-metadata read targets are run-root contained, Scenario: Artifact root changes are observed, Scenario: Contained artifact root is still followed (+3 more)

### Community 465 - "Requirement: Global logging settings supply operational fields"
Cohesion: 0.17
Nodes (11): MODIFIED Requirements, Requirement: Global logging settings supply operational fields, Requirement: Runner diagnostics use the project file logger, Scenario: Application logs stay separate, Scenario: Invalid global file is non-fatal, Scenario: Missing global file keeps runner defaults, Scenario: Operational fields are applied, Scenario: Records are append-only (+3 more)

### Community 466 - "check_latency.py"
Cohesion: 0.06
Nodes (40): Unreleased — latency-budget, Unreleased — measurement-hardening, _adr_problem(), _artifact(), _budget(), budget_report(), check(), check_budget_text() (+32 more)

### Community 468 - "Requirements"
Cohesion: 0.20
Nodes (9): logview/presentation Specification, Purpose, Requirement: Two color modes, Requirement: Wireshark-like navigation controls, Requirements, Scenario: Auto-scroll state is visible, Scenario: Combined mode, Scenario: Criticality mode (+1 more)

### Community 469 - "ShardState"
Cohesion: 0.04
Nodes (48): Entry, name, value, EnumTraits<nexigen::logging::ShardState>, entries, from_string(), ShardState, Active (+40 more)

### Community 470 - "Requirement: Function Group execution"
Cohesion: 0.12
Nodes (16): ADDED Requirements, MODIFIED Requirements, Requirement: Function Group execution, Requirement: In-flight transition cancellation, Requirement: StateClient command reception, Requirement: Transition failure result, Scenario: EM receives a SetState command, Scenario: Group processes are switched (+8 more)

### Community 471 - "Requirements"
Cohesion: 0.06
Nodes (31): hw/can/monitor-app Specification, Purpose, Requirement: Every message kind is rendered distinctly, Requirement: Filters select useful traffic, Requirement: Human and machine output are available, Requirement: Rendering is real-time and bounded, Requirement: The monitor exits gracefully, Requirement: The monitor subscribes to a channel set (+23 more)

### Community 472 - "Requirement: Runtime level control"
Cohesion: 0.17
Nodes (11): logging/log-level Specification, Purpose, Requirement: Runtime level control, Requirement: Sub-threshold calls short-circuit, Requirements, Scenario: Filtered call performs no logging work, Scenario: Filtered call reports success, Scenario: Filtered-path latency is bounded (+3 more)

### Community 473 - "Requirement: Conforming no-op logger"
Cohesion: 0.13
Nodes (14): logging/null-logger Specification, Purpose, Requirement: Calls compile away, Requirement: Conforming no-op logger, Requirement: NullLogger diagnostic string, Requirement: NullLogger exposes empty diagnostic snapshots, Requirements, Scenario: All null diagnostics are empty (+6 more)

### Community 474 - "RootFG"
Cohesion: 0.03
Nodes (78): Entry, name, value, EnumTraits<nexigen::sm::RootFG>, entries, from_string(), RootFG, Off (+70 more)

### Community 475 - "Requirement: Coverage includes forked supervisors"
Cohesion: 0.05
Nodes (43): Purpose, quality/coverage Specification, Requirement: Aggregate and branch coverage are gated, Requirement: Coverage denominator is the built source set, Requirement: Coverage includes forked supervisors, Requirement: Coverage verdict is identical locally and in CI, Requirement: ExecutionManager and hub coverage gates, Requirement: Hardware tool glue is scored separately from tools (+35 more)

### Community 476 - "ADDED Requirements"
Cohesion: 0.07
Nodes (29): ADDED Requirements, Purpose, Requirement: App settings aggregate every subsystem, Requirement: App settings are serializable, Requirement: Environment overrides are documented and typed, Requirement: Invalid input degrades to best effort, Requirement: Merge precedence matches logging, Requirement: Metrics and tracing use explicit file pairs (+21 more)

### Community 478 - "Iceoryx2TraceSinkConfig"
Cohesion: 0.03
Nodes (54): Iceoryx2TraceSinkConfig, app_id, service_name, subscriber_max_buffer_depth, std::formatter<nexigen::tracing::Iceoryx2TraceSinkConfig>, to_string(), Context, D1 — Two separate executables, not one role-based binary (+46 more)

### Community 479 - "Requirement: Event header and timestamp provenance"
Cohesion: 0.13
Nodes (14): MODIFIED Requirements, Requirement: Event header and timestamp provenance, Requirement: Hardware gateway ingress, Scenario: Canonical projection is optional, Scenario: Driver does not convert ticks, Scenario: FPGA metadata crosses the gateway, Scenario: Header layout is pinned, Scenario: ISR path is allocation-free (+6 more)

### Community 480 - "E2eProfile"
Cohesion: 0.07
Nodes (40): check_message(), checksum_bits(), counter_mask(), Crc16, crc16(), state_, Crc32P4, crc32p4() (+32 more)

### Community 481 - "suite_supervisor_control_test.cpp"
Cohesion: 0.09
Nodes (14): ProcessHandler, FakeControlHost, admission_, commands_path_, events_path_, executed_, fail_state_requests_, in_progress_requests_ (+6 more)

### Community 482 - "BitActivity"
Cohesion: 0.10
Nodes (11): BitActivity, frames_, matrix_, max_bytes, max_frames, window_ns, BitActivityCell, frames (+3 more)

### Community 483 - "example_of_system_manifest.yaml"
Cohesion: 0.18
Nodes (10): function_groups, initial_state, name, states, global_settings, default_bg_cpu_mask, iceoryx2_root_dir, ipc_cleanup_on_crash (+2 more)

### Community 484 - "prometheus_http"
Cohesion: 0.18
Nodes (11): exporters, ipc_summary_publisher, prometheus_http, enabled, history_size, service_name, bind_address, enabled (+3 more)

### Community 485 - "phm_health_alerts"
Cohesion: 0.18
Nodes (11): shm_free_space_min_mb, soc_temp_critical_celsius, soc_temp_warning_celsius, phm_health_alerts, enabled, hardware_limits, phm_ipc_channel, process_resource_limits (+3 more)

### Community 486 - "scraping"
Cohesion: 0.18
Nodes (11): composite_reset_method, scalar_reset_method, scraping, reset_policies, scrape_interval_ms, shm_registry, fallback_to_last_valid, max_retries (+3 more)

### Community 487 - "opsx-explore.md"
Cohesion: 0.18
Nodes (10): Check for context, Ending Discovery, Guardrails, OpenSpec Awareness, Planning a Change, The Stance, What You Don't Have To Do, What You Might Do (+2 more)

### Community 488 - "EdsObject"
Cohesion: 0.04
Nodes (42): EdsCobIdEntry, cob_id, comm_index, disabled, pdo, transmit, to_string(), EdsMappingEntry (+34 more)

### Community 489 - "ADDED Requirements"
Cohesion: 0.18
Nodes (10): ADDED Requirements, Purpose, Requirement: Compile-time format/argument checking, Requirement: FormatWithLocation wrapper type, Requirement: Wrapper adds no producer-side formatting, Scenario: Hot path sees only storage, Scenario: Implicit construction from a literal with arguments, Scenario: Location is the caller's statement (+2 more)

### Community 490 - "Requirement: Runnable command-line settings example"
Cohesion: 0.18
Nodes (10): ADDED Requirements, Requirement: Runnable command-line settings example, Scenario: All four artifact kinds are written, Scenario: Command-line options drive initialization, Scenario: Existing output directory is cleared, Scenario: Failures are reported, Scenario: Help prints usage without initializing, Scenario: Inputs are prepared before parsing (+2 more)

### Community 491 - "SettingsDiagnostic"
Cohesion: 0.06
Nodes (61): ApplicationImpl<Policy>::diagnostics(), SettingsDiagnostic, field, message, source, to_string(), Requirement: Settings diagnostics are serializable, Scenario: Diagnostic JSON round-trips (+53 more)

### Community 492 - "time_base_device.cpp"
Cohesion: 0.02
Nodes (101): ADR 0008 — Hardware domain access seam, Alternatives considered, Consequences, Context, Decision, References, Access modes, D1 — identity and capabilities (+93 more)

### Community 493 - "Requirement: Portable Release mode"
Cohesion: 0.18
Nodes (10): ADDED Requirements, Purpose, Requirement: Downloaded dependencies are content-pinned, Requirement: Portable Release mode, Scenario: Correct archive is accepted, Scenario: Native mode remains the default, Scenario: Portable binaries run on another CPU, Scenario: Portable mode removes host-specific flags (+2 more)

### Community 494 - "ADDED Requirements"
Cohesion: 0.18
Nodes (10): ADDED Requirements, Purpose, Requirement: Suite stop is final and idempotent, Requirement: Suite supervision is cold path only, Scenario: No supervision work on application hot paths, Scenario: Stop is idempotent, Scenario: Stop succeeds when the suite supervisor is gone, Scenario: Stop terminates every application (+2 more)

### Community 495 - "Requirement: Documented example invocation"
Cohesion: 0.18
Nodes (10): MODIFIED Requirements, Requirement: Documented example invocation, Requirement: Runnable example catalogue, Scenario: Example executables exist after a default build, Scenario: Examples are self-contained, Scenario: Reader can build and run an example from the README, Scenario: Reader can run and clean the command-line settings example, Scenario: Reader can run and clean the suite demonstration (+2 more)

### Community 496 - "E2eHeader"
Cohesion: 0.05
Nodes (40): Capabilities, `com`: межпроцессный обмен без утечек iceoryx2, Горячий и холодный путь, Ключевые типы, Контракты и границы, Ответственность, Связи, Событийные каналы (+32 more)

### Community 497 - "DiagnosticBinding"
Cohesion: 0.07
Nodes (26): DiagnosticBinding, self, D3 — Bind before the worker starts; live rebind only on a control thread, D9 — App wiring, Capabilities, Impact, Modified Capabilities, New Capabilities (+18 more)

### Community 498 - "Requirement: Child environment and CPU affinity are configurable"
Cohesion: 0.18
Nodes (10): MODIFIED Requirements, Requirement: Child environment and CPU affinity are configurable, Scenario: Application name is passed via argv, Scenario: CPU affinity restricts the child, Scenario: CPUs above 63 reach the child unchanged, Scenario: Empty CPU set retains existing reset behavior, Scenario: Environment entries are visible to the child, Scenario: Invalid CPU index is rejected before fork (+2 more)

### Community 499 - "Requirement: Affinity failures are non-fatal warnings"
Cohesion: 0.18
Nodes (10): MODIFIED Requirements, Requirement: Affinity failures are non-fatal warnings, Scenario: Applications are not affected by a failed pin, Scenario: Invalid control CPU is ignored, Scenario: Invalid logger CPU is ignored, Scenario: Kernel rejection is ignored, Scenario: Partial application is reported accurately, Scenario: Required control or logger failure aborts initialization (+2 more)

### Community 500 - "FunctionGroupRegistry"
Cohesion: 0.06
Nodes (11): FunctionGroupRegistry, groups_, manifest_, GroupRuntime, app_names, apps_by_state, state_index, undefined (+3 more)

### Community 501 - "run_test_matrix.py"
Cohesion: 0.15
Nodes (26): build_command(), build_parser(), canonical_manifest_text(), Cell, _cell_summary_prefix(), configure_command(), ctest_command(), CtestParse (+18 more)

### Community 502 - "ADDED Requirements"
Cohesion: 0.18
Nodes (10): ADDED Requirements, Purpose, Requirement: Function Group execution, Requirement: StateClient command reception, Requirement: StateClient diagnostics, Scenario: EM receives a SetState command, Scenario: Group processes are switched, Scenario: StateClient renders its last command (+2 more)

### Community 503 - "ADDED Requirements"
Cohesion: 0.18
Nodes (10): ADDED Requirements, Purpose, Requirement: Current state publication, Requirement: Prepare-for-transition handshake, Requirement: TriggerIn request service, Scenario: Application requests a mode change, Scenario: Late process reads the state, Scenario: Services acknowledge before the switch (+2 more)

### Community 504 - "Requirements"
Cohesion: 0.18
Nodes (10): logging/format-api Specification, Purpose, Requirement: Compile-time format/argument checking, Requirement: FormatWithLocation wrapper type, Requirement: Wrapper adds no producer-side formatting, Requirements, Scenario: Hot path sees only storage, Scenario: Implicit construction from a literal with arguments (+2 more)

### Community 505 - "Requirement: Portable Release mode"
Cohesion: 0.18
Nodes (10): Purpose, quality/reproducible-builds Specification, Requirement: Downloaded dependencies are content-pinned, Requirement: Portable Release mode, Requirements, Scenario: Correct archive is accepted, Scenario: Native mode remains the default, Scenario: Portable binaries run on another CPU (+2 more)

### Community 507 - "sink_pack_negative.cpp"
Cohesion: 0.22
Nodes (8): Ala, visit, Bet, visit, DupA, visit, DupPack, Triple

### Community 508 - "generator_test.cpp"
Cohesion: 0.16
Nodes (33): generator_metric_conflict(), parse_overrun_warnings(), test_create_maps_service_name_failure(), test_create_rejects_duplicate_metrics(), test_create_rejects_invalid_config(), test_create_reports_each_metric_conflict(), test_create_reports_eventfd_fault(), test_eintr_preserves_absolute_grid() (+25 more)

### Community 509 - "Requirements"
Cohesion: 0.06
Nodes (31): hw/can/receiver-app Specification, Purpose, Requirement: Per-channel rings isolate overload, Requirement: Startup and shutdown are explicit, Requirement: Status reflects channel health, Requirement: The receiver accepts a channel list, Requirement: The receiver exposes operational telemetry, Requirement: The receiver preserves the driver stream (+23 more)

### Community 510 - "Requirements"
Cohesion: 0.08
Nodes (25): exec/resource-groups Specification, Purpose, Requirement: Applications resolve one resource group, Requirement: Budget validation, Requirement: Group cgroups are prepared before launch, Requirement: Resource group vocabulary, Requirement: Resource limits are enforced at launch, Requirement: The child joins its group cgroup (+17 more)

### Community 511 - "ci.yml"
Cohesion: 0.17
Nodes (12): real_cgroup, on, pull_request, push, schedule, workflow_dispatch, branches, default (+4 more)

### Community 512 - "Fanout"
Cohesion: 0.24
Nodes (3): Fanout, members_, size

### Community 513 - "4. Функциональные требования"
Cohesion: 0.06
Nodes (31): 4.1 Захват (`CM-CAP`), 4.2 История (`CM-HIS`), 4.3 Независимые представления, клонирование и режимы таблицы (`CM-VIEW`), 4.4 Подсистема CANopen и профили `*.eds` (`CM-CO`), 4.5 Время, дельты и тепловая карта загрузки шины (`CM-TIM` & `CM-HMP`), 4.6 Фильтрация, поиск, закладки и офлайн-режим (`CM-FLT` & `CM-OFF`), 4.7 Ресурсы, ECO и CLI (`CM-RES` & `CM-CLI`), 4. Функциональные требования (+23 more)

### Community 514 - "check_link_graph.py"
Cohesion: 0.08
Nodes (25): _check_tables(), collect_ownership(), collect_violations(), _visit(), _contains_unreadable_expression(), declared_targets(), iter_commands(), main() (+17 more)

### Community 515 - "SyncMode"
Cohesion: 0.03
Nodes (69): Entry, name, value, EnumTraits<nexigen::chrono::LockState>, entries, from_string(), LockState, FreeRun (+61 more)

### Community 516 - "environment_variables"
Cohesion: 0.20
Nodes (10): NEXIGEN_BG_CPU_MASK, NEXIGEN_CGROUP_ROOT, NEXIGEN_DEFAULT_LOG_LEVEL, NEXIGEN_INSTANCE_ID, NEXIGEN_LOG_DIR, NEXIGEN_MAX_METRICS_PER_APP, NEXIGEN_SM_RT_CPU_MASK, NEXIGEN_TRACE_DUMP_DIR (+2 more)

### Community 517 - "Requirement: Error code catalogue"
Cohesion: 0.20
Nodes (9): MODIFIED Requirements, Requirement: Compile-time error code naming, Requirement: Error code catalogue, Scenario: Enumerators are available and distinct, Scenario: Name of a known code is resolvable at compile time, Scenario: Naming allocates nothing, Scenario: Success is representable, Scenario: Throttle rejection is distinguishable from queue rejection (+1 more)

### Community 518 - "Requirement: Conforming no-op logger"
Cohesion: 0.20
Nodes (9): ADDED Requirements, Purpose, Requirement: Calls compile away, Requirement: Conforming no-op logger, Scenario: Every call succeeds silently, Scenario: Level control is still honored, Scenario: NullLogger satisfies the concept, Scenario: Optimized loop leaves no logging residue (+1 more)

### Community 519 - "Tasks"
Cohesion: 0.20
Nodes (9): 1. nlohmann_json build integration (design D1), 2. Enum vocabulary: from_string, JSON, formatter (design D2), 3. Universal to_string inventory (design D9), 4. FormatWithLocation, packing, deferred LogRecord (design D3–D5), 5. Multi-producer shard transport (design D6–D7), 6. Logger API migration (design D8, D10), 7. Concurrency and latency verification, 8. Full-matrix integration checks (+1 more)

### Community 520 - "Requirement: Sharded drop accounting without contention"
Cohesion: 0.20
Nodes (9): MODIFIED Requirements, Requirement: Sharded drop accounting without contention, Scenario: Drop summary emitted without throttle, Scenario: Failed summary push preserves counters, Scenario: Flush-time drop summary is emitted, Scenario: Full shard drops only that shard's producer, Scenario: Snapshot aggregates all shards, Scenario: Summary includes all drop causes (+1 more)

### Community 521 - "ADDED Requirements"
Cohesion: 0.20
Nodes (9): ADDED Requirements, Purpose, Requirement: Pre-allocated shard pool, Requirement: Shard Draining and pool return, Requirement: Thread-local slot registration and pool exhaustion, Scenario: Freed shard is reusable, Scenario: Pool exhaustion counts drops instead of aborting, Scenario: Zero steady-state allocation (+1 more)

### Community 522 - "ADDED Requirements"
Cohesion: 0.04
Nodes (53): ADDED Requirements, Purpose, Requirement: At least one settings directory is required, Requirement: CLI log level overrides loaded settings, Requirement: Command-line contract is documented, Requirement: Command-line types are serializable, Requirement: Fixed file names produce the four settings pairs, Requirement: Global and local directory shapes are validated (+45 more)

### Community 523 - "Proposal"
Cohesion: 0.20
Nodes (9): Capabilities, Coverage budget, Impact, Modified Capabilities, New Capabilities, Proposal, Unreachable-line policy, What Changes (+1 more)

### Community 524 - "BatchCountingSink"
Cohesion: 0.04
Nodes (35): BatchCountingSink, events, events_at_hook, hooks, BatchGatedSink, entered, flushes, hold (+27 more)

### Community 525 - "Requirement: Error code catalogue"
Cohesion: 0.20
Nodes (9): MODIFIED Requirements, Requirement: Error code catalogue, Scenario: Conflict formats by name, Scenario: Conflict has stable value and naming, Scenario: Conflict is distinguishable from NotInitialized, Scenario: Enumerators are available and distinct, Scenario: Success is representable, Scenario: Throttle rejection is distinguishable from queue rejection (+1 more)

### Community 526 - "TransitionResult"
Cohesion: 0.07
Nodes (28): Управление состояниями (SM), State management (SM), Entry, name, value, EnumTraits<nexigen::contracts::TransitionResult>, entries, from_string() (+20 more)

### Community 527 - "ADDED Requirements"
Cohesion: 0.20
Nodes (9): ADDED Requirements, Purpose, Requirement: Runner logging is cold path only, Requirement: Suite metadata preserves runner affinity, Scenario: Application hot paths are untouched, Scenario: Missing runner lists mean no pinning, Scenario: Only runner processes write the runner log, Scenario: Suite directory reproduces affinity (+1 more)

### Community 528 - "Tasks"
Cohesion: 0.20
Nodes (9): 1. Runner module boilerplate, 2. Resource_metadata / Exit_metadata, 3. Instance directory creation and resource.json, 4. Settings generation, 5. Process launch and supervision, 6. CLI binary, 7. Build and full verification matrix, Follow-up (not part of this change) (+1 more)

### Community 529 - "metric_mapping_test.cpp"
Cohesion: 0.12
Nodes (38): suite_error_gate(), test_code_change_logs_immediately(), test_filtered_level_does_not_mark_logged(), test_filtered_recovery_still_closes_episode(), test_first_error_and_recovery_bypass_exhausted_budget(), test_first_error_opens_episode_and_logs(), test_flapping_restarts_the_hold_window(), test_forced_repeat_at_suppressed_threshold() (+30 more)

### Community 530 - "Requirement: Live updates use Server-Sent Events"
Cohesion: 0.20
Nodes (9): MODIFIED Requirements, Requirement: Live updates use Server-Sent Events, Scenario: All streams are available, Scenario: Heartbeat keeps the connection alive, Scenario: Replay then live, Scenario: Slow client is closed, Scenario: SSE headers are correct, Scenario: Tree snapshots are streamed (+1 more)

### Community 531 - "ADDED Requirements"
Cohesion: 0.06
Nodes (32): ADDED Requirements, Purpose, Requirement: CANopen vocabulary is canonical and serializable, Requirement: COB-ID routes follow the predefined set and EDS overrides, Requirement: EDS and DCF files produce immutable dictionaries, Requirement: PDO payloads unpack bit-exactly, Requirement: SDO frames decode and segmented transfers assemble, Requirement: The core is transport- and UI-independent (+24 more)

### Community 532 - "Requirements"
Cohesion: 0.25
Nodes (7): canopen/core Specification, Purpose, Requirement: The core is transport- and UI-independent, Requirements, Scenario: Core links without transport, Scenario: Deterministic decode, Scenario: Viewer compatibility

### Community 533 - "Design"
Cohesion: 0.20
Nodes (9): Context, D1 — Header-only `tools/detail/cli.hpp` with `nexigen::tools::parse_u64`, D2 — Unify on the `parse_u64` name, Decisions, Design, Goals / Non-Goals, Migration Plan, Open Questions (+1 more)

### Community 534 - "Requirement: HTTP listener is loopback by default"
Cohesion: 0.20
Nodes (9): hub/http-api delta spec, MODIFIED Requirements, Requirement: HTTP listener is loopback by default, Scenario: Bracketed IPv6 listener is honored, Scenario: Default listener is localhost, Scenario: Full-dual-stack wildcard binds both families, Scenario: Invalid address fails startup, Scenario: Listen override is honored (+1 more)

### Community 535 - "UpdateCoordinator"
Cohesion: 0.04
Nodes (38): compute_deadline(), std::formatter<nexigen::sm::UpdateCoordinator>, UpdateCoordinator, em_client_, group_index_, manager_, next_request_id_, previous_state_ (+30 more)

### Community 536 - "Requirement: Merged settings apply to provider configuration"
Cohesion: 0.20
Nodes (9): ADDED Requirements, MODIFIED Requirements, Requirement: Merged settings apply to provider configuration, Requirement: Worker thread settings preserve legacy affinity compatibility, Scenario: Canonical worker fields merge across sources, Scenario: Legacy affinity maps to the worker CPU set, Scenario: Legacy environment override remains effective, Scenario: Provider config receives every mapped field (+1 more)

### Community 537 - "Counter"
Cohesion: 0.08
Nodes (23): ComTestMeter, evicted, lost, publish_failed, published, received, Counter, calls (+15 more)

### Community 538 - "ADDED Requirements"
Cohesion: 0.20
Nodes (9): ADDED Requirements, Requirement: Crash cleanup before restart, Requirement: Dependency-ordered startup, Requirement: Startup-timeout recovery policy, Scenario: Dependent waits for its dependency, Scenario: Missing dependency fails startup, Scenario: Relaunch reuses the same identifiers, Scenario: Timed-out process is logged and recovered (+1 more)

### Community 539 - "ADDED Requirements"
Cohesion: 0.20
Nodes (9): ADDED Requirements, Purpose, Requirement: Declarative health manifest, Requirement: Manifest diagnostics, Requirement: Manifest serialization, Scenario: Manifest configures supervision, Scenario: Manifest renders its processes, Scenario: Manifest round-trips (+1 more)

### Community 540 - "ADDED Requirements"
Cohesion: 0.20
Nodes (9): ADDED Requirements, Purpose, Requirement: Declarative state-management manifest, Requirement: Manifest diagnostics, Requirement: Manifest serialization, Scenario: Manifest configures the arbitration, Scenario: Manifest renders its groups, Scenario: Manifest round-trips (+1 more)

### Community 541 - "ADDED Requirements"
Cohesion: 0.20
Nodes (9): ADDED Requirements, Purpose, Requirement: Performance metrics, Requirement: Telemetry diagnostics, Requirement: Transition audit log, Scenario: Metrics reflect arbitration behavior, Scenario: Telemetry renders its counters, Scenario: Transitions are journaled without blocking (+1 more)

### Community 542 - "LateEventPolicy"
Cohesion: 0.05
Nodes (41): Capabilities, `synchro`: фазовая сетка поверх событий, Горячий и холодный путь, Ключевые типы, Контракты и границы, Связи, Читать дальше, Entry (+33 more)

### Community 543 - "Requirements"
Cohesion: 0.05
Nodes (42): hw/can/sender-app Specification, Purpose, Requirement: Driver errors are surfaced without hiding state, Requirement: Only transmittable messages reach the driver, Requirement: Startup, shutdown and telemetry are explicit, Requirement: The sender accepts a channel list, Requirement: The submit path does not re-batch admitted packets, Requirement: The transmit queue holds whole packets (+34 more)

### Community 544 - "Requirements"
Cohesion: 0.05
Nodes (38): phm/manifest Specification, Purpose, Requirement: Alive count configuration, Requirement: Declarative health manifest, Requirement: Expected process identity, Requirement: Fork/join configuration, Requirement: Manifest diagnostics, Requirement: Manifest serialization (+30 more)

### Community 545 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Compile-time generator, 2. Migrate builtin schemas, 3. Producer surface, 4. Verification, Tasks

### Community 546 - "Requirements"
Cohesion: 0.20
Nodes (9): Purpose, Requirement: Performance metrics, Requirement: Telemetry diagnostics, Requirement: Transition audit log, Requirements, Scenario: Metrics reflect arbitration behavior, Scenario: Telemetry renders its counters, Scenario: Transitions are journaled without blocking (+1 more)

### Community 547 - "ProbeSink"
Cohesion: 0.22
Nodes (6): ProbeSink, batch_status, batches, flush_status, flushes, suite_composite_injection()

### Community 548 - "monitor.cpp"
Cohesion: 0.08
Nodes (19): PdoConfigWrite, changed, cob_changed, disabled, epoch, new_cob, old_cob, pdo (+11 more)

### Community 549 - "SyncConsumerConfig"
Cohesion: 0.14
Nodes (12): SyncRunner<Logger>::consumer(), SyncRunner<Logger>::create(), SyncRunner<Logger>::run(), SyncRunner<Logger>::run_once(), SyncRunner<Logger>::~SyncRunner(), SyncRunner<Logger>::to_string(), SyncRunner<Logger>::wait_set(), SyncRunner<Logger>::wake_up() (+4 more)

### Community 550 - "cstdio"
Cohesion: 0.02
Nodes (118): LocalTimeBase, fail(), run_wait_loop(), build_bounds(), expect(), main(), print_histogram(), work_units() (+110 more)

### Community 551 - "TransportHeader"
Cohesion: 0.04
Nodes (36): std::formatter<nexigen::com::TransportHeader>, TransportHeader, app_id, pid, publisher_id, sequence, Requirement: Raw introspection subscriber, Requirement: Transport header serialization (+28 more)

### Community 552 - "unique_service"
Cohesion: 0.17
Nodes (26): consumer_metric_conflict(), make_payload(), now_ns(), publish(), test_attachment_and_delegation(), test_clock_fault_in_check_timeout(), test_clock_fault_in_handle_event(), test_consumer_instruments_are_registered() (+18 more)

### Community 553 - "Snapshot"
Cohesion: 0.05
Nodes (35): Delivery: a worker and a snapshot, Доставка: воркер и снимок, Snapshot, realtime_offset_ns, stamp, std::formatter<nexigen::chrono::Snapshot>, Context, D0. A concept moves to `core` only when it removes a dependency edge (+27 more)

### Community 554 - "ADDED Requirements"
Cohesion: 0.07
Nodes (26): ADDED Requirements, Purpose, Requirement: Live and Replay modes share one list, Requirement: Named stream list, Requirement: Replay transport controls, Requirement: Single active stream, Requirement: Single-video display, Requirement: Streams disappear when stale (+18 more)

### Community 555 - "EventChannel"
Cohesion: 0.05
Nodes (19): InputSubscription, channel_, EventChannel, node_, std::formatter<nexigen::com::EventChannel<T>>, Capabilities, Impact, Modified Capabilities (+11 more)

### Community 556 - "Requirement: Quiescable logger contract"
Cohesion: 0.10
Nodes (20): logging/logger-quiescence Specification, Purpose, Requirement: Post-quiescence records are dropped without blocking, Requirement: Quiescable logger contract, Requirement: Quiescence is terminal and idempotent, Requirement: Quiescence stops the consumer and keeps the logger alive, Requirements, Scenario: Composite quiesces every member (+12 more)

### Community 557 - "Requirements"
Cohesion: 0.04
Nodes (46): logging/logging-settings Specification, Purpose, Requirement: Environment overrides are documented and typed, Requirement: Explicit compile-time capacity limits are checked, Requirement: File-size explicit presence is tracked, Requirement: Invalid input degrades to best effort, Requirement: Message capacity explicit presence is tracked, Requirement: Runnable single-file settings example (+38 more)

### Community 558 - "Requirement: Dependency-ordered startup"
Cohesion: 0.14
Nodes (13): MODIFIED Requirements, Requirement: Dependency-ordered startup, Requirement: Startup-timeout recovery policy, Scenario: Cross-state dependency is rejected, Scenario: Dependent waits for its dependency, Scenario: Dependent waits for Terminated, Scenario: Exhausted startup budget fails the transition, Scenario: Missing dependency fails startup (+5 more)

### Community 559 - "Tasks"
Cohesion: 0.07
Nodes (29): Context, D2: Per-module coverage gates in the report tool, D3: Function-pointer diagnostic sink, D4: Status-returning stream reconciliation, D5: Header parsing helper, D6: One warning at the state-write helper, D7: Build pinning and portable mode, Decisions (+21 more)

### Community 560 - "provided_services"
Cohesion: 0.22
Nodes (9): provided_services, required_services, communication, history_size, max_subscribers, service_name, buffer_capacity, report_overflow_to_phm (+1 more)

### Community 561 - "phm_supervision"
Cohesion: 0.22
Nodes (9): max_duration_ms, source_checkpoint_id, target_checkpoint_id, alive_checkpoint_id, cycle_time_ms, deadline_supervision, max_margin_ms, recovery_action (+1 more)

### Community 562 - "processes"
Cohesion: 0.22
Nodes (9): ADAS_FG, MachineState, processes, app_id, args, dependencies, executable_path, function_groups (+1 more)

### Community 563 - "storage"
Cohesion: 0.22
Nodes (9): buffer_size_kb, max_interval_ms, storage, buffer_flush, default_min_level, enabled, file_prefix, format (+1 more)

### Community 564 - "crash_dump"
Cohesion: 0.22
Nodes (9): enabled, min_level, output_directory, ring_buffer_capacity, triggers, crash_dump, on_level, on_signal (+1 more)

### Community 565 - "descriptive_statistics"
Cohesion: 0.22
Nodes (9): compute_mean, compute_min_max, compute_stddev, zero_count_behavior, export_raw_buckets, target_quantiles, math_post_processing, descriptive_statistics (+1 more)

### Community 566 - "TraceDaemonConfig"
Cohesion: 0.04
Nodes (44): std::formatter<nexigen::tracing::TraceDaemonConfig>, to_string(), TraceDaemonConfig, app_name, bg_cpu_affinity, drain_interval_ms, dump_directory, max_dump_files (+36 more)

### Community 567 - "Высокоуровневые требования: Архитектура управления состояниями платформы Nexigen"
Cohesion: 0.22
Nodes (8): 1. Общие положения, 2.1. `nexigen::sm` — Управление состояниями системы (State Management), 2.2. `nexigen::exec` — Исполнительная часть (Execution Management), 2.3. `nexigen::phm` — Контроль здоровья платформы (Platform Health Management), 2. Требования к распределению ответственности по пространствам имен, 3. Схема взаимодействия подсистем (Sequence Diagram), 4. Требования к реализации межпроцессного взаимодействия (C++23 + iceoryx2), Высокоуровневые требования: Архитектура управления состояниями платформы Nexigen

### Community 568 - "Requirement: Invalid input degrades to best effort"
Cohesion: 0.11
Nodes (17): MODIFIED Requirements, REMOVED Requirements, Requirement: Canonical and legacy worker settings merge deterministically, Requirement: Environment overrides are documented and typed, Requirement: Invalid input degrades to best effort, Scenario: Affinity override accepts a core list, Scenario: Invalid enum value keeps the previous value, Scenario: Level override parses enum names (+9 more)

### Community 569 - "Requirement: Runnable composite logger example"
Cohesion: 0.22
Nodes (8): ADDED Requirements, Requirement: Runnable composite logger example, Scenario: Both accessor forms address the same sink, Scenario: Composite diagnostics render, Scenario: Global level control fans out, Scenario: Heterogeneous sinks receive the same record, Scenario: Per-sink configuration stays independent, Spec Delta

### Community 570 - "Requirement: Runnable file logger example"
Cohesion: 0.22
Nodes (8): ADDED Requirements, Requirement: Runnable file logger example, Scenario: Affinity outcome is reported, Scenario: Cold-path read-back verification, Scenario: Configuration is inspectable, Scenario: Configured JSONL file is produced, Scenario: UTF-8 messages survive the pipeline, Spec Delta

### Community 571 - "CaptureConfig"
Cohesion: 0.14
Nodes (14): CaptureConfig, bitstream, codec, height, max_payload_bytes, service, width, LiveCaptureThread::LiveCaptureThread() (+6 more)

### Community 572 - "MODIFIED Requirements"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: Documented example invocation, Requirement: Runnable example catalogue, Scenario: Example executables exist after a default build, Scenario: Examples are self-contained, Scenario: Reader can build and run an example from the README, Scenario: Stale duplicated build notes are removed, Spec Delta

### Community 573 - "Requirement: Suite manifest is validated before launch"
Cohesion: 0.06
Nodes (30): ADDED Requirements, MODIFIED Requirements, REMOVED Requirements, Requirement: Application settings directory merges over the suite directory, Requirement: Settings sources merge per application, Requirement: Suite manifest has a fixed schema, Requirement: Suite manifest is validated before launch, Scenario: Application directory replaces the suite directory (+22 more)

### Community 574 - "MODIFIED Requirements"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: Documented example invocation, Requirement: Runnable example catalogue, Scenario: Example executables exist after a default build, Scenario: Examples are self-contained, Scenario: Reader can build and run an example from the README, Scenario: Stale duplicated build notes are removed, Spec Delta

### Community 575 - "MODIFIED Requirements"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: Documented example invocation, Requirement: Runnable example catalogue, Scenario: Example executables exist after a default build, Scenario: Examples are self-contained, Scenario: Reader can build and run an example from the README, Scenario: Stale duplicated build notes are removed, Spec Delta

### Community 576 - "MODIFIED Requirements"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: Documented example invocation, Requirement: Runnable example catalogue, Scenario: Example executables exist after a default build, Scenario: Examples are self-contained, Scenario: Reader can build and run an example from the README, Scenario: Stale duplicated build notes are removed, Spec Delta

### Community 577 - "MODIFIED Requirements"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: Documented example invocation, Requirement: Runnable example catalogue, Scenario: Example executables exist after a default build, Scenario: Examples are self-contained, Scenario: Reader can build and run an example from the README, Scenario: Stale duplicated build notes are removed, Spec Delta

### Community 578 - "MODIFIED Requirements"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: Documented example invocation, Requirement: Runnable example catalogue, Scenario: Example executables exist after a default build, Scenario: Examples are self-contained, Scenario: Reader can build and run an example from the README, Scenario: Stale duplicated build notes are removed, Spec Delta

### Community 579 - "Tasks"
Cohesion: 0.22
Nodes (8): 1. Hub model, 2. Discovery and inotify, 3. Streaming, 4. HTTP API and SSE, 5. Web UI, 6. CLI, build, and documentation, 7. Integration verification, Tasks

### Community 580 - "ADDED Requirements"
Cohesion: 0.22
Nodes (8): ADDED Requirements, Requirement: A failed exec fails the start visibly, Requirement: Setup handshake completes only after a successful exec, runner/process-supervision delta spec, Scenario: Nonexistent binary fails visibly without resource.json, Scenario: Redirected streams do not hide the failure, Scenario: Setup failures still fail the start before exec, Scenario: Successful exec observes EOF, not a pre-exec magic write

### Community 581 - "Requirement: Dynamic quota updates are race-free"
Cohesion: 0.22
Nodes (8): ADDED Requirements, logging/spam-protection delta spec, REMOVED Requirements, Requirement: Dynamic quota updates are race-free, Requirement: Dynamic quota updates are wait-free, Scenario: Boundary mixture of fields is tolerated, Scenario: Config change takes effect without stopping producers, Scenario: No torn quota read

### Community 582 - "Requirement: Child environment and CPU affinity are configurable"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: Child environment and CPU affinity are configurable, Scenario: Application name is passed via argv, Scenario: CPU affinity restricts the child, Scenario: Environment entries are visible to the child, Scenario: Invalid CPU index is rejected before fork, Scenario: Runner identity takes precedence, Spec Delta

### Community 583 - "Requirement: Trace spans carry the application name"
Cohesion: 0.22
Nodes (8): ADDED Requirements, MODIFIED Requirements, Requirement: Sink configuration serialization, Requirement: Trace spans carry the application name, Scenario: Empty app name is omitted or empty, Scenario: Sink configs round-trip through JSON, Scenario: Span line carries the app field, Spec Delta

### Community 584 - "Requirement: Initialization follows a fixed order"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: Initialization follows a fixed order, Scenario: Best-effort partial application does not trigger rollback, Scenario: Failure rolls back partial initialization, Scenario: Logger is ready before providers start, Scenario: Repeated initialization is idempotent, Scenario: Required worker-attribute failure starts no non-RT fallback, Spec Delta

### Community 585 - "Requirements"
Cohesion: 0.07
Nodes (26): Purpose, Requirement: Live and Replay modes share one list, Requirement: Named stream list, Requirement: Replay transport controls, Requirement: Single active stream, Requirement: Single-video display, Requirement: Streams disappear when stale, Requirement: Viewer state serialization (+18 more)

### Community 586 - "WorkloadSpec"
Cohesion: 0.05
Nodes (44): is_video(), Mode, McapChunked1m, McapChunked256k, McapNoMessageIndex, McapUnchunked, McapVideo, NxrecBatched1m (+36 more)

### Community 588 - "CanRecordRing"
Cohesion: 0.03
Nodes (50): D4. Reuse `co_map_epoch`; no ring layout change, 3. CanOpen, backend, and CLI, CanOpenReindexer::progress(), ReindexProgress::ratio(), ReindexProgress::to_string(), ReindexProgress, active, scanned (+42 more)

### Community 589 - "Decisions"
Cohesion: 0.05
Nodes (36): SampleHeader, publisher_id, sequence, Context, D10: Concurrency and memory rules inside the benchmark, D1: Separate opt-in benchmark tree and target, D2: Two sinks per candidate, D3: Deterministic shared payload stream (+28 more)

### Community 591 - "ADDED Requirements"
Cohesion: 0.22
Nodes (8): ADDED Requirements, Purpose, Requirement: Application state diagnostics, Requirement: Report application state, Scenario: Application reports running, Scenario: Reporter renders its state, Scenario: Unreported application stays starting, Spec Delta

### Community 592 - "Requirement: Missing acknowledgement escalates to the watchdog"
Cohesion: 0.08
Nodes (24): ADDED Requirements, MODIFIED Requirements, Requirement: Local process recovery, Requirement: Missing acknowledgement escalates to the watchdog, Requirement: Recovery outcome vocabulary, Requirement: Recovery request correlation, Requirement: SafeState escalation, Scenario: Absent acknowledgement fires the watchdog (+16 more)

### Community 593 - "E2eStatus"
Cohesion: 0.06
Nodes (29): E2eStatus, Error, Ok, Repeated, WrongSequence, Entry, name, value (+21 more)

### Community 594 - "exec/application-state Specification"
Cohesion: 0.20
Nodes (9): exec/application-state Specification, Purpose, Requirement: Application state diagnostics, Requirement: Report application state, Requirements, Scenario: Application reports running, Scenario: Reporter is reachable from COM-gated consumers, Scenario: Reporter renders its state (+1 more)

### Community 595 - "production_main.cpp"
Cohesion: 0.16
Nodes (25): base_settings(), compute_stats(), directory_bytes(), heap_in_use(), main(), Options, keep, out_directory (+17 more)

### Community 597 - "Requirement: Dependency-ordered startup"
Cohesion: 0.14
Nodes (13): MODIFIED Requirements, Requirement: Dependency-ordered startup, Requirement: Startup-timeout recovery policy, Scenario: Cross-state dependency is rejected, Scenario: Dependent waits for its dependency, Scenario: Dependent waits for Terminated, Scenario: Exhausted startup budget fails the transition, Scenario: Missing dependency fails startup (+5 more)

### Community 598 - "Requirements"
Cohesion: 0.06
Nodes (35): phm/supervision Specification, Purpose, Requirement: Alive supervision, Requirement: Babbling idiot protection, Requirement: Core isolation, Requirement: Deadline supervision, Requirement: Exhaustion escalates instead of restarting, Requirement: Lifecycle-armed supervision (+27 more)

### Community 599 - "next_deadline"
Cohesion: 0.12
Nodes (21): add_interval(), deadline_less(), next_deadline(), Context, Decisions, Design, Goals / Non-Goals, Risks / Trade-offs (+13 more)

### Community 600 - "Requirement: Daemon readiness is reported"
Cohesion: 0.15
Nodes (12): ADDED Requirements, MODIFIED Requirements, Requirement: Daemon readiness is reported, Requirement: Process lifecycle states, Scenario: Daemon reports readiness before serving, Scenario: Daemon terminating before readiness is a failure, Scenario: Non-reporting daemon starts running, Scenario: Non-reporting process lifecycle (+4 more)

### Community 601 - "build-test"
Cohesion: 0.17
Nodes (12): name, runs-on, strategy, timeout-minutes, build_type, cmake_args, container_options, name (+4 more)

### Community 602 - "ImportStats"
Cohesion: 0.05
Nodes (54): Context, Design, Goals / Non-Goals, Risks / Trade-offs, 2. Log viewer model, civil_to_epoch_ns(), ImportSession::ratio(), ImportSession::to_string() (+46 more)

### Community 603 - "example_of_log_daemon_config.yaml"
Cohesion: 0.25
Nodes (7): daemon_name, sinks, throttling, burst_limit, enabled, max_messages_per_sec_per_context, version

### Community 604 - "network"
Cohesion: 0.25
Nodes (8): enabled, listen_port, control_server, default_min_level, enabled, endpoint, protocol, network

### Community 605 - "nexigen::phm — the Platform Health Manager"
Cohesion: 0.05
Nodes (38): Unreleased — coverage-debt-wave3, Alive supervision, Code map, Deadline supervision, Identity, Key invariants and gotchas, Logical supervision, nexigen::phm — the Platform Health Manager (+30 more)

### Community 606 - "example_of_metrics_daemon_config.yaml"
Cohesion: 0.25
Nodes (7): daemon_name, resources, bg_cpu_affinity, max_memory_mb, priority_nice, scheduling_policy, version

### Community 607 - "os_telemetry"
Cohesion: 0.25
Nodes (8): cgroup_root, enabled, network_interfaces, proc_fs_path, thermal_zones, os_telemetry, name, path

### Community 608 - "Спецификация требований к демону сбора метрик и мониторинга ресурсов (MetricsDaemon)"
Cohesion: 0.25
Nodes (7): 1. Введение и область применения, 2. Жизненный цикл и изоляция ресурсов (Lifecycle & CPU Affinity), 3. Механизм чтения, сброса и математической постобработки (Scraping & Post-Processing), 4. Контроль квот и интеграция с PHM (Resource Watchdog & Alerting), 5. Интерфейсы экспорта и хранения (Exporters & Persistence), 6. Конфигурация (MetricsDaemon Manifest), Спецификация требований к демону сбора метрик и мониторинга ресурсов (MetricsDaemon)

### Community 609 - "Спецификация требований к демону трассировки (TraceDaemon)"
Cohesion: 0.25
Nodes (7): 1. Введение и область применения, 2. Жизненный цикл и изоляция ресурсов (Lifecycle & CPU Affinity), 3. Режимы работы и сбор данных (Collection Modes), 4. Интеграция с трассировкой ядра ОС (Kernel & Scheduling Trace), 5. Формат экспорта и визуализация (Perfetto Serialization), 6. Конфигурация (TraceDaemon Manifest), Спецификация требований к демону трассировки (TraceDaemon)

### Community 610 - "ADDED Requirements"
Cohesion: 0.04
Nodes (46): ADDED Requirements, Purpose, Requirement: Driver and cleanup scripts, Requirement: Event-driven receive, Requirement: Flaky receiver terminates and the platform raises it, Requirement: Generated manifests and daemon configuration, Requirement: Per-vector trace propagation, Requirement: Platform integration of every application (+38 more)

### Community 611 - "Requirement: Runnable console logger example"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: Runnable console logger example, Scenario: Console diagnostics render, Scenario: Levels format directly, Scenario: Multi-threaded console logging completes, Scenario: Runtime level filtering is visible, Spec Delta

### Community 612 - "Requirements"
Cohesion: 0.09
Nodes (22): metrics/state-gauge Specification, Purpose, Requirement: Multi-threaded last-writer-wins, Requirement: Single-threaded state storage, Requirement: State read surface, Requirement: State recording surface, Requirement: State reset windows, Requirement: State serialization contract (+14 more)

### Community 613 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 614 - "CaptureThread"
Cohesion: 0.04
Nodes (32): IngressQueue, affinity_is_allowed(), CaptureStats, ingress_size, last_error, overflow, publishers, received (+24 more)

### Community 615 - "Requirement: SpscShardRing overflow policies"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Purpose, Requirement: SpscShardRing overflow policies, Scenario: DropNewest never blocks the producer, Scenario: Overflow policy is configurable at runtime, Scenario: OverwriteOldest is TSan-clean, Spec Delta

### Community 616 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 617 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 618 - "ExecutionTimeMonitor"
Cohesion: 0.08
Nodes (10): ExecutionTimeMonitor, impl_, std::formatter<nexigen::exec::detail::ExecutionTimeMonitor>, to_string(), Context, Decisions, Design, Goals / Non-Goals (+2 more)

### Community 619 - "SyncConsumer"
Cohesion: 0.03
Nodes (40): Measured results, std::formatter<nexigen::synchro::SyncConsumer<Logger>>, SyncConsumer, impl_, SyncConsumerImpl, std::formatter<nexigen::synchro::SyncGenerator<Logger>>, SyncGenerator, impl_ (+32 more)

### Community 620 - "Requirement: App bootstrap loads files or uses defaults"
Cohesion: 0.25
Nodes (7): MODIFIED Requirements, Requirement: App bootstrap loads files or uses defaults, Scenario: Create with a settings directory, Scenario: Create without a settings directory, Scenario: Help is not an error, Scenario: Settings failure prints diagnostics, Spec Delta

### Community 621 - "Requirement: LogDaemon configuration"
Cohesion: 0.09
Nodes (21): ADDED Requirements, MODIFIED Requirements, Requirement: Daemon formats a final JSON line, Requirement: Daemon reports storage failures, Requirement: Daemon writes to disk with rotation, Requirement: LogDaemon configuration, Scenario: Buffered lines do not cross a rotation boundary, Scenario: Config loads from file (+13 more)

### Community 622 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 623 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 624 - "Requirements"
Cohesion: 0.04
Nodes (50): examples/simulation-suite Specification, Purpose, Requirement: Driver and cleanup scripts, Requirement: Event-driven receive, Requirement: Flaky receiver terminates and the platform raises it, Requirement: Generated manifests and daemon configuration, Requirement: Per-vector trace propagation, Requirement: Platform integration of every application (+42 more)

### Community 625 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 626 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 627 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Coverage above 95%, 2. Coverage gate, 3. clang-tidy, 4. Documentation, 5. Verification, Tasks, Workflow follow-up

### Community 628 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 629 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 630 - "Tasks"
Cohesion: 0.10
Nodes (19): boundary_master(), Context, D1. Config flag `publish_unchanged` (default `true`), D2. Change detection via a per-recording-unit generation counter, D3. Occupied-slot list for O(occupied) harvest, D4. Per-batch omitted accounting, D5. (Measured) Boundary-table footprint and first-touch latency — deferred, Decisions (+11 more)

### Community 631 - "Requirement: State write failures are reported"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: State write failures are reported, Scenario: Failed instance exit write is recorded, Scenario: Failed suite exit write is recorded, Scenario: Failed suite state write is recorded, Scenario: Successful writes stay quiet, Spec Delta

### Community 632 - "Requirement: Documented example invocation"
Cohesion: 0.17
Nodes (11): MODIFIED Requirements, Requirement: Documented example invocation, Requirement: Runnable example catalogue, Scenario: Example executables exist after a default build, Scenario: Examples are self-contained, Scenario: Reader can build and run an example from the README, Scenario: Reader can run and clean the command-line settings example, Scenario: Reader can run and clean the suite demonstration (+3 more)

### Community 633 - "CanDriver"
Cohesion: 0.05
Nodes (30): CanDriver, VirtualCanDriver, impl_, D10 - Configuration and CLI, D11 - Failure and shutdown behavior, D1 - Vendor-neutral `CanDriver`, not an OS CAN adapter, D2 - One `CanMessage` value with an explicit kind, D3 - Driver metadata is authoritative (+22 more)

### Community 634 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 635 - "CliOptions"
Cohesion: 0.05
Nodes (46): Context, D1. Auto-detect, then explicit override, D2. Scale the atlas and style before the first frame, D3. Startup-only memory and no hot-path impact, D4. CLI and documentation contract, D5. Verification, Decisions, Design (+38 more)

### Community 636 - "Requirement: Settings sources merge per application"
Cohesion: 0.25
Nodes (8): Requirement: Settings sources merge per application, Scenario: Application global path replaces the suite path, Scenario: Invalid settings values fail the launch, Scenario: Local path is resolved from the manifest directory, Scenario: Local settings override global settings, Scenario: Missing settings files keep defaults, Scenario: Suite global settings apply by default, Scenario: Unreadable settings file fails the launch

### Community 637 - "Requirement: Suite manifest is validated before launch"
Cohesion: 0.25
Nodes (8): Requirement: Suite manifest is validated before launch, Scenario: CPU index outside the online set is rejected, Scenario: Duplicate application identity is rejected, Scenario: Invalid settings paths are rejected, Scenario: Unknown impact value is rejected, Scenario: Unknown log level is rejected, Scenario: Unsafe identity or relative run directory is rejected, Scenario: Validation failure starts nothing

### Community 638 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 639 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Runner logging facade and global settings, 2. Runner affinity and child isolation, 3. CLI logging, 4. Suite supervisor logging, 5. Documentation, 6. Integration verification, Tasks

### Community 640 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 641 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 642 - "Requirement: Optional worker logger"
Cohesion: 0.25
Nodes (7): chrono/chrono-provider delta spec, MODIFIED Requirements, Requirement: Optional worker logger, Scenario: Clock log level serializes, Scenario: Double start with a logger is rejected without rebinding, Scenario: Worker logs through the bound logger, Scenario: Worker runs without a logger

### Community 643 - "Requirement: Thread-local slot registration"
Cohesion: 0.25
Nodes (7): logging/multi-producer delta spec, MODIFIED Requirements, Requirement: Thread-local slot registration, Scenario: Registration happens once per thread, Scenario: Steady-state path never contends, Scenario: TLS cache exhaustion drops without burning registration slots, Scenario: Two threads get two distinct shards

### Community 644 - "Requirement: Suite manifest has a fixed schema"
Cohesion: 0.25
Nodes (7): MODIFIED Requirements, Requirement: Suite manifest has a fixed schema, Scenario: Complete manifest is accepted, Scenario: Optional fields default deterministically, Scenario: Runner name is optional, Scenario: Unknown fields are ignored, Spec Delta

### Community 645 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 646 - "string"
Cohesion: 0.25
Nodes (5): BusMeterIdentity, name, version, to_string(), BusMeterIdentity::to_string()

### Community 647 - "RecordKind"
Cohesion: 0.05
Nodes (37): 1.1 Назначение, 1.2 Область действия, 1.3 Связь с `nexigen-logview`, 1.4 Термины, 1. Назначение и область, 3.1 `CanMessage` (входной кадр), 3.2 `CanChannelStatus` (статус канала), 3.3 `CanIngressRecord` (передача в UI) (+29 more)

### Community 648 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 649 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Baseline and scaffolding, 2. Extract JSON enum validators, 3. Recompose `json_enum_fields_valid`, 4. Extend unit tests, 5. Verification and quality gates, Tasks, Workflow follow-up

### Community 650 - "Tasks"
Cohesion: 0.29
Nodes (6): 1. Baseline and scaffolding, 2. Decompose `validate_suite_manifest`, 3. Extend unit tests, 4. Verification and quality gates, Tasks, Workflow follow-up

### Community 651 - "http_server_test.cpp"
Cohesion: 0.17
Nodes (26): connect_loopback(), fill_bulk_stream(), test_http_max_clients(), test_http_reset_client(), test_http_server(), test_http_server_all_stream_sse(), test_http_server_backpressure(), test_http_server_cursor_resume() (+18 more)

### Community 652 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 653 - "ADDED Requirements"
Cohesion: 0.13
Nodes (14): ADDED Requirements, Requirement: Recovery response carries a rejection reason, Requirement: Recovery restart consumes the restart budget, Requirement: Recovery restart is admitted asynchronously, Scenario: Accepted answer echoes the request id, Scenario: Accepted restart still publishes lifecycle, Scenario: Answer arrives before the process stops, Scenario: Budget exhaustion is not a crash retry (+6 more)

### Community 654 - "Requirement: File writer placement comes from the application pool"
Cohesion: 0.10
Nodes (20): ADDED Requirements, MODIFIED Requirements, REMOVED Requirements, Requirement: Background writer CPU core affinity, Requirement: File logger vocabulary diagnostic strings, Requirement: File writer placement comes from the application pool, Requirement: Legacy affinity does not implicitly pin the file writer, Requirement: Logging files carry no background placement (+12 more)

### Community 655 - "EventConsumerSet"
Cohesion: 0.07
Nodes (16): EventConsumerSet, count_, slots_, waitset_, wake_guard_, wake_listener_, wake_notifier_, wake_requested_ (+8 more)

### Community 657 - "check_rtti_policy.py"
Cohesion: 0.15
Nodes (16): blank_literals_and_comments(), check_compile_commands(), _entry_tokens(), find_in_text(), has_allow_marker(), has_skipped_component(), is_digit_separator(), is_production_path() (+8 more)

### Community 658 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 659 - "ADDED Requirements"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: Function Group configuration, Requirement: Function Group diagnostics, Scenario: Group switch starts its processes, Scenario: Group switch stops its processes, Scenario: Groups render their states, Spec Delta

### Community 660 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 661 - ".window"
Cohesion: 0.36
Nodes (3): PayloadBlob::create(), splitmix64(), window_offset()

### Community 662 - "ADDED Requirements"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Purpose, Requirement: PHM fault-event interface, Requirement: Recovery diagnostics, Scenario: Fault event drives SafeState, Scenario: Recovery renders its last fault, Spec Delta

### Community 663 - "execution_manager_launch.cpp"
Cohesion: 0.08
Nodes (24): main(), read_exit(), remove_tree(), temp_dir(), test_attribution(), test_finalize(), test_group_signal(), test_settle_polling() (+16 more)

### Community 664 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. LogFrame type, 2. Iceoryx2LoggerConfig, 3. Sink + logger, 4. Tests, 5. Verification matrix, Tasks, Workflow follow-up

### Community 665 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 666 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 667 - "rules"
Cohesion: 0.25
Nodes (7): context, rules, design, proposal, specs, tasks, schema

### Community 668 - "AppRegistry"
Cohesion: 0.09
Nodes (16): AppRegistry, capacity, next_color_, slots_, used_, AppSlot, color_index, hash (+8 more)

### Community 669 - "Requirement: Affinity failures are non-fatal warnings"
Cohesion: 0.25
Nodes (8): Requirement: Affinity failures are non-fatal warnings, Scenario: Applications are not affected by a failed pin, Scenario: Invalid control CPU is ignored, Scenario: Invalid logger CPU is ignored, Scenario: Kernel rejection is ignored, Scenario: Partial application is reported accurately, Scenario: Required control or logger failure aborts initialization, Scenario: Scheduler rejection is reported by attribute

### Community 670 - "Requirements"
Cohesion: 0.06
Nodes (34): chrono/chrono-settings Specification, Purpose, Requirement: Environment overrides are documented and typed, Requirement: Invalid input degrades to best effort, Requirement: Invalid sink configuration degrades to best effort, Requirement: Manual kind records ignored worker fields, Requirement: Merge precedence is file then environment, Requirement: Settings loading is cold path only (+26 more)

### Community 671 - "Requirement: HTTP listener is loopback by default"
Cohesion: 0.25
Nodes (8): Requirement: HTTP listener is loopback by default, Scenario: Default listener is localhost, Scenario: Full-dual-stack wildcard binds both families, Scenario: Invalid address fails startup, Scenario: IPv6 address forms bind AF_INET6, Scenario: Listen override is honored, Scenario: Loopback classification does not truncate IPv6 literals, Scenario: Non-loopback bind warns

### Community 672 - "Requirement: Malformed requests are rejected consistently"
Cohesion: 0.25
Nodes (8): Requirement: Malformed requests are rejected consistently, Scenario: HTTP version is unsupported, Scenario: Invalid limit and cursor values are ignored, Scenario: Invalid percent escape is treated literally, Scenario: Request line exceeds its limit, Scenario: Request line has no target, Scenario: Unsupported method does not change state, Scenario: URL cannot bypass the request-line limit

### Community 673 - "MetricDaemonConfig"
Cohesion: 0.08
Nodes (23): MetricDaemonConfig, batch_flush_interval_ms, bg_cpu_affinity, bind_address, enable_http, endpoint, http_thread, max_metrics (+15 more)

### Community 674 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 675 - "SpanRing"
Cohesion: 0.03
Nodes (63): SpanRing, head_, slots_, build_trace_dump_header(), create_directories(), incident_trace_sort_key(), is_incident_trace_name(), make_directory() (+55 more)

### Community 677 - "Requirements"
Cohesion: 0.06
Nodes (30): Purpose, Requirement: All deserialization is exception-free under `JSON_NOEXCEPTION=1`, Requirement: Complexity of decomposed functions stays within the project target, Requirement: DroppedStats deserialization is non-throwing and partial-field safe, Requirement: Identifier hex format is fixed and round-trips, Requirement: Serialization helpers do not change hot-path contracts, Requirement: SpanAttribute deserialization is all-or-nothing, Requirement: SpanRecord deserialization delegates to substructure helpers (+22 more)

### Community 678 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 679 - "ADDED Requirements"
Cohesion: 0.11
Nodes (18): ADDED Requirements, Purpose, Requirement: Lifecycle sink contract, Requirement: One sink method vocabulary, Requirement: Shared sink binding, Requirement: Sink delivery contract, Scenario: Binding costs no allocation, Scenario: Conforming sink satisfies the concept (+10 more)

### Community 680 - "ExecutionManager"
Cohesion: 0.03
Nodes (67): Unreleased — p3-42-quarantine-readmission, ExecutionManager, 1. File relocation, 2. Identifier sweep (design D2 map), 3. Spec text update, 4. Grep gate, 5. Full gate, Tasks (+59 more)

### Community 681 - "custom_metric_rules"
Cohesion: 0.29
Nodes (7): app_id, critical_threshold, metric_name, phm_Fault_id, statistic, warning_threshold, custom_metric_rules

### Community 682 - "disk_flight_recorder"
Cohesion: 0.29
Nodes (7): enabled, file_format, flush_interval_sec, flush_on_safestate, max_total_storage_mb, storage_directory, disk_flight_recorder

### Community 683 - "Event system (`com/event-system`)"
Cohesion: 0.05
Nodes (34): Channel model, Event system (`com/event-system`), FPGA gateway, Header, Limits, Loss handling, Publishing, status_channel_config() (+26 more)

### Community 684 - "3. Описание сущностей системы"
Cohesion: 0.12
Nodes (15): 1. Назначение и эксплуатационные параметры, 2. Транспортная архитектура (iceoryx2), 3.1. Заголовок события (`EventHeader`), 3.2. Маркер пустых данных (`EmptyPayload`), 3.3. Конфигурация канала (`ChannelConfig`), 3.4. Генератор событий (`EventProducer<T>`), 3.5. Базовый интерфейс приемника (`IEventConsumer`), 3.6. Приемник событий (`EventConsumer<T>`) (+7 more)

### Community 685 - "Tasks"
Cohesion: 0.40
Nodes (4): 1. Machine model and references, 2. ARXML and cross-check, 3. CLI and docs, Tasks

### Community 687 - "Requirement: Runnable simple settings example"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: Runnable simple settings example, Scenario: Example creates its own inputs, Scenario: Failures are visible, Scenario: Logger initializes from the merged files, Spec Delta

### Community 688 - "Tasks"
Cohesion: 0.29
Nodes (6): 1. Simple settings example, 2. Build and CTest registration, 3. Documentation, 4. Verification matrix, Tasks, Workflow follow-up

### Community 689 - "Requirement: CTest smoke coverage for every example"
Cohesion: 0.29
Nodes (6): MODIFIED Requirements, Requirement: CTest smoke coverage for every example, Scenario: Argument-driven smoke variants run under ctest, Scenario: Disabled examples register no tests, Scenario: Examples run under ctest, Spec Delta

### Community 690 - "Tasks"
Cohesion: 0.29
Nodes (6): 1. Fix the coverage target, 2. Add CI, 3. Documentation, 4. Verification, Tasks, Workflow follow-up

### Community 691 - "Requirement: Manifest launch settings reach each child"
Cohesion: 0.29
Nodes (7): Requirement: Manifest launch settings reach each child, Scenario: Arguments are passed exactly, Scenario: CPU affinity is restricted, Scenario: Environment additions are visible to the child, Scenario: Identity variables take precedence, Scenario: Idle timeout terminates the application, Scenario: Rejected affinity is a launch failure

### Community 692 - "Requirement: Suite status reports aggregate and application state"
Cohesion: 0.29
Nodes (7): Requirement: Suite status reports aggregate and application state, Scenario: Degraded and failed suites are distinguishable, Scenario: JSON output matches text output, Scenario: Running suite reports every application, Scenario: Status is independent of the query route, Scenario: Stopped suite reports stopped, Scenario: Unknown suite has no record

### Community 693 - "Proposal"
Cohesion: 0.29
Nodes (6): Capabilities, Impact, Modified Capabilities, Proposal, What Changes, Why

### Community 694 - "Requirement: Suite runner log path follows the runner layout"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: Suite runner log path follows the runner layout, Scenario: Missing suite id keeps the runner log unset, Scenario: Runner log resolves under the suite artifact directory, Scenario: Runner log stream is discoverable and openable, Spec Delta

### Community 695 - "Proposal"
Cohesion: 0.29
Nodes (6): Capabilities, Impact, Modified Capabilities, Proposal, What Changes, Why

### Community 696 - "Proposal"
Cohesion: 0.29
Nodes (6): Capabilities, Impact, Modified Capabilities, Proposal, What Changes, Why

### Community 697 - "Requirement: Embedded script parses and bootstraps"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: Embedded script parses and bootstraps, Scenario: Connection badge leaves the initial state, Scenario: Initial tree is fetched and rendered, Scenario: Script parses without error, Spec Delta

### Community 698 - ".collect_now"
Cohesion: 0.02
Nodes (102): 3.1 One provider per process, 3.2 The meter is the identity, not a namespace, 3.3 Creation returns a result, never a throw, 3.4 Handles are borrowed, 3. From process to instrument, 3.1 Один провайдер на процесс, 3.2 Meter — это идентичность, а не пространство имён, 3.3 Создание возвращает результат, а не бросает (+94 more)

### Community 700 - "Requirement: Stateless infrastructure policy"
Cohesion: 0.29
Nodes (6): MODIFIED Requirements, Requirement: Stateless infrastructure policy, Scenario: Components outlive the providers, Scenario: Logger and sinks receive the application name, Scenario: Policy types are validated at compile time, Spec Delta

### Community 701 - "Requirement: Application name is app-level"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: Application name is app-level, Scenario: App name is set on the aggregate, Scenario: App name renders and serializes, Scenario: Empty app name is allowed, Spec Delta

### Community 703 - "StateAck"
Cohesion: 0.05
Nodes (40): A `contracts` module, not an allow-list, ADR 0015 — Module layering gate and the shared `contracts` module, Amendment — 2026-12-13, Amendment — 2026-12-13, Consequences, Context, Coverage re-baseline, Decision (+32 more)

### Community 704 - "Tasks"
Cohesion: 0.04
Nodes (54): D16 — Tests and latency gates, D8 — Counter and Gauge layout, Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, Why (+46 more)

### Community 705 - "E2eConfig"
Cohesion: 0.06
Nodes (29): E2eConfig, data_id, max_delta_counter, profile, std::formatter<nexigen::com::E2eConfig>, E2ePending, sample_, E2ePublisher (+21 more)

### Community 706 - "ADDED Requirements"
Cohesion: 0.08
Nodes (23): ADDED Requirements, Purpose, Requirement: Bookmarks are record-level, Requirement: Filters compose without deleting data, Requirement: Find does not filter, Requirement: Selection follows record identity, Requirement: The visible index updates incrementally, Scenario: Bookmarks survive filtering (+15 more)

### Community 707 - "ADDED Requirements"
Cohesion: 0.08
Nodes (23): ADDED Requirements, Purpose, Requirement: A hard memory budget, Requirement: ECO mode protects the host, Requirement: Export is asynchronous, Requirement: Threads are low priority and placeable, Requirement: UI work is time-sliced, Scenario: Affinity is applied (+15 more)

### Community 708 - "Requirement: Runtime level control"
Cohesion: 0.29
Nodes (6): MODIFIED Requirements, Requirement: Runtime level control, Scenario: Level lowered mid-run admits more, Scenario: Level raised mid-run filters more, Scenario: Reads and writes need no synchronization primitives, Spec Delta

### Community 709 - "ADDED Requirements"
Cohesion: 0.11
Nodes (17): ADDED Requirements, Purpose, Requirement: Feed policy, Requirement: Injectable device boundary, Requirement: Watchdog diagnostics, Requirement: Watchdog ownership and lifecycle, Scenario: Clean shutdown disarms, Scenario: Expired process stops the feed (+9 more)

### Community 710 - "Design"
Cohesion: 0.29
Nodes (6): Context, Decisions, Design, Goals / Non-Goals, Open Questions, Risks / Trade-offs

### Community 711 - "Requirement: Background snapshot delivery and collection period"
Cohesion: 0.09
Nodes (22): ADDED Requirements, MODIFIED Requirements, Requirement: Background snapshot delivery and collection period, Requirement: Deferred worker start, Requirement: Optional worker logger, Requirement: Provider construction and sink binding, Requirement: Provider shutdown, Scenario: Clean shutdown drains the sink (+14 more)

### Community 712 - "DatasetInfo"
Cohesion: 0.02
Nodes (102): fail(), main(), EnumTraits<nexigen::contracts::AppState>, entries, fallback, EnumTraits<nexigen::core::LogLevel>, entries, from_string() (+94 more)

### Community 713 - "size_t"
Cohesion: 0.07
Nodes (30): layout_traits<std::array<T, N>>, count, layout_traits<T[N]>, count, FanoutStubAlpha, visit, FanoutStubBeta, visit (+22 more)

### Community 714 - "start_mode.hpp"
Cohesion: 0.22
Nodes (4): OverrunSkip, next_phase, skipped, SyncSchedule

### Community 715 - "Requirement: Feed policy"
Cohesion: 0.11
Nodes (17): phm/watchdog Specification, Purpose, Requirement: Feed policy, Requirement: Injectable device boundary, Requirement: Watchdog diagnostics, Requirement: Watchdog ownership and lifecycle, Requirements, Scenario: Clean shutdown disarms (+9 more)

### Community 716 - "Requirements"
Cohesion: 0.29
Nodes (6): execution_manager/logging Specification, Purpose, Requirement: ExecutionManager logging is cold path only, Requirements, Scenario: Application hot paths are untouched, Scenario: Only execution_manager processes write the execution_manager log

### Community 717 - "Requirement: Live updates use Server-Sent Events"
Cohesion: 0.29
Nodes (7): Requirement: Live updates use Server-Sent Events, Scenario: All streams are available, Scenario: Heartbeat keeps the connection alive, Scenario: Replay then live, Scenario: Slow client is closed, Scenario: SSE headers are correct, Scenario: Tree snapshots are streamed

### Community 719 - "Requirements"
Cohesion: 0.06
Nodes (30): core/worker-thread Specification, Purpose, Requirement: Body contract is two-phase and stop-aware, Requirement: Start publishes a readable readiness snapshot, Requirement: The worker applies its own ThreadSpec before the body, Requirement: WorkerThread accepts a configurable stack size, Requirement: WorkerThread diagnostics follow the serialization contract, Requirement: WorkerThread keeps its lifetime contract observable (+22 more)

### Community 720 - "validate.sh"
Cohesion: 0.50
Nodes (8): ccache_report(), cpp_changed_files(), ctest_summary_ok(), gate_filtered(), record_failure(), validate.sh script, timed(), usage()

### Community 721 - "ADDED Requirements"
Cohesion: 0.05
Nodes (42): ADDED Requirements, MODIFIED Requirements, REMOVED Requirements, Requirement: Chrono settings carry a sink configuration, Requirement: Chrono settings carry the file sink configuration, Requirement: Invalid input degrades to best effort, Requirement: Invalid sink configuration degrades to best effort, Requirement: Merge precedence is deterministic (+34 more)

### Community 722 - "Requirement: Lifecycle-armed supervision"
Cohesion: 0.20
Nodes (9): ADDED Requirements, Requirement: Lifecycle-armed supervision, Requirement: Lifecycle channel diagnostics, Scenario: Legacy PHM keeps working, Scenario: Lifecycle diagnostics are readable, Scenario: Running arms supervision, Scenario: Terminated does not trigger recovery, Scenario: Terminating suspends supervision (+1 more)

### Community 723 - "sm_test.cpp"
Cohesion: 0.09
Nodes (16): main(), make_lsm_config(), make_lsm_manifest(), make_manager(), make_manifest(), run_suite(), test_ipc(), test_lightweight_state_machine() (+8 more)

### Community 725 - "Requirement: Shared sink binding"
Cohesion: 0.11
Nodes (18): core/sink-concepts Specification, Purpose, Requirement: Lifecycle sink contract, Requirement: One sink method vocabulary, Requirement: Shared sink binding, Requirement: Sink delivery contract, Requirements, Scenario: Binding costs no allocation (+10 more)

### Community 726 - "Decisions"
Cohesion: 0.11
Nodes (17): Context, D10. Concurrency and memory model, D11. Migration and rollback, D1. Manifest schema (v1), D2. Directory layout and metadata, D3. Process model: suite supervisor over per-instance supervisors, D4. Start handshake, D5. Restart policy and state machine (+9 more)

### Community 727 - "resources"
Cohesion: 0.33
Nodes (6): resources, background_cpu_affinity, max_memory_mb, priority, scheduling_policy, worker_cpu_affinity

### Community 728 - "resources"
Cohesion: 0.33
Nodes (6): max_write_bytes_per_sec, resources, bg_cpu_affinity, io_throttle, priority_nice, scheduling_policy

### Community 729 - "ADDED Requirements"
Cohesion: 0.15
Nodes (12): ADDED Requirements, Requirement: Budget validation, Requirement: Group cgroups are prepared before launch, Requirement: The child joins its group cgroup, Scenario: A failed join starts nothing, Scenario: A relative cgroup root is rejected, Scenario: A short CPU period is rejected, Scenario: An unavailable hierarchy fails the start (+4 more)

### Community 731 - "ADDED Requirements"
Cohesion: 0.06
Nodes (33): ADDED Requirements, Purpose, Requirement: Loss and diagnostics are observable, Requirement: One client can mix several channels and directions, Requirement: Publishers preserve CAN metadata and are bounded, Requirement: Receive callbacks are serialized on the App run thread, Requirement: Status subscriptions expose channel health, Requirement: The client exits gracefully (+25 more)

### Community 732 - "Requirement: Civil time diagnostic string"
Cohesion: 0.33
Nodes (5): ADDED Requirements, Requirement: Civil time diagnostic string, Scenario: Decomposition renders fully, Scenario: Free helper matches member, Spec Delta

### Community 733 - "Requirement: Timestamp diagnostic string"
Cohesion: 0.33
Nodes (5): ADDED Requirements, Requirement: Timestamp diagnostic string, Scenario: Member and free forms agree, Scenario: Value appears in the text, Spec Delta

### Community 734 - "InitialMachineStateTransitionResultResponse"
Cohesion: 0.10
Nodes (20): ADDED Requirements, Requirement: Initial machine result conversion set, Requirement: Initial machine transition result query, Requirement: MachineFG is a reserved EM Function Group, Requirement: MachineFG Off is EM-owned, Requirement: The EM owns the initial MachineFG transition, Scenario: External Off is rejected, Scenario: Hostile JSON leaves the response unchanged (+12 more)

### Community 735 - "5. Oversized tests — split into focused sub-functions"
Cohesion: 0.10
Nodes (29): 5. Oversized tests — split into focused sub-functions, 1. Remove the test method from the production header, 2. Define the seam in the test TU, 3. Verification, Tasks, provider_affinity(), provider_drop_counters(), provider_flush() (+21 more)

### Community 737 - "ADDED Requirements"
Cohesion: 0.08
Nodes (23): ADDED Requirements, Purpose, Requirement: Benchmark is isolated from production artifacts, Requirement: Candidate storage modes cover the decision space, Requirement: Metrics and integrity are reported, Requirement: Publish-path header cost is measured, Requirement: Results are reproducible and drive a recommendation, Requirement: Workloads are deterministic and identical across formats (+15 more)

### Community 738 - "ADDED Requirements"
Cohesion: 0.17
Nodes (11): ADDED Requirements, Requirement: Platform-control manifest fields, Requirement: Resource group validation, Requirement: Trusted and mapping validation, Scenario: Duplicate resource group is rejected, Scenario: Existing manifest stays valid, Scenario: New fields round-trip, Scenario: Port mapping to an unknown group is rejected (+3 more)

### Community 739 - "Decisions"
Cohesion: 0.18
Nodes (10): Context, D1 — Bulk reformat with the pinned version instead of aligning tooling to the tree, D2 — Accept the expanded `NX_CHECK` macro in `log_daemon_test.cpp`, D3 — Accept the formatter's string-literal splitting, D4 — `.git-blame-ignore-revs` lands in a second commit, D5 — Verification order, Decisions, Design (+2 more)

### Community 740 - "Requirements"
Cohesion: 0.08
Nodes (23): Purpose, quality/storage-format-benchmark Specification, Requirement: Benchmark is isolated from production artifacts, Requirement: Candidate storage modes cover the decision space, Requirement: Metrics and integrity are reported, Requirement: Publish-path header cost is measured, Requirement: Results are reproducible and drive a recommendation, Requirement: Workloads are deterministic and identical across formats (+15 more)

### Community 741 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Drop visibility implementation, 2. Tests, 3. Validation, Tasks, Workflow follow-up

### Community 742 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Pin nlohmann::json to v3.12.0, 2. Actualize documentation figures, 3. Verification, Tasks, Workflow follow-up

### Community 743 - "ADDED Requirements"
Cohesion: 0.09
Nodes (21): ADDED Requirements, Purpose, Requirement: Closure concentration is enforced as a count, Requirement: JSON reachability is enforced as a shrink-only share, Requirement: Sampled include cost is measured and reported, Requirement: The budget parser and its self-test describe the new semantics, Requirement: The header ratio is a reference metric, not a target, Scenario: A lower ratio lowers the ceiling (+13 more)

### Community 744 - "ExpositionBuffer"
Cohesion: 0.08
Nodes (12): ExpositionBuffer, buffers, capacity, lengths, published, Body, exposition, server (+4 more)

### Community 745 - "Requirement: PHM fault-event interface"
Cohesion: 0.14
Nodes (13): ADDED Requirements, MODIFIED Requirements, Requirement: PHM fault-event interface, Requirement: Recovery acknowledgement event, Scenario: Accepted is sent after actuation, Scenario: Every notification is answered, Scenario: Fault event drives SafeState, Scenario: Missing SafeState rejects (+5 more)

### Community 746 - "state_manager.cpp"
Cohesion: 0.13
Nodes (15): is_off_like(), StateManager::find_group_index(), StateManager::find_state(), StateManager::force_state(), StateManager::group_count(), StateManager::group_name(), StateManager::has_state(), StateManager::is_allowed() (+7 more)

### Community 748 - "Requirement: Effective log level applies to each application"
Cohesion: 0.33
Nodes (6): Requirement: Effective log level applies to each application, Scenario: Absent level preserves settings, Scenario: Application level overrides the suite, Scenario: Effective level beats settings and environment, Scenario: Generated logging settings carry the level, Scenario: Suite level applies by default

### Community 749 - "Requirement: Failure impact restarts the whole suite"
Cohesion: 0.33
Nodes (6): Requirement: Failure impact restarts the whole suite, Scenario: Exhausted suite budget fails the suite, Scenario: Failure application crash restarts every application, Scenario: Failure application ignores its own retry budget, Scenario: Suite restart budget is shared, Scenario: Suite restart creates new attempt files for every application

### Community 750 - "Requirement: Restarts follow abnormal termination only"
Cohesion: 0.33
Nodes (6): Requirement: Restarts follow abnormal termination only, Scenario: Abnormal exit triggers a delayed retry, Scenario: Exhausted per-application retries mark the application failed, Scenario: Normal exit does not restart, Scenario: Operator stop does not restart, Scenario: Retries create new artifact files

### Community 751 - "Requirement: Manifest configures runner thread affinity"
Cohesion: 0.33
Nodes (6): Requirement: Manifest configures runner thread affinity, Scenario: Applications keep their own affinity, Scenario: Control thread is pinned, Scenario: Empty lists mean no pinning, Scenario: Logger falls back to global affinity, Scenario: Logger worker is pinned

### Community 752 - "Requirement: Runner level follows manifest, then global settings"
Cohesion: 0.33
Nodes (6): Requirement: Runner level follows manifest, then global settings, Scenario: Application level does not affect the runner, Scenario: Explicit suite level wins, Scenario: Global level applies when the manifest omits it, Scenario: Missing settings fall through to info, Scenario: Suite directory uses recorded global settings

### Community 753 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 754 - "Requirement: Meter publication is serialized with harvesting"
Cohesion: 0.33
Nodes (5): ADDED Requirements, metrics/metric-provider delta spec, Requirement: Meter publication is serialized with harvesting, Scenario: Concurrent identical get_meter hands out one meter, Scenario: get_meter races the harvester

### Community 755 - "Design"
Cohesion: 0.15
Nodes (12): Context, D1: The worker owns one pending event error, D2: `publish_sync` combines the event latch with the sink flush, D3: Iceoryx2 needs no sink change, D4: Test with a failing in-process sink, D5: Existing flush semantics remain, Decisions, Design (+4 more)

### Community 756 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 757 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 758 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 759 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 760 - "app"
Cohesion: 0.09
Nodes (30): ADR 0005 — Observability is embedded by the runtime, not the core, Alternatives considered, Consequences, Context, Decision, References, `app`: точка сборки приложения, `Application<Policy>`: минимальное приложение (+22 more)

### Community 761 - "Requirement: SafeState priority"
Cohesion: 0.33
Nodes (5): ADDED Requirements, Requirement: SafeState priority, Scenario: Ordinary transitions proceed afterwards, Scenario: SafeState overtakes queued transitions, Spec Delta

### Community 762 - "Requirements"
Cohesion: 0.08
Nodes (23): logview/filtering Specification, Purpose, Requirement: Bookmarks are record-level, Requirement: Filters compose without deleting data, Requirement: Find does not filter, Requirement: Selection follows record identity, Requirement: The visible index updates incrementally, Requirements (+15 more)

### Community 763 - "Requirements"
Cohesion: 0.07
Nodes (28): logview/resources Specification, Purpose, Requirement: A hard memory budget, Requirement: ECO mode protects the host, Requirement: Export is asynchronous, Requirement: Threads are low priority and placeable, Requirement: UI work is time-sliced, Requirement: View indexes and snapshots fit explicit budgets (+20 more)

### Community 764 - "canopen_registry.cpp"
Cohesion: 0.10
Nodes (18): CanOpenRegistry::at(), CanOpenRegistry::bind(), CanOpenRegistry::find(), CanOpenRegistry::free_slot(), CanOpenRegistry::observe_heartbeat(), CanOpenRegistry::refresh_dictionary(), CanOpenRegistry::set_nmt_state(), CanOpenRegistry::slot_for() (+10 more)

### Community 765 - "Requirement: ExecutionManager level follows the manifest, then the settings directory"
Cohesion: 0.29
Nodes (7): Requirement: ExecutionManager level follows the manifest, then the settings directory, Scenario: Application level does not affect the execution_manager, Scenario: Environment level applies without a settings file, Scenario: Explicit suite level wins, Scenario: Missing settings fall through to info, Scenario: Settings level applies when the manifest omits it, Scenario: Suite directory uses recorded settings

### Community 766 - "Requirement: Suite logging settings supply operational fields"
Cohesion: 0.25
Nodes (8): Requirement: Suite logging settings supply operational fields, Scenario: Anti-spam settings do not become a file throttle, Scenario: Environment-only operational fields apply, Scenario: ExecutionManager identity is not overridden by the file, Scenario: Invalid settings file is non-fatal, Scenario: Legacy affinity remains readable, Scenario: Missing settings file keeps execution_manager defaults, Scenario: Operational fields are applied

### Community 767 - "Requirement: Manifest configures execution_manager thread affinity"
Cohesion: 0.33
Nodes (6): Requirement: Manifest configures execution_manager thread affinity, Scenario: Applications keep their own affinity, Scenario: Control thread is pinned, Scenario: Empty lists mean no pinning, Scenario: Logger falls back to global affinity, Scenario: Logger worker is pinned

### Community 768 - "Requirement: Read-only JSON endpoints"
Cohesion: 0.33
Nodes (6): Requirement: Read-only JSON endpoints, Scenario: Health reports readiness, Scenario: Recent records are limited, Scenario: Stream list is returned, Scenario: Tree is returned, Scenario: Unknown stream is not found

### Community 769 - "Requirement: Request headers are matched case-insensitively"
Cohesion: 0.33
Nodes (6): Requirement: Request headers are matched case-insensitively, Scenario: A similarly named header is not used, Scenario: Header whitespace is tolerated, Scenario: Invalid cursor is ignored, Scenario: Lowercase header resumes the stream, Scenario: Mixed-case header resumes the stream

### Community 770 - "McapOutput"
Cohesion: 0.08
Nodes (14): impl_, channel, output, schema, stats, writer, McapOutput::close(), McapOutput::McapOutput() (+6 more)

### Community 771 - "ExecutionManagerMetrics::Impl"
Cohesion: 0.09
Nodes (16): ExecutionManagerMetrics::add_throttled_usec(), ExecutionManagerMetrics::ExecutionManagerMetrics(), ExecutionManagerMetrics::has_group(), ExecutionManagerMetrics::has_tick_jitter(), ExecutionManagerMetrics::Impl, counters_, meter_, provider_ (+8 more)

### Community 772 - "Requirement: Manifest and config deserialization uses a shared field vocabulary"
Cohesion: 0.20
Nodes (9): ADDED Requirements, Requirement: Field-extraction helpers are non-throwing and cold-path only, Requirement: Manifest and config deserialization uses a shared field vocabulary, Scenario: Missing field leaves the destination untouched, Scenario: Object and array composition keep the current semantics, Scenario: Out-of-range unsigned value is rejected without terminating, Scenario: Vocabulary is cold-path only, Scenario: Wrong-typed field is ignored (+1 more)

### Community 773 - "WaitOutcome"
Cohesion: 0.06
Nodes (22): 4.3b `synchro` — фазовая синхронизация (gate), IEventConsumer, Entry, name, value, EnumTraits<nexigen::com::WaitOutcome>, entries, from_string() (+14 more)

### Community 774 - "ADDED Requirements"
Cohesion: 0.09
Nodes (21): ADDED Requirements, Purpose, Requirement: Application identifier is a fixed 16-byte code, Requirement: Identifier construction never truncates, Requirement: Identifier is attribution, not authentication, Requirement: Identifier values render and serialize, Requirement: Identifiers are unique within the suite, Scenario: A spoofed identifier grants nothing (+13 more)

### Community 776 - "ADDED Requirements"
Cohesion: 0.07
Nodes (29): ADDED Requirements, Purpose, Requirement: Context extraction, Requirement: Cross-thread context linking, Requirement: Disabled and dropped short-circuit, Requirement: RAII span lifecycle, Requirement: ScopedSpan serialization surface, Requirement: Sub-20-nanosecond enqueue (+21 more)

### Community 777 - "Requirement: Function Group initial state"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: Function Group initial state, Scenario: Default initial state is the first non-Off state, Scenario: Initial-state transition failure is visible, Scenario: MachineFG starts in Startup, Scenario: Suite start enters the configured state, Scenario: Unknown initial state is rejected, Spec Delta

### Community 778 - "Gauge"
Cohesion: 0.08
Nodes (8): Gauge, storage_, GaugeStorage<ValueType, ConcurrencyPolicy::SingleThreaded, Reset>, cell_, MeterPasskey, std::formatter<nexigen::metrics::Gauge<ValueType, Concurrency, Access, Reset>>, to_json(), to_string()

### Community 779 - "Proposal"
Cohesion: 0.29
Nodes (6): Capabilities, Impact, Modified Capabilities, Proposal, What Changes, Why

### Community 780 - "security"
Cohesion: 0.40
Nodes (5): security, capabilities, group, sha256_checksum, user

### Community 781 - "context_overrides"
Cohesion: 0.50
Nodes (5): app_id, context_id, min_level, context_overrides, context_overrides

### Community 782 - "Decisions"
Cohesion: 0.20
Nodes (9): Context, D1 — Exclusion via one `--not-match-d` regex, not a per-directory list, D2 — `lans=["cpp"]` with a compatibility fallback, D3 — Filter `alignas` by identifier, mirroring the gate, D4 — Verify by cross-check, not by trusting the change, Decisions, Design, Goals / Non-Goals (+1 more)

### Community 783 - "Error"
Cohesion: 0.03
Nodes (61): ADR 0025 — Compiled `com` vocabulary and the transport split, Baseline, Consequences, Context, Measurements, Entry, name, value (+53 more)

### Community 784 - "FakeWatchdogDevice"
Cohesion: 0.07
Nodes (16): TestWatchdogDevice, disarms, feeds, opened_, opened_path, FakeWatchdogDevice, disarms, fail_open (+8 more)

### Community 785 - "Requirements"
Cohesion: 0.09
Nodes (21): core/app-id Specification, Purpose, Requirement: Application identifier is a fixed 16-byte code, Requirement: Identifier construction never truncates, Requirement: Identifier is attribution, not authentication, Requirement: Identifier values render and serialize, Requirement: Identifiers are unique within the suite, Requirements (+13 more)

### Community 787 - "Requirements"
Cohesion: 0.07
Nodes (28): hw/can/client Specification, Purpose, Requirement: Loss and diagnostics are observable, Requirement: One client can mix several channels and directions, Requirement: Publishers preserve CAN metadata and are bounded, Requirement: Status subscriptions expose channel health, Requirement: The client exits gracefully, Requirement: The client is thread-safe at the documented boundaries (+20 more)

### Community 788 - "Requirement: Degrade and not-impact levels bound the damage"
Cohesion: 0.40
Nodes (5): Requirement: Degrade and not-impact levels bound the damage, Scenario: Degrade exhaustion degrades the suite, Scenario: Neither level restarts the suite, Scenario: Not-impact exhaustion leaves the suite running, Scenario: Not-impact retries never change suite state

### Community 789 - "Requirement: Affinity failures are non-fatal warnings"
Cohesion: 0.40
Nodes (5): Requirement: Affinity failures are non-fatal warnings, Scenario: Applications are not affected by a failed pin, Scenario: Invalid control CPU is ignored, Scenario: Invalid logger CPU is ignored, Scenario: Kernel rejection is ignored

### Community 790 - "Requirement: CLI commands record their outcome"
Cohesion: 0.40
Nodes (5): Requirement: CLI commands record their outcome, Scenario: Command failure is recorded, Scenario: Stop and status are recorded, Scenario: Successful single-instance start is recorded, Scenario: Successful suite start is recorded

### Community 791 - "Requirement: Global logging settings supply operational fields"
Cohesion: 0.40
Nodes (5): Requirement: Global logging settings supply operational fields, Scenario: Invalid global file is non-fatal, Scenario: Missing global file keeps runner defaults, Scenario: Operational fields are applied, Scenario: Runner identity is not overridden by the file

### Community 792 - "Requirement: Log location follows the manifest and suite metadata"
Cohesion: 0.40
Nodes (5): Requirement: Log location follows the manifest and suite metadata, Scenario: Missing manifest uses the working-directory fallback, Scenario: Suite directory selects the recorded artifact path, Scenario: Unreadable suite metadata uses the fallback, Scenario: Valid manifest selects the suite artifact directory

### Community 793 - "Requirement: Suite supervisor records lifecycle and policy events"
Cohesion: 0.40
Nodes (5): Requirement: Suite supervisor records lifecycle and policy events, Scenario: Application exit is recorded, Scenario: Retry and failure decisions are recorded, Scenario: Stop and forced stop are recorded, Scenario: Whole-suite restart is recorded

### Community 794 - "Decisions"
Cohesion: 0.20
Nodes (9): Context, D1 — Move only `to_json`/`from_json`, keep free `to_string` inline, D2 — One `.cpp` per entity, named after its header, D3 — Declarations in the header carry the attributes; definitions are plain, D4 — Symbol check expects weak-to-strong promotion, not new API, Decisions, Design, Goals / Non-Goals (+1 more)

### Community 795 - "Tasks"
Cohesion: 0.40
Nodes (4): 1. Frame the SSE body as chunked, 2. Pin the contract and verify, Tasks, Workflow follow-up

### Community 796 - "Tasks"
Cohesion: 0.40
Nodes (4): 1. Extract the shared parser, 2. Verify, Tasks, Workflow follow-up

### Community 797 - "Tasks"
Cohesion: 0.40
Nodes (4): 1. Shared machinery, 2. Sweep deletions, 3. Verification, Tasks

### Community 798 - "`nexigen::metrics`: телеметрия, которая не заходит на горячий путь"
Cohesion: 0.09
Nodes (23): 10. Чек-лист для production, 1. Что входит в модуль, 2. Главное правило: запись — горячая, всё остальное — холодное, 5.1 Counter, 5.2 Gauge, 5.3 StateGauge, 5.4 DescriptiveStatistics, 5.5 ExplicitBucketHistogram (+15 more)

### Community 799 - "MODIFIED Requirements"
Cohesion: 0.40
Nodes (4): MODIFIED Requirements, Requirement: Complexity of decomposed functions stays within the project target, Scenario: Post-refactor lizard report, Spec Delta

### Community 800 - "SupervisedEntity"
Cohesion: 0.06
Nodes (27): D2. Dated file targets, D3. `com` residual audit, D4. Ratchet and documentation, Decision, std::formatter<nexigen::phm::SupervisedEntity>, SupervisedEntity, checkpoint_, claim_ (+19 more)

### Community 801 - "MODIFIED Requirements"
Cohesion: 0.40
Nodes (4): MODIFIED Requirements, Requirement: SafeState escalation, Scenario: Critical failure escalates to SafeState, Spec Delta

### Community 802 - "Design"
Cohesion: 0.40
Nodes (4): Context, Decisions, Design, Goals / Non-Goals

### Community 803 - "SpscRingBuffer"
Cohesion: 0.10
Nodes (13): Один потребитель: рабочий поток, ConsumerCell, head, tail_cache, ProducerCell, head_cache, tail, SpscRingBuffer (+5 more)

### Community 804 - "PdoConfigTracker"
Cohesion: 0.09
Nodes (14): PdoConfigTracker, config_, dictionary_, node_id_, PdoConfigTracker::apply_cob_write(), PdoConfigTracker::apply_mapping_write(), PdoConfigTracker::apply_write(), PdoConfigTracker::build_defaults() (+6 more)

### Community 805 - "Requirement: CLI commands record their outcome"
Cohesion: 0.40
Nodes (5): Requirement: CLI commands record their outcome, Scenario: Command failure is recorded, Scenario: Stop and status are recorded, Scenario: Successful single-instance start is recorded, Scenario: Successful suite start is recorded

### Community 806 - "Requirement: Log location follows the manifest and suite metadata"
Cohesion: 0.40
Nodes (5): Requirement: Log location follows the manifest and suite metadata, Scenario: Missing manifest uses the working-directory fallback, Scenario: Suite directory selects the recorded artifact path, Scenario: Unreadable suite metadata uses the fallback, Scenario: Valid manifest selects the suite artifact directory

### Community 807 - "Requirement: State write failures are reported"
Cohesion: 0.40
Nodes (5): Requirement: State write failures are reported, Scenario: Failed instance exit write is recorded, Scenario: Failed suite exit write is recorded, Scenario: Failed suite state write is recorded, Scenario: Successful writes stay quiet

### Community 808 - "Requirement: Suite supervisor records lifecycle and policy events"
Cohesion: 0.40
Nodes (5): Requirement: Suite supervisor records lifecycle and policy events, Scenario: Application exit is recorded, Scenario: Retry and failure decisions are recorded, Scenario: Stop and forced stop are recorded, Scenario: Whole-suite restart is recorded

### Community 809 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 810 - "Requirement: HTTP parsing and errors are bounded"
Cohesion: 0.40
Nodes (5): Requirement: HTTP parsing and errors are bounded, Scenario: Keep-alive is supported, Scenario: Oversized request is rejected, Scenario: Unknown path is not found, Scenario: Unsupported method is rejected

### Community 811 - "Requirement: Logger concept"
Cohesion: 0.13
Nodes (14): ADDED Requirements, Purpose, Requirement: Level logger concept, Requirement: Logger concept, Requirement: Message concept, Scenario: Constrained module uses the shared concept, Scenario: Logging loggers satisfy the concept, Scenario: Minimal logger satisfies the concept (+6 more)

### Community 813 - "can_channel_status_schema"
Cohesion: 0.07
Nodes (27): can_channel_status_schema(), can_message_batch_schema(), sync_payload_schema(), Risks / Trade-offs, D4 — Descriptor builders co-located with the payload type, Goals / Non-Goals, 2. Descriptor builders, Context (+19 more)

### Community 814 - "TriggerResponse"
Cohesion: 0.08
Nodes (14): ApplicationImpl<Policy>::attach_input(), ApplicationImpl<Policy>::group_state(), ApplicationImpl<Policy>::identity_text(), ApplicationImpl<Policy>::initialize(), ApplicationImpl<Policy>::logger(), ApplicationImpl<Policy>::record_failure(), ApplicationImpl<Policy>::run(), ApplicationImpl<Policy>::run_cycle() (+6 more)

### Community 815 - "operator new"
Cohesion: 0.60
Nodes (3): arena_exhausted(), operator delete(), operator new()

### Community 816 - "operator new"
Cohesion: 0.60
Nodes (3): arena_exhausted(), operator delete(), operator new()

### Community 817 - "run_suite_demo.sh"
Cohesion: 0.83
Nodes (3): find_app(), find_runner(), run_suite_demo.sh script

### Community 818 - "Design"
Cohesion: 0.22
Nodes (8): Context, D1 — Rename to PascalCase, do not add `// NX_ALLOW_NAMING` opt-outs, D2 — Fix the result-value finding by renaming the test local, not by opting out, D3 — Rename in place, one file per commit-sized step, Decisions, Design, Goals / Non-Goals, Risks / Trade-offs

### Community 819 - "Requirement: ExecutionManager and hub coverage gates"
Cohesion: 0.07
Nodes (26): ADDED Requirements, MODIFIED Requirements, Requirement: Aggregate and branch coverage are gated, Requirement: Coverage denominator is the built source set, Requirement: Coverage verdict is identical locally and in CI, Requirement: ExecutionManager and hub coverage gates, Requirement: Realtime viewer tooling is measured, Scenario: A lowered floor without an ADR is rejected (+18 more)

### Community 820 - "Requirement: Strict JSON record schema"
Cohesion: 0.13
Nodes (14): MODIFIED Requirements, Requirement: Flush synchronizes the file, Requirement: Strict JSON record schema, Scenario: Escaping is correct and allocation-free, Scenario: Field order and shape are exact, Scenario: Flush surfaces a rotation open failure, Scenario: Flush surfaces a skipped line, Scenario: Flush surfaces write failure (+6 more)

### Community 821 - "Producer"
Cohesion: 0.06
Nodes (20): arg_offsets(), arg_string_payload(), arg_total(), cached_thread_id(), Counters, accepted, buffer_full, rate_limited (+12 more)

### Community 822 - "Requirement: Logger concept"
Cohesion: 0.13
Nodes (14): core/concepts Specification, Purpose, Requirement: Level logger concept, Requirement: Logger concept, Requirement: Message concept, Requirements, Scenario: Constrained module uses the shared concept, Scenario: Logging loggers satisfy the concept (+6 more)

### Community 823 - "lifecycle"
Cohesion: 0.50
Nodes (4): restart_attempts, shutdown_timeout_ms, startup_timeout_ms, lifecycle

### Community 824 - "ipc_iceoryx2"
Cohesion: 0.50
Nodes (4): ipc_iceoryx2, batch_timeout_ms, event_channel, service_name

### Community 825 - "rotation"
Cohesion: 0.50
Nodes (4): compression, max_archive_files, max_file_size_mb, rotation

### Community 826 - "StatePublication"
Cohesion: 0.08
Nodes (15): StatePublication, fields_, std::formatter<nexigen::sm::StatePublication>, to_string(), copy_name(), is_off_like(), LsmRuntime::create(), LsmRuntime::handles() (+7 more)

### Community 827 - "Design"
Cohesion: 0.22
Nodes (8): Context, D1 — Separator rule: apostrophe between two hex digits, D2 — Self-test inside each script, one CTest entry, D3 — Rename the two revealed declarations in this change, Decisions, Design, Goals / Non-Goals, Risks / Trade-offs

### Community 828 - "Design"
Cohesion: 0.22
Nodes (8): Context, D1 — Policy change plus targeted rejoin, not a mechanical "join everything", D2 — Rejoin by merging raw literal bodies, then reformat, D3 — Prove the option actually does the work, Decisions, Design, Goals / Non-Goals, Risks / Trade-offs

### Community 829 - "Design"
Cohesion: 0.22
Nodes (8): Context, D1 — Commit the graphify plugin, ignore the session analyzer, D2 — Commit `initial_spec/` as provenance, D3 — Ignore the leftovers with anchored, root-scoped patterns, Decisions, Design, Goals / Non-Goals, Risks / Trade-offs

### Community 830 - "Requirement: Each attempt writes to a new artifact directory"
Cohesion: 0.50
Nodes (4): Requirement: Each attempt writes to a new artifact directory, Scenario: Control files stay in the instance directory, Scenario: First attempt uses attempt-0001, Scenario: Restart creates the next attempt directory

### Community 831 - "Requirement: Generated settings point at the attempt artifacts"
Cohesion: 0.50
Nodes (4): Requirement: Generated settings point at the attempt artifacts, Scenario: External sink paths are overridden, Scenario: Four settings files are written, Scenario: Sink paths point into the attempt directory

### Community 832 - "Requirement: Suite launch is detached"
Cohesion: 0.50
Nodes (4): Requirement: Suite launch is detached, Scenario: A per-application launch failure does not fail start, Scenario: Manifest or supervisor failure fails start, Scenario: Start returns while applications keep running

### Community 833 - "Requirement: Suite manifest has a fixed schema"
Cohesion: 0.50
Nodes (4): Requirement: Suite manifest has a fixed schema, Scenario: Complete manifest is accepted, Scenario: Optional fields default deterministically, Scenario: Unknown fields are ignored

### Community 834 - "Requirement: Suite metadata lives in a deterministic suite directory"
Cohesion: 0.50
Nodes (4): Requirement: Suite metadata lives in a deterministic suite directory, Scenario: Another process can operate from the suite directory, Scenario: Metadata writes are atomic, Scenario: Suite directory is created on start

### Community 835 - "Requirement: Suite types follow the serialization contract"
Cohesion: 0.50
Nodes (4): Requirement: Suite types follow the serialization contract, Scenario: Hostile suite JSON is ignored, Scenario: Impact and state enums round-trip through text and JSON, Scenario: Manifest and status structures round-trip

### Community 836 - "Requirement: Logger lifecycle is fork-safe"
Cohesion: 0.50
Nodes (4): Requirement: Logger lifecycle is fork-safe, Scenario: Final records survive process exit, Scenario: Pre-restart records are durable, Scenario: Restart does not inherit a logger thread

### Community 837 - "Requirement: Logging is best-effort"
Cohesion: 0.50
Nodes (4): Requirement: Logging is best-effort, Scenario: Both locations fail without changing outcome, Scenario: Runtime write failure does not stop supervision, Scenario: Unwritable primary path falls back

### Community 838 - "Requirement: Runner diagnostics use the project file logger"
Cohesion: 0.50
Nodes (4): Requirement: Runner diagnostics use the project file logger, Scenario: Application logs stay separate, Scenario: Records are append-only, Scenario: Suite run writes runner.jsonl

### Community 839 - "logging/spsc-shard-ring delta spec"
Cohesion: 0.50
Nodes (3): logging/spsc-shard-ring delta spec, REMOVED Requirements, Requirement: SpscShardRing overflow policies

### Community 840 - "architecture.md"
Cohesion: 0.07
Nodes (23): `create` does everything cold, in one call, fail-fast, Declaring instruments and ports, Identity is required, Prerequisites, Supervision is optional and environment-gated, The facade and the kernel, The shape to carry away, The time base is `External` by default (+15 more)

### Community 841 - "Requirement: Function Group initial state"
Cohesion: 0.25
Nodes (7): MODIFIED Requirements, Requirement: Function Group initial state, Scenario: Default initial state is the first non-Off state, Scenario: Initial-state transition failure is visible, Scenario: Suite start enters the configured state, Scenario: Unknown initial state is rejected, Spec Delta

### Community 842 - "EventConsumer"
Cohesion: 0.08
Nodes (12): Waiting, EventConsumer, duplicates_, lost_, meter_, on_event_, on_loss_, service_name_ (+4 more)

### Community 843 - "ADDED Requirements"
Cohesion: 0.09
Nodes (22): ADDED Requirements, Purpose, Requirement: Boot sessions are not mixed silently, Requirement: Configuration persists safely, Requirement: Offline launch, Requirement: Open a saved or foreign log, Requirement: Save selected records, Scenario: Corrupt configuration (+14 more)

### Community 845 - "LogViewModel"
Cohesion: 0.03
Nodes (99): 5. Step 3 — Panes via a table, never one function, 9. Anti-patterns observed (with numbers), Counters, evicted, received, rejected, synthetic, total (+91 more)

### Community 846 - "Client"
Cohesion: 0.14
Nodes (9): ClientTelemetry, correlation_, outstanding_, PendingResponse, inner_, telemetry_, std::formatter<nexigen::com::PendingResponse<Req, Resp>>, to_string() (+1 more)

### Community 847 - "Requirements"
Cohesion: 0.12
Nodes (16): core/integrity Specification, Purpose, Requirement: Allocation-free hashing path, Requirement: Constant-time digest comparison, Requirement: CRC-32C and CRC-64 primitives, Requirement: Verified file load, Requirements, Scenario: Buffer hashing allocates nothing (+8 more)

### Community 848 - "Requirements"
Cohesion: 0.07
Nodes (29): Purpose, Requirement: Context extraction, Requirement: Cross-thread context linking, Requirement: Disabled and dropped short-circuit, Requirement: RAII span lifecycle, Requirement: ScopedSpan serialization surface, Requirement: Sub-20-nanosecond enqueue, Requirement: Wait-free span updates (+21 more)

### Community 849 - "Requirement: ExecutionManager diagnostics use the project file logger"
Cohesion: 0.50
Nodes (4): Requirement: ExecutionManager diagnostics use the project file logger, Scenario: Application logs stay separate, Scenario: Records are append-only, Scenario: Suite run writes execution_manager.jsonl

### Community 850 - "Requirement: Logger lifecycle is fork-safe"
Cohesion: 0.50
Nodes (4): Requirement: Logger lifecycle is fork-safe, Scenario: Final records survive process exit, Scenario: Pre-restart records are durable, Scenario: Restart does not inherit a logger thread

### Community 851 - "Requirement: Logging is best-effort"
Cohesion: 0.50
Nodes (4): Requirement: Logging is best-effort, Scenario: Both locations fail without changing outcome, Scenario: Runtime write failure does not stop supervision, Scenario: Unwritable primary path falls back

### Community 852 - "Requirement: Suite metadata preserves execution_manager affinity"
Cohesion: 0.50
Nodes (4): Requirement: Suite metadata preserves execution_manager affinity, Scenario: Legacy suite metadata remains readable, Scenario: Missing execution_manager lists mean no pinning, Scenario: Suite directory reproduces affinity

### Community 853 - "Requirement: Control-plane refresh failures are reported"
Cohesion: 0.50
Nodes (4): Requirement: Control-plane refresh failures are reported, Scenario: A failing refresh does not stop serving, Scenario: Rescan failure is reported, Scenario: Stream sync failure is reported

### Community 854 - "Requirement: Web assets are served by the binary"
Cohesion: 0.50
Nodes (4): Requirement: Web assets are served by the binary, Scenario: Assets are served, Scenario: Assets work offline, Scenario: Index is served

### Community 855 - "PhcCrossTimestampClock"
Cohesion: 0.08
Nodes (8): PhcCrossTimestampClock, fd_, clock_time_ns(), PhcCrossTimestampClock::backend(), PhcCrossTimestampClock::open(), PhcCrossTimestampClock::operator=(), PhcCrossTimestampClock::PhcCrossTimestampClock(), PhcCrossTimestampClock::read_pair()

### Community 856 - "Iceoryx2LoggerConfig"
Cohesion: 0.03
Nodes (79): apply_to(), Iceoryx2LoggerConfig, app_id, background_cpus, history_size, initial_level, max_subscribers, service_name (+71 more)

### Community 857 - "Requirement: Dockable three-zone layout"
Cohesion: 0.12
Nodes (16): MODIFIED Requirements, Requirement: Dockable three-zone layout, Requirement: Inspector shows one record, Requirement: Toolbar reports state, Scenario: Copy, Scenario: Counters, Scenario: ECO badge, Scenario: Focus changes the inspector (+8 more)

### Community 858 - "throttle_tracker.cpp"
Cohesion: 0.31
Nodes (5): ThrottleTracker::find(), ThrottleTracker::from_manifest(), ThrottleTracker::observe(), ThrottleTracker::throttled(), ThrottleTracker::tracks()

### Community 860 - "Watchdog"
Cohesion: 0.03
Nodes (30): PosixWatchdogDevice, disarmed_, fd_, std::formatter<nexigen::phm::WatchdogConfig>, to_string(), WatchdogConfig, device, enabled (+22 more)

### Community 861 - "Storage-format benchmark results"
Cohesion: 0.10
Nodes (19): Build, Production writer companion, Recorder storage-format benchmark, Results, Run, Tests, CRC sensitivity (file sink, 5 × 0.5 s), Environment (+11 more)

### Community 863 - "ADDED Requirements"
Cohesion: 0.08
Nodes (24): ADDED Requirements, Purpose, Requirement: Compile-time sizing and pool allocation, Requirement: Event notification on publish, Requirement: Non-blocking overflow, Requirement: Port diagnostics, Requirement: Subscriber lag telemetry, Requirement: Subscriber receive (+16 more)

### Community 864 - "ADDED Requirements"
Cohesion: 0.09
Nodes (22): ADDED Requirements, Purpose, Requirement: Anomalous deltas are highlighted, Requirement: Arrival order is preserved, Requirement: Delta computation modes, Requirement: One anchor record, Requirement: Timestamp display modes, Scenario: Clear the anchor (+14 more)

### Community 866 - "ADDED Requirements"
Cohesion: 0.06
Nodes (30): ADDED Requirements, Purpose, Requirement: CPU core affinity, Requirement: Factory hierarchy and passkey construction, Requirement: Meter instrument creation, Requirement: Pre-allocated aligned metric registry, Requirement: Provider configuration serialization, Requirement: Provider shutdown (+22 more)

### Community 867 - "Requirement: `HttpServer::Impl::start` is split into setup phases"
Cohesion: 0.67
Nodes (3): Requirement: `HttpServer::Impl::start` is split into setup phases, Scenario: Epoll setup failure is reported cleanly, Scenario: IPv6 dual-stack binding is isolated

### Community 868 - "Requirement: The API is observation-only"
Cohesion: 0.67
Nodes (3): Requirement: The API is observation-only, Scenario: No control endpoint exists, Scenario: State files are not modified

### Community 871 - "smoke_test.sh"
Cohesion: 0.40
Nodes (4): ALLOWED_SUPPORT, fail(), FORBIDDEN_SUPPORT, smoke_test.sh script

### Community 872 - "AGENTS.md"
Cohesion: 0.20
Nodes (9): Agent skills, Architecture, build, Domain docs, graphify, Issue tracker, Monitor tools, Observability (+1 more)

### Community 904 - "DomainCoefficient"
Cohesion: 0.03
Nodes (60): ADR 0007 — Two estimation regimes for domain coefficients, Alternatives considered, Consequences, Context, Decision, References, Client (time_base_client.hpp), Correlation pairs (time_base_device.hpp) (+52 more)

### Community 905 - "exec/update-state Specification"
Cohesion: 0.20
Nodes (9): exec/update-state Specification, Purpose, Requirement: Daemons relaunch after Update, Requirement: Update is an off-like EM state, Requirements, Scenario: Completed oneshot stays terminal, Scenario: Daemon returns after update, Scenario: Entering Update stops the group (+1 more)

### Community 906 - "inject_loss"
Cohesion: 0.06
Nodes (29): ADR 0053 — Synchro header declaration surfaces and installed `synchro/detail/*_impl.hpp`, Context, D1. Declaration surfaces and COM-only definitions support, D2. Registry, packaging, probes and budgets, Decision, Recorded evidence, Rejected alternatives, inject_loss() (+21 more)

### Community 907 - "RunResult"
Cohesion: 0.05
Nodes (35): LatencyStats, max_ns, mean_ns, p50_ns, p999_ns, p99_ns, RunMetadata, build_type (+27 more)

### Community 908 - "Requirements"
Cohesion: 0.09
Nodes (22): logview/offline Specification, Purpose, Requirement: Boot sessions are not mixed silently, Requirement: Configuration persists safely, Requirement: Offline launch, Requirement: Open a saved or foreign log, Requirement: Save selected records, Requirements (+14 more)

### Community 909 - "Requirements"
Cohesion: 0.09
Nodes (22): logview/time Specification, Purpose, Requirement: Anomalous deltas are highlighted, Requirement: Arrival order is preserved, Requirement: Delta computation modes, Requirement: One anchor record, Requirement: Timestamp display modes, Requirements (+14 more)

### Community 910 - "Requirements"
Cohesion: 0.05
Nodes (39): Purpose, Requirement: ChromeTraceSink Perfetto-compatible output, Requirement: Complexity of decomposed functions stays within the project target, Requirement: CompositeTraceSink fan-out, Requirement: ConsoleTraceSink, Requirement: JsonFileTraceSink JSONL output, Requirement: JsonFileTraceSink rotation and rate limiting, Requirement: Live sink serialization surfaces (+31 more)

### Community 912 - "HistogramSnapshot"
Cohesion: 0.02
Nodes (89): expect(), ExplicitHist, ExponentialHist, main(), measure_durations(), percentiles_ordered(), report_explicit(), report_exponential() (+81 more)

### Community 913 - "Requirement: Ring buffer diagnostic string"
Cohesion: 0.33
Nodes (5): ADDED Requirements, Requirement: Ring buffer diagnostic string, Scenario: Snapshot names capacity and occupancy, Scenario: Third-thread call is safe, Spec Delta

### Community 914 - "MemoryPlan"
Cohesion: 0.07
Nodes (23): Comments, Если временно выключаем, Если оставляем Heatmap, Контекст, Критерии готовности проработки, Открытые вопросы, Проработать Heatmap в canview или временно отключить, Что нужно проработать (+15 more)

### Community 915 - "ConsoleSink"
Cohesion: 0.13
Nodes (7): ConsoleSink, fd_, len_, line_, line_capacity, std::formatter<nexigen::chrono::ConsoleSink>, to_string()

### Community 918 - "build.sh"
Cohesion: 0.48
Nodes (5): build_one(), cache_value(), list_dirs(), build.sh script, usage()

### Community 919 - "Requirement: ExecutionManager level follows the manifest, then the settings directory"
Cohesion: 0.08
Nodes (24): ADDED Requirements, MODIFIED Requirements, REMOVED Requirements, Requirement: ExecutionManager level follows manifest, then global settings, Requirement: ExecutionManager level follows the manifest, then the settings directory, Requirement: Global logging settings supply operational fields, Requirement: Manifest configures execution_manager thread affinity, Requirement: Suite logging settings supply operational fields (+16 more)

### Community 920 - "FindState"
Cohesion: 0.09
Nodes (8): FindState::current(), FindState, matcher_, matches_, scan_order_, scan_total_, scanning_, make_matcher()

### Community 921 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 922 - "TimeDomainClass"
Cohesion: 0.03
Nodes (63): 4. The scales, 4. Шкалы, Карта: одна строка на шкалу, The map: one row per scale, Entry, name, value, EnumTraits<nexigen::chrono::TimeDomainClass> (+55 more)

### Community 923 - "ADDED Requirements"
Cohesion: 0.22
Nodes (8): ADDED Requirements, Requirement: Daemons relaunch after Update, Requirement: Update is an off-like EM state, Scenario: Completed oneshot stays terminal, Scenario: Daemon returns after update, Scenario: Entering Update stops the group, Scenario: Undeclared Update is rejected, Spec Delta

### Community 924 - "TimeContext"
Cohesion: 0.04
Nodes (47): 2.1 Контекст, 2.2 Компоненты, 2.3 Потоки и владение данными, 2.4 Режимы работы, 2. Обзор системы, 2.1 Контекст, 2.2 Компоненты, 2.3 Потоки и владение данными (+39 more)

### Community 928 - "ADDED Requirements"
Cohesion: 0.11
Nodes (17): ADDED Requirements, Purpose, Requirement: Hot-path safety of timestamps, Requirement: Monotonic clock sourcing, Requirement: Nanosecond timestamp value type, Requirement: Timestamp arithmetic, Scenario: Clock discipline, Scenario: Clock failure is non-fatal (+9 more)

### Community 929 - "Requirements"
Cohesion: 0.04
Nodes (48): Purpose, quality/architecture-facts Specification, Requirement: Active changes require expected-facts.tsv in static gates, Requirement: Architecture facts come from tracked repository sources, Requirement: Archived changes with expected-facts are verified in static gates, Requirement: Archived fact mismatches require a valid amendment, Requirement: Covered documents embed a generated facts region, Requirement: Diagram edges match the direct module include graph (+40 more)

### Community 930 - "GapMarker"
Cohesion: 0.04
Nodes (59): `nexigen-recd`: сбор телеметрии, Время и жизненный цикл, Границы, Как называются каналы, Как устроен цикл, Карта данных, Один writer и цена этого решения, Полный шард — это данные, а не ошибка (+51 more)

### Community 931 - "Requirements"
Cohesion: 0.08
Nodes (25): Purpose, quality/header-cost Specification, Requirement: Closure concentration is enforced as a count, Requirement: Compile-cost decisions separate graph metrics from timing, Requirement: JSON reachability is enforced as a shrink-only share, Requirement: Sampled include cost is measured and reported, Requirement: The budget parser and its self-test describe the new semantics, Requirement: The header ratio is a reference metric, not a target (+17 more)

### Community 932 - "ADDED Requirements"
Cohesion: 0.08
Nodes (25): ADDED Requirements, Purpose, Requirement: Another module's detail headers are not included, Requirement: Existing violations are recorded in a dated, shrink-only baseline, Requirement: Forwarding shim headers are exempt from the rank rule, Requirement: Modules have a declared rank and may include only lower ranks, Requirement: The layering check runs wherever the other static gates run, Scenario: A daemon may use its own module's detail (+17 more)

### Community 934 - "Requirements"
Cohesion: 0.05
Nodes (38): Purpose, quality/module-layering Specification, Requirement: Another module's detail headers are not included, Requirement: Documented ranks come from the rank table, Requirement: Existing violations are recorded in a dated, shrink-only baseline, Requirement: Forwarding shim headers are exempt from the rank rule, Requirement: Modules have a declared rank and may include only lower ranks, Requirement: The diagram places each module by rank (+30 more)

### Community 937 - "Status"
Cohesion: 0.04
Nodes (44): BlockingSink, batches, entered, first_count, last_count, release, second_count, CapturingSink (+36 more)

### Community 938 - "ADDED Requirements"
Cohesion: 0.10
Nodes (20): exec/execution-time-supervision Specification, Purpose, Requirement: A violation is reported as a metric and a log, Requirement: Detection is cold path only, Requirement: Supervisor tick latency is reported as a p99.9 histogram, Requirement: Throttling is detected from the group cgroup, Requirements, Scenario: A non-budgeted group is not read (+12 more)

### Community 939 - "TelemetryIdentity"
Cohesion: 0.16
Nodes (15): ConsolePolicy::emplace_logger(), ConsolePolicy::emplace_metrics_sink(), ConsolePolicy::emplace_trace_sink(), FilePolicy::emplace_logger(), FilePolicy::emplace_metrics_sink(), FilePolicy::emplace_trace_sink(), NullPolicy::emplace_logger(), NullPolicy::emplace_metrics_sink() (+7 more)

### Community 940 - "Decision"
Cohesion: 0.10
Nodes (19): ADR 0012 — clang-tidy starts from an expiring baseline, Amendments, Consequences, Context, Decision, ADR 0041 — The clang-tidy baseline is pinned, counted and shrink-only, Consequences, Context (+11 more)

### Community 941 - "cstdint"
Cohesion: 0.02
Nodes (48): EnumTraits<nexigen::app::StopReason>, entries, from_string(), to_string(), EnumTraits<nexigen::canopen::CoService>, entries, from_string(), to_string() (+40 more)

### Community 944 - "CallbackProgression"
Cohesion: 0.10
Nodes (18): CallbackProgression, Continue, Stop, Entry, name, value, EnumTraits<nexigen::com::CallbackProgression>, entries (+10 more)

### Community 945 - "log_daemon_test.cpp"
Cohesion: 0.08
Nodes (64): Counter, value, FakeProvider, stamper_, FakeStamper, counter, Wave1Meter, acquire_exhausted (+56 more)

### Community 947 - "ADDED Requirements"
Cohesion: 0.09
Nodes (21): ADDED Requirements, Purpose, Requirement: Capacity comes from the memory budget, Requirement: Oldest records are overwritten, Requirement: Pause freezes the view, not capture, Requirement: Received and synthetic records are distinct, Requirement: Records keep an absolute identity, Scenario: A larger budget raises the capacity (+13 more)

### Community 948 - "EventProducer"
Cohesion: 0.04
Nodes (31): EventProducer, app_id_, config_, epoch_, meter_, notifier_, publish_failed_, published_ (+23 more)

### Community 949 - "Tasks"
Cohesion: 0.29
Nodes (6): 1. Apply and prove the reformat, 2. Verify no behavioral change, 3. Blame hygiene and documentation, 4. Close out the change, Tasks, Workflow follow-up

### Community 950 - "Tasks"
Cohesion: 0.29
Nodes (6): 1. Metrics examples, 2. Core and suite examples, 3. Application CLI example, 4. Verification, Tasks, Workflow follow-up

### Community 951 - "Requirements"
Cohesion: 0.09
Nodes (21): logview/history Specification, Purpose, Requirement: Capacity comes from the memory budget, Requirement: Oldest records are overwritten, Requirement: Pause freezes the view, not capture, Requirement: Received and synthetic records are distinct, Requirement: Records keep an absolute identity, Requirements (+13 more)

### Community 952 - "Tasks"
Cohesion: 0.29
Nodes (6): 1. Fix the stripper in both guards, 2. Clear the revealed violations, 3. Pin the regression, 4. Verification, Tasks, Workflow follow-up

### Community 954 - "StorageSettings"
Cohesion: 0.06
Nodes (29): RecorderConfig, channels, schemas, storage, StorageSettings, boot_token, boot_uuid, format (+21 more)

### Community 955 - "Meter"
Cohesion: 0.08
Nodes (13): Meter, provider_, MeterPasskey, MetricProvider, std::formatter<nexigen::metrics::MeterPasskey>, to_string(), Capabilities, Impact (+5 more)

### Community 956 - "Requirement: Function Group execution"
Cohesion: 0.25
Nodes (7): MODIFIED Requirements, Requirement: Function Group execution, Scenario: Group processes are switched, Scenario: MachineFG Off is rejected, Scenario: Running transition reports InProgress, Scenario: Unknown group is rejected, Spec Delta

### Community 957 - "ResourceGroupConfig"
Cohesion: 0.04
Nodes (43): 7. Отложено / беклог (кратко), HostCapacity, cpu_count, memory_bytes, std::formatter<nexigen::exec::HostCapacity>, to_string(), Capabilities, Impact (+35 more)

### Community 958 - "StreamManager"
Cohesion: 0.03
Nodes (64): StreamLimits, max_line_bytes, read_chunk_bytes, ring_bytes, ring_records, subscriber_bytes, StreamManager, diagnostic_context_ (+56 more)

### Community 959 - "MODIFIED Requirements"
Cohesion: 0.06
Nodes (32): ADDED Requirements, MODIFIED Requirements, RENAMED Requirements, Requirement: Application exposes loss and output-channel configuration, Requirement: Application owns the application runtime lifecycle, Requirement: Application provides a cyclic run entry, Requirement: Declared instruments and ports must be valid before run, Requirement: Graceful signals and exit codes (+24 more)

### Community 960 - "TimestampDomain"
Cohesion: 0.11
Nodes (16): Entry, name, value, EnumTraits<nexigen::com::TimestampDomain>, entries, from_string(), std::formatter<nexigen::com::TimestampDomain>, TimestampDomain (+8 more)

### Community 961 - "E2eSubscriber"
Cohesion: 0.05
Nodes (25): E2eMessage, header, payload, E2eReceiver, data_id_, have_last_, last_, max_delta_ (+17 more)

### Community 963 - "Minimap"
Cohesion: 0.09
Nodes (16): 5.1 Компоновка по умолчанию, 5.2 Окно `Log`, 5.3 Таблица, 5.4 Горячие клавиши, 5.5 Статус, 5. Пользовательский интерфейс, Minimap::to_string(), Minimap (+8 more)

### Community 964 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 966 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 967 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 968 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Scope the line counter, 2. Scope the complexity analysis, 3. Verification, Tasks, Workflow follow-up

### Community 969 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 970 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 971 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Policy, 2. Rejoin the formatter artefacts, 3. Verification, Tasks, Workflow follow-up

### Community 972 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 973 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 974 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Track the workflow inputs, 2. Ignore the local leftovers, 3. Verification, Tasks, Workflow follow-up

### Community 975 - "ADDED Requirements"
Cohesion: 0.13
Nodes (14): ADDED Requirements, Requirement: Alive count configuration, Requirement: Fork/join configuration, Requirement: Watchdog configuration, Scenario: Count fields are parsed, Scenario: Counts default to legacy behaviour, Scenario: Disabled by default, Scenario: Feed period longer than half the timeout is rejected (+6 more)

### Community 976 - "canopen_registry.cpp"
Cohesion: 0.06
Nodes (16): CanOpenRegistry, capacity, slots_, NodeBinding, alias, channel_id, colour, dictionary (+8 more)

### Community 977 - "SpanId"
Cohesion: 0.09
Nodes (12): active_span_stack(), ActiveFrame, span_id, trace_id, ActiveSpanStack, frames_, SpanId, TraceId (+4 more)

### Community 980 - "ADDED Requirements"
Cohesion: 0.09
Nodes (22): ADDED Requirements, MODIFIED Requirements, REMOVED Requirements, Requirement: Merge precedence is file then environment, Requirement: Merge precedence matches the other subsystems, Requirement: Settings source is explicit, Requirement: Settings sources are explicit, Requirement: Sink fields follow file precedence (+14 more)

### Community 982 - "SupervisionChannels"
Cohesion: 0.09
Nodes (16): std::formatter<nexigen::app::SupervisionChannels>, SupervisionChannels, checkpoint_service, claim_channel, claim_enabled, claim_event, claim_interval, enabled (+8 more)

### Community 983 - "Requirement: Initialization follows a fixed order"
Cohesion: 0.15
Nodes (12): MODIFIED Requirements, Requirement: Initialization follows a fixed order, Scenario: Attach failure reaches the bootstrap channel, Scenario: Best-effort partial application does not trigger rollback, Scenario: Diagnostics are bound before providers start, Scenario: Failure rolls back partial initialization, Scenario: Logger is ready before providers start, Scenario: Missing time base fails initialization (+4 more)

### Community 984 - "ProviderKind"
Cohesion: 0.07
Nodes (31): Entry, name, value, EnumTraits<nexigen::chrono::ProviderKind>, entries, from_string(), ProviderKind, daemon (+23 more)

### Community 985 - "Tasks"
Cohesion: 0.07
Nodes (24): ADR 0047 — Policy declaration surfaces, split `ApplicationImpl`, and optional application definitions, Consequences, Context, D1. Policy headers declare; support headers define, D2. `ApplicationImpl` declaration surface and optional definitions, D3. Packaging, installation and public surface, Decision, Verification (+16 more)

### Community 986 - "settings_io.hpp"
Cohesion: 0.06
Nodes (65): add_diagnostic(), apply_env_fields(), env_value(), EnvField, env_name, field, FileRead, Absent (+57 more)

### Community 987 - "TracerProviderConfig"
Cohesion: 0.01
Nodes (138): std::formatter<nexigen::tracing::TracerProviderConfig>, TracerProviderConfig, background_cpus, max_spans_per_window, max_tracers, window_ns, worker_poll_interval_us, Settings (+130 more)

### Community 989 - "Requirements"
Cohesion: 0.06
Nodes (32): app/runtime Specification, Purpose, Requirement: Application configures its background threads from the pool, Requirement: Application owns the application runtime lifecycle, Requirement: Application provides a cyclic run entry, Requirement: Declared instruments and ports must be valid before run, Requirement: Graceful signals and exit codes, Requirement: One or more event inputs and an optional event output (+24 more)

### Community 990 - "Requirement: Row text is copyable"
Cohesion: 0.18
Nodes (10): ADDED Requirements, Requirement: Row text is copyable, Requirement: Table rows have unique interaction identity, Scenario: Copy full record from the context menu, Scenario: Copy message from the context menu, Scenario: Ctrl+C copies the hovered row, Scenario: Fallback to the selected row, Scenario: Hovering visible rows is conflict-free (+2 more)

### Community 991 - "Requirement: Reported drop cells reset after synthesis"
Cohesion: 0.09
Nodes (22): MODIFIED Requirements, Requirement: Adopted slots start from clean producer state, Requirement: Drop summaries are synthesized by the worker, Requirement: Reported drop cells reset after synthesis, Requirement: Sharded drop accounting without contention, Scenario: Consumer is the only resetter of reported cells, Scenario: Destructor after pool destruction is a no-op, Scenario: Drops accumulating after a summary reach the next summary (+14 more)

### Community 992 - "Iceoryx2MetricSink"
Cohesion: 0.09
Nodes (13): Iceoryx2MetricSink, config_, frame_, header_, node_, notifier_, pid_, publisher_ (+5 more)

### Community 993 - "Requirement: Startup and shutdown sequencing"
Cohesion: 0.20
Nodes (9): MODIFIED Requirements, Requirement: Startup and shutdown sequencing, Scenario: Application groups wait for PlatformFG Run, Scenario: Restart re-enters startup without power-off, Scenario: Shutdown sequences the groups, Scenario: Standalone SM keeps the synchronous fallback, Scenario: Startup advances through the states, Scenario: Startup failure aborts visibly (+1 more)

### Community 995 - ".initialize"
Cohesion: 0.06
Nodes (31): D8 — Supervision lifecycle joins the existing fixed order, Requirement: Process-global signal ownership guard, Scenario: Different policies still conflict, Scenario: Failed initialization releases ownership, Scenario: Second infrastructure is rejected, 1. Core: configurable worker stack size, 2. Manifest and EM: background pool declaration and delivery, 3. App: `background_cpus` and central application (+23 more)

### Community 996 - "RecordShard"
Cohesion: 0.09
Nodes (18): 5.6 Запись и конвертация raw-сессии, Dropped, channel_id, count, first_sequence, RecordEnvelope, channel_id, event_ns (+10 more)

### Community 998 - ".restart"
Cohesion: 0.09
Nodes (28): D10 — Test TU, latency harness, and the Release overhead benchmark, D11 — Example and documentation, D2 — `Stopwatch` layout: 64-byte, single cache line, zero atomics, D3 — Sampling and the clock-failure policy, D4 — Control-path arithmetic (the exact operations), D5 — Enum contract: `stopwatch_state.hpp`, PascalCase spellings, exact pattern copy, D6 — `LapSnapshot`: value struct, state-first layout, 24 bytes, D7 — `ScopedStopwatch`: single class template + CTAD, sink stored inline (+20 more)

### Community 999 - "Requirement: Session manifest and segment triplet"
Cohesion: 0.11
Nodes (18): ADDED Requirements, MODIFIED Requirements, Requirement: Session manifest and segment triplet, Requirement: Time and sequence mapping, Requirement: Time-base history persistence, Scenario: Capture time survives storage, Scenario: Channel declares its native domain, Scenario: Daemon downtime is a gap (+10 more)

### Community 1000 - "Requirements"
Cohesion: 0.06
Nodes (30): metrics/exponential-histogram Specification, Purpose, Requirement: Bitwise bucket index mapping, Requirement: Bounded bucket storage and coarsening, Requirement: Exponential histogram percentile snapshots, Requirement: Exponential histogram reset windows, Requirement: Exponential scale configuration, Requirement: Multi-threaded exponential histogram recording (+22 more)

### Community 1002 - "JsonFileSink"
Cohesion: 0.12
Nodes (7): JsonFileSink, fd_, len_, scratch_, scratch_capacity, std::formatter<nexigen::chrono::JsonFileSink>, to_string()

### Community 1003 - "RootLifecycleClient"
Cohesion: 0.08
Nodes (13): RootLifecycleClient, app_name_, command_, next_request_id_, query_, reporter_, RootLifecycleClient::create(), advance_platform_startup() (+5 more)

### Community 1004 - "RecorderDaemonConfig"
Cohesion: 0.08
Nodes (21): RecorderDaemonConfig, event_services, events, logs, max_segment_bytes, metrics, retention_bytes, run_id (+13 more)

### Community 1006 - "SyncGeneratorImpl"
Cohesion: 0.03
Nodes (58): Body, owner, StatsStorage, cycles_completed, last_jitter_ns, last_phase_time_ns, max_jitter_ns, notify_failures (+50 more)

### Community 1009 - "Design"
Cohesion: 0.15
Nodes (12): Context, D1: Optional `on_batch_end()` hook, D2: FileSink batches complete lines, D3: Iceoryx2 coalesces notifications and drop scans, D4: Throughput test and gate, D5: Tests, Decisions, Design (+4 more)

### Community 1010 - "NullSink"
Cohesion: 0.10
Nodes (23): BootIdentity, token, uuid, Context, Decisions, Design, Goals / Non-Goals, Risks / Trade-offs (+15 more)

### Community 1011 - "ADDED Requirements"
Cohesion: 0.07
Nodes (26): ADDED Requirements, Purpose, Requirement: Body contract is two-phase and stop-aware, Requirement: Start publishes a readable readiness snapshot, Requirement: The worker applies its own ThreadSpec before the body, Requirement: WorkerThread diagnostics follow the serialization contract, Requirement: WorkerThread keeps its lifetime contract observable, Requirement: WorkerThread owns the thread and body without type erasure (+18 more)

### Community 1012 - "Requirement: Alive supervision"
Cohesion: 0.15
Nodes (12): MODIFIED Requirements, Requirement: Alive supervision, Requirement: Logical supervision, Scenario: All branches entered before the join pass, Scenario: Join without every branch fails logic, Scenario: Legacy manifest keeps at-least-one semantics, Scenario: Legitimate faster execution passes, Scenario: Missing checkpoints fail aliveness (+4 more)

### Community 1013 - "ADDED Requirements"
Cohesion: 0.08
Nodes (23): ADDED Requirements, Purpose, Requirement: Accepted findings are counted per path and check, Requirement: More findings than accepted fail, Requirement: Regeneration is explicit and reproducible, Requirement: Rows carry a deadline and a check-family reason, Requirement: The analyzer version is pinned and enforced, Requirement: The baseline is shrink-only (+15 more)

### Community 1019 - "Changelog"
Cohesion: 0.04
Nodes (56): A `core-detail-count` row no longer outlives its include, Architecture documents and README checked against repository facts, Changelog, Custom policies: a definitions header instead of a header that includes a source, `exec` sub-area targets, TelemetryCore declaration surface and application supervision helper, Packaging: 10 promoted helpers leave the installed public surface, Packaging: 118 compatibility shims removed, Packaging: the installed public surface is the contract (+48 more)

### Community 1020 - "PublishSubscribeOptions"
Cohesion: 0.02
Nodes (68): Configuration language, Язык конфигурации, EventConsumerStats, current_epoch, duplicates, first_sequence, has_received, history_skipped (+60 more)

### Community 1021 - "Requirement: Single-call publication of a caller-owned payload"
Cohesion: 0.22
Nodes (8): ADDED Requirements, Requirement: Single-call publication of a caller-owned payload, Scenario: Diagnostics stay consistent, Scenario: Lost-sample snapshot spans the call, Scenario: Payload is delivered unchanged, Scenario: Publication is allocation-free, Scenario: Transport refusal is reported, not blocked, Spec Delta

### Community 1025 - "json_reach_share"
Cohesion: 0.02
Nodes (150): Unreleased — app-compile-surface-wave2, Unreleased — compile-surface-wave3, Unreleased — quality-docs-governance, Wave 1 converts the `exec`, `chrono` and `canopen` vocabulary JSON, Wave 2 converts the `tracing`, `metrics`, `synchro` and `app` JSON, Wave 3 converts `hw`, `recorder`, `logging`, `hub`, `phm` and `contracts`, Wave 4 converts `core`, `sm`, `runtime` and `diagnostics`, json_direct_carriers() (+142 more)

### Community 1026 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal

### Community 1028 - "ADDED Requirements"
Cohesion: 0.07
Nodes (26): ADDED Requirements, Purpose, Requirement: Architecture facts come from tracked repository sources, Requirement: Covered documents embed a generated facts region, Requirement: Diagram edges match the direct module include graph, Requirement: Facts parity runs in the existing gate entrypoints, Requirement: Module tables agree with repository metadata, Scenario: A drifting document blocks a commit (+18 more)

### Community 1029 - "Residual `com` lines (70)"
Cohesion: 0.09
Nodes (12): ADR 0063: Coverage debt wave 3 — COM app, dated file targets and COM residual triage, Context, Final ratchet / facts, Rejected alternatives, Residual `app` lines (48), Residual `com` lines (70), Verification evidence, EventId (+4 more)

### Community 1030 - "GapReason"
Cohesion: 0.11
Nodes (18): Entry, name, value, EnumTraits<nexigen::canview::GapReason>, entries, from_json(), from_string(), GapReason (+10 more)

### Community 1031 - "MetricProvider"
Cohesion: 0.11
Nodes (12): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why, 1. Fallible infrastructure accessors (+4 more)

### Community 1032 - "Requirement: Shutdown is idempotent and flushes in order"
Cohesion: 0.08
Nodes (23): ADDED Requirements, MODIFIED Requirements, Requirement: Infrastructure stop reason is serializable, Requirement: Run loop observes the stop request, Requirement: Shutdown is idempotent and flushes in order, Requirement: SIGHUP requests a graceful stop, Scenario: Double shutdown is harmless, Scenario: Every accepted record is flushed (+15 more)

### Community 1033 - "3. Scenarios"
Cohesion: 0.21
Nodes (10): 3. Scenarios, `OBS-BOOT` — pre-logger bootstrap diagnostics, `OBS-COLD` — detailed lifecycle and configuration journal, `OBS-EDGE` — log on state transition, first error, and recovery, `OBS-HOT-ERR` — bounded hot-path error event, `OBS-SNAP` — pull-based diagnostic snapshot, `OBS-SPAN` — low-frequency transaction span, log_eds_result() (+2 more)

### Community 1034 - "CaptureStats"
Cohesion: 0.09
Nodes (17): CaptureStats, active_channels, bus_idle, driver_drops, duplicates, failed_channels, hardware_gaps, ingress_losses (+9 more)

### Community 1035 - "Requirement: Suite logging settings supply operational fields"
Cohesion: 0.11
Nodes (17): MODIFIED Requirements, Requirement: ExecutionManager level follows the manifest, then the settings directory, Requirement: Suite logging settings supply operational fields, Scenario: Anti-spam settings do not become a file throttle, Scenario: Application level does not affect the execution_manager, Scenario: Environment level applies without a settings file, Scenario: Environment-only operational fields apply, Scenario: ExecutionManager identity is not overridden by the file (+9 more)

### Community 1036 - "Requirements"
Cohesion: 0.08
Nodes (23): Purpose, quality/tidy-baseline Specification, Requirement: Accepted findings are counted per path and check, Requirement: More findings than accepted fail, Requirement: Regeneration is explicit and reproducible, Requirement: Rows carry a deadline and a check-family reason, Requirement: The analyzer version is pinned and enforced, Requirement: The baseline is shrink-only (+15 more)

### Community 1037 - "Примеры"
Cohesion: 0.12
Nodes (16): 1. Минимальный одиночный daemon, 2. Daemon + oneshot со стартом в порядке зависимостей, 3. Политика рестарта и влияния, 4. State-dependent startup, 5. Least privilege, RT priority, resource groups, trusted platform, 6. Целостность настроек + гейт базы времени, Function Groups, Impact и тип процесса (+8 more)

### Community 1038 - "Requirements"
Cohesion: 0.07
Nodes (28): core/serialization Specification, Purpose, Requirement: Field-extraction helpers are non-throwing and cold-path only, Requirement: Manifest and config deserialization uses a shared field vocabulary, Requirement: nlohmann_json build integration, Requirement: Non-throwing enum from_json under -fno-exceptions, Requirement: Universal cold-path to_string contract, Requirement: Universal enum std::formatter specialization (+20 more)

### Community 1039 - "app_settings.cpp"
Cohesion: 0.15
Nodes (15): 1. app_settings error paths, 2. command_line edge cases, 3. supervision_settings diagnostics and formatting, 4. telemetry_layout trailing separator, 5. Verify the gate clears, Tasks, aggregate_loader_status(), AppSettingsPaths::to_string() (+7 more)

### Community 1040 - "Requirement: Explicit provider quiescence"
Cohesion: 0.09
Nodes (21): ADDED Requirements, MODIFIED Requirements, Requirement: Explicit provider quiescence, Requirement: Provider and tracer factory hierarchy, Requirement: Shutdown drain and flush barrier, Scenario: Accepted spans are delivered, Scenario: Dead handles report NotInitialized, Scenario: Destruction does not drain twice (+13 more)

### Community 1041 - "ADR 0036 — Narrowing the wide header set: mechanical and structural cuts"
Cohesion: 0.08
Nodes (23): The wide header set falls 22 → 13 and tracing settings move behind an accessor, Unreleased — narrow-wide-headers, ADR 0036 — Narrowing the wide header set: mechanical and structural cuts, Baseline: the 22 wide headers, Blast radius: `settings.tracing` as a member, Consequences, Context, D1. Group A — mechanical (22 → 16) (+15 more)

### Community 1042 - "Requirement: Publish-subscribe service options"
Cohesion: 0.12
Nodes (16): ADDED Requirements, Requirement: Event service options, Requirement: Publish-subscribe service options, Requirement: Service option serialization, Scenario: Buffer depth still works, Scenario: Event listener limit is applied, Scenario: Event node limit is applied, Scenario: Event notifier limit is applied (+8 more)

### Community 1043 - "DeterministicClient"
Cohesion: 0.08
Nodes (19): DeterministicClient, config_, rng_state_, start_ns_, DeterministicConfig, cycle_period_ns, seed, std::formatter<nexigen::exec::DeterministicClient> (+11 more)

### Community 1044 - "Requirement: Declarative health manifest"
Cohesion: 0.29
Nodes (6): MODIFIED Requirements, Requirement: Declarative health manifest, Scenario: Lifecycle channel needs no new field, Scenario: Manifest configures supervision, Scenario: Process entry carries its supervision parameters, Spec Delta

### Community 1045 - "Requirements"
Cohesion: 0.08
Nodes (25): app/policies Specification, Purpose, Requirement: Console policy maps all telemetry to the console, Requirement: File policy maps telemetry to configured JSONL files, Requirement: Logger policies check compile-time capacities, Requirement: Null policy discards all telemetry, Requirement: Policies are stateless and satisfy the infrastructure policy contract, Requirement: Policy diagnostics are total (+17 more)

### Community 1046 - "RuntimeSuite"
Cohesion: 0.03
Nodes (120): The platform publishes its first pinned p99.9 series, Unreleased — latency-baseline, ADR 0038 — Latency measurement: five pinned scenarios, a versioned artifact and no budget yet, Baseline, Consequences, Context, ADR 0039 — Latency budget: the measured baseline becomes a failing gate, Consequences (+112 more)

### Community 1047 - "SpanKind"
Cohesion: 0.02
Nodes (80): 6.1 Identifiers, 6.2 The record, 6.3 Attributes, 6.4 Kinds and status, 6. The data model, in detail, 6.1 Идентификаторы, 6.2 Запись, 6.3 Атрибуты (+72 more)

### Community 1048 - "CanMessage"
Cohesion: 0.03
Nodes (61): CanMessage, can_id, channel_id, data, dlc, error_flags, extended, frame_flags (+53 more)

### Community 1049 - "FileSink"
Cohesion: 0.06
Nodes (30): FileSink, active_key_, batch_buffer_, batch_capacity, batch_used_, boot_text_, boot_token_, bytes_written_ (+22 more)

### Community 1050 - "query_service_shape"
Cohesion: 0.21
Nodes (8): query_service_shape(), ServiceShape, buffer_depth, history, max_nodes, max_publishers, max_subscribers, safe_overflow

### Community 1051 - "WaitSetGuard"
Cohesion: 0.08
Nodes (13): std::formatter<nexigen::com::WaitSetAttachmentId>, to_string(), WaitSetAttachmentId, inner_, std::formatter<nexigen::com::WaitSetGuard>, to_string(), WaitSetGuard, inner_ (+5 more)

### Community 1052 - "Requirements"
Cohesion: 0.08
Nodes (25): core/meter-concepts Specification, Purpose, Requirement: Counter concept, Requirement: Descriptive statistics concept, Requirement: Gauge concept, Requirement: Histogram concept, Requirement: Instrument meter concept, Requirement: Meter concept (+17 more)

### Community 1056 - "rotation.cpp"
Cohesion: 0.06
Nodes (55): Entry, name, value, EnumTraits<nexigen::logging::RotationSchedule>, entries, from_string(), RotationSchedule, Custom (+47 more)

### Community 1057 - "identity_test.sh"
Cohesion: 0.36
Nodes (8): expect_fault(), expect_no_fault(), identity_test.sh script, start_helper(), start_phmd(), stop_helper(), stop_phmd(), write_manifest()

### Community 1062 - "StressResult"
Cohesion: 0.25
Nodes (8): StressResult, consumer_retries, order_violations, pop_sum, producer_retries, push_sum, received, sent

### Community 1063 - "Requirement: Time-base diagnostics binding"
Cohesion: 0.09
Nodes (23): ADDED Requirements, MODIFIED Requirements, Requirement: Client attach and required domains, Requirement: Time-base diagnostics binding, Scenario: Attach failure reaches the bootstrap channel, Scenario: Attach requires a published base, Scenario: Binding a healthy client reports Started, Scenario: Conversion never reports (+15 more)

### Community 1064 - "Decisions"
Cohesion: 0.11
Nodes (17): Context, D-A. Topology: one daemon per suite, supervised by exec, D-B. Transport: POSIX shared memory + seqlock in `core`, not `com::Field`, D-C. Block layout and concurrency, D-D. Canonical scale and the TSC edge, D-E. Device contract: pair on one edge, raw counter, no correction, D-F. Estimator and publication policy, D-G. Client and failure semantics (+9 more)

### Community 1065 - "metric_mapping.hpp"
Cohesion: 0.12
Nodes (29): record_bus_off(), record_cycle(), record_cycle_overrun(), record_driver_drop(), record_emcy(), record_frame_processed(), record_frame_received(), record_frame_unrouted() (+21 more)

### Community 1067 - "Decisions"
Cohesion: 0.09
Nodes (20): Context, D1 — PlatformFG is a Function Group, not a separate enum, D2 — State vocabulary, D3 — Startup vs Verify, D4 — Process termination behavior, D5 — Readiness reporting, D6 — Unexpected self-termination and Unrecoverable State, D7 — State-transition confirmation (+12 more)

### Community 1068 - "ADDED Requirements"
Cohesion: 0.07
Nodes (26): ADDED Requirements, Purpose, Requirement: Daemon aggregates the latest record per metric, Requirement: Daemon renders Prometheus text exposition, Requirement: Daemon serves GET /metrics over HTTP, Requirement: Daemon subscribes and drains frames without polling, Requirement: Daemon writes a quota-bounded JSON-lines history, Requirement: MetricsDaemon configuration (+18 more)

### Community 1069 - "Requirements"
Cohesion: 0.07
Nodes (27): metrics/snapshot-format Specification, Purpose, Requirement: All deserialization is exception-free under `JSON_NOEXCEPTION=1`, Requirement: Complexity of decomposed functions stays within the project target, Requirement: Histogram snapshots distinguish configured and effective scale, Requirement: Identity and scalar snapshots round-trip safely, Requirement: MetricBatchSnapshot deserialization is array-length safe, Requirement: MetricProviderConfig reads the background pool safely (+19 more)

### Community 1070 - "crc32c"
Cohesion: 0.23
Nodes (5): Crc32c, crc32c(), state_, make_crc32c_table(), D3: CRC-32C coverage and acceleration

### Community 1071 - "Requirements"
Cohesion: 0.10
Nodes (20): logview/capture Specification, Purpose, Requirement: Attaches to the live log service, Requirement: Capture never blocks the UI, Requirement: Losses become visible gap records, Requirement: Rejects unknown wire versions, Requirement: Transport status is observable, Requirements (+12 more)

### Community 1072 - "ADDED Requirements"
Cohesion: 0.12
Nodes (16): ADDED Requirements, Purpose, Requirement: A runtime header is JSON-free, Requirement: Non-template runtime bodies are compiled, Requirement: Runtime primitives live in a module below their users and above core, Requirement: The move preserves behavior and hot-path properties, Scenario: A module using runtime primitives ranks above them, Scenario: Affinity is compiled (+8 more)

### Community 1073 - "Requirements"
Cohesion: 0.12
Nodes (16): core/runtime-boundary Specification, Purpose, Requirement: A runtime header is JSON-free, Requirement: Non-template runtime bodies are compiled, Requirement: Runtime primitives live in a module below their users and above core, Requirement: The move preserves behavior and hot-path properties, Requirements, Scenario: A module using runtime primitives ranks above them (+8 more)

### Community 1075 - "Спецификация подсистемы единого времени (ChronoService)"
Cohesion: 0.14
Nodes (13): 1. Назначение и цели, 2. Домены времени и их назначение, 3. Архитектура и потоки данных, 4.1. Режимы аппаратной топологии, 4.2. Режимы синхронизации (State Machine), 4. Режимы работы, 5.1. Уровень ядра (Драйверы PCIe), 5.2. Фоновый демон `chronod` (`ChronoService`) (+5 more)

### Community 1076 - "crc64"
Cohesion: 0.26
Nodes (4): Crc64, crc64(), state_, make_crc64_table()

### Community 1078 - "telemetry_core.cpp"
Cohesion: 0.08
Nodes (10): SignalWatcher::thread_mask(), SignalWatcher::thread_report(), TelemetryCore<policies::ConsolePolicy, 256, 8>, TelemetryCore<policies::FilePolicy, 256, 8>, TelemetryCore<policies::NullPolicy, 256, 8>, check_enum(), main(), NoDiagnostic (+2 more)

### Community 1080 - "Iceoryx2MetricSinkConfig"
Cohesion: 0.10
Nodes (21): Iceoryx2MetricSinkConfig, app_id, service_name, subscriber_max_buffer_size, std::formatter<nexigen::metrics::Iceoryx2MetricSinkConfig>, to_string(), Requirement: Iceoryx2 metric sink configuration, Scenario: Config diagnostics contract (+13 more)

### Community 1081 - "LoggerCore"
Cohesion: 0.07
Nodes (4): LoggerCore, producer_, startup_diagnostic_, worker_

### Community 1082 - "HeatmapWindow"
Cohesion: 0.03
Nodes (56): ChannelTiming, data_bitrate, fd, nominal_bitrate, estimate_frame_timing(), FrameTiming, available, bits (+48 more)

### Community 1083 - "LogView"
Cohesion: 0.04
Nodes (43): D1. Split `LogSession` from `LogView`, CloneAdjustments, bookmarks_dropped, selection_dropped, t0_cleared, CloneOptions, anomaly_threshold, bookmarks (+35 more)

### Community 1084 - "ADDED Requirements"
Cohesion: 0.12
Nodes (16): ADDED Requirements, Purpose, Requirement: Allocation-free hashing path, Requirement: Constant-time digest comparison, Requirement: CRC-32C and CRC-64 primitives, Requirement: Verified file load, Scenario: Buffer hashing allocates nothing, Scenario: Changed content is refused (+8 more)

### Community 1086 - "ADDED Requirements"
Cohesion: 0.07
Nodes (28): ADDED Requirements, Purpose, Requirement: Bitwise bucket index mapping, Requirement: Bounded bucket storage and coarsening, Requirement: Exponential histogram percentile snapshots, Requirement: Exponential histogram reset windows, Requirement: Exponential scale configuration, Requirement: Multi-threaded exponential histogram recording (+20 more)

### Community 1087 - "main"
Cohesion: 0.13
Nodes (12): run_suite(), run_app_command_line_suites(), main(), main(), run_app_policies_suites(), suite_logging_self_metrics(), run_app_stop_reason_suites(), run_app_supervision_channels_suites() (+4 more)

### Community 1088 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1089 - "Stopwatch"
Cohesion: 0.09
Nodes (30): std::formatter<nexigen::diagnostics::Stopwatch>, Stopwatch, accumulated_ns_, anchor_, lap_anchor_, no_lap_value, to_string(), Context (+22 more)

### Community 1090 - "Decisions"
Cohesion: 0.14
Nodes (13): Context, D1: Normalize string-like arguments before layout and packing, D2: Compile-time slot layout, D3: Pending cells and cumulative totals, D4: Summary claim and reset, D5: `DroppedStats` is cumulative and self-describing, D6: Tests pin the contracts, Decisions (+5 more)

### Community 1091 - "ADDED Requirements"
Cohesion: 0.07
Nodes (27): ADDED Requirements, Purpose, Requirement: App bootstrap loads files or uses defaults, Requirement: App owns the application runtime lifecycle, Requirement: Application identity is required, Requirement: Declared instruments and ports must be valid before run, Requirement: Graceful signals and exit codes, Requirement: One event input and an optional event output (+19 more)

### Community 1092 - "Requirement: Child credentials are dropped before exec"
Cohesion: 0.17
Nodes (11): ADDED Requirements, Requirement: Child credentials are dropped before exec, Requirement: Non-root launch policy, Scenario: A failed drop starts nothing, Scenario: An explicit uid satisfies the policy, Scenario: GID without UID is rejected, Scenario: Root is refused under the policy, Scenario: The child runs as the configured user (+3 more)

### Community 1094 - "CaptureStats"
Cohesion: 0.13
Nodes (13): CaptureStats, decode_rejections, frames_decoded, frames_dropped, frames_received, handoff_depth, last_decode_ns, total_decode_ns (+5 more)

### Community 1096 - "ADDED Requirements"
Cohesion: 0.10
Nodes (20): ADDED Requirements, Purpose, Requirement: Hot path performs zero allocation and meets latency budgets, Requirement: Sampled from the nexigen chrono clock domain, Requirement: Stopwatch diagnostic rendering, Requirement: Stopwatch state machine with accumulated intervals, Scenario: Default construction uses the raw monotonic clock, Scenario: Explicit Stamp_source stamps drive the same semantics (+12 more)

### Community 1102 - "telemetry_core_test.cpp"
Cohesion: 0.05
Nodes (60): make_test_infra(), test_settings(), TestInfra, find_record(), test_counter_capacity_failure_rolls_back(), test_logger_self_metrics_are_harvested(), test_records_before_binding_are_uncounted(), test_rejection_surfaces_at_startup() (+52 more)

### Community 1103 - "mcap_adapter.cpp"
Cohesion: 0.05
Nodes (46): action_for(), ChunkHeader, compression_size, crc, end, start, uncompressed, count_records_in_memory() (+38 more)

### Community 1104 - "Requirement: Execution cross-check"
Cohesion: 0.10
Nodes (20): exec/machine-manifest Specification, Purpose, Requirement: Execution cross-check, Requirement: Machine declares capacity, Requirement: Machine Manifest vocabulary, Requirement: Machine reference resolution, Requirement: Machine validation, Requirements (+12 more)

### Community 1105 - "nexigen-exec/main.cpp"
Cohesion: 0.19
Nodes (34): D5 — CLI: file-local helpers in one TU, byte-identical output, What Changes, 6. `nexigen-run` CLI report helpers, 3. `nexigen-run` CLI — per-verb option structs and shared target resolution, What Changes, Why, 1. Baseline and guards, 4. nexigen-run CLI (+26 more)

### Community 1106 - "Pod"
Cohesion: 0.09
Nodes (19): Amendment, Final archive fact correction, Successor archive correction (2026-12-21 enforce-archived-facts), 0. Baseline and guardrails, 1. Split `tests/com` monoliths, 3. Root-cause the known timing-sensitive suites, 4. ADR, spec, docs and traceability, Amendment reference (+11 more)

### Community 1107 - ".delivery_status"
Cohesion: 0.07
Nodes (28): ADDED Requirements, Requirement: Provider diagnostic transitions, Requirement: Provider diagnostics binding, Scenario: A bound callback receives provider events, Scenario: A failing delivery degrades once, Scenario: Quiescence is reported last, Scenario: Recovery is reported, Scenario: Start is reported once (+20 more)

### Community 1112 - "run_suite_2_apps.sh"
Cohesion: 0.83
Nodes (3): find_app(), find_bin(), run_suite_2_apps.sh script

### Community 1114 - "EventListener"
Cohesion: 0.04
Nodes (22): EventListener, inner_, service_name_, SyncConsumer<Logger>::listener(), StubCodeConsumer, test_compiled_vocabulary_surface(), Counter, value (+14 more)

### Community 1115 - "ADDED Requirements"
Cohesion: 0.08
Nodes (25): ADDED Requirements, Purpose, Requirement: Constexpr policy names, Requirement: Non-throwing policy JSON serialization, Requirement: Policy enum formatting, Requirement: Public type diagnostic strings, Requirement: Public type formatting, Requirement: Public type JSON serialization (+17 more)

### Community 1116 - "Requirement: StateClient command reception"
Cohesion: 0.29
Nodes (6): MODIFIED Requirements, Requirement: StateClient command reception, Scenario: EM receives a SetState command, Scenario: Result vocabulary round-trips, Scenario: Superseded request is canceled, Spec Delta

### Community 1117 - "Requirement: Provider control plane"
Cohesion: 0.40
Nodes (5): Requirement: Provider control plane, Scenario: Collection errors do not crash, Scenario: Control plane closes after quiescence, Scenario: Harvest status reflects the last collection, Scenario: Startup status reports success by default

### Community 1121 - "VectorSample"
Cohesion: 0.04
Nodes (50): render_received(), std::formatter<simulation_suite::VectorSample>, to_string(), VectorSample, sent_ns, sequence, values, Context (+42 more)

### Community 1122 - ".nanoseconds"
Cohesion: 0.03
Nodes (54): std::formatter<nexigen::chrono::Timestamp>, D6 — Registry layout and memory budget, ADDED Requirements, Purpose, Requirement: Background snapshot delivery and collection period, Requirement: CPU core affinity, Requirement: Provider configuration serialization, Requirement: Provider construction and sink binding (+46 more)

### Community 1124 - "ADDED Requirements"
Cohesion: 0.15
Nodes (12): ADDED Requirements, Requirement: Concurrent flush callers own their status, Requirement: Flush barrier targets the accepted sequence, Requirement: Flush wakes an idle worker, Scenario: A later clean barrier is OK, Scenario: An empty barrier completes immediately, Scenario: Idle flush does not wait for the poll ceiling, Scenario: One failure reaches one caller (+4 more)

### Community 1125 - "Requirement: Logger concept core surface"
Cohesion: 0.11
Nodes (17): ADDED Requirements, MODIFIED Requirements, Requirement: Convenience methods carry call-site location, Requirement: Drop reporting moves to snapshots, Requirement: Format arguments reach the sink verbatim, Requirement: Logger concept convenience methods, Requirement: Logger concept core surface, Scenario: Argument packs are accepted (+9 more)

### Community 1126 - "ADDED Requirements"
Cohesion: 0.12
Nodes (16): ADDED Requirements, Requirement: Execution cross-check, Requirement: Machine Manifest vocabulary, Requirement: Machine reference resolution, Requirement: Machine validation, Scenario: Command mismatch fails, Scenario: Duplicate machine is rejected, Scenario: Hostile JSON leaves the machine unchanged (+8 more)

### Community 1127 - "Requirement: Pending transitions carry a request id"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: Pending transitions carry a request id, Scenario: Cancellation drops the pending transition, Scenario: InProgress retries reuse the id, Scenario: MachineFG requests use their own ids, Spec Delta

### Community 1128 - "ADDED Requirements"
Cohesion: 0.06
Nodes (31): ADDED Requirements, Purpose, Requirement: Per-span formation stays within its budget, Requirement: Publication never blocks and drops are counted, Requirement: Sequence numbers make gaps observable, Requirement: Sink configuration and diagnostics, Requirement: Sink publishes each span zero-copy from the worker, Requirement: Source hashes are memoized on the worker (+23 more)

### Community 1129 - "ADDED Requirements"
Cohesion: 0.12
Nodes (15): ADDED Requirements, Purpose, Requirement: Capture failure is visible, Requirement: Capture statistics serialization, Requirement: Latest-frame-wins bounded hand-off, Requirement: Subscribe by stream name, Scenario: Config epoch changes are observed, Scenario: Hand-off does not allocate (+7 more)

### Community 1130 - "Requirement: Optional machine cross-check before launch"
Cohesion: 0.33
Nodes (5): ADDED Requirements, Requirement: Optional machine cross-check before launch, Scenario: Matching machine starts, Scenario: Mismatch refuses startup, Spec Delta

### Community 1131 - "SuiteMetadata"
Cohesion: 0.02
Nodes (84): 4.9 `exec` — исполнение и супервизия, AppState, Exited, Failed, Restarting, Running, Stopped, Unknown (+76 more)

### Community 1132 - "Requirement: Local process recovery"
Cohesion: 0.20
Nodes (9): MODIFIED Requirements, Requirement: Local process recovery, Requirement: SafeState escalation, Scenario: Critical failure escalates to SafeState, Scenario: Expired process is restarted, Scenario: Missing Execution Manager escalates, Scenario: Rejected restart escalates, Scenario: Watchdog reset is local actuation (+1 more)

### Community 1133 - "Requirement: Dependency-ordered startup"
Cohesion: 0.12
Nodes (15): ADDED Requirements, MODIFIED Requirements, Requirement: Dependency-ordered startup, Requirement: Time-base loss retry gate, Scenario: Cross-state dependency is rejected, Scenario: Dependent waits for its dependency, Scenario: Dependent waits for Terminated, Scenario: Missing dependency fails startup (+7 more)

### Community 1135 - "Requirement: LSM-bound TriggerIn execution"
Cohesion: 0.33
Nodes (5): ADDED Requirements, Requirement: LSM-bound TriggerIn execution, Scenario: LSM runs in the arbitration loop, Scenario: No binding keeps the existing service, Spec Delta

### Community 1148 - "ADDED Requirements"
Cohesion: 0.12
Nodes (15): ADDED Requirements, Purpose, Requirement: Decode status serialization, Requirement: Off-thread decode, on-thread upload, Requirement: Raw codec coverage, Requirement: Unsupported codec is explicit, Scenario: Bayer is demosaiced, Scenario: Compressed codec reports unsupported (+7 more)

### Community 1149 - "SessionWriter::Impl"
Cohesion: 0.05
Nodes (47): channel_bit(), mono_now(), segment_base(), SessionWriter::append(), SessionWriter::append_from_shard(), SessionWriter::append_time_base(), SessionWriter::append_time_snapshot(), SessionWriter::append_time_sync() (+39 more)

### Community 1151 - "ADDED Requirements"
Cohesion: 0.12
Nodes (15): ADDED Requirements, Purpose, Requirement: Bounded replay memory, Requirement: Capture-time replay clock, Requirement: Frame extraction, Requirement: Session inventory, Scenario: CRC failure is reported, Scenario: Frames are read by stream (+7 more)

### Community 1152 - "ApplicationSupervision"
Cohesion: 0.12
Nodes (7): ApplicationSupervision, impl_, to_string(), Requirement: The application runtime body separates supervision from lifecycle, Scenario: Supervision behavior is unchanged, Scenario: Supervision lives in the detail helper, Scenario: The public application closure is unchanged

### Community 1153 - "NmtState"
Cohesion: 0.08
Nodes (22): HeartbeatEvent, boot_up, node_id, state, to_string(), Entry, name, value (+14 more)

### Community 1154 - "Requirement: LSM manifest validation"
Cohesion: 0.33
Nodes (5): ADDED Requirements, Requirement: LSM manifest validation, Scenario: Existing manifest remains valid, Scenario: Unknown group is rejected, Spec Delta

### Community 1155 - "Requirements"
Cohesion: 0.06
Nodes (33): Purpose, quality/latency Specification, Requirement: A budget is recorded per scenario, Requirement: A method change blocks the comparison, Requirement: A regression fails only when both bounds are exceeded, Requirement: An absolute breach fails, Requirement: Five scenarios are measured, one row each, Requirement: Sampling and repeats are fixed (+25 more)

### Community 1156 - "Requirement: Child environment and CPU affinity are configurable"
Cohesion: 0.17
Nodes (11): MODIFIED Requirements, Requirement: Child environment and CPU affinity are configurable, Scenario: Application identifier is passed via argv, Scenario: Application name is passed via argv, Scenario: CPU affinity restricts the child, Scenario: CPUs above 63 reach the child unchanged, Scenario: Empty CPU set retains existing reset behavior, Scenario: Environment entries are visible to the child (+3 more)

### Community 1157 - "CompositeTraceSink"
Cohesion: 0.13
Nodes (5): 4.3. Низкие, CompositeTraceSink, std::formatter<nexigen::tracing::CompositeTraceSink<Sinks...>>, to_json(), to_string()

### Community 1158 - "FakeMeter"
Cohesion: 0.15
Nodes (9): Counter, value, FakeMeter, accepted, buffer_full, rate_limited, slot_exhausted, suppressed_rate (+1 more)

### Community 1159 - "Полное руководство по Zero-Jitter и Real-Time программированию в Linux (Ядро, C++20/23 и Rust)"
Cohesion: 0.12
Nodes (16): 1.1. Иерархия классов планирования, 1.2. Контракт `SCHED_DEADLINE` и контроль допуска (Admission Control), 1.3. Изоляция ядер: GRUB и `cgroups v2`, 1.4. Ожидаемые задержки (Latency), 2.1. Сводная карта инструментов C++17/20/23, 2.2. Эталонный модуль на C++23 (`rt_deadline_cpp23.cpp`), 2.3. Сборка C++23 (`CMakeLists.txt`), 3.1. Сравнение Rust (Stable) и C++23 в задачах реального времени (+8 more)

### Community 1161 - "ADDED Requirements"
Cohesion: 0.10
Nodes (19): ADDED Requirements, Requirement: `exec` public surface and behavior are preserved, Requirement: `exec` splits into ordered sub-area targets inside one module, Requirement: `ExecutionStateTracker` definitions are compiled out of line, Requirement: Large exec units are split along their phase seams, Requirement: Sub-area target links are acyclic and mechanically checked, Scenario: A downward sub-area include passes, Scenario: An upward sub-area include fails (+11 more)

### Community 1162 - "mutation_score.py"
Cohesion: 0.15
Nodes (11): classify(), collect_mutants(), _empty(), main(), merge_status(), _mutant_key(), relative_path(), score_reports() (+3 more)

### Community 1163 - "Design"
Cohesion: 0.29
Nodes (6): Context, Decisions, Design, Goals / Non-Goals, Migration Plan, Risks / Trade-offs

### Community 1164 - "Requirement: Virtual-free fan-out composition"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: Virtual-free fan-out composition, Scenario: Composite of composites works, Scenario: Every sink receives every accepted record, Scenario: Flush keeps the first failure, Scenario: No virtual dispatch exists, Scenario: Shared non-polymorphic pack supplies member plumbing, Spec Delta

### Community 1165 - "ADR 0033 — Out-of-line JSON wave 2: tracing, metrics, synchro, app"
Cohesion: 0.12
Nodes (15): ADR 0033 — Out-of-line JSON wave 2: tracing, metrics, synchro, app, Baseline, Consequences, D1. `enum_traits` → `enum_engine` is part of every conversion, D2. Per-module commits with their own ceilings, D3. Converted-but-not-listable headers are recorded, not hidden, D4. Ceilings follow measurement, not the projection, D5. Sample and tests (+7 more)

### Community 1166 - "Requirements"
Cohesion: 0.12
Nodes (15): Purpose, Requirement: Capture failure is visible, Requirement: Capture statistics serialization, Requirement: Latest-frame-wins bounded hand-off, Requirement: Subscribe by stream name, Requirements, Scenario: Config epoch changes are observed, Scenario: Hand-off does not allocate (+7 more)

### Community 1167 - "Decisions"
Cohesion: 0.11
Nodes (17): Context, D10 — Migration and tests, D1 — Composition replaces inheritance, D2 — Stateless policy contract, D3 — `Infrastructure` API and member order, D4 — Heap-only factory, D5 — Process-global signal ownership guard, D6 — Initialization order and rollback (+9 more)

### Community 1168 - "ADDED Requirements"
Cohesion: 0.09
Nodes (21): ADDED Requirements, Purpose, Requirement: Accepted non-signature public headers are listed and dated, Requirement: Hot-path template state may stay public, Requirement: Promotion out of detail requires a public signature, Requirement: The installed surface is budgeted and shrink-only, Requirement: The listed-surface rule covers promoted detail headers, Scenario: A header-only template may be promoted (+13 more)

### Community 1169 - "Requirements"
Cohesion: 0.12
Nodes (15): Purpose, Requirement: Decode status serialization, Requirement: Off-thread decode, on-thread upload, Requirement: Raw codec coverage, Requirement: Unsupported codec is explicit, Requirements, Scenario: Bayer is demosaiced, Scenario: Compressed codec reports unsupported (+7 more)

### Community 1170 - "Design"
Cohesion: 0.17
Nodes (11): Context, D1: Intrusive list with a cold static lock, D2: Destruction and stale TLS safety, D3: Tests, D4: Documentation, Decisions, Design, Goals / Non-Goals (+3 more)

### Community 1171 - ".create"
Cohesion: 0.10
Nodes (28): Requirement: Application bootstrap loads files or uses defaults, Requirement: Application enables optional supervision, Requirement: Application identity is required, Scenario: Create with a settings directory, Scenario: Create without a settings directory, Scenario: Help is not an error, Scenario: Manifest identity is accepted, Scenario: Missing identifier fails create (+20 more)

### Community 1172 - "Decisions"
Cohesion: 0.14
Nodes (13): Context, D1: File throughput fixture and floor, D2: Console benchmark, D3: Iceoryx2 benchmark, D4: Compile-time batch/scratch guard, D5: Batch size stays 64, D6: Tests and docs, Decisions (+5 more)

### Community 1173 - "ADDED Requirements"
Cohesion: 0.11
Nodes (18): ADDED Requirements, Purpose, Requirement: nlohmann_json build integration, Requirement: Non-throwing enum from_json under -fno-exceptions, Requirement: Universal cold-path to_string contract, Requirement: Universal enum std::formatter specialization, Requirement: Universal enum string and JSON vocabulary, Scenario: Configure succeeds without a system package (+10 more)

### Community 1174 - "Requirement: Recovery acknowledgement timeout configuration"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: Recovery acknowledgement timeout configuration, Scenario: Absent field takes the default, Scenario: Configured timeout is parsed, Scenario: Timeout round-trips through JSON, Scenario: Zero timeout is rejected, Spec Delta

### Community 1175 - "SyncConsumerMetrics"
Cohesion: 0.09
Nodes (18): MultiThreaded, SyncConsumerMetrics, dropped_late, e2e_latency, generator_skips, ipc_latency, locked, received (+10 more)

### Community 1176 - "MatrixFixture"
Cohesion: 0.24
Nodes (3): MatrixFixture, MatrixRunnerTest, write_stubs()

### Community 1177 - "ADDED Requirements"
Cohesion: 0.11
Nodes (17): ADDED Requirements, Purpose, Requirement: Background-thread CPU isolation, Requirement: Error vocabulary, Requirement: Minimal service manifest, Requirement: Node and daemon-less discovery, Requirement: Protocol-independent boundary, Requirement: Service naming (+9 more)

### Community 1178 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1179 - "CanOpenErrorDomain"
Cohesion: 0.12
Nodes (15): CanOpenErrorDomain, Bus, Emcy, Nmt, Pdo, Sdo, Signal, Transport (+7 more)

### Community 1180 - "JsonFileSinkConfig"
Cohesion: 0.11
Nodes (16): JsonFileSinkConfig, append, path, std::formatter<nexigen::chrono::JsonFileSinkConfig>, to_string(), 1. Move the metrics serializers, 2. Move the chrono serializers, 3. Verification (+8 more)

### Community 1181 - "Requirements"
Cohesion: 0.12
Nodes (16): com/request-response Specification, Purpose, Requirement: Asynchronous pending responses, Requirement: Correlation of requests, Requirement: Method port diagnostics, Requirement: Method zero-copy and non-POD rejection, Requirement: Synchronous call with timeout, Requirement: Typed client and server (+8 more)

### Community 1182 - "ConsolePolicy"
Cohesion: 0.03
Nodes (78): 1. Minimal standalone application, 2. A cyclic application, 3. A supervised application, 4. A console-only application, Typical examples, ConsolePolicy, std::formatter<nexigen::app::policies::ConsolePolicy>, to_string() (+70 more)

### Community 1183 - "Requirements"
Cohesion: 0.12
Nodes (15): Purpose, Requirement: Bounded replay memory, Requirement: Capture-time replay clock, Requirement: Frame extraction, Requirement: Session inventory, Requirements, Scenario: CRC failure is reported, Scenario: Frames are read by stream (+7 more)

### Community 1184 - "ADDED Requirements"
Cohesion: 0.09
Nodes (22): ADDED Requirements, Purpose, Requirement: Explicit bucket configuration, Requirement: Explicit histogram percentile snapshots, Requirement: Explicit histogram recording and aggregation, Requirement: Explicit histogram reset windows, Requirement: Multi-threaded explicit histogram recording, Scenario: Bounds are immutable after creation (+14 more)

### Community 1185 - "registry_test.cpp"
Cohesion: 0.12
Nodes (19): app_spec(), edge_manifest(), main(), registry_manifest(), run_suite(), startup(), test_machine_manifest_json(), test_machine_manifest_model() (+11 more)

### Community 1186 - "Requirements"
Cohesion: 0.09
Nodes (21): Purpose, quality/public-surface Specification, Requirement: Accepted non-signature public headers are listed and dated, Requirement: Hot-path template state may stay public, Requirement: Promotion out of detail requires a public signature, Requirement: The installed surface is budgeted and shrink-only, Requirement: The listed-surface rule covers promoted detail headers, Requirements (+13 more)

### Community 1187 - "to_string"
Cohesion: 0.17
Nodes (9): to_string(), Context, D1 — Delete the seven delegate formatters, D2 — Visibility is already guaranteed, Decisions, Design, Goals / Non-Goals, Migration Plan (+1 more)

### Community 1188 - "Requirement: Fault log record integrity"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: Fault log record integrity, Scenario: A flipped byte is detected, Scenario: A truncated tail is reported, Scenario: Legacy records stay readable, Scenario: Written records verify, Spec Delta

### Community 1189 - "ADDED Requirements"
Cohesion: 0.13
Nodes (14): ADDED Requirements, Purpose, Requirement: Drop accounting, Requirement: ECO throttling, Requirement: Fixed memory budget, Requirement: Resource settings serialization, Scenario: Budget bounds buffers, Scenario: Drops are visible (+6 more)

### Community 1190 - "Design"
Cohesion: 0.25
Nodes (7): Context, Decisions, Design, Goals / Non-Goals, Migration Plan, Open Questions, Risks / Trade-offs

### Community 1191 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1192 - "Requirement: RT priority capability is opt-in"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: RT priority capability is opt-in, Scenario: A failed drop starts nothing, Scenario: Opt-in keeps the capability, Scenario: The default drops CAP_SYS_NICE, Scenario: The opt-in cannot target a non-root uid, Spec Delta

### Community 1193 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Pinned catalog, 2. Traceability matrix, 3. Static gate, 4. Wiring, 5. Integration verification, Tasks, Workflow follow-up

### Community 1195 - "Requirement: Adopted slots start from clean producer state"
Cohesion: 0.12
Nodes (15): ADDED Requirements, MODIFIED Requirements, Requirement: Adopted slots start from clean producer state, Requirement: Shard reuse preserves every record, Requirement: Slot exhaustion drops instead of blocking, Scenario: Destructor after pool destruction is a no-op, Scenario: Draining shard is not claimable before it is drained, Scenario: Freed shard is reusable (+7 more)

### Community 1196 - "Requirement: Readable metric concept"
Cohesion: 0.11
Nodes (18): metrics/metric-concepts Specification, Purpose, Requirement: Compile-time access gating, Requirement: Instrument conformance is pinned, Requirement: Metric concept core surface, Requirement: Readable metric concept, Requirements, Scenario: Conformance assertions compile (+10 more)

### Community 1202 - "state_client_test.cpp"
Cohesion: 0.10
Nodes (38): D1. State-client teardown: RAII `TestRun` fixture with unique dirs and full stop/reap, app_running(), Binding, instance_dir, manager, call_serving(), count_processes_for_run(), count_processes_with_state_client_run() (+30 more)

### Community 1204 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1205 - "Requirement: Expected process identity"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: Expected process identity, Scenario: A name that cannot fit a claim is rejected, Scenario: An absent field keeps the legacy path, Scenario: Expected UID round-trips, Scenario: UID zero is rejected, Spec Delta

### Community 1206 - "SpanAttribute"
Cohesion: 0.03
Nodes (74): bounded_text_length(), from_string(), SpanAttribute, key, text_inline, type, value, std::formatter<nexigen::tracing::SpanAttribute> (+66 more)

### Community 1207 - "com_failures_test.cpp"
Cohesion: 0.05
Nodes (55): `com` (`+75` kills, baseline 188/304 → 263/304 = 86.5), EndpointMeter, EndpointMeter<com::EventConsumer<T, OnEvent, OnLoss, M>>, EndpointMeter<com::EventProducer<T, M>>, EndpointMeter<com::Publisher<T, H, M>>, EndpointMeter<com::Subscriber<T, H, M>>, EventCallback, LossCallback (+47 more)

### Community 1208 - "SchemaDescriptor"
Cohesion: 0.08
Nodes (16): 4.3 `com` — межпроцессный обмен (gate), SchemaDescriptor, data, data_crc32c, data_size, encoding, name, std::formatter<nexigen::com::SchemaDescriptor> (+8 more)

### Community 1211 - "Requirements"
Cohesion: 0.10
Nodes (20): com/waitset Specification, Purpose, Requirement: Attachment lifecycle, Requirement: Callback dispatch and source identity, Requirement: Deadline attachment, Requirement: Event notification attachment, Requirement: Interval attachment, Requirement: Multiplexed blocking wait (+12 more)

### Community 1212 - "Requirement: Invalid input degrades to best effort"
Cohesion: 0.15
Nodes (12): MODIFIED Requirements, Requirement: Invalid input degrades to best effort, Requirement: Message capacity explicit presence is tracked, Scenario: Default message capacity is not flagged, Scenario: Explicit message capacity is flagged, Scenario: Invalid enum value keeps the previous value, Scenario: Malformed capacity is not an explicit request, Scenario: Malformed JSON is reported but does not stop the load (+4 more)

### Community 1214 - "Requirements"
Cohesion: 0.13
Nodes (14): Purpose, Requirement: Drop accounting, Requirement: ECO throttling, Requirement: Fixed memory budget, Requirement: Resource settings serialization, Requirements, Scenario: Budget bounds buffers, Scenario: Drops are visible (+6 more)

### Community 1215 - "Requirements"
Cohesion: 0.03
Nodes (57): chrono/time-base Specification, Purpose, Requirement: 1 Hz service snapshot, Requirement: Canonical monotonic scale, Requirement: Client attach and required domains, Requirement: Coefficient history, Requirement: Daemon configuration, Requirement: Hardware domain access modes (+49 more)

### Community 1216 - "VideoDrainStats"
Cohesion: 0.14
Nodes (11): std::formatter<nexigen::recorder::VideoDrainStats>, to_string(), VideoDrainStats, config_fallbacks, discovery_failures, malformed_configs, malformed_samples, samples_received (+3 more)

### Community 1217 - "Requirements"
Cohesion: 0.09
Nodes (22): app/settings Specification, Purpose, Requirement: App settings are serializable, Requirement: Application identifier is app-level, Requirement: Application name is app-level, Requirement: Application settings carry the background core pool, Requirement: Settings loading is cold path only, Requirements (+14 more)

### Community 1218 - "Requirements"
Cohesion: 0.10
Nodes (20): Purpose, Requirement: Complexity of decomposed functions stays within the project target, Requirement: Refactored internals preserve all observable behavior, Requirement: `start_suite` is split into validation, conflict check, and supervisor launch, Requirement: `stop_suite` is split into request, wait, and finalize phases, Requirement: `suite_status` is split into metadata/state loading and per-app merging, Requirement: Suite supervisor loop uses an explicit application state machine, Requirements (+12 more)

### Community 1219 - "Requirement: Consumer waiting and multiplexing"
Cohesion: 0.25
Nodes (8): Requirement: Consumer waiting and multiplexing, Scenario: Capacity is fixed, Scenario: Consumer modes are exclusive, Scenario: Idle wait does not spin, Scenario: Set wakes on any consumer, Scenario: Single consumer waits without a timeout, Scenario: Timeout is a normal outcome, Scenario: Wake-up interrupts the wait

### Community 1220 - "HealthState"
Cohesion: 0.03
Nodes (45): Канал здоровья, The health channel, HealthChannel, service_name_, std::formatter<nexigen::phm::HealthChannel>, to_string(), Entry, name (+37 more)

### Community 1224 - "make_telemetry_core"
Cohesion: 0.09
Nodes (22): Unreleased — compile-surface-wave4, make_telemetry_core(), Context, D1. `exec` stays one module, split into ordered sub-area targets, D2. Cold-path tracker definitions and the two large exec units, D3. `TelemetryCore`: declaration surface, compiled built-ins, definitions support, D4. Split the application runtime body's supervision half, Decisions (+14 more)

### Community 1226 - "Requirement: Nanosecond UTC timestamps via calibrated clocks"
Cohesion: 0.14
Nodes (13): MODIFIED Requirements, Requirement: Nanosecond UTC timestamps via calibrated clocks, Requirement: Strict JSON record schema, Scenario: Escaping is correct and allocation-free, Scenario: Field order and shape are exact, Scenario: File timestamps track wall time, Scenario: Legacy lines remain readable, Scenario: Monotonic instant is the source of truth (+5 more)

### Community 1227 - "Requirement: Event channel capture"
Cohesion: 0.18
Nodes (10): MODIFIED Requirements, Requirement: Event channel capture, Scenario: Channel names the application, Scenario: Channel names the payload type, Scenario: Epoch change is not a gap, Scenario: Event is recorded with header and payload, Scenario: Event transport gap is recorded, Scenario: Missing application code falls back to the service (+2 more)

### Community 1228 - "Tasks"
Cohesion: 0.29
Nodes (6): 1. Row identity fix, 2. Copy interactions, 3. Documentation, 4. Verification, 5. Release hygiene, Tasks

### Community 1232 - "json"
Cohesion: 0.12
Nodes (25): collect_array(), collect_array_into(), collect_object_array(), read_bool(), read_counter(), read_fixed_bytes(), read_fixed_string(), read_nullable_signed() (+17 more)

### Community 1237 - "ADDED Requirements"
Cohesion: 0.10
Nodes (20): ADDED Requirements, Purpose, Requirement: Attachment lifecycle, Requirement: Callback dispatch and source identity, Requirement: Deadline attachment, Requirement: Event notification attachment, Requirement: Interval attachment, Requirement: Multiplexed blocking wait (+12 more)

### Community 1239 - "Requirement: Chrono sink concept"
Cohesion: 0.25
Nodes (7): MODIFIED Requirements, Requirement: Chrono sink concept, Scenario: Conforming sinks satisfy the concept, Scenario: Missing or wrong member rejects the concept, Scenario: Old delivery name is rejected, Scenario: Sink callbacks are allocation-free, Spec Delta

### Community 1240 - "Counter"
Cohesion: 0.20
Nodes (6): Counter, value, FakeMeter, acquire_exhausted, calibration_failed, snapshot_failed

### Community 1241 - "Requirement: Consumer sink contract"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: Consumer sink contract, Scenario: Delivery uses on_event, Scenario: Flush uses the shared name, Scenario: Sink is checked at compile time, Scenario: Start and stop are part of the contract, Spec Delta

### Community 1242 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1243 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1244 - "Requirement: Settings files are digest-verified before launch"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: Settings files are digest-verified before launch, Scenario: A changed settings file starts nothing, Scenario: An absent section keeps plain behavior, Scenario: Malformed entries are rejected, Scenario: Matching settings start the suite, Spec Delta

### Community 1245 - "Counter"
Cohesion: 0.20
Nodes (6): Counter, value, FakeMeter, buffer_full, slot_exhausted, started

### Community 1246 - "ADDED Requirements"
Cohesion: 0.13
Nodes (14): ADDED Requirements, Purpose, Requirement: A com transport header may depend on the transport and keeps its bodies inline, Requirement: A com vocabulary header carries neither the transport nor the JSON parser, Requirement: The group of every com header is declared and checked, Scenario: A transport header is not reported, Scenario: A vocabulary header that includes the transport fails, Scenario: An unlisted header fails (+6 more)

### Community 1247 - "nexigen-recd/main.cpp"
Cohesion: 0.09
Nodes (15): apply_flag(), channel_topic(), find_value_option(), FlagOption, name, target, value, Recorder (+7 more)

### Community 1248 - "ADDED Requirements"
Cohesion: 0.08
Nodes (25): ADDED Requirements, Purpose, Requirement: Capture time and source sequence preservation, Requirement: `.nxvid` blob layout, Requirement: Optional per-frame CRC, Requirement: Storage-only video responsibility, Requirement: Video frame references, Requirement: Video gap reporting (+17 more)

### Community 1249 - "Design"
Cohesion: 0.29
Nodes (6): Context, Decisions, Design, Goals / Non-Goals, Migration Plan, Risks / Trade-offs

### Community 1250 - "Requirement: Restarts follow abnormal termination only"
Cohesion: 0.13
Nodes (14): ADDED Requirements, MODIFIED Requirements, Requirement: PHM recovery requests are served, Requirement: Restarts follow abnormal termination only, Scenario: Abnormal exit triggers a delayed retry, Scenario: Exhausted per-application retries mark the application failed, Scenario: Normal exit does not restart, Scenario: Operator stop does not restart (+6 more)

### Community 1251 - "Design"
Cohesion: 0.29
Nodes (6): Context, Decisions, Design, Goals / Non-Goals, Migration Plan, Risks / Trade-offs

### Community 1252 - ".decode"
Cohesion: 0.03
Nodes (56): The CANopen decoders move into the canopen module, Unreleased — canopen-decoders, public_headers(), ADR 0028 — CANopen decoders belong to the CANopen module, Alternatives considered, Baseline, Consequences, Context (+48 more)

### Community 1253 - "ADDED Requirements"
Cohesion: 0.14
Nodes (13): ADDED Requirements, Purpose, Requirement: CANopen nodes filter by channel and node, Requirement: Clones freeze a bounded snapshot, Requirement: Overwrite selection and export are key-based, Scenario: All frames for selected keys, Scenario: Clone clipping, Scenario: PAUSED clone is isolated (+5 more)

### Community 1254 - "ADDED Requirements"
Cohesion: 0.05
Nodes (39): ADDED Requirements, Purpose, Requirement: Bus-idle heartbeats are first-class messages, Requirement: CAN vocabulary is serializable, Requirement: Channel state and error counters are observable, Requirement: Channels have unique names and bounded configuration, Requirement: Every ISO-11898 frame kind is explicit, Requirement: Hardware provenance is preserved unchanged (+31 more)

### Community 1255 - "safety_loop_test.sh"
Cohesion: 0.52
Nodes (5): fail(), run_case(), safety_loop_test.sh script, start_daemon(), stop_daemon()

### Community 1256 - "Requirement: A violation is reported as a metric and a log"
Cohesion: 0.12
Nodes (15): ADDED Requirements, Purpose, Requirement: A violation is reported as a metric and a log, Requirement: Detection is cold path only, Requirement: Throttling is detected from the group cgroup, Scenario: A non-budgeted group is not read, Scenario: A throttled budgeted group is detected, Scenario: Entering throttling logs once (+7 more)

### Community 1257 - "ADDED Requirements"
Cohesion: 0.17
Nodes (11): ADDED Requirements, Requirement: Example diagnostic formatting, Requirement: Runnable SPSC telemetry example, Requirement: Wait-free outcome handling in the example, Scenario: Empty queue is classified, Scenario: Error codes render directly, Scenario: Final queue summary, Scenario: Full queue is classified (+3 more)

### Community 1258 - "MODIFIED Requirements"
Cohesion: 0.10
Nodes (20): MODIFIED Requirements, Purpose, Requirement: A user-defined policy is supported through a documented definitions unit, Requirement: Library headers do not write to stderr, Requirement: Runtime behavior is unchanged, Requirement: The application header declares the facade and does not define the runtime, Scenario: A custom policy instantiates in the user's TU, Scenario: A failed bootstrap still reports its cause (+12 more)

### Community 1259 - "Design"
Cohesion: 0.29
Nodes (6): Context, Decisions, Design, Goals / Non-Goals, Migration Plan, Risks / Trade-offs

### Community 1260 - "Design"
Cohesion: 0.29
Nodes (6): Context, Decisions, Design, Goals / Non-Goals, Migration Plan, Risks / Trade-offs

### Community 1261 - "Requirement: Flush drains asynchronously-accepted records"
Cohesion: 0.20
Nodes (9): MODIFIED Requirements, Requirement: Flush drains asynchronously-accepted records, Scenario: A write failure is reported by the next flush, Scenario: Continuous production does not extend the barrier, Scenario: Destruction does not lose accepted records, Scenario: Flush on an idle logger succeeds immediately, Scenario: Flush returns after the last record is visible, Scenario: The failure report is cleared (+1 more)

### Community 1262 - "Realtime log viewer (`nexigen-logview`)"
Cohesion: 0.18
Nodes (10): Clone, ECO и бюджет, Realtime log viewer (`nexigen-logview`), Вкладки и окна, Запуск, Потери и пауза, Сборка, Управление (+2 more)

### Community 1263 - "validate_amendment"
Cohesion: 0.10
Nodes (19): Unreleased — harden-closeout-checks, _has_structured_fact_line(), validate_amendment(), Context, D1. Active-change validation function and wiring, D2. Exact amendment reference token, D3. Tests, Decisions (+11 more)

### Community 1264 - "viewer_mode.hpp"
Cohesion: 0.09
Nodes (22): Entry, name, value, EnumTraits<nexigen::videoview::ViewerMode>, entries, from_json(), from_string(), std::formatter<nexigen::videoview::ViewerMode> (+14 more)

### Community 1265 - "Decisions"
Cohesion: 0.12
Nodes (16): Context, D1. File layout and fixed names, D2. Preparation order and cleanup safety, D3. Generated settings contents, D4. Command-line composition, D5. Workload and bounded runtime, D6. Stateless file policy, D7. Runner and cleanup scripts (+8 more)

### Community 1266 - "MetricAggregator"
Cohesion: 0.08
Nodes (21): MetricAggregator, slots_, used_, Slot, frame, used, Context, D10. Memory layout after the change (+13 more)

### Community 1267 - "Requirement: Execution Manager health heartbeat"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: Execution Manager health heartbeat, Scenario: A deployment without the channel is unaffected, Scenario: A missing heartbeat expires the EM, Scenario: The EM heartbeat reaches PHM, Spec Delta

### Community 1269 - "validate_execution_against_machine"
Cohesion: 0.15
Nodes (12): Context, D1 — Capacity source: host query with a manifest override, D2 — CPU admission is per-CPU, conservatively accounted, D3 — Memory admission is resident memory only, D4 — Admission runs at validation, before any process starts, D5 — No concurrent/atomic component, Decisions, Design (+4 more)

### Community 1270 - "Методическое пособие: Готовые решения и лучшие практики Zero-Jitter управления памятью и планирования в C++17 / C++20 / C++23 (Версия 4.0)"
Cohesion: 0.13
Nodes (14): 1. Сводная таблица готовых инструментов и практик, 2. Защита от False Sharing (C++17), 3. Data-Oriented Design и локальность кэша (C++20 / C++23), 4.1. Настройка Hugepages в Linux, 4.2. Связка `mmap` + `std::pmr`, 4. Hugepages, `mlockall`, Pre-faulting и полиморфные аллокаторы (`std::pmr`), 5. Прогрев стека потока и верификация через `getrusage`, 6. Интеграция с планировщиком `SCHED_DEADLINE` и `cgroups v2` (+6 more)

### Community 1271 - "Requirement: Flush synchronizes the file"
Cohesion: 0.20
Nodes (9): MODIFIED Requirements, Requirement: Flush synchronizes the file, Scenario: Continuous production does not extend the barrier, Scenario: Flush drains the pending batch, Scenario: Flush surfaces a rotation open failure, Scenario: Flush surfaces a skipped line, Scenario: Flush surfaces write failure, Scenario: Flushed data is durable (+1 more)

### Community 1273 - "decode_test.cpp"
Cohesion: 0.17
Nodes (19): ascii_lower(), dictionary_from(), read_source(), run_decode_tests(), test_decode_layer_surface(), test_eds_library(), test_emcy_and_sync(), test_ingest_epochs() (+11 more)

### Community 1274 - "Machine"
Cohesion: 0.07
Nodes (19): Machine, cpu_count, function_groups, memory_mb, name, processes, MachineManifest, machines (+11 more)

### Community 1275 - "can_transmitter.cpp"
Cohesion: 0.11
Nodes (14): CanTransmitter::CanTransmitter(), CanTransmitter::dropped(), CanTransmitter::enqueue(), CanTransmitter::enqueue_batch(), CanTransmitter::failed(), CanTransmitter::find(), CanTransmitter::on_driver_message(), CanTransmitter::publish_status() (+6 more)

### Community 1276 - "ADDED Requirements"
Cohesion: 0.07
Nodes (26): ADDED Requirements, REMOVED Requirements, Requirement: Merge precedence is file then environment, Requirement: Merge precedence matches the other subsystems, Requirement: Settings source is explicit, Requirement: Settings sources are explicit, Requirement: Sink fields follow file precedence, Requirement: Sink fields merge with documented precedence (+18 more)

### Community 1277 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1278 - "Requirements"
Cohesion: 0.08
Nodes (25): Purpose, Requirement: All deserialization is exception-free under `JSON_NOEXCEPTION=1`, Requirement: Complexity of decomposed functions stays within the project target, Requirement: DroppedStats deserialization is non-throwing and partial-field safe, Requirement: Identifier hex format is fixed and round-trips, Requirement: Serialization helpers do not change hot-path contracts, Requirement: SpanAttribute deserialization is all-or-nothing, Requirement: SpanRecord deserialization delegates to substructure helpers (+17 more)

### Community 1279 - "Requirement: Blocking collection without polling"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: Blocking collection without polling, Scenario: Disabled stream has no attachment, Scenario: Idle collector does not poll, Scenario: Publication wakes the collector, Scenario: SIGTERM stops within one interval, Spec Delta

### Community 1280 - "ApplicationCreateError"
Cohesion: 0.07
Nodes (29): ApplicationCreateError, code, message, transport, operator==(), std::formatter<nexigen::app::ApplicationCreateError>, LoadedSettings, help_requested (+21 more)

### Community 1281 - "exponential_histogram_test.cpp"
Cohesion: 0.20
Nodes (21): exp_hist_containment(), exp_hist_edge_records(), exp_hist_empty(), exp_hist_fallback(), exp_hist_generation_and_scale(), exp_hist_log_uniform(), exp_hist_sharded(), exp_hist_windowed() (+13 more)

### Community 1282 - "Decisions"
Cohesion: 0.14
Nodes (13): Context, D1 — Detection is a throttled-counter advance, D2 — Sampling runs on the existing supervisor tick, D3 — Metric is a monotonic per-group throttled-time counter, D4 — Log is edge-triggered, D5 — Cold path only, no hot-path allocation, D6 — Transport output is a COM-gated sink harvested on the tick, Decisions (+5 more)

### Community 1283 - "ProcessSupervision"
Cohesion: 0.09
Nodes (17): DeadlineClock, started, ForkFrame, entered, fork_index, ProcessSupervision, checkpoints_this_window, consecutive_failures (+9 more)

### Community 1290 - "ADDED Requirements"
Cohesion: 0.10
Nodes (20): ADDED Requirements, Purpose, Requirement: Bound frames become decoded records, unbound frames stay raw, Requirement: Decode mode needs no GUI, Requirement: Decoding is opt-in and needs at least one EDS binding, Requirement: EDS bindings are validated before monitoring starts, Requirement: Filters apply before decoding, Scenario: A binding without decode is rejected (+12 more)

### Community 1297 - "ResourceGuard"
Cohesion: 0.09
Nodes (12): ResourceGuard, above_windows_, below_windows_, config_, initialized_, input_pending_, last_cpu_percent_, last_rate_ (+4 more)

### Community 1298 - "ADDED Requirements"
Cohesion: 0.10
Nodes (20): ADDED Requirements, Purpose, Requirement: Contracts depend only on core and payload concepts, Requirement: Exchanged payloads stay wire-compatible between modules of one build, Requirement: Moving a payload does not change its representation, Requirement: Old include paths and names keep compiling through shims, Requirement: Shared lifecycle and recovery payloads live in a contracts module, Scenario: A forbidden dependency fails the layering gate (+12 more)

### Community 1299 - "ServiceManifest"
Cohesion: 0.08
Nodes (29): ProvidedService, e2e, history_size, max_subscribers, service_name, RequiredService, buffer_capacity, e2e (+21 more)

### Community 1300 - "Proposal"
Cohesion: 0.29
Nodes (6): Capabilities, Impact, Modified Capabilities, Proposal, What Changes, Why

### Community 1301 - "proc_start_ticks"
Cohesion: 0.04
Nodes (52): Code map, Function Groups and state, Instance lifecycle: one directory, three files, Integrity, Key invariants, Process model: `daemon` vs `oneshot`, Restart and impact policy, Function Groups и состояние (+44 more)

### Community 1302 - "LiveDiscovery"
Cohesion: 0.12
Nodes (6): LiveDiscovery, node_, subscriber_, std::formatter<nexigen::videoview::LiveDiscovery>, to_json(), to_string()

### Community 1303 - "ADR 0023 — The installed public surface is demoted by signature, with hot-path exceptions"
Cohesion: 0.09
Nodes (19): ADR 0023 — The installed public surface is demoted by signature, with hot-path exceptions, Context, Decision, Logging classification (21 promotions), Pilot results (after demoting `layout`, `registry_slot`, `probes`), Remaining modules (3.2/3.3), format_param, Capabilities (+11 more)

### Community 1304 - "core/http_parse.hpp"
Cohesion: 0.18
Nodes (16): ascii_lower(), equals_ignore_case(), header_value(), parse_request_line(), query_value(), RequestLine, method, path (+8 more)

### Community 1305 - "iceoryx2_trace_sink_test.cpp"
Cohesion: 0.09
Nodes (24): fnv1a_64(), 1. Reusable test fixtures, LatencyStats, max_ns, median_ns, p999_ns, p99_ns, make_record() (+16 more)

### Community 1306 - "ADDED Requirements"
Cohesion: 0.22
Nodes (8): ADDED Requirements, Requirement: Host counter certification, Requirement: Jitter-tolerant probe sampling, Scenario: Certification preserves the caller's affinity, Scenario: Coherent counter is published, Scenario: Incoherent counters are rejected, Scenario: Scheduling jitter is not counter skew, Spec Delta

### Community 1307 - "composite_logger_test.cpp"
Cohesion: 0.06
Nodes (39): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why, 4. Test decomposition (P4) (+31 more)

### Community 1308 - "CanMessageBatch"
Cohesion: 0.02
Nodes (77): CanBatchRing, CanTransmitter, channels_, driver_, status_schema_announcer_, tracking_sink_, workers_, Channel (+69 more)

### Community 1309 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. EM heartbeat, 2. Example and matrix, 3. Verification, Tasks, Workflow follow-up

### Community 1310 - "Requirement: Worker logger binding"
Cohesion: 0.29
Nodes (6): MODIFIED Requirements, Requirement: Worker logger binding, Scenario: Non-conforming logger is rejected, Scenario: Worker logs through the bound logger, Scenario: Worker runs without a logger, Spec Delta

### Community 1311 - "can_tool_options_test.cpp"
Cohesion: 0.33
Nodes (15): base_args(), expect_error(), expect_error_with_null_value(), main(), parse(), temp_path(), test_alias_and_identity_options(), test_backend_validation() (+7 more)

### Community 1312 - "Requirements"
Cohesion: 0.10
Nodes (20): canopen/decode-cli Specification, Purpose, Requirement: Bound frames become decoded records, unbound frames stay raw, Requirement: Decode mode needs no GUI, Requirement: Decoding is opt-in and needs at least one EDS binding, Requirement: EDS bindings are validated before monitoring starts, Requirement: Filters apply before decoding, Requirements (+12 more)

### Community 1313 - "Requirement: Trivially-copyable message contract"
Cohesion: 0.29
Nodes (6): MODIFIED Requirements, Requirement: Trivially-copyable message contract, Scenario: Alias resolves to the core concept, Scenario: Non-POD payload is a compile error, Scenario: POD payload is accepted, Spec Delta

### Community 1314 - "Tasks"
Cohesion: 0.40
Nodes (4): 1. Matrix refresh, 2. Verification, Tasks, Workflow follow-up

### Community 1315 - "Requirement: Meter and counter model the core concepts"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: Meter and counter model the core concepts, Scenario: Concept conformance is pinned, Scenario: Factory errors match the concept contract, Scenario: Metrics has no telemetry dependency, Spec Delta

### Community 1316 - "LogicalFork"
Cohesion: 0.13
Nodes (9): LogicalFork, branch_entries, fork_id, join_id, std::formatter<nexigen::phm::LogicalFork>, to_string(), from_json(), LogicalFork::to_string() (+1 more)

### Community 1317 - "JsonFileMetricSink"
Cohesion: 0.07
Nodes (27): JsonFileMetricSink, app_, app_len_, boot_text_, boot_token_, discarded_batches_, fd_, scratch_ (+19 more)

### Community 1318 - "Domain Docs"
Cohesion: 0.33
Nodes (5): Before exploring, read these, Domain Docs, File structure, Flag ADR conflicts, Use the glossary's vocabulary

### Community 1319 - "Issue tracker: Local Markdown"
Cohesion: 0.33
Nodes (5): Conventions, Issue tracker: Local Markdown, Wayfinding operations, When a skill says "fetch the relevant ticket", When a skill says "publish to the issue tracker"

### Community 1320 - "run_simulation_suite.sh"
Cohesion: 0.60
Nodes (5): collect_binaries(), find_app(), find_bin(), run_simulation_suite.sh script, wait_for_line()

### Community 1321 - "Decisions"
Cohesion: 0.14
Nodes (13): Context, D1 — Model, D2 — Reference syntax, D3 — ARXML profile, D4 — Validation and execution cross-check, D5 — CLI, D6 — No hot path or concurrency, Decisions (+5 more)

### Community 1322 - "JsonFileTraceSinkConfig"
Cohesion: 0.05
Nodes (31): ChromeTraceSink, base_ns_, base_set_, config_, fd_, first_event_, pid_, scratch_ (+23 more)

### Community 1323 - "Requirements"
Cohesion: 0.06
Nodes (34): app/compile-surface Specification, Purpose, Requirement: A user-defined policy is supported through a documented definitions unit, Requirement: Library headers do not write to stderr, Requirement: Policy headers are declaration surfaces with definitions support, Requirement: Runtime behavior is unchanged, Requirement: The application header declares the facade and does not define the runtime, Requirement: The application runtime body separates declaration and optional definitions (+26 more)

### Community 1324 - "Requirement: Time-base manifest binding"
Cohesion: 0.20
Nodes (9): ADDED Requirements, Requirement: Time-base manifest binding, Scenario: Absent binding disables the gate, Scenario: Binding names the daemon and the segment, Scenario: Malformed segment is rejected, Scenario: Segment defaults from the suite id, Scenario: Segment without a process is rejected, Scenario: Unknown daemon process is rejected (+1 more)

### Community 1325 - "ADDED Requirements"
Cohesion: 0.11
Nodes (18): ADDED Requirements, Requirement: Five scenarios are measured, one row each, Requirement: Sampling and repeats are fixed, Requirement: The artifact has a fixed schema and a freshness rule, Requirement: The benchmark is opt-in and isolated from production, Requirement: The harness pins the thread and reads a raw monotonic clock, Requirement: The release bar reports the artifact and evaluates no threshold, Scenario: A complete artifact passes (+10 more)

### Community 1326 - "check_document"
Cohesion: 0.31
Nodes (8): Authorities, check_document(), _column_role(), _is_table_separator(), _normalised_header(), parse_rank_rows(), RankRow, resolve_type()

### Community 1331 - "ADDED Requirements"
Cohesion: 0.12
Nodes (16): ADDED Requirements, Purpose, Requirement: Asynchronous pending responses, Requirement: Correlation of requests, Requirement: Method port diagnostics, Requirement: Method zero-copy and non-POD rejection, Requirement: Synchronous call with timeout, Requirement: Typed client and server (+8 more)

### Community 1332 - "Requirement: Span publication wakes waiting collectors"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: Span publication wakes waiting collectors, Scenario: Collector wakes on a span, Scenario: Notification failure is non-fatal, Scenario: Stop releases the companion service, Spec Delta

### Community 1333 - "Requirements"
Cohesion: 0.29
Nodes (6): Metadata, Overview, REC-SVC-001: Execution Manifest & Resource Isolation, REC-SVC-002: Function Group & State Machine Integration, REC-SVC-003: Health Monitoring & Storage Guardrails (`phm`), Requirements

### Community 1334 - "Client"
Cohesion: 0.15
Nodes (6): Client, inner_, service_name_, telemetry_, std::formatter<nexigen::com::Client<Req, Resp>>, to_string()

### Community 1335 - "Requirement: SpanFrame is a fixed pointer-free wire record"
Cohesion: 0.08
Nodes (25): MODIFIED Requirements, Requirement: Sequence numbers make gaps observable, Requirement: Sink configuration and diagnostics, Requirement: SpanFrame is a fixed pointer-free wire record, Scenario: A dropped frame leaves a gap, Scenario: Attribute array round-trips cleanly, Scenario: Companion event name fits the transport, Scenario: Configuration round-trips through JSON (+17 more)

### Community 1336 - "RunIdentity"
Cohesion: 0.02
Nodes (145): 7. Сквозные контракты, Безопасность и целостность, Горячий и холодный путь, Идентичность запуска и телеметрия, Ошибки и сериализация, Потоки и affinity, Формат JSONL v2 (монотонное время), RunIdentity (+137 more)

### Community 1337 - "Requirement: Stateless infrastructure policy"
Cohesion: 0.29
Nodes (6): MODIFIED Requirements, Requirement: Stateless infrastructure policy, Scenario: Components outlive the providers, Scenario: Logger and sinks receive the application name, Scenario: Policy types are validated at compile time, Spec Delta

### Community 1338 - "check_architecture_docs.py"
Cohesion: 0.14
Nodes (26): check_archived_changes(), check_change_facts(), check_diagram(), check_facts_region(), collect_facts(), _default_fact_docs(), _diagram_text(), _doc_text() (+18 more)

### Community 1339 - "VirtualCanDriver::Impl"
Cohesion: 0.03
Nodes (48): ADR 0058: Coverage debt wave 2 — tools-hw, hw, COM and com-viewers closure, `coverage.module com` → 97.2 % (floor 97.1), `coverage.branch com` → 87.4 % (floor 87.3), `coverage.module hw` → 100.0 % non-COM, 96.2 % COM, `coverage.module tools-hw` → 100.0 %, `coverage.total com-viewers` → 95.2 %, Decision, Ratchet outcomes, Rejected alternatives (+40 more)

### Community 1340 - ".name"
Cohesion: 0.14
Nodes (7): fail(), main(), count_lines(), fail(), main(), EmbeddedTimeBase, segment_

### Community 1341 - "SessionCounters"
Cohesion: 0.10
Nodes (15): Context, D1: Compute the status after the final flush and close, D2: Reuse exit code 1, D3: `skipped_lines` does not affect the exit status, D4: Lifecycle test, D5: Unit-test the accounting seam, Decisions, Design (+7 more)

### Community 1347 - "Snippets (canonical, trim on use)"
Cohesion: 0.13
Nodes (14): Chan merge, Explicit bucket search, Exponential index (no log/pow per record), Gauge set = reassign, not delta, Harvest + change detection, Inventory, Lock order in collect_now, nexigen::metrics — implementation fragments (+6 more)

### Community 1348 - "TimedFrame"
Cohesion: 0.13
Nodes (17): key_for(), make_anchor(), push_timed(), run_time_tests(), test_anchor_table_and_utc(), test_overwrite_bytes_and_selection(), test_overwrite_table(), test_time_modes_and_deltas() (+9 more)

### Community 1349 - "suppression_test.cpp"
Cohesion: 0.27
Nodes (16): ProducerMax, suite_suppression(), test_config_surface(), test_console_applies_policy(), test_default_file_config_anti_spam_policy(), test_file_applies_policy(), test_file_throttle_and_spam_are_independent(), test_late_binding_counts_only_after_publish() (+8 more)

### Community 1350 - "app_spec"
Cohesion: 0.18
Nodes (53): `exec/app-suite`, app_spec(), base_manifest(), contains(), failed_with(), file_exists(), find_app(), first_config() (+45 more)

### Community 1351 - "Publisher"
Cohesion: 0.06
Nodes (26): make_publisher(), Publisher, evicted_, inner_, meter_, publish_failed_, published_, service_name_ (+18 more)

### Community 1352 - "string_view"
Cohesion: 0.12
Nodes (14): env(), env_u64(), fail(), fail_status(), has_directory_option(), initialize_infrastructure(), main(), prepare_command_line() (+6 more)

### Community 1353 - "Requirements"
Cohesion: 0.08
Nodes (25): Purpose, recorder/video-storage Specification, Requirement: Capture time and source sequence preservation, Requirement: `.nxvid` blob layout, Requirement: Optional per-frame CRC, Requirement: Storage-only video responsibility, Requirement: Video frame references, Requirement: Video gap reporting (+17 more)

### Community 1354 - "Requirement: Application identifier is app-level"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: Application identifier is app-level, Scenario: Identifier is set on the aggregate, Scenario: Identifier reaches every sink, Scenario: Identifier renders and serializes, Scenario: Unset identifier is allowed, Spec Delta

### Community 1355 - "E2eClient"
Cohesion: 0.11
Nodes (10): E2eClient, config_, inner_, next_counter_, receiver_, E2eResponse, payload, state (+2 more)

### Community 1356 - "Requirements"
Cohesion: 0.10
Nodes (20): Purpose, Requirement: Declarative state-management manifest, Requirement: LSM manifest validation, Requirement: Manifest diagnostics, Requirement: Manifest serialization, Requirement: SM manifest carries background thread specs, Requirement: SM manifest carries lightweight state machines, Requirements (+12 more)

### Community 1357 - "check_safety_traceability.py"
Cohesion: 0.25
Nodes (10): _check_capability(), _check_evidence(), _expect(), main(), parse_catalog(), parse_matrix(), run(), scan() (+2 more)

### Community 1358 - "Measurements"
Cohesion: 0.40
Nodes (4): Measurements, Trace sink: `Iceoryx2TraceSink::on_span`, Transport: `tests/com/latency_test.cpp`, Unchanged gates

### Community 1359 - "sha256_file"
Cohesion: 0.13
Nodes (16): sha256_file(), sha256_hex(), to_hex(), Context, Decisions, Design, Goals / Non-Goals, Migration Plan (+8 more)

### Community 1360 - "VariableSample"
Cohesion: 0.17
Nodes (4): std::formatter<nexigen::com::VariableSample<T>>, to_string(), VariableSample, inner_

### Community 1361 - "chrono_test.cpp"
Cohesion: 0.02
Nodes (45): to_string(), CompositeSink, std::formatter<nexigen::chrono::CompositeSink<Sinks...>>, to_json(), to_string(), Timestamp, ns_, to_string() (+37 more)

### Community 1362 - "SequenceTracker"
Cohesion: 0.11
Nodes (14): ChannelState, anchor, frames_have_sequence, last_dropped_count, last_sequence_gap, profile, sequence, status_seen (+6 more)

### Community 1363 - "machine_manifest.cpp"
Cohesion: 0.16
Nodes (17): duplicate_function_group(), duplicate_machine(), duplicate_process(), Machine::find_function_group(), Machine::find_process(), Machine::to_string(), MachineFunctionGroup::to_string(), MachineManifest::find_machine() (+9 more)

### Community 1364 - "Requirement: Snapshot UTC resolution requires the time base"
Cohesion: 0.18
Nodes (10): ADDED Requirements, REMOVED Requirements, Requirement: Snapshot UTC resolution, Requirement: Snapshot UTC resolution requires the time base, Scenario: Attached base names the snapshot, Scenario: No wall-clock sample is taken at startup, Scenario: Startup requires a published base, Scenario: Trigger path never reads the wall clock (+2 more)

### Community 1365 - "FakeCanHwRuntime"
Cohesion: 0.11
Nodes (19): create_fake_runtime(), expect_code(), fail_fake_runtime(), FakeCanHwRuntime, control_, owned_, FakeCreateResult, FakeHwControl (+11 more)

### Community 1366 - "Status"
Cohesion: 0.09
Nodes (16): TracerProvider<ShardCapacity, MaxThreads>::answer_flush(), TracerProvider<ShardCapacity, MaxThreads>::bind_diagnostics(), TracerProvider<ShardCapacity, MaxThreads>::deliver_batch(), TracerProvider<ShardCapacity, MaxThreads>::delivery_status(), TracerProvider<ShardCapacity, MaxThreads>::flush(), TracerProvider<ShardCapacity, MaxThreads>::quiesce(), TracerProvider<ShardCapacity, MaxThreads>::shutdown_drain(), TracerProvider<ShardCapacity, MaxThreads>::TracerProvider() (+8 more)

### Community 1367 - "ADDED Requirements"
Cohesion: 0.11
Nodes (18): ADDED Requirements, Purpose, Requirement: Compile-time level naming, Requirement: LogLevel JSON serialization, Requirement: LogLevel name parsing, Requirement: Severity catalogue, Requirement: std::formatter for LogLevel, Scenario: Enumerators are distinct and severity-ordered (+10 more)

### Community 1372 - "Decisions"
Cohesion: 0.10
Nodes (19): Context, D10. Build budget is measured on public headers, D11. Supply chain is built from the CMake dependency graph, D12. Safety positions gain owner and deadline columns, D1. One ratchet file owns every threshold, D2. The coverage denominator is the built source set, D3. Viewer tooling is measured, GUI layers are excluded by declaration, D4. Flakes are quarantined, never retried (+11 more)

### Community 1373 - "Requirements"
Cohesion: 0.09
Nodes (22): contracts/shared-contracts Specification, Purpose, Requirement: Contracts depend only on core and payload concepts, Requirement: Exchanged payloads stay wire-compatible between modules of one build, Requirement: Moving a payload does not change its representation, Requirement: Old include paths and names keep compiling through shims, Requirement: Shared lifecycle and recovery payloads live in a contracts module, Requirements (+14 more)

### Community 1374 - "Decisions"
Cohesion: 0.11
Nodes (18): Context, D10 — Timestamp and serialization, D11 — Deterministic fault injection stays test-only, D1 — Capability lives in `nexigen::com`, D2 — `EventHeader` is a 64-byte user header, D3 — Service options are additive, D4 — `EventChannel<T>` is a factory, not a service owner, D5 — Payload and callback contracts (+10 more)

### Community 1376 - "CaptureSink"
Cohesion: 0.15
Nodes (9): CaptureSink, seen_, expect(), main(), step_access_policies(), step_diagnostics(), step_multi_threaded(), step_reset_policies() (+1 more)

### Community 1377 - "Requirement: Perfetto gap objects"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: Perfetto gap objects, Scenario: Clean dataset has no gap objects, Scenario: Every gap is emitted, Scenario: Gap appears in Perfetto output, Scenario: Gap keeps its position, Spec Delta

### Community 1378 - "ADDED Requirements"
Cohesion: 0.11
Nodes (17): ADDED Requirements, Purpose, Requirement: A public header does not include its module's detail headers, Requirement: Detail headers are not installed, Requirement: Installed public headers are self-contained, Requirement: The detail baseline is dated and shrink-only, Scenario: A detail header may use its module's detail, Scenario: A fixed include leaves a stale row (+9 more)

### Community 1379 - "CanOpenRuntimeState"
Cohesion: 0.10
Nodes (20): CanOpenRuntimeState, Degraded, Error, Running, Starting, Stopped, Entry, name (+12 more)

### Community 1381 - "Requirement: WorkerThread accepts a configurable stack size"
Cohesion: 0.17
Nodes (11): ADDED Requirements, MODIFIED Requirements, Requirement: WorkerThread accepts a configurable stack size, Requirement: WorkerThread owns the thread and body without type erasure, Scenario: A second start is rejected, Scenario: Default stack is the small background size, Scenario: Destruction joins the body, Scenario: Explicit stack size is applied (+3 more)

### Community 1382 - "ExecutionManagerMetrics"
Cohesion: 0.08
Nodes (8): ExecutionManagerMetrics, impl_, RegistrationFailure, code, group, std::formatter<nexigen::exec::ExecutionManagerMetrics>, std::formatter<nexigen::exec::ExecutionManagerMetrics::RegistrationFailure>, to_string()

### Community 1384 - "EventHeader"
Cohesion: 0.07
Nodes (19): EventHeader, app_id, domain_epoch, domain_id, event_code, flags, hardware_event_code, hardware_sequence (+11 more)

### Community 1385 - "Requirement: Background core pool is declared per suite and per application"
Cohesion: 0.17
Nodes (11): ADDED Requirements, Requirement: Background core pool is declared per suite and per application, Requirement: Background core pool is validated against the application CPUs, Scenario: Absent field means no background pinning, Scenario: Background pool is a subset of a resource-group CPU set, Scenario: Background pool outside the application CPUs is rejected, Scenario: Background pool round-trips through the manifest, Scenario: Background pool within the application CPUs is accepted (+3 more)

### Community 1386 - "nexigen-recd/main.cpp"
Cohesion: 0.10
Nodes (43): add_event_wakeups(), drain_events(), drain_logs(), drain_metrics(), drain_schemas(), drain_streams(), drain_traces(), FlagOptions (+35 more)

### Community 1387 - "Iceoryx2Sink"
Cohesion: 0.07
Nodes (18): Iceoryx2Sink, batch_dirty_, batch_first_, frame_, header_, last_dropped_total_, node_, notifier_ (+10 more)

### Community 1388 - "Decisions"
Cohesion: 0.13
Nodes (14): Context, D1: Internal `LoggerCore` base, no runtime polymorphism, D2: Core parameters are sink + capacities + meter; config stays derived, D3: Move only exact duplicates, D4: `Iceoryx2Sink<Producer>` is solved with a producer alias, D5: Published surface is frozen; the two accessors are the only addition, D6: Core doc comments describe mechanics, specs stay with the loggers, D7: Tests pin parity, not inheritance details (+6 more)

### Community 1389 - "DroppedStats"
Cohesion: 0.24
Nodes (5): DroppedStats, buffer_full, rate_limited, slot_exhausted, std::formatter<nexigen::tracing::DroppedStats>

### Community 1390 - "Requirement: Daemon subscribes and drains log frames"
Cohesion: 0.25
Nodes (7): MODIFIED Requirements, Requirement: Daemon subscribes and drains log frames, Scenario: Frame arrives and is processed, Scenario: Idle daemon costs zero CPU, Scenario: Notification activation is consumed, Scenario: Real daemon receives a published frame end-to-end, Spec Delta

### Community 1391 - "SegmentFileHeader"
Cohesion: 0.12
Nodes (13): SegmentFileHeader, file_kind, flags, header_crc32c, magic, reserved0, reserved1, segment_seq (+5 more)

### Community 1392 - "SinkBinding"
Cohesion: 0.10
Nodes (20): SinkBinding, self, 1. Core vocabulary, 2. Chrono migration, 3. Metrics migration, 4. Tracing migration, 5. Logging migration, 6. Aliases, docs, and validation (+12 more)

### Community 1393 - "format_json_line"
Cohesion: 0.09
Nodes (15): D8. Sink/JSON rendering path, 1. Shared-memory block primitives, 2. Time-base daemon, 4. Execution gates, 5. Lossless JSONL streams, 6. Recorder and export, 7. Hardware path, 8. Integration and release gates (+7 more)

### Community 1394 - "ADDED Requirements"
Cohesion: 0.14
Nodes (13): ADDED Requirements, Purpose, Requirement: Fault storage, Requirement: Local process recovery, Requirement: Recovery action vocabulary, Requirement: Recovery diagnostics, Requirement: SafeState escalation, Scenario: Critical failure escalates to SafeState (+5 more)

### Community 1395 - "Design"
Cohesion: 0.15
Nodes (11): StateStorage, Context, Capabilities, Impact, Proposal, What Changes, Why, 1. Fix the copy helper signatures (+3 more)

### Community 1396 - "HttpFront"
Cohesion: 0.11
Nodes (21): HttpFront, server, stop, worker, start_http(), stop_http(), D3 — metricsd HTTP: `WorkerThread` + stop_callback, 1. Probe helper (+13 more)

### Community 1397 - "Requirements"
Cohesion: 0.10
Nodes (19): exec/manifest-accessor Specification, Purpose, Requirement: ARXML execution-manifest profile, Requirement: Auto-detected suite load, Requirement: Format detection, Requirement: Machine Manifest loading, Requirement: Manifest format vocabulary, Requirement: Minimal XML reader (+11 more)

### Community 1398 - "Requirement: CPU-pinned background consumer"
Cohesion: 0.13
Nodes (14): MODIFIED Requirements, Requirement: CPU-pinned background consumer, Requirement: Provider serialization surfaces, Scenario: CPU above 63 is supported, Scenario: Handles and snapshots render diagnostics, Scenario: Idle consumer wake-ups are bounded by the ceiling, Scenario: Live provider objects are not deserializable, Scenario: Per-shard FIFO and fair drain hold (+6 more)

### Community 1399 - "Requirement: App settings aggregate every subsystem"
Cohesion: 0.09
Nodes (21): ADDED Requirements, MODIFIED Requirements, Requirement: App settings aggregate every subsystem, Requirement: App settings are serializable, Requirement: Application identifier is app-level, Requirement: Application settings carry the signal-watcher thread spec, Requirement: Settings loading is cold path only, Scenario: Chrono settings render through App_settings (+13 more)

### Community 1400 - "Requirements"
Cohesion: 0.11
Nodes (17): Purpose, quality/detail-privacy Specification, Requirement: A public header does not include its module's detail headers, Requirement: Detail headers are not installed, Requirement: Installed public headers are self-contained, Requirement: The detail baseline is dated and shrink-only, Requirements, Scenario: A detail header may use its module's detail (+9 more)

### Community 1401 - "ADDED Requirements"
Cohesion: 0.12
Nodes (16): ADDED Requirements, MODIFIED Requirements, Requirement: Consumer-side rendering of packed records, Requirement: Deferred type-erased argument formatting, Requirement: Hot-path latency budget, Requirement: LogRecord diagnostic string, Requirement: Wait-free producer enqueue, Scenario: Budget excludes background work (+8 more)

### Community 1402 - "GroupStatePayload"
Cohesion: 0.29
Nodes (8): fail(), group_payload(), main(), make_group_state_field(), GroupStatePayload, state, to_string(), ApplicationSupervision::group_state()

### Community 1403 - "ADDED Requirements"
Cohesion: 0.15
Nodes (12): ADDED Requirements, Requirement: Executable digest verification, Requirement: SHA-256 implementation, Requirement: Trusted executable policy, Scenario: Empty input matches, Scenario: Known vector matches, Scenario: Matching digest starts, Scenario: Mismatch is refused (+4 more)

### Community 1404 - "read_verified"
Cohesion: 0.12
Nodes (12): read_verified(), Context, Decisions, Design, Goals / Non-Goals, Migration Plan, Risks / Trade-offs, 1. Manifest section (+4 more)

### Community 1405 - "ADDED Requirements"
Cohesion: 0.14
Nodes (13): ADDED Requirements, Requirement: Command-line tools install when built, Requirement: Exported CMake package, Requirement: Installable header and library tree, Requirement: Transitive dependency discovery, Scenario: Archives are installed, Scenario: Consumer links without manual dependency setup, Scenario: External discovery succeeds (+5 more)

### Community 1406 - "jobs"
Cohesion: 0.12
Nodes (15): container, name, runs-on, steps, timeout-minutes, concurrency, cancel-in-progress, group (+7 more)

### Community 1407 - "ADDED Requirements"
Cohesion: 0.12
Nodes (16): ADDED Requirements, Requirement: A budget is recorded per scenario, Requirement: A method change blocks the comparison, Requirement: A regression fails only when both bounds are exceeded, Requirement: An absolute breach fails, Requirement: The nightly job enforces the budget and keeps run history, Scenario: A budget needs an observation window, Scenario: A method change blocks the comparison (+8 more)

### Community 1408 - "CanViewModel"
Cohesion: 0.04
Nodes (50): Context, Decisions, Design, Dialog flow, Goals / Non-Goals, Model-owned title validation, Risks / Trade-offs, Stable window ID: `Can: <title>###canview-view-<id>` (+42 more)

### Community 1409 - "Examples"
Cohesion: 0.12
Nodes (16): 1. Minimal single daemon, 2. Daemon + oneshot with dependency-ordered startup, 3. Restart and impact policy, 4. State-dependent startup, 5. Least privilege, RT priority, resource groups, trusted platform, 6. Settings integrity + time-base gate, Background core pool and CPU budget, Code map (+8 more)

### Community 1412 - "json_free_candidates.py"
Cohesion: 0.25
Nodes (9): candidates(), closure(), cycles(), visit(), direct_json(), load_graph(), main(), module_of() (+1 more)

### Community 1415 - "ADDED Requirements"
Cohesion: 0.09
Nodes (22): ADDED Requirements, Purpose, Requirement: Fan-out construction constraints, Requirement: Plumbing serialization scope, Requirement: Shared file-open policy, Requirement: Shared full-write loop, Requirement: Shared settings loader vocabulary, Requirement: Variadic fan-out member pack (+14 more)

### Community 1416 - "Decisions"
Cohesion: 0.15
Nodes (12): Context, D1 — Reuse `chrono::Chrono_settings` directly, D2 — Policy contract gains a required `Chrono_sink` + `emplace_chrono_sink`, D3 — Two-phase construction and shutdown order, D4 — Member lifetime order, D5 — Module-local worker log hook, D6 — No new concurrent or atomic state, Decisions (+4 more)

### Community 1417 - "explicit_histogram_test.cpp"
Cohesion: 0.12
Nodes (26): 2. Shared state, 3. Per-file plan, 4. No ODR / linkage impact, Context, Decisions, Design, Goals / Non-Goals, Migration Plan (+18 more)

### Community 1419 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1420 - "StatisticsSnapshot"
Cohesion: 0.02
Nodes (81): 4.1 `core` — словарь платформы, 4.3a `com/event-system` — событийные каналы, 4.4 `logging` — асинхронные логи, 4.5 `metrics` — метрики, 4.7 `diagnostics` — измерения интервалов, 4. Модули, StatisticsSnapshot, count (+73 more)

### Community 1421 - "Requirement: Daemon subscribes and drains frames without polling"
Cohesion: 0.29
Nodes (6): MODIFIED Requirements, Requirement: Daemon subscribes and drains frames without polling, Scenario: Frame arrives and is processed, Scenario: Idle daemon costs zero CPU, Scenario: Notification activation is consumed, Spec Delta

### Community 1422 - "SdoCompletedWrite"
Cohesion: 0.11
Nodes (11): SdoCompletedWrite, data, index, size, subindex, to_string(), SdoDecoder::take_completed(), SdoAssembler::queue_completed() (+3 more)

### Community 1424 - "Requirements"
Cohesion: 0.08
Nodes (24): Purpose, quality/docs-drift Specification, Requirement: Active prose documentation is checked for link and path drift, Requirement: Forbidden legacy tokens fail in active prose and specifications, Requirement: Legacy token exemptions are narrow allowlist entries, Requirement: Normative specifications are checked for link drift, Requirement: The drift allowlist is explicit and fails closed, Requirement: The gate integrates with static quality checks and fixtures (+16 more)

### Community 1426 - "Requirements"
Cohesion: 0.07
Nodes (26): Purpose, Requirement: Automatic intra-thread parent tracking, Requirement: Cache-line-aligned span record, Requirement: Propagable span context, Requirement: Span attribute capacity bounds, Requirement: Span attribute string storage, Requirement: Trace and span identifier generation, Requirements (+18 more)

### Community 1427 - "ADDED Requirements"
Cohesion: 0.14
Nodes (13): ADDED Requirements, Requirement: Applications resolve one resource group, Requirement: Resource group vocabulary, Requirement: Resource limits are enforced at launch, Scenario: Application CPU override wins, Scenario: Group defaults apply, Scenario: Hostile JSON leaves the group unchanged, Scenario: Limit failure is visible (+5 more)

### Community 1428 - "ExportFormat"
Cohesion: 0.13
Nodes (14): Entry, name, value, EnumTraits<nexigen::logview::ExportFormat>, entries, ExportFormat, Csv, Jsonl (+6 more)

### Community 1429 - "Requirements"
Cohesion: 0.10
Nodes (19): phm/supervised-entity Specification, Purpose, Requirement: Checkpoint reporting, Requirement: Function Group state read, Requirement: Health status reporting, Requirement: Optional identity claim from the supervised entity, Requirement: Supervised entity configuration, Requirement: Supervised entity diagnostics (+11 more)

### Community 1430 - "reset_path"
Cohesion: 0.09
Nodes (68): `logging/file-logger`, D1: Two small helpers in a harness-free header, D2: Apply to static per-run roots, D3: Regression test, D4: Verification, Decisions, 1. Fixture helpers, 2. File and throughput fixtures (+60 more)

### Community 1431 - "SpamProtection"
Cohesion: 0.08
Nodes (16): message_hash(), SpamProtection, bypass_min_level_, enable_repeat_suppression_, max_messages_per_sec_per_shard_, repeat_suppression_window_ms_, to_string(), SpamShardState (+8 more)

### Community 1435 - "Decisions"
Cohesion: 0.12
Nodes (15): Context, D1. A static parser, not a configured build tree, D2. Target table is data, D3. Reachability: all of a module's own targets, then primary targets only, D4. Rank rule on links reuses the layering table, D5. Unused-link report is direct and module-level only, D6. Baseline format and ceilings, D7. What is repaired (+7 more)

### Community 1436 - "TimeSyncPolicy"
Cohesion: 0.04
Nodes (46): 9. Watching a scale for health, TimeSyncMonitor, previous_mono_ns_, previous_offset_ns_, std::formatter<nexigen::chrono::TimeSyncPolicy>, TimeSyncPolicy, max_rate_ppm, max_step_ns (+38 more)

### Community 1437 - "Decisions"
Cohesion: 0.14
Nodes (13): Context, D1. A definitions-support header carries the member definitions, D2. The definitions and implementation headers are definitions support, D3. The wrapper is deleted, not deprecated, D4. The packaging consumer is the acceptance test, D5. Header-includes-source becomes a gate, D6. `packaging` gains the definitions-support exception, Decisions (+5 more)

### Community 1438 - "Requirements"
Cohesion: 0.10
Nodes (20): execution_manager/instance-lifecycle Specification, Purpose, Requirement: exit.json captures exit metadata, Requirement: Generated settings contain absolute sink paths, Requirement: Instance directory layout is deterministic, Requirement: Lifecycle is cold path only, Requirement: resource.json and exit.json are serializable, Requirements (+12 more)

### Community 1442 - "GapReason"
Cohesion: 0.15
Nodes (15): gap_reason_from_string(), GapReason, ChecksumMismatch, EncoderOverload, IoBackpressure, IoxRingOverflow, Unknown, record_type_from_string() (+7 more)

### Community 1443 - "Requirement: Pre-allocated aligned metric registry"
Cohesion: 0.12
Nodes (15): ADDED Requirements, MODIFIED Requirements, Requirement: Harvest delivery does not hold the registry lock, Requirement: Pre-allocated aligned metric registry, Requirement: Provider configuration is validated before allocation, Scenario: Capacity exhaustion is reported, Scenario: Configured capacity is honored for every kind, Scenario: Creation proceeds during sink delivery (+7 more)

### Community 1445 - "Requirement: Another module's detail headers are not included"
Cohesion: 0.13
Nodes (14): MODIFIED Requirements, Requirement: Another module's detail headers are not included, Requirement: Existing violations are recorded in a dated, shrink-only baseline, Scenario: A core-detail row with no remaining include fails as stale, Scenario: A daemon may use its own module's detail, Scenario: A duplicate core-detail row fails, Scenario: A fixed violation leaves a stale row, Scenario: A foreign detail include fails the check (+6 more)

### Community 1446 - "WaitSet"
Cohesion: 0.09
Nodes (12): std::formatter<nexigen::com::WaitSet>, to_string(), WaitSet, inner_, Context, D1 — `create_without_signal_handling()` plus the daemon's own handlers, D2 — Keep the interval attachment as the exit-latency bound, D3 — Regression test as a shell lifecycle test, matching metricsd's smoke test (+4 more)

### Community 1447 - "ADDED Requirements"
Cohesion: 0.22
Nodes (8): ADDED Requirements, Requirement: Launch-time resource setup, Requirement: Pre-fork trust gate, Scenario: Failed trust gate creates no layout, Scenario: Memory limit failure fails the start, Scenario: Trust gate runs before the fork, Scenario: Working folder is applied before exec, Spec Delta

### Community 1448 - "Requirement: Meter binding fans out to every member"
Cohesion: 0.18
Nodes (10): ADDED Requirements, Requirement: Meter binding fans out to every member, Requirement: Meter binding keeps the first member failure, Scenario: Counter-free members accept the binding, Scenario: Diagnostics survive binding, Scenario: Empty composite succeeds, Scenario: Every member receives the meter, Scenario: First failure wins (+2 more)

### Community 1449 - "SdoEventKind"
Cohesion: 0.10
Nodes (19): Entry, name, value, EnumTraits<nexigen::canopen::SdoEventKind>, entries, from_string(), SdoEventKind, Abort (+11 more)

### Community 1450 - "recd_smoke.sh"
Cohesion: 0.52
Nodes (5): recd_smoke.sh script, wait_for_log(), wait_for_recd_ready(), wait_for_service(), wait_for_session()

### Community 1451 - "Decisions"
Cohesion: 0.12
Nodes (16): Context, D1. Root CMake option and test-enable ordering, D2. Example target factory in `examples/CMakeLists.txt`, D3. `examples/core/ex_spsc_ring_buffer.cpp`, D4. `examples/logging/ex_console_logger.cpp`, D5. `examples/logging/ex_file_logger.cpp`, D6. `examples/logging/ex_composite_logger.cpp`, D7. README update (+8 more)

### Community 1452 - "ADDED Requirements"
Cohesion: 0.12
Nodes (16): ADDED Requirements, Purpose, Requirement: Daemon formats a final JSON line, Requirement: Daemon subscribes and drains log frames, Requirement: Daemon writes to disk with rotation, Requirement: LogDaemon configuration, Requirement: LogDaemon diagnostics, Scenario: Config loads from file (+8 more)

### Community 1454 - "Requirement: Executable digest verification"
Cohesion: 0.14
Nodes (13): exec/trusted-executable Specification, Purpose, Requirement: Executable digest verification, Requirement: SHA-256 implementation, Requirement: Trusted executable policy, Requirements, Scenario: Empty input matches, Scenario: Known vector matches (+5 more)

### Community 1458 - "VideoFrameHeader"
Cohesion: 0.06
Nodes (25): parse_video_frame(), std::formatter<nexigen::com::VideoFrameHeader>, to_string(), video_frame_sample_bytes(), VideoFrameHeader, bitstream, capture_mono_ns, codec (+17 more)

### Community 1460 - "ConsoleSink"
Cohesion: 0.08
Nodes (14): ConsoleSink, len_, line_, line_capacity, line_truncated_, msg_, msg_capacity, pending_write_error_ (+6 more)

### Community 1461 - "VisitState"
Cohesion: 0.20
Nodes (5): visit_record(), VisitState, have_video, records, video

### Community 1464 - "CompositeLogger"
Cohesion: 0.06
Nodes (16): CompositeLogger, level_, to_string(), Cell, level, pad_, LevelControl, cell_ (+8 more)

### Community 1467 - "Requirement: Initialization follows a fixed order"
Cohesion: 0.10
Nodes (19): MODIFIED Requirements, Requirement: Infrastructure exposes logger, metric and tracer factories, Requirement: Infrastructure stop reason is serializable, Requirement: Initialization follows a fixed order, Scenario: Best-effort partial application does not trigger rollback, Scenario: Chrono access exposes the clock service, Scenario: Factory access before initialization is rejected, Scenario: Failure rolls back partial initialization (+11 more)

### Community 1468 - "Requirement: Traceability matrix"
Cohesion: 0.12
Nodes (16): ADDED Requirements, MODIFIED Requirements, Requirement: Traceability matrix, Requirement: Unclosed rows carry an owner and a target date, Scenario: A dated row that is still open passes, Scenario: Accepted deviation replaces the row, Scenario: An expired target date fails, Scenario: Dangling paths fail the gate (+8 more)

### Community 1469 - "Requirement: Repeat suppression collapses identical messages"
Cohesion: 0.17
Nodes (11): MODIFIED Requirements, Requirement: Per-shard token-bucket rate limiter, Requirement: Repeat suppression collapses identical messages, Scenario: Disabled repeat suppression keeps every message, Scenario: Identical consecutive messages are collapsed, Scenario: Messages at or above bypass_min_level always pass, Scenario: Rate limiting is wait-free, Scenario: Suppressed repeats accumulate in the counter (+3 more)

### Community 1471 - "Design"
Cohesion: 0.17
Nodes (11): Context, D1: Extract only pure helpers, D2: libFuzzer harness behind an option, D3: Inline test-only fault seam, D4: Analyzer opt-ins, Decisions, Design, Goals / Non-Goals (+3 more)

### Community 1474 - "SchemaAnnouncer"
Cohesion: 0.10
Nodes (11): SchemaAnnouncer, announcer_, descriptor_, port_, std::formatter<nexigen::com::SchemaAnnouncer>, to_string(), SchemaPublisher, descriptor_ (+3 more)

### Community 1475 - "CanToolOptions"
Cohesion: 0.03
Nodes (102): CAN tool support moved to tool-only `tools/can-support`, ADR 0044 — Tool-only CAN support in `tools/can-support`, Consequences, Context, D1. `tools/can-support` STATIC target and `nexigen::tools::can` namespace, D2. Remove `hw -> app`; lower `hw` to rank 3, D3. Preserve the tool API and behavior contract, D4. Tests, budgets and quality metadata (+94 more)

### Community 1476 - "NullDiagnosticLogger"
Cohesion: 0.11
Nodes (17): NullDiagnosticLogger, ADDED Requirements, Purpose, Requirement: Diagnostic binding and logger concept, Scenario: A bound callback receives the event, Scenario: An unbound binding is a no-op, Scenario: Null logger conforms and renders, Scenario: The concept accepts and rejects (+9 more)

### Community 1477 - "Decisions"
Cohesion: 0.13
Nodes (14): Context, D1. Why the ratio stops being a target, D2. `json_reach_share`, D3. `header_closure_over_50`, D4. Sampled include cost, D5. Budget rows after the change, D6. Shared graph walk, D7. Documentation (+6 more)

### Community 1478 - "main"
Cohesion: 0.09
Nodes (25): 1. Baseline, 2. tests/tracing/tracing_test.cpp, 3. tests/app/app_test.cpp, 4. tests/hub/hub_test.cpp, 7. Verification, Tasks, Workflow follow-up, main() (+17 more)

### Community 1479 - "DataSample"
Cohesion: 0.10
Nodes (18): DataSample, message, sequence, Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal (+10 more)

### Community 1481 - "string"
Cohesion: 0.03
Nodes (45): main(), print_line(), to_json(), location_drops(), 1. Add the overflow counter, co_inspector_text(), CoDecoded::add_signal(), CoDecoded::set_text() (+37 more)

### Community 1482 - "CanMessageKind"
Cohesion: 0.10
Nodes (16): event_code_for(), CanMessageKind, BusIdle, ClassicData, Error, FdData, Overload, Remote (+8 more)

### Community 1483 - "check_ratchet.py"
Cohesion: 0.21
Nodes (10): compare(), _expect(), _is_iso_date(), load_baseline(), main(), _mention(), parse(), Row (+2 more)

### Community 1484 - "Requirements"
Cohesion: 0.13
Nodes (14): diagnostics/examples Specification, Purpose, Requirement: ex_stopwatch demonstrates loop tick budgeting, Requirement: ex_stopwatch_histogram is buildable, runnable, and a CTest smoke test, Requirement: ex_stopwatch_histogram records measured scopes into a histogram, Requirement: ex_stopwatch is buildable, runnable, and a CTest smoke test, Requirements, Scenario: Bucket bounds reflect the measured envelope (+6 more)

### Community 1485 - "check_module_namespace.py"
Cohesion: 0.23
Nodes (10): brace_pairs(), is_enum_traits_only(), main(), mask_literals(), match_angle(), namespace_blocks(), parse_exceptions(), run() (+2 more)

### Community 1487 - "Decisions"
Cohesion: 0.17
Nodes (11): 1. Validator decomposition, 2. Keep validators in the anonymous namespace, 3. Test through the public orchestrator, 4. Error handling stays uniform, 5. CPU online count is fetched once, Context, Decisions, Design (+3 more)

### Community 1488 - "Decisions"
Cohesion: 0.14
Nodes (13): Context, D1. Two groups, declared in one file, D2. Vocabulary serialization moves out of line, D3. `event_id` stops constructing the transport value, D4. Compiled units are per area, D5. Transport closure is a recorded ceiling, not a target, D6. Documentation states the rule, not the numbers, Decisions (+5 more)

### Community 1489 - "nexigen-canview/cli.cpp"
Cohesion: 0.09
Nodes (53): apply_errors_only(), apply_headless(), apply_help(), apply_json(), apply_max_records(), apply_memory_mb(), apply_mock(), apply_rate() (+45 more)

### Community 1491 - "`nexigen::metrics`: telemetry that stays out of the hot path"
Cohesion: 0.09
Nodes (23): 10. A checklist for production use, 1. What the module contains, 2. The one rule: record is hot, everything else is cold, 5.1 Counter, 5.2 Gauge, 5.3 StateGauge, 5.4 DescriptiveStatistics, 5.5 ExplicitBucketHistogram (+15 more)

### Community 1492 - "CanFrameFlags"
Cohesion: 0.11
Nodes (14): CanFrameFlags, bit_rate_switch, bits, error_state_indicator, has_hardware_sequence, has_hardware_timestamp, std::formatter<nexigen::wire::can::CanFrameFlags>, to_string() (+6 more)

### Community 1493 - "datetime"
Cohesion: 0.10
Nodes (23): chain_to_heavy(), discovered(), load_graph(), main(), parse_baseline(), parse_groups(), pretty_chain(), run() (+15 more)

### Community 1494 - "Decisions"
Cohesion: 0.14
Nodes (13): Context, D1: Uniform config initializer, D2: One startup diagnostic surface, D3: Skipped-record snapshots, D4: File config default, D5: Batch-hook noexcept, D6: Tests, Decisions (+5 more)

### Community 1495 - "ADDED Requirements"
Cohesion: 0.12
Nodes (16): ADDED Requirements, Purpose, Requirement: A shim exists only for a released consumer, Requirement: A shim forwards to an existing header and nothing else, Requirement: The repository never includes a shim, Requirement: The shim count is budgeted per module and only shrinks, Scenario: A dangling shim fails, Scenario: A new shim exceeds the budget (+8 more)

### Community 1496 - "Requirement: CPU budgets are admitted per CPU"
Cohesion: 0.11
Nodes (17): ADDED Requirements, Purpose, Requirement: Admission is a cold-path validation gate, Requirement: CPU budgets are admitted per CPU, Requirement: Machine capacity is resolved from the host or the manifest, Requirement: Memory budgets are admitted against machine memory, Scenario: A manifest override wins, Scenario: A memory budget within capacity is admitted (+9 more)

### Community 1497 - "Requirement: CPU budgets are admitted per CPU"
Cohesion: 0.11
Nodes (17): exec/admission-control Specification, Purpose, Requirement: Admission is a cold-path validation gate, Requirement: CPU budgets are admitted per CPU, Requirement: Host capacity is resolved from the host or the manifest, Requirement: Memory budgets are admitted against host memory, Requirements, Scenario: A manifest override wins (+9 more)

### Community 1499 - "Requirement: Exponential histogram reset windows"
Cohesion: 0.17
Nodes (11): MODIFIED Requirements, Requirement: Exponential histogram reset windows, Requirement: Exponential scale configuration, Scenario: Coarsening keeps the configured scale visible, Scenario: Cumulative buckets persist, Scenario: Out-of-range scale is rejected, Scenario: Records racing a reset land once, Scenario: Reset-on-read reports window samples (+3 more)

### Community 1500 - "Requirements"
Cohesion: 0.12
Nodes (16): Purpose, quality/shim-retirement Specification, Requirement: A shim exists only for a released consumer, Requirement: A shim forwards to an existing header and nothing else, Requirement: The repository never includes a shim, Requirement: The shim count is budgeted per module and only shrinks, Requirements, Scenario: A dangling shim fails (+8 more)

### Community 1501 - "Requirements"
Cohesion: 0.12
Nodes (16): Purpose, Requirement: Complexity of decomposed functions stays within the project target, Requirement: Refactored internals preserve all observable behavior, Requirement: `Runner::start` is split into validation, layout, and launch phases, Requirement: `Runner::stop` uses state helpers, Requirement: `supervise_child` delegates to wait helpers, Requirements, runner/process-supervision — internal structure (delta) (+8 more)

### Community 1502 - "Requirement: Wait-set consumers consume fired listener activations"
Cohesion: 0.22
Nodes (8): ADDED Requirements, Requirement: Wait-set consumers consume fired listener activations, Scenario: Activation consumption failure is surfaced, Scenario: Fired consumer activation is consumed, Scenario: Idle wait after traffic does not spin, Scenario: Wake activation is consumed, Scenario: Wake flag is authoritative, Spec Delta

### Community 1504 - "http_sse_hub_test.cpp"
Cohesion: 0.09
Nodes (23): ADR 0052 — Hub HTTP server decomposition into router, SSE hub and transport seams, Behavior preservation and verification, Context, D2. Socket-free SSE seam `src/hub/http_sse_hub.{hpp,cpp}`, D4. Tests, budgets, docs and facts, Decision, Measurements, Rejected alternatives (+15 more)

### Community 1506 - "Design"
Cohesion: 0.17
Nodes (11): D1 — Serialize State records in the sink, D2 — Render client-side in the existing viewer, D3 — Dispatch on the metric `kind`, D4 — Keep the raw JSON fallback, Decisions, 1. Fix state serialization in the sink, 2. Structured metric rendering in the hub, 3. Verify (+3 more)

### Community 1507 - "Requirements"
Cohesion: 0.08
Nodes (25): core/sink-plumbing Specification, Purpose, Requirement: Fan-out construction constraints, Requirement: Full-write failure observer, Requirement: Plumbing serialization scope, Requirement: Shared file-open policy, Requirement: Shared full-write loop, Requirement: Shared settings loader vocabulary (+17 more)

### Community 1509 - "Requirement: A user-defined policy is supported through a documented definitions unit"
Cohesion: 0.10
Nodes (19): ADDED Requirements, MODIFIED Requirements, Requirement: A user-defined policy is supported through a documented definitions unit, Requirement: Policy headers are declaration surfaces with definitions support, Requirement: The application runtime body separates declaration and optional definitions, Scenario: A custom policy instantiates in the user's TU, Scenario: Built-in policies and library units stay linked, Scenario: Custom core and optional definitions preserve behavior (+11 more)

### Community 1510 - "NullMeter"
Cohesion: 0.06
Nodes (35): Counter, NullMeter, Context, Design, Migration Plan, Risks / Trade-offs, ADDED Requirements, Requirement: Meter counters for accepted and dropped records (+27 more)

### Community 1511 - "logging/latency_test.cpp"
Cohesion: 0.12
Nodes (17): measure_metered_accepted(), measure_one_pass(), measure_repeat_suppression_cost(), Medians, accepted, filtered, filtered_max, filtered_p999 (+9 more)

### Community 1513 - "MODIFIED Requirements"
Cohesion: 0.10
Nodes (20): MODIFIED Requirements, REMOVED Requirements, Requirement: Canonical and legacy worker settings merge deterministically, Requirement: Environment overrides are documented and typed, Requirement: Invalid input degrades to best effort, Requirement: Merge precedence is deterministic, Requirement: Runnable simple settings example, Requirement: Settings sources are explicit (+12 more)

### Community 1517 - "ADDED Requirements"
Cohesion: 0.10
Nodes (20): ADDED Requirements, Purpose, Requirement: Budget-overrun check, Requirement: Construction overloads and default-clock fallback, Requirement: Hot-path and layout guarantees, Requirement: RAII scope measurement, Requirement: ScopedStopwatch diagnostic rendering, Scenario: Default budget participates when configured (+12 more)

### Community 1519 - "Requirements"
Cohesion: 0.10
Nodes (20): Purpose, Requirement: CAN wire vocabulary lives in the wire module, Requirement: Docs and registries declare the wire module, Requirement: Formatting and JSON contracts move with their types, Requirement: Non-template wire bodies are compiled, Requirement: Only plain wire values live in wire, Requirements, Scenario: A moved header compiles standalone (+12 more)

### Community 1521 - "TODO.md"
Cohesion: 0.07
Nodes (23): ADR 0018 — Application compile surface, Budget and escape hatch, Consequences, Context, Decision, Measured before/after, ADR 0019 — Header ownership, per-module build files and module subdivisions, Consequences (+15 more)

### Community 1523 - "SupervisionStatus"
Cohesion: 0.06
Nodes (37): Словарь ошибок и статусов, Entry, name, value, EnumTraits<nexigen::phm::SupervisionStatus>, entries, from_string(), SupervisionStatus (+29 more)

### Community 1524 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1525 - "Requirement: View indexes and snapshots fit explicit budgets"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: View indexes and snapshots fit explicit budgets, Scenario: Find storage is lazy, Scenario: Live-index memory is bounded, Scenario: Paused snapshots are bounded, Scenario: Rejected view allocation, Spec Delta

### Community 1526 - "Requirement: Infrastructure exposes logger, metric and tracer factories"
Cohesion: 0.14
Nodes (13): MODIFIED Requirements, Requirement: Infrastructure exposes logger, metric and tracer factories, Scenario: Chrono access exposes the clock service, Scenario: Chrono access requires successful initialization, Scenario: Control plane is closed after shutdown, Scenario: Factory access before initialization is rejected, Scenario: Handles do not survive the infrastructure, Scenario: Issued handles survive shutdown (+5 more)

### Community 1529 - "RecordHeader"
Cohesion: 0.20
Nodes (10): RecordHeader, channel_id, flags, header_crc32c, magic, mono_ns, payload_crc32c, payload_size (+2 more)

### Community 1534 - "resource_mode.hpp"
Cohesion: 0.15
Nodes (13): Entry, name, value, EnumTraits<nexigen::viewer::ResourceMode>, entries, from_json(), from_string(), ResourceMode (+5 more)

### Community 1535 - "analyzer-nightly"
Cohesion: 0.29
Nodes (7): container, if, name, runs-on, steps, timeout-minutes, analyzer-nightly

### Community 1536 - "ADDED Requirements"
Cohesion: 0.10
Nodes (20): ADDED Requirements, Purpose, Requirement: Attaches to the live log service, Requirement: Capture never blocks the UI, Requirement: Losses become visible gap records, Requirement: Rejects unknown wire versions, Requirement: Transport status is observable, Scenario: A UI stall does not stop capture (+12 more)

### Community 1537 - "re"
Cohesion: 0.08
Nodes (27): backed_names(), declaration_like(), declaration_lines(), declared_names(), is_detail_header(), main(), opens_function(), parse_list() (+19 more)

### Community 1538 - "vocabulary_test.cpp"
Cohesion: 0.20
Nodes (17): same_policy(), suite_vocabulary(), test_error_domain_json_and_format(), test_error_domain_names(), test_error_domain_parse_rejects_case_and_unknown(), test_policy_defaults(), test_policy_formatter_matches_to_string(), test_policy_json_non_object_is_ignored() (+9 more)

### Community 1539 - "composite_logger_test.cpp"
Cohesion: 0.07
Nodes (24): Context, D1: NullLogger zero snapshots, D2: Composite constrained folds, D3: Tests, D4: Documentation, Decisions, Design, Goals / Non-Goals (+16 more)

### Community 1542 - "hw/can/can_vocabulary_test.cpp"
Cohesion: 0.25
Nodes (16): check(), main(), test_batch(), test_batch_ring(), test_channel_config_contract(), test_config_and_services(), test_default_batch_fallback(), test_driver_capabilities() (+8 more)

### Community 1543 - "CountingMeter"
Cohesion: 0.16
Nodes (9): Counter, value, CountingMeter, accepted, buffer_full, rate_limited, slot_exhausted, suppressed_rate (+1 more)

### Community 1544 - "ExportWriter"
Cohesion: 0.03
Nodes (63): 1. Scaffolding and dependencies, 2. Stage A — capture and history (headless), 3. Stage B — UI shell, table, filtering, colors, 4. Stage C — time, export, import, ECO, 5. Integration, documentation, release, Tasks, Workflow follow-up, ExportRecord::to_string() (+55 more)

### Community 1545 - "Decisions"
Cohesion: 0.12
Nodes (15): Context, D10. Concept re-expression, D1. JSON dependency rides `nexigen::core`'s INTERFACE, D2. Enum vocabulary headers (ADL by co-location), D3. `FormatWithLocation<Args...>` (new `include/nexigen/logging/format_with_location.hpp`), D4. Deferred-payload `LogRecord`: pinned 192 B layout, D5. Argument packing: fixed-offset trivially-copyable serialization, D6. `detail::Producer` becomes a shard array (`MaxThreads = 32` default, template parameter) (+7 more)

### Community 1546 - "IceMeter"
Cohesion: 0.16
Nodes (9): Counter, value, IceMeter, accepted, buffer_full, rate_limited, slot_exhausted, suppressed_rate (+1 more)

### Community 1547 - "Rgba"
Cohesion: 0.12
Nodes (10): Rgba::to_string(), from_json(), Rgba, a, b, g, r, std::formatter<nexigen::logview::Rgba> (+2 more)

### Community 1548 - "Requirement: Flush synchronizes the file"
Cohesion: 0.15
Nodes (12): MODIFIED Requirements, Requirement: Asynchronous wait-free JSON-lines file output, Requirement: Flush synchronizes the file, Scenario: Accepted records land in the file, Scenario: Batched write keeps every line complete, Scenario: Flush drains the pending batch, Scenario: Flush surfaces a rotation open failure, Scenario: Flush surfaces a skipped line (+4 more)

### Community 1550 - "eco_trigger.hpp"
Cohesion: 0.22
Nodes (10): EcoTrigger, Both, Cpu, None, Storm, from_json(), from_string(), std::formatter<nexigen::viewer::EcoTrigger> (+2 more)

### Community 1552 - "Requirement: Factory hierarchy and passkey construction"
Cohesion: 0.13
Nodes (14): MODIFIED Requirements, Requirement: Factory hierarchy and passkey construction, Requirement: Meter instrument creation, Scenario: Counter and gauge creation, Scenario: Direct construction is rejected, Scenario: Histogram creation parameters, Scenario: Instrument types are distinct, Scenario: Invalid histogram parameters (+6 more)

### Community 1553 - "path_utils.hpp"
Cohesion: 0.26
Nodes (10): absolute_from_cwd(), absolute_path(), current_directory(), directory_of(), has_parent_segment(), instance_dir_path(), is_allowed_id_char(), join_path() (+2 more)

### Community 1554 - "Proposal"
Cohesion: 0.22
Nodes (8): Capabilities, Impact, Modified Capabilities, New Capabilities, Non-Goals, Proposal, What Changes, Why

### Community 1555 - "RawSubscriber"
Cohesion: 0.09
Nodes (12): RawSubscriber, dynamic_payload_, node_, sample_, service_, service_name_text_, subscriber_, user_header_size_ (+4 more)

### Community 1557 - ".prepare"
Cohesion: 0.12
Nodes (17): Context, Decisions, Design, Goals / Non-Goals, Migration Plan, Open Questions, Risks / Trade-offs, Requirement: Calibration gates issuance (+9 more)

### Community 1558 - "Requirement: Canonical and legacy worker settings merge deterministically"
Cohesion: 0.22
Nodes (8): ADDED Requirements, MODIFIED Requirements, Requirement: Canonical and legacy worker settings merge deterministically, Scenario: Canonical fields override legacy fields in one source, Scenario: Console does not inherit legacy file affinity, Scenario: Explicit empty canonical CPUs clear affinity, Scenario: Legacy environment affinity remains compatible, Spec Delta

### Community 1559 - "PdoSignal"
Cohesion: 0.10
Nodes (14): PdoSignal, bits, byte_count, bytes, index, kind, raw, real (+6 more)

### Community 1560 - "Requirement: Quiescence is terminal and idempotent"
Cohesion: 0.29
Nodes (6): MODIFIED Requirements, Requirement: Quiescence is terminal and idempotent, Scenario: Flush after quiescence reports NotInitialized, Scenario: Initialize while running is rejected, Scenario: Repeated quiesce is harmless, Spec Delta

### Community 1562 - "Tasks"
Cohesion: 0.40
Nodes (4): 1. XML reader, 2. ARXML profile and accessor, 3. CLI and docs, Tasks

### Community 1563 - "Decision"
Cohesion: 0.29
Nodes (6): ADR 0060: Measurement protocol — deterministic graph metrics decide, hardened timing corroborates, Context, Prototype, Rejected alternatives, Residual risks and caveats, Verification

### Community 1564 - "observability_test_support.cpp"
Cohesion: 0.06
Nodes (40): check_no_locking(), read_source(), suite_allocation(), test_gate_headers_have_no_locking_primitives(), test_gate_operations_never_allocate(), failed_result(), is_observability_path(), scan_core_tree() (+32 more)

### Community 1565 - "Decisions"
Cohesion: 0.12
Nodes (16): Context, D1 — SpanFrame: 384 Б, identity внутри, указатели → хэши, D2 — Альтернативы: 64 Б + словарь отложены по триггеру, D3 — FNV-1a 64 с memo-кэшем на worker, D4 — Дренаж по интервалу, без Event на каждый спан, D5 — Переполнение: DiscardData + счётчик, on_span всегда успешен, D6 — Всё состояние sink — worker-confined, без атомиков, D7 — Отдельная INTERFACE-цель nexigen_tracing_com (+8 more)

### Community 1566 - "Quality gates"
Cohesion: 0.06
Nodes (35): Accepted residual floors, Architecture documentation parity, Archive facts verification, Bypass, CI, clang-tidy, com vocabulary/transport split, Coverage (+27 more)

### Community 1568 - "Логирование в nexigen: бюджет, запись и контракт"
Cohesion: 0.10
Nodes (21): 1. Фильтр уровня, 2. Слот шарда, 3. Идентификатор потока, 4. Метка времени, 5. Оконный throttle, 6. Упаковка аргументов, 7. `try_push`, `flush()`: что именно обещает барьер (+13 more)

### Community 1569 - "can_virtual_e2e.sh"
Cohesion: 0.60
Nodes (3): can_virtual_e2e.sh script, wait_for_log(), wait_for_sender_output()

### Community 1570 - "Requirements"
Cohesion: 0.12
Nodes (16): core/thread-management — internal structure (delta), Purpose, Requirement: `apply_thread_spec_self` delegates to single-attribute applicators, Requirement: Complexity of decomposed functions stays within the project target, Requirement: `parse_thread_spec_json` delegates to field parsers, Requirement: Refactored internals preserve all observable behavior, Requirement: Required-mode rollback remains centralized, Requirements (+8 more)

### Community 1571 - "DeltaMode"
Cohesion: 0.13
Nodes (14): DeltaMode, FromAnchor, PerApplication, PreviousVisible, Entry, name, value, EnumTraits<nexigen::logview::DeltaMode> (+6 more)

### Community 1572 - "Design"
Cohesion: 0.14
Nodes (13): Concurrency / memory layout, Context, D1 — Scenario resolution, D2 — Process orchestration, D3 — Reporting, D4 — Declaration seams, D5 — Behavior preservation, Design (+5 more)

### Community 1573 - "Requirement: Documented ranks come from the rank table"
Cohesion: 0.15
Nodes (12): ADDED Requirements, Requirement: Documented ranks come from the rank table, Requirement: The diagram places each module by rank, Requirement: The documentation parity check runs with the static gates, Scenario: A duplicated module fails, Scenario: A misplaced diagram node fails, Scenario: A missing module fails, Scenario: A second layer numbering fails (+4 more)

### Community 1575 - "Tasks"
Cohesion: 0.22
Nodes (8): 1. `core::ErrorCode::Conflict`, 2. Infrastructure API, Policy and heap-only factory, 3. Process-global signal ownership, 4. Application tests migration, 5. Example and documentation, 6. Verification, Tasks, Workflow follow-up

### Community 1576 - "nexigen-videoview/cli.cpp"
Cohesion: 0.16
Nodes (12): handle_flag(), handle_value_option(), Match, Failed, Handled, NotHandled, parse_cli(), take_value() (+4 more)

### Community 1577 - "Requirement: Event header and timestamp provenance"
Cohesion: 0.18
Nodes (10): MODIFIED Requirements, Requirement: Event header and timestamp provenance, Scenario: Application code travels with the header, Scenario: Canonical projection is optional, Scenario: Header layout is pinned, Scenario: Optional hardware fields are explicit, Scenario: Sixteen-byte identifier travels whole, Scenario: Software event time is host-domain (+2 more)

### Community 1578 - "CanIngressRecord"
Cohesion: 0.02
Nodes (74): Context, D10 — Canonical session JSONL v1, legacy import, D11 — Memory ledger and degraded mode, D12 — Resources, ECO, and threads, D13 — UI layout and interaction contract, D14 — Lifecycle and failure policy, D15 — Build and test seams, D1 — A separate `nexigen-canview` tool, no shared viewer library yet (+66 more)

### Community 1579 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1580 - "Requirement: Archived fact mismatches require a valid amendment"
Cohesion: 0.14
Nodes (13): MODIFIED Requirements, Requirement: Active changes require expected-facts.tsv in static gates, Requirement: Archived fact mismatches require a valid amendment, Scenario: Active before facts must match computed values, Scenario: Active change without expected-facts fails the static gate, Scenario: Malformed active expected-facts fails with path and error, Scenario: Missing or incomplete amendment fails, Scenario: Prose-only fact mention is not a structured line (+5 more)

### Community 1581 - "Requirement: App settings are serializable"
Cohesion: 0.14
Nodes (13): ADDED Requirements, MODIFIED Requirements, Requirement: App settings aggregate every subsystem, Requirement: App settings are serializable, Requirement: Chrono settings use an explicit file pair, Scenario: Chrono pair is supplied, Scenario: Chrono settings render through App_settings, Scenario: Loader output has no from_json (+5 more)

### Community 1582 - "color_mode.hpp"
Cohesion: 0.15
Nodes (13): ColorMode, Combined, Criticality, Entry, name, value, EnumTraits<nexigen::logview::ColorMode>, entries (+5 more)

### Community 1583 - "instance_io_test.cpp"
Cohesion: 0.37
Nodes (10): known_metadata_document(), main(), read_metadata_loop(), remove_tree(), temp_dir(), test_atomic_metadata_visibility(), test_instance_dirs(), test_json_io() (+2 more)

### Community 1584 - "TransitionPreparation"
Cohesion: 0.13
Nodes (7): std::formatter<nexigen::sm::TransitionPreparation>, to_string(), TransitionPreparation, publisher_, service_name_, TransitionPreparationPayload, target_state

### Community 1585 - "prometheus_render_test.cpp"
Cohesion: 0.40
Nodes (12): contains(), make_frame(), render(), suite_prometheus_render(), test_prometheus_counter(), test_prometheus_descriptive_statistics(), test_prometheus_edges(), test_prometheus_gauge() (+4 more)

### Community 1587 - "4.5 Представление (`LV-PRS`)"
Cohesion: 0.15
Nodes (13): 4.5 Представление (`LV-PRS`), LV-PRS-01. Цвета уровней и приложений, LV-PRS-02. Два режима раскраски, LV-PRS-03. Dockable-компоновка, LV-PRS-04. Виртуализированная таблица, LV-PRS-05. Инспектор одной записи, LV-PRS-06. Тулбар отражает состояние, LV-PRS-07. Миникарта (+5 more)

### Community 1588 - "Settings"
Cohesion: 0.03
Nodes (67): Settings, app_id, app_name, background_cpus, chrono, logging, metrics, supervision (+59 more)

### Community 1589 - "Requirement: UI scales for high-DPI displays"
Cohesion: 0.22
Nodes (8): ADDED Requirements, Requirement: UI scales for high-DPI displays, Scenario: Automatic scale on a high-DPI display, Scenario: Explicit 4K scale, Scenario: Headless mode is unaffected, Scenario: Invalid scale is rejected, Scenario: Scale is visible in diagnostics, Spec Delta

### Community 1592 - "ADDED Requirements"
Cohesion: 0.11
Nodes (18): ADDED Requirements, Purpose, Requirement: Active documentation is checked for link and path drift, Requirement: Forbidden legacy tokens fail outside a narrow allowlist, Requirement: The drift allowlist is explicit and fails closed, Requirement: The gate integrates with static quality checks and fixtures, Scenario: Allowlist entry suppresses only its documented target, Scenario: Broken local Markdown link fails (+10 more)

### Community 1593 - "ADDED Requirements"
Cohesion: 0.14
Nodes (13): ADDED Requirements, Requirement: Concrete async loggers expose one config initializer, Requirement: Sink skips are observable, Requirement: Startup rejection is diagnosable, Scenario: A clean sink reports zero, Scenario: Console has no zero-argument config overload, Scenario: Console truncation increments the count, Scenario: Explicit config compiles for every logger (+5 more)

### Community 1594 - "Tasks"
Cohesion: 0.09
Nodes (20): Context, D1: Extract phases without changing call order, D2: Deterministic malformed-request corpus, D3: Receiver-allowlisted `.value()` guard, D4: Static-analysis nits, Decisions, Design, Goals / Non-Goals (+12 more)

### Community 1595 - "Requirement: Worker publishes frames off the hot path"
Cohesion: 0.17
Nodes (11): MODIFIED Requirements, Requirement: Drop count crosses the process boundary, Requirement: Worker publishes frames off the hot path, Scenario: A frame reaches a subscriber, Scenario: Notifications coalesce per batch, Scenario: One drop scan per batch, Scenario: Overflow is reported in the next frame, Scenario: Producer path stays allocation-free (+3 more)

### Community 1596 - "Requirement: Flush drains asynchronously-accepted records"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: Flush drains asynchronously-accepted records, Scenario: A write failure is reported by the next flush, Scenario: Destruction does not lose accepted records, Scenario: Flush on an idle logger succeeds immediately, Scenario: Flush returns after the last record is visible, Scenario: The failure report is cleared, Spec Delta

### Community 1597 - "Requirements"
Cohesion: 0.10
Nodes (19): Purpose, quality/json-out-of-line Specification, Requirement: A public header of any module declares JSON without the parser, Requirement: Inline diagnostic JSON delegates to compiled definitions, Requirement: Progress is tracked by direct carriers, Requirement: The definition is compiled, not moved into a companion header, Requirement: The reachable floor of the approach is recorded, Requirements (+11 more)

### Community 1598 - "Decisions"
Cohesion: 0.14
Nodes (13): Context, D1 — Location and link targets, D2 — Extend the helper with optional extra targets, D3 — Calibrated clock and probe-derived bounds, D4 — Measurement and recording path, D5 — Console rendering and self-verification, D6 — Documentation, Decisions (+5 more)

### Community 1601 - "Requirement: Gauge recording surface"
Cohesion: 0.20
Nodes (9): MODIFIED Requirements, Requirement: Gauge recording surface, Scenario: Addition is defined at the upper range edge, Scenario: Gauge hot-path latency gate, Scenario: Multi-threaded gauge changes are exact, Scenario: Set establishes the observed aggregate, Scenario: Single-threaded gauge operations are exact, Scenario: Subtraction is defined at the lower range edge (+1 more)

### Community 1603 - "Проработать локальное логирование и сбор метрик в canview и logview"
Cohesion: 0.29
Nodes (6): Comments, Контекст, Критерии готовности проработки, Открытые вопросы, Проработать локальное логирование и сбор метрик в canview и logview, Что нужно проработать

### Community 1604 - "Requirement: JSON-lines file sink"
Cohesion: 0.20
Nodes (9): MODIFIED Requirements, Requirement: JSON-lines file sink, Scenario: Batch becomes one JSON line, Scenario: Flush persists pending data, Scenario: JSON strings are escaped, Scenario: Multiple batches append, Scenario: Open and write failures surface, Scenario: State records serialize their value (+1 more)

### Community 1605 - "size_t"
Cohesion: 0.09
Nodes (20): ArgLayout, offsets, scalar_bytes, string_count, string_payload, string_prefix_bytes, string_slot, total (+12 more)

### Community 1606 - "raw_subscriber.cpp"
Cohesion: 0.14
Nodes (11): c_name(), make_node(), make_service_name(), query_service_types(), RawSubscriber::create(), RawSubscriber::operator=(), RawSubscriber::RawSubscriber(), RawSubscriber::receive() (+3 more)

### Community 1607 - "Requirements"
Cohesion: 0.11
Nodes (18): core/log-level Specification, Purpose, Requirement: Compile-time level naming, Requirement: LogLevel JSON serialization, Requirement: LogLevel name parsing, Requirement: Severity catalogue, Requirement: std::formatter for LogLevel, Requirements (+10 more)

### Community 1608 - "Decisions"
Cohesion: 0.12
Nodes (16): Context, D1 — Manifest: one Function Group and per-state startup configurations, D2 — State→process table and transition engine, D3 — Process table and lifecycle states, D4 — Control host in this change, D5 — StateClient protocol and transition results, D6 — Execution dependencies, D7 — Timeouts and failure handling (+8 more)

### Community 1609 - "Decisions"
Cohesion: 0.12
Nodes (16): Context, D10. Migration and rollback, D1. Free-function logging facade, no new public type, D2. Path and level resolution, D3. Global logging settings, D4. Runner thread affinity, D5. CLI command ordering, D6. Suite supervisor integration and fork suspension (+8 more)

### Community 1610 - "ADDED Requirements"
Cohesion: 0.11
Nodes (18): ADDED Requirements, Purpose, Requirement: A vocabulary header declares JSON without the parser, Requirement: ADL and output are unchanged, Requirement: The core library compiles the JSON definitions, Requirement: The JSON-share ceiling follows the measured split, Scenario: Core is a compiled target, Scenario: Coverage sees the new units (+10 more)

### Community 1611 - "Options"
Cohesion: 0.18
Nodes (11): apply_string_option(), is_string_option(), main(), Options, config, machine, manifest_sha256, run_dir (+3 more)

### Community 1612 - "Decisions"
Cohesion: 0.20
Nodes (9): Baseline cleared, not baseline-filtered, Bypass is explicit and rechecked, Context, `core.hooksPath`, not copied files, Coverage is a separate ladder tier, Decisions, Design, Hooks call one shared runner (+1 more)

### Community 1613 - "Approach"
Cohesion: 0.18
Nodes (10): Approach, Context, core/thread-management, design: refactor-high-complexity-functions, Key Decisions, Open Questions, Risks and Mitigations, runner/app-suite (+2 more)

### Community 1614 - "Спецификация требований к модулю Execution Manager (EM)"
Cohesion: 0.22
Nodes (8): 1. Введение и область применения, 2. Управление жизненным циклом процессов (Process Lifecycle Management), 3. Управление состояниями системы (State Management), 4. Управление ресурсами и безопасность (Resource & Security Management), 5. Взаимодействие «Клиент-Сервер» (Execution Client API), 6. Конфигурация (Manifest Requirements), 7. Взаимодействие со средой выполнения и ОС (Runtime Environment), Спецификация требований к модулю Execution Manager (EM)

### Community 1615 - "Tasks"
Cohesion: 0.22
Nodes (8): 1. Clang `-Werror` cleanliness, 2. Install and export, 3. Packaging smoke test, 4. CI, 5. Documentation, 6. Verification, Tasks, Workflow follow-up

### Community 1616 - "CompileCommandModeTest"
Cohesion: 0.14
Nodes (4): CompileCommandModeTest, ValidateFixture, ValidateScriptTest, write_stubs()

### Community 1617 - "SpanFrame"
Cohesion: 0.02
Nodes (109): Configuration, Deferred, Running, Snapshot format, Trace Daemon (`nexigen-traced`), Trigger and shutdown, SpanFrame, app_id (+101 more)

### Community 1618 - "ADDED Requirements"
Cohesion: 0.29
Nodes (7): ADDED Requirements, Requirement: CANopen state is bounded, Requirement: EMCY frames are decoded, Scenario: EDS budget, Scenario: EMCY, Scenario: SDO buffer, Scenario: SYNC is not EMCY

### Community 1619 - "worker_thread_test.cpp"
Cohesion: 0.07
Nodes (37): BasicBody, count, ran, seen, seen_out, BlockingBody, ran, CvBody (+29 more)

### Community 1620 - "Requirement: Multi-publisher sequence tracking"
Cohesion: 0.22
Nodes (8): ADDED Requirements, Requirement: Multi-publisher sequence tracking, Scenario: Gaps stay per publisher, Scenario: Interleaved publishers do not restart, Scenario: New publisher establishes its own baseline, Scenario: One publisher restarts, Scenario: Single-publisher channel is unchanged, Spec Delta

### Community 1621 - "Requirements"
Cohesion: 0.29
Nodes (6): hw/can/canopen-viewer Specification, Purpose, Requirement: EMCY frames are decoded, Requirements, Scenario: EMCY, Scenario: SYNC is not EMCY

### Community 1622 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1623 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. File benchmark and compile-time guard, 2. Console benchmark, 3. Iceoryx2 benchmark, 4. Batch-size decision and documentation, 5. Integration verification, Tasks, Workflow follow-up

### Community 1624 - "Status"
Cohesion: 0.09
Nodes (16): BackgroundPoolPolicy, CapturingMetricPolicy, CapturingMetricSink, capacity, count, records, ComponentTrackingPolicy, EmplaceEdgePolicy (+8 more)

### Community 1626 - "manifest_accessor.cpp"
Cohesion: 0.12
Nodes (26): array_json(), decode_entities(), decode_entity(), decode_numeric_entity(), is_array_key(), is_bool_key(), is_numeric_key(), is_space() (+18 more)

### Community 1627 - "Requirements"
Cohesion: 0.10
Nodes (20): diagnostics/stopwatch Specification, Purpose, Requirement: Hot path performs zero allocation and meets latency budgets, Requirement: Sampled from the nexigen chrono clock domain, Requirement: Stopwatch diagnostic rendering, Requirement: Stopwatch state machine with accumulated intervals, Requirements, Scenario: Default construction uses the raw monotonic clock (+12 more)

### Community 1629 - "ADDED Requirements"
Cohesion: 0.09
Nodes (21): ADDED Requirements, Purpose, Requirement: Alive supervision, Requirement: Babbling idiot protection, Requirement: Core isolation, Requirement: Deadline supervision, Requirement: Logical supervision, Requirement: Status aggregation (+13 more)

### Community 1630 - "can_heartbeat_smoke.sh"
Cohesion: 0.60
Nodes (3): can_heartbeat_smoke.sh script, wait_for_heartbeats(), wait_for_log()

### Community 1631 - "Tasks"
Cohesion: 0.11
Nodes (16): Context, Design, Future work: derive PHM manifest `service_name` from `app_id`, Future work: run-scoping of channel names (`run_id` / `suite_id`), Goals / Non-Goals, Migration Plan, Open Questions, Risks / Trade-offs (+8 more)

### Community 1632 - "MODIFIED Requirements"
Cohesion: 0.08
Nodes (25): MODIFIED Requirements, Requirement: Infrastructure exposes logger, metric and tracer factories, Requirement: Initialization follows a fixed order, Requirement: Runnable minimal infrastructure example, Requirement: Shutdown is idempotent and flushes in order, Requirement: Stateless infrastructure policy, Scenario: Chrono access exposes the clock service, Scenario: Components outlive the providers (+17 more)

### Community 1633 - "DrainWindow"
Cohesion: 0.12
Nodes (10): BenchCore, BenchLogger, DrainSink, window_, DrainWindow, capacity, count, samples (+2 more)

### Community 1634 - "ChannelConfig"
Cohesion: 0.11
Nodes (12): ChannelConfig, default_timestamp_domain, history_size, max_consumers, max_publishers, max_supported_consumers, queue_size, std::formatter<nexigen::com::ChannelConfig> (+4 more)

### Community 1636 - "Decisions"
Cohesion: 0.13
Nodes (14): Context, D1. Product-only denominator, D2. Single ownership by path, D3. Strict and effective scores, floor on strict, D4. TSV schema v2, D5. Self-test before the first real run, D6. Floors follow the reproducible baseline, D7. Survivor triage by cluster, behavior-asserting tests (+6 more)

### Community 1638 - "Args"
Cohesion: 0.17
Nodes (13): Что значит «записать лог», Args, duration, root_mode, scenario, configured_command_result(), main(), parse_args() (+5 more)

### Community 1639 - "ADDED Requirements"
Cohesion: 0.12
Nodes (15): ADDED Requirements, Purpose, Requirement: Checkpoint reporting, Requirement: Function Group state read, Requirement: Health status reporting, Requirement: Supervised entity configuration, Requirement: Supervised entity diagnostics, Scenario: Application observes SafeState (+7 more)

### Community 1640 - "Requirement: Function-Group-port authorization"
Cohesion: 0.15
Nodes (12): exec/state-client-access-control Specification, Purpose, Requirement: Function-Group-port authorization, Requirement: Requester identity in StateCommand, Requirement: State Manager propagates the requester, Requirements, Scenario: Authorized requester switches a group, Scenario: Command round-trips the requester (+4 more)

### Community 1641 - "Requirement: Installable header and library tree"
Cohesion: 0.11
Nodes (17): packaging Specification, Purpose, Requirement: Command-line tools install when built, Requirement: Exported CMake package, Requirement: Installable header and library tree, Requirement: Transitive dependency discovery, Requirements, Scenario: Archives are installed (+9 more)

### Community 1645 - "ADDED Requirements"
Cohesion: 0.09
Nodes (22): ADDED Requirements, Purpose, Requirement: A module may be reorganized inside its rank, Requirement: Every header is owned by exactly one target, Requirement: The build system is defined per module, Requirement: The install surface is the public file sets, Requirement: The link check uses the owning target, Scenario: A doubly owned header fails (+14 more)

### Community 1646 - "can_fault_seed_smoke.sh"
Cohesion: 0.48
Nodes (5): run_once(), can_fault_seed_smoke.sh script, wait_for_fault_quiescence(), wait_for_log(), wait_for_monitor_record()

### Community 1647 - "Design"
Cohesion: 0.18
Nodes (10): Context, D1 — Inline stateless policy, D2 — Direct main, default settings, D3 — Demonstrate all three paths, D4 — Failure visibility, Decisions, Design, Goals / Non-Goals (+2 more)

### Community 1648 - "Requirement: TracerProviderConfig reads the background pool safely"
Cohesion: 0.22
Nodes (8): ADDED Requirements, REMOVED Requirements, Requirement: TracerProviderConfig deserialization uses safe nlohmann accessors, Requirement: TracerProviderConfig reads the background pool safely, Scenario: Background CPU array sets the pool, Scenario: Legacy core_mask is ignored, Scenario: Out-of-range poll interval is clamped, Spec Delta

### Community 1649 - "Proposal"
Cohesion: 0.22
Nodes (8): Capabilities, Dependency, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1650 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1651 - "resolve_config"
Cohesion: 0.30
Nodes (9): create_model(), import_offline(), main(), make_ui_options(), parse_options(), persist_config(), resolve_config(), resolve_config_path() (+1 more)

### Community 1652 - "CanTimestampSource"
Cohesion: 0.12
Nodes (14): CanTimestampSource, DriverFallback, Hardware, Simulated, Entry, name, value, EnumTraits<nexigen::wire::can::CanTimestampSource> (+6 more)

### Community 1653 - "Requirements"
Cohesion: 0.07
Nodes (27): Purpose, quality/target-ownership Specification, Requirement: A module may be reorganized inside its rank, Requirement: A module may expose ordered sub-area targets inside its rank, Requirement: Every header is owned by exactly one target, Requirement: The build system is defined per module, Requirement: The install surface is the public file sets, Requirement: The link check uses the owning target (+19 more)

### Community 1654 - "Requirement: SpanRecord deserialization delegates to substructure helpers"
Cohesion: 0.18
Nodes (10): MODIFIED Requirements, Requirement: SpanRecord deserialization delegates to substructure helpers, Scenario: Attribute array helper clears stale slots when a reset is declared, Scenario: Attribute array helper preserves an empty-key attribute, Scenario: Attribute array helper respects the maximum, Scenario: Attribute array helper skips malformed elements, Scenario: Header helper parses timing fields, Scenario: Location helper interns file and function strings (+2 more)

### Community 1655 - "TelemetryCore"
Cohesion: 0.08
Nodes (34): Хранилище переживает shutdown, Storage survives shutdown, Requirement: Runnable minimal telemetry core example, Requirement: TelemetryCore exposes logger, metric and tracer factories, Scenario: Chrono access exposes the clock service, Scenario: Chrono access requires successful initialization, Scenario: Control plane is closed after shutdown, Scenario: Example exercises logging, metrics and tracing (+26 more)

### Community 1656 - "stream_entry.cpp"
Cohesion: 0.33
Nodes (9): StreamEntry::to_string(), from_json(), read_bitstream(), read_bool_field(), read_codec(), read_kind(), read_string_field(), read_uint_field() (+1 more)

### Community 1657 - "Requirement: Composite exposes aggregated diagnostics"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: Composite exposes aggregated diagnostics, Scenario: Drops sum across members, Scenario: Empty and Null composites report zero, Scenario: Members without snapshots are rejected at compile time, Scenario: Pending records sum across members, Spec Delta

### Community 1658 - "SignalWatcher::start_erased"
Cohesion: 0.24
Nodes (4): D1. App — compiled supervision/monitor-style declaration surfaces, load_telemetry_core_settings(), SignalWatcher::start_erased(), TelemetryCoreRuntime::attach_time_base()

### Community 1659 - "SequenceOutcome"
Cohesion: 0.10
Nodes (18): Entry, name, value, EnumTraits<nexigen::canview::SequenceOutcome>, entries, from_string(), SequenceObservation, lost_before (+10 more)

### Community 1660 - "ADDED Requirements"
Cohesion: 0.11
Nodes (17): ADDED Requirements, Purpose, Requirement: A viewer keeps only its own behavior, Requirement: Duplication is checked, Requirement: Files identical across viewers exist only in the shared layer, Requirement: The viewer layer has a GUI-free core and a GUI-only part, Scenario: A copied file fails the check, Scenario: A new viewer follows the recipe (+9 more)

### Community 1662 - "Requirement: Hardware tool glue is scored separately from tools"
Cohesion: 0.20
Nodes (9): ADDED Requirements, Requirement: Hardware tool glue is scored separately from tools, Requirement: Tool entry-point tests contribute to coverage, Scenario: A new bucket requires a ratchet row, Scenario: Coverable tools keep their own floor, Scenario: Daemon entry-point tests run under coverage, Scenario: Hardware glue is isolated, Scenario: Hardware-only tests stay declared (+1 more)

### Community 1663 - "ADDED Requirements"
Cohesion: 0.11
Nodes (18): ADDED Requirements, Purpose, Requirement: Application exposes supervision reporting, Requirement: Explicit settings override the convention, Requirement: Supervision channel names are derived by convention, Requirement: Supervision construction is cold path only, Requirement: Supervision handles are constructed once and fail-fast, Scenario: A channel failure fails create (+10 more)

### Community 1664 - "Requirement: Startup splash"
Cohesion: 0.29
Nodes (7): Requirement: Startup splash, Scenario: Capture is not delayed by the splash, Scenario: High-DPI aspect ratio, Scenario: Splash image failure, Scenario: Splash is non-interactive, Scenario: Splash precedes the workspace, Scenario: Test modes skip the splash

### Community 1665 - "Requirement: PHM fault-event interface"
Cohesion: 0.12
Nodes (15): Purpose, Requirement: PHM fault-event interface, Requirement: Recovery acknowledgement event, Requirement: Recovery diagnostics, Requirements, Scenario: Accepted is sent after actuation, Scenario: Every notification is answered, Scenario: Fault event drives SafeState (+7 more)

### Community 1666 - "Proposal"
Cohesion: 0.22
Nodes (8): Capabilities, Impact, Modified Capabilities, New Capabilities, Non-Goals, Proposal, What Changes, Why

### Community 1667 - "quickstart_recorder_smoke.sh"
Cohesion: 0.60
Nodes (3): quickstart_recorder_smoke.sh script, wait_for_process_service(), wait_for_session()

### Community 1668 - "Decisions"
Cohesion: 0.15
Nodes (12): Context, D1 — One binary, role and timing via environment (not CLI tokens), D2 — Settings via `--global-settings <instance_dir>/settings`, D3 — Three-role manifest with concrete timings, D5 — Exit path per role, D6 — Script-generated manifest (no machine-specific absolute paths), D7 — No new concurrent/atomic component, Decisions (+4 more)

### Community 1670 - "manifest_accessor_test.cpp"
Cohesion: 0.42
Nodes (13): machine_load_fails(), main(), remove_tree(), suite_load_fails(), temp_dir(), test_arxml_rich_document(), test_detect(), test_json_and_read_errors() (+5 more)

### Community 1671 - "Requirements"
Cohesion: 0.11
Nodes (18): app/supervision Specification, Purpose, Requirement: Application exposes supervision reporting, Requirement: Explicit settings override the convention, Requirement: Supervision channel names are derived by convention, Requirement: Supervision construction is cold path only, Requirement: Supervision handles are constructed once and fail-fast, Requirements (+10 more)

### Community 1673 - "Requirement: Runnable minimal infrastructure example"
Cohesion: 0.20
Nodes (9): ADDED Requirements, REMOVED Requirements, Requirement: Runnable application lifecycle example, Requirement: Runnable minimal infrastructure example, Scenario: Example exercises logging, metrics and tracing, Scenario: Example reports failures, Scenario: Example stops and flushes, Scenario: Example uses a direct main flow (+1 more)

### Community 1674 - "architecture_facts_integration_test.py"
Cohesion: 0.25
Nodes (8): ArchitectureFactsIntegrationTest, copy_repo(), _ignore(), init_git(), run_change_facts(), show_facts(), stale_facts_document(), write_expected_facts()

### Community 1675 - "Proposal"
Cohesion: 0.22
Nodes (8): Capabilities, Impact, Modified Capabilities, New Capabilities, Non-Goals, Proposal, What Changes, Why

### Community 1676 - "Requirement: Daemon opens the log service with the shared capacity options"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: Daemon opens the log service with the shared capacity options, Scenario: Daemon installs the shared service shape, Scenario: Incompatible live service is rejected, Scenario: Late subscriber sees the same depth, Spec Delta

### Community 1677 - "Requirement: Drop reporting moves to snapshots"
Cohesion: 0.25
Nodes (7): MODIFIED Requirements, Requirement: Drop reporting moves to snapshots, Scenario: A summary does not shrink the public totals, Scenario: DroppedStats formats and serializes every cause, Scenario: Silent drop is still auditable, Scenario: Throttled drops are auditable, Spec Delta

### Community 1678 - "Proposal"
Cohesion: 0.22
Nodes (8): Capabilities, Impact, Modified Capabilities, New Capabilities, Non-Goals, Proposal, What Changes, Why

### Community 1679 - "Requirement: Function-Group-port authorization"
Cohesion: 0.17
Nodes (11): ADDED Requirements, Requirement: Function-Group-port authorization, Requirement: Requester identity in StateCommand, Requirement: State Manager propagates the requester, Scenario: Authorized requester switches a group, Scenario: Command round-trips the requester, Scenario: Empty mapping keeps compatibility, Scenario: Internal MachineFG request names the SM (+3 more)

### Community 1680 - "Requirement: Composite aggregates diagnostic snapshots"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: Composite aggregates diagnostic snapshots, Scenario: Diagnostics use the first non-empty member, Scenario: Empty and Null composites report zero and empty, Scenario: Missing snapshots reject only the aggregate, Scenario: Skip counts sum across members, Spec Delta

### Community 1681 - "Requirement: Per-shard token-bucket rate limiter"
Cohesion: 0.25
Nodes (7): MODIFIED Requirements, Requirement: Per-shard token-bucket rate limiter, Scenario: Messages at or above bypass_min_level always pass, Scenario: Rate limiting is wait-free, Scenario: Throttled records are counted, Scenario: Unreported throttled count survives slot adoption, Spec Delta

### Community 1682 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1683 - "mcap_output_test.cpp"
Cohesion: 0.40
Nodes (9): main(), remove_tree(), test_create_and_verify(), test_create_failure(), test_move_assignment(), test_moved_from_guards(), test_verify_failures(), test_write_error_latches() (+1 more)

### Community 1685 - "Requirement: Active documentation is checked for link and path drift"
Cohesion: 0.11
Nodes (17): MODIFIED Requirements, Requirement: Active documentation is checked for link and path drift, Requirement: Forbidden legacy tokens fail outside a narrow allowlist, Requirement: The gate integrates with static quality checks and fixtures, Scenario: Article drift is in scope, Scenario: Broken local Markdown link fails, Scenario: Clean active documentation passes, Scenario: Fixture tests cover failure and success paths (+9 more)

### Community 1687 - "execution_time_budgets_test.cpp"
Cohesion: 0.14
Nodes (29): contains(), count_occurrences(), cpu_group(), delegated_cgroup_base(), heap_in_use(), main(), make_marking_control_host(), make_recording_sink() (+21 more)

### Community 1690 - "CliOptions"
Cohesion: 0.13
Nodes (14): CliOptions, config_given, config_path, help, session, session_given, stream, stream_given (+6 more)

### Community 1691 - "Requirements"
Cohesion: 0.10
Nodes (20): exec/subareas Specification, Purpose, Requirement: `exec` public surface and behavior are preserved, Requirement: `exec` splits into ordered sub-area targets inside one module, Requirement: `ExecutionStateTracker` definitions are compiled out of line, Requirement: Large exec units are split along their phase seams, Requirement: Sub-area target links are acyclic and mechanically checked, Requirements (+12 more)

### Community 1693 - "ADDED Requirements"
Cohesion: 0.12
Nodes (16): ADDED Requirements, Purpose, Requirement: Decoding behavior is unchanged, Requirement: Decoding belongs to the canopen module, Requirement: The decode path is tested headless, Requirement: The viewer keeps only presentation and its own history, Scenario: Coverage sees the moved lines, Scenario: Decode tests run without a viewer (+8 more)

### Community 1694 - "sys"
Cohesion: 0.12
Nodes (4): generate_svg_line_chart(), main(), ProjectAnalyzer, SessionAnalyzer

### Community 1695 - "Requirements"
Cohesion: 0.12
Nodes (16): canopen/decoders Specification, Purpose, Requirement: Decoding behavior is unchanged, Requirement: Decoding belongs to the canopen module, Requirement: The decode path is tested headless, Requirement: The viewer keeps only presentation and its own history, Requirements, Scenario: Coverage sees the moved lines (+8 more)

### Community 1696 - "Design"
Cohesion: 0.25
Nodes (7): Context, Decisions, Design, Goals / Non-Goals, Migration Plan, Open Questions, Risks / Trade-offs

### Community 1698 - "Requirement: Calibration gates issuance"
Cohesion: 0.29
Nodes (6): MODIFIED Requirements, Requirement: Calibration gates issuance, Scenario: Calibration failure is surfaced and retrievable, Scenario: Issuance before prepare is rejected, Scenario: Prepared provider issues calibrated sources, Spec Delta

### Community 1699 - "Tasks"
Cohesion: 0.22
Nodes (8): 1. Hook scripts, 2. Installer, 3. Coverage ladder, 4. Clear the baseline, 5. Documentation, 6. Verification, 7. Re-calibrate the floors, Tasks

### Community 1701 - "ADDED Requirements"
Cohesion: 0.17
Nodes (11): ADDED Requirements, Requirement: ErrorCode JSON serialization, Requirement: ErrorCode name parsing, Requirement: std::formatter for ErrorCode, Scenario: Bogus name is rejected, Scenario: Error code formats by name, Scenario: Error code formats inside a log call, Scenario: Every enumerator name parses (+3 more)

### Community 1702 - "Requirement: SpanRecord deserialization delegates to substructure helpers"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: SpanRecord deserialization delegates to substructure helpers, Scenario: Attribute array helper preserves an empty-key attribute, Scenario: Attribute array helper respects the maximum, Scenario: Attribute array helper skips malformed elements, Scenario: Header helper parses timing fields, Scenario: Location helper interns file and function strings, Spec Delta

### Community 1706 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1707 - "ADR 0034 — Out-of-line JSON wave 3: hw, recorder, logging, hub, phm, contracts"
Cohesion: 0.12
Nodes (15): ADR 0034 — Out-of-line JSON wave 3: hw, recorder, logging, hub, phm, contracts, Baseline, Consequences, D1. `contracts` becomes one `STATIC` library, D2. Order: `contracts`, `hw`, then the rest, D3. One coverage row for `contracts`, enforced in both builds, D4. The unlock is verified, not assumed, Decision (+7 more)

### Community 1708 - "Decisions"
Cohesion: 0.14
Nodes (13): Concurrency / memory layout, Context, D1 — Placement: `nexigen::core::affinity` (named sub-namespace, flat header), D2 — Header-only inline; INTERFACE wiring for `_GNU_SOURCE` + Threads, D3 — Shims: declaration headers become forward-only aliases, D4 — Contract parity (moved verbatim), D5 — Runner flavor stays in runner, D6 — Tests (+5 more)

### Community 1709 - "image"
Cohesion: 0.21
Nodes (12): container, container, image, options, container, container, container, if (+4 more)

### Community 1710 - "Requirement: Auto-scroll follows latest by default"
Cohesion: 0.33
Nodes (6): Requirement: Auto-scroll follows latest by default, Scenario: Manual scrolling disables auto-scroll, Scenario: New view follows the tail, Scenario: Operator disables auto-scroll, Scenario: Pause preserves the toggle, Scenario: Toggle back on

### Community 1711 - "Requirement: First and last message navigation"
Cohesion: 0.33
Nodes (6): Requirement: First and last message navigation, Scenario: First message, Scenario: Last message with auto-scroll off, Scenario: Last message with auto-scroll on, Scenario: Navigation respects filters and empty views, Scenario: Paused view navigation

### Community 1712 - "Requirement: UI scales for high-DPI displays"
Cohesion: 0.33
Nodes (6): Requirement: UI scales for high-DPI displays, Scenario: Automatic scale on a high-DPI display, Scenario: Explicit 4K scale, Scenario: Headless mode is unaffected, Scenario: Invalid scale is rejected, Scenario: Scale is visible in diagnostics

### Community 1714 - "Requirement: Shutdown drain and flush barrier"
Cohesion: 0.20
Nodes (9): MODIFIED Requirements, Requirement: Shutdown drain and flush barrier, Scenario: Dead handles report NotInitialized, Scenario: Destruction does not lose accepted records, Scenario: Flush fails fast after the consumer stops, Scenario: Flush waits for durability, Scenario: Quiesced provider is not drained again, Scenario: Repeated initialization notices a dead consumer (+1 more)

### Community 1715 - "`can_fault_seed_smoke` падает по таймауту в конфигурации TSan"
Cohesion: 0.25
Nodes (7): `can_fault_seed_smoke` падает по таймауту в конфигурации TSan, Воспроизведение, Комментарии, Причина, Проблема, Проверка, Решение

### Community 1716 - "ADDED Requirements"
Cohesion: 0.14
Nodes (13): ADDED Requirements, Purpose, Requirement: Pinning the calling thread by core mask, Requirement: Querying the calling thread's affinity, Requirement: Single implementation behind module shims, Scenario: Audit finds one implementation and four forwarders, Scenario: Each thread pins only itself, Scenario: Existing call sites and suites unchanged (+5 more)

### Community 1719 - "Decisions"
Cohesion: 0.14
Nodes (13): Context, D1: Bound the barrier with per-shard producer positions, D2: Serialize flush callers with a control-plane mutex, D3: Wake mechanism, D4: Worker loop, D5: Status and summary ownership, D6: Tests, Decisions (+5 more)

### Community 1720 - "Requirement: SpanRecord deserialization delegates to substructure helpers"
Cohesion: 0.20
Nodes (9): MODIFIED Requirements, Requirement: SpanRecord deserialization delegates to substructure helpers, Scenario: Attribute array helper preserves an empty-key attribute, Scenario: Attribute array helper respects the maximum, Scenario: Attribute array helper skips malformed elements, Scenario: Header helper parses timing fields, Scenario: Location helper interns file and function strings, Scenario: Location intern overflow is counted (+1 more)

### Community 1723 - "E2eServer"
Cohesion: 0.14
Nodes (7): E2eServer, config_, inner_, next_counter_, receiver_, std::formatter<nexigen::com::E2eServer<Req, Resp>>, to_string()

### Community 1724 - "Decision"
Cohesion: 0.17
Nodes (11): ADR 0016 — JSON-free core vocabulary and the listed-header gate, Break the cycle and free `serialization_mandate.hpp`, Consequences, Context, Decision, `error_code.hpp` owns the vocabulary; `result.hpp` is the umbrella, Installed package, Measurements (+3 more)

### Community 1725 - "Requirement: Legacy affinity does not implicitly pin the file writer"
Cohesion: 0.33
Nodes (5): ADDED Requirements, Requirement: Legacy affinity does not implicitly pin the file writer, Scenario: Canonical worker spec still pins the file writer, Scenario: Legacy affinity is ignored by the file writer, Spec Delta

### Community 1726 - "LongLineConsoleSink"
Cohesion: 0.16
Nodes (5): from_json(), to_json(), LongLineConsoleSink, long_function, sink

### Community 1727 - "Design"
Cohesion: 0.15
Nodes (12): Context, D1. `contracts` becomes one `STATIC` library, with no COM unit, D2. Order: `contracts` first, then `hw`, then the rest, D3. A coverage row for `contracts`, D4. The unlock is verified, not assumed, D5. Ceilings from the measurement, Decisions, Design (+4 more)

### Community 1728 - "Decision"
Cohesion: 0.17
Nodes (11): ADR 0069: Scenario traceability wave 3 — four more capabilities bound truthfully and staged module floors raised, Alternatives rejected, Baseline, Context, D1. Truthful binding protocol, D2. Ratchet rows and map regeneration, D3. Documentation sync, D4. Truthful-evidence notes (+3 more)

### Community 1729 - "Requirement: CPU-pinned background consumer"
Cohesion: 0.14
Nodes (13): MODIFIED Requirements, Purpose, Requirement: CPU-pinned background consumer, Requirement: Provider serialization surfaces, Scenario: Handles and snapshots render diagnostics, Scenario: Idle consumer wake-ups are bounded by the ceiling, Scenario: Live provider objects are not deserializable, Scenario: Per-shard FIFO and fair drain hold (+5 more)

### Community 1730 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1731 - "Requirement: Checkpoint claim channel"
Cohesion: 0.11
Nodes (18): phm/identity Specification, Purpose, Requirement: Checkpoint claim channel, Requirement: Checkpoint gating, Requirement: Claim verification through /proc, Requirement: Security event channel, Requirements, Scenario: A claim reaches the daemon (+10 more)

### Community 1732 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1733 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1734 - "Requirement: Worker publishes frames off the hot path"
Cohesion: 0.25
Nodes (7): MODIFIED Requirements, Requirement: Worker publishes frames off the hot path, Scenario: A frame reaches a subscriber, Scenario: Producer path stays allocation-free, Scenario: Publication works with zero subscribers, Scenario: Publish failure is reported by the next flush, Spec Delta

### Community 1736 - "Sha256"
Cohesion: 0.19
Nodes (8): load_be32(), rotr(), Sha256, buffer_, buffer_len_, state_, total_len_, store_be32()

### Community 1737 - "DeltaMode"
Cohesion: 0.12
Nodes (14): DeltaMode, FromT0, PerCanId, PreviousVisible, Entry, name, value, EnumTraits<nexigen::canview::DeltaMode> (+6 more)

### Community 1738 - "build"
Cohesion: 0.32
Nodes (8): is_valid_channel_name(), validate_channel_name(), build(), rx_service(), status_service(), tx_service(), vbus_rx_service(), vbus_tx_service()

### Community 1739 - "parse_expected_facts"
Cohesion: 0.11
Nodes (16): Unreleased — enforce-change-closure, parse_expected_facts(), ADR 0071: Archive facts enforced by the normal static gate, Consequences, Context, D1. Scan archived changes in the default gate, D2. Reuse amendment validation, do not duplicate it, D3. Gates, documentation and tests (+8 more)

### Community 1740 - "ADDED Requirements"
Cohesion: 0.12
Nodes (16): ADDED Requirements, Purpose, Requirement: A public header of any module declares JSON without the parser, Requirement: Progress is tracked by direct carriers, Requirement: The definition is compiled, not moved into a companion header, Requirement: The reachable floor of the approach is recorded, Scenario: A converted header leaves the direct carrier set, Scenario: A header-only module becomes compiled (+8 more)

### Community 1741 - "Спецификация требований к демону Platform Health Management (PHM)"
Cohesion: 0.22
Nodes (8): 1. Введение и область применения, 2. Мониторинг выполнения (Supervision Core), 3. Сбор и обработка локальных сбоев (Health Channel Management), 4. Стратегии восстановления и интеграция с EM (Recovery Actions), 5. Инфраструктурные требования и транспорт iceoryx2 (Infrastructure & IPC), 6. Конфигурация (Configuration Manifest), 7. Взаимодействие со средой выполнения и ОС (Runtime Environment), Спецификация требований к демону Platform Health Management (PHM)

### Community 1742 - "regenerate-rus-docs.py"
Cohesion: 0.05
Nodes (30): analyze_file(), command_for(), load_entries(), main(), parse_findings(), run(), self_test(), components() (+22 more)

### Community 1743 - "Requirement: Application configures its background threads from the pool"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: Application configures its background threads from the pool, Scenario: Background threads stay on the time-sharing scheduler, Scenario: Empty pool requests no placement, Scenario: Every background thread inherits the pool, Scenario: The run thread is unaffected, Spec Delta

### Community 1744 - "VideoFrameRef"
Cohesion: 0.18
Nodes (11): VideoFrameRef, capture_mono_ns, codec, frame_flags, height, reserved, stride, vid_crc32c (+3 more)

### Community 1745 - "Requirement: Flush failures are bounded and diagnosable"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: Flush failures are bounded and diagnosable, Scenario: A busy caller is bounded by its deadline, Scenario: A newer barrier supersedes an abandoned target, Scenario: Sink failure is named, Scenario: Timeout is reported and then cleared, Spec Delta

### Community 1746 - "with"
Cohesion: 0.15
Nodes (13): openspec, name, runs-on, steps, timeout-minutes, with, fetch-depth, if-no-files-found (+5 more)

### Community 1747 - "Design"
Cohesion: 0.18
Nodes (10): 1. Validator decomposition, 2. Reuse the existing `read_log_level` pattern, 3. Keep helpers internal, 4. Test through `load_suite_manifest`, Context, Decisions, Design, Goals / Non-Goals (+2 more)

### Community 1748 - "Design"
Cohesion: 0.25
Nodes (7): Context, D1 — Derive service names from `NEXIGEN_RUN_ID`, D2 — Producers own a `com::SchemaPublisher`, Decisions, Design, Goals / Non-Goals, Risks / Trade-offs

### Community 1749 - "Counter"
Cohesion: 0.11
Nodes (7): Counter, storage_, CounterStorage<ConcurrencyPolicy::SingleThreaded, Reset>, cell_, MeterPasskey, std::formatter<nexigen::metrics::Counter<Concurrency, Access, Reset>>, to_string()

### Community 1750 - "Requirement: Dockable three-zone layout"
Cohesion: 0.40
Nodes (5): Requirement: Dockable three-zone layout, Scenario: Layout is restored, Scenario: Panes dock and undock, Scenario: Several Log windows are visible together, Scenario: Several Log windows share a dock node

### Community 1751 - "Requirement: Inspector shows one record"
Cohesion: 0.40
Nodes (5): Requirement: Inspector shows one record, Scenario: Copy, Scenario: Focus changes the inspector, Scenario: Possible truncation, Scenario: Select a record

### Community 1752 - "SyncError"
Cohesion: 0.05
Nodes (42): Entry, name, value, EnumTraits<nexigen::synchro::SyncErrorKind>, entries, from_string(), SyncErrorKind, Clock (+34 more)

### Community 1753 - "Requirement: Row text is copyable"
Cohesion: 0.40
Nodes (5): Requirement: Row text is copyable, Scenario: Copy full record from the context menu, Scenario: Copy message from the context menu, Scenario: Ctrl+C copies the hovered row, Scenario: Fallback to the selected row

### Community 1758 - "Tasks"
Cohesion: 0.40
Nodes (4): 1. Unify the worker-thread mapping, 2. Verification, Tasks, Workflow follow-up

### Community 1759 - "Tasks"
Cohesion: 0.29
Nodes (6): 1. Extract the barrier helpers, 2. Extract the drain, idle and shutdown helpers, 3. Rewire run_loop, 4. Verification, Tasks, Workflow follow-up

### Community 1761 - "Design"
Cohesion: 0.20
Nodes (9): Context, D1 — 8.2 is a measurement first, a fix only on failure, D2 — 13.2 parity is local-first, CI-confirmed, Decisions, Design, Goals / Non-Goals, Open Questions, Risks / Trade-offs (+1 more)

### Community 1763 - "load_logging_settings"
Cohesion: 0.04
Nodes (50): fail(), main(), write_file(), Context, D1 — New module and dependency direction, D2 — CRTP contract and member order, D3 — Initialization order and rollback, D4 — Stop flag, run loop and atomics (+42 more)

### Community 1764 - "Decisions"
Cohesion: 0.14
Nodes (13): Context, D1: Shared fixed-text helper, D2: Reuse the core settings vocabulary, D3: Optional observer on the shared full-write loop, D4: One sanitizer definition for logging tests, D5: Docs/spec sync, D6: Tests, Decisions (+5 more)

### Community 1765 - "ADDED Requirements"
Cohesion: 0.04
Nodes (50): ADDED Requirements, Purpose, Requirement: Byte-verbatim frame storage, Requirement: Collector configuration serialization, Requirement: Event channel capture, Requirement: Export compatibility, Requirement: Instrumentation counters are recorded as metrics, Requirement: Loss becomes a gap record (+42 more)

### Community 1766 - "clean.sh"
Cohesion: 0.35
Nodes (10): age_days(), clean_builds(), clean_gcov(), clean_junk(), free_kb(), is_kept(), remove_path(), clean.sh script (+2 more)

### Community 1768 - "Proposal"
Cohesion: 0.22
Nodes (8): Capabilities, Impact, Modified Capabilities, New Capabilities, Non-Goals, Proposal, What Changes, Why

### Community 1769 - "ADDED Requirements"
Cohesion: 0.13
Nodes (14): ADDED Requirements, Purpose, Requirement: Hot-path vocabulary headers are JSON-free, Requirement: The JSON-free property is listed and checked, Requirement: The serialization mandate header does not include the result header, Scenario: A clean listed header passes, Scenario: A hot-path header includes the light vocabulary, Scenario: A hot-path header is on the list (+6 more)

### Community 1771 - "Requirement: View tabs have editable titles"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: View tabs have editable titles, Scenario: Clone with a custom title, Scenario: Empty title is rejected, Scenario: Rename keeps view state and docking, Scenario: Same-named clones stay distinct, Spec Delta

### Community 1772 - "Requirement: Level and application colors"
Cohesion: 0.50
Nodes (4): Requirement: Level and application colors, Scenario: Default level colors, Scenario: New application gets a color, Scenario: Reset colors

### Community 1773 - "Requirement: Minimap marks severity and bookmarks"
Cohesion: 0.50
Nodes (4): Requirement: Minimap marks severity and bookmarks, Scenario: Bookmarks are visible, Scenario: Errors are visible, Scenario: Minimap follows the buffer

### Community 1774 - "Requirement: Toolbar reports state"
Cohesion: 0.50
Nodes (4): Requirement: Toolbar reports state, Scenario: Counters, Scenario: ECO badge, Scenario: Pause badge

### Community 1777 - "Proposal"
Cohesion: 0.22
Nodes (8): Capabilities, Impact, Modified Capabilities, New Capabilities, Non-Goals, Proposal, What Changes, Why

### Community 1778 - "D1. Truthful wave-2 bindings"
Cohesion: 0.09
Nodes (19): D1. Truthful wave-2 bindings, test_com_mutation_event_limits(), test_producer_loss_total(), test_subscriber_counts_gap_three(), receive_any_pod_header(), receive_any_pod_payload(), receive_pod_header(), receive_pod_payload() (+11 more)

### Community 1779 - "Requirement: Table rows have unique interaction identity"
Cohesion: 0.67
Nodes (3): Requirement: Table rows have unique interaction identity, Scenario: Hovering visible rows is conflict-free, Scenario: Selection survives unique row identities

### Community 1780 - "Requirement: The table is virtualized"
Cohesion: 0.67
Nodes (3): Requirement: The table is virtualized, Scenario: Column set, Scenario: Full history scroll

### Community 1781 - "ADR 0011 — `com` branch coverage starts at the measured baseline"
Cohesion: 0.40
Nodes (4): ADR 0011 — `com` branch coverage starts at the measured baseline, Consequences, Context, Decision

### Community 1782 - "ADDED Requirements"
Cohesion: 0.17
Nodes (11): ADDED Requirements, Requirement: Action-index validation, Requirement: Error recovery table, Requirement: Transition tables and action lists, Scenario: Actions run in order, Scenario: Failing action stops the transition, Scenario: Missing transition is rejected, Scenario: No recovery rule is visible (+3 more)

### Community 1783 - "StreamKind"
Cohesion: 0.14
Nodes (13): Entry, name, value, EnumTraits<nexigen::videoview::StreamKind>, entries, from_json(), from_string(), std::formatter<nexigen::videoview::StreamKind> (+5 more)

### Community 1785 - "LossReason"
Cohesion: 0.11
Nodes (15): Entry, name, value, EnumTraits<nexigen::com::LossReason>, entries, from_string(), LossReason, Duplicate (+7 more)

### Community 1786 - "Requirement: A passive monitor advances protocol state in frame order"
Cohesion: 0.29
Nodes (7): Requirement: A passive monitor advances protocol state in frame order, Scenario: Binding rebuild, Scenario: Expired assembly, Scenario: Frame-rate storage, Scenario: Monitor advances interleaved nodes independently, Scenario: Sequential remap, Scenario: Unrouted frame

### Community 1787 - "Proposal"
Cohesion: 0.22
Nodes (8): Capabilities, Impact, Modified Capabilities, New Capabilities, Non-Goals, Proposal, What Changes, Why

### Community 1788 - "ADDED Requirements"
Cohesion: 0.12
Nodes (15): ADDED Requirements, Requirement: ARXML execution-manifest profile, Requirement: Auto-detected suite load, Requirement: Format detection, Requirement: Manifest format vocabulary, Requirement: Minimal XML reader, Scenario: ARXML suite loads, Scenario: CLI accepts either format (+7 more)

### Community 1790 - "LevelStyle"
Cohesion: 0.14
Nodes (8): LevelStyle::to_string(), from_json(), LevelStyle, background, text, std::formatter<nexigen::logview::LevelStyle>, to_json(), to_string()

### Community 1791 - "check_detail_privacy.py"
Cohesion: 0.20
Nodes (8): main(), normalize_include(), parse_baseline(), public_header(), public_headers_from_ownership(), run(), scan(), Violation

### Community 1793 - "SettingsPath"
Cohesion: 0.05
Nodes (41): SettingsPath, file, std::formatter<nexigen::core::SettingsPath>, to_string(), Capabilities, Impact, Modified Capabilities, New Capabilities (+33 more)

### Community 1795 - "schedule_tracker_test.cpp"
Cohesion: 0.20
Nodes (9): header_with_epoch(), loss(), position(), test_tracker_duplicate_and_reset(), test_tracker_first_position(), test_tracker_generator_skips(), test_tracker_resync_causes(), test_tracker_sequential_and_cycle_boundary() (+1 more)

### Community 1797 - "check_capacity"
Cohesion: 0.02
Nodes (84): apply_common_settings(), map_settings(), check_capacity(), Settings, diagnostics, loaded, max_file_size_set, max_threads_set (+76 more)

### Community 1800 - "Requirements"
Cohesion: 0.12
Nodes (15): Purpose, Requirement: Action-index validation, Requirement: Error recovery table, Requirement: LSM configuration names its Function Group, Requirement: Transition tables and action lists, Requirements, Scenario: Actions run in order, Scenario: Failing action stops the transition (+7 more)

### Community 1802 - "Requirement: NullLogger exposes empty diagnostic snapshots"
Cohesion: 0.33
Nodes (5): ADDED Requirements, Requirement: NullLogger exposes empty diagnostic snapshots, Scenario: All null diagnostics are empty, Scenario: Null member contributes nothing to a composite, Spec Delta

### Community 1803 - "Requirement: JsonFileTraceSink rotation and rate limiting"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: JsonFileTraceSink rotation and rate limiting, Scenario: A failed write does not consume rate budget, Scenario: Rate limiting drops with an exact summary, Scenario: Rotation can be disabled, Scenario: Rotation files are named by their UTC window, Scenario: Unthrottled sinks write everything, Spec Delta

### Community 1804 - "Decisions"
Cohesion: 0.12
Nodes (16): Actual thread inventory, Context, D1. Fixed 1024-bit `CpuSet`, not a dynamic bitset, D2. `ThreadSpec` is a fixed, immutable-at-start value, D3. Self-application with an explicit report and bounded rollback, D4. Startup publication is the only new shared state, D5. Integration does not alter worker algorithms, D6. One settings pipeline, with compatibility at the boundary (+8 more)

### Community 1805 - "Requirement: Trace daemon configuration diagnostics"
Cohesion: 0.29
Nodes (6): MODIFIED Requirements, Requirement: Trace daemon configuration diagnostics, Scenario: Configuration round-trips through JSON, Scenario: Formatter matches the member diagnostic, Scenario: Missing fields keep their prior value, Spec Delta

### Community 1806 - "ExecutionDependency"
Cohesion: 0.21
Nodes (7): ExecutionDependency, process, state, std::formatter<nexigen::exec::ExecutionDependency>, to_string(), from_json(), to_json()

### Community 1807 - "Requirements"
Cohesion: 0.17
Nodes (11): Metadata, Overview, REC-001: Zero-Impact Subscription & Ingestion, REC-002: Segmented Storage Layout & Out-of-Band Video Blobs, REC-003: Compressed Video Pass-Through, REC-004: All-Intra Encoding for RAW Video Streams, REC-005: Sparse Indexing & Fast Extraction, REC-006: Data Integrity & Crash Resilience (+3 more)

### Community 1808 - "Requirement: The transmit queue holds whole packets"
Cohesion: 0.14
Nodes (13): ADDED Requirements, Requirement: The submit path does not re-batch admitted packets, Requirement: The transmit queue holds whole packets, Scenario: Driver backpressure is counted per message, Scenario: Empty or oversized packet is rejected, Scenario: Full queue drops the whole packet, Scenario: Invalid message rejects the whole packet, Scenario: Message order is preserved (+5 more)

### Community 1809 - "Requirement: Aggregation capacity is explicit"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: Aggregation capacity is explicit, Scenario: Capacity is reported, Scenario: Existing key still updates when full, Scenario: New key is rejected when full, Spec Delta

### Community 1810 - "Design"
Cohesion: 0.22
Nodes (8): Context, D1 — Replace the method with a `friend` declaration, D2 — Define the seam in the test TU, D3 — Update the call site, Decisions, Design, Goals / Non-Goals, Risks / Trade-offs

### Community 1812 - "Design"
Cohesion: 0.15
Nodes (12): Context, D1. Formalize build-wide COM RTTI; reject localization (ADR 0048), D2. Single CMake source of truth and cleanup of redundant overrides, D3. Mechanical guard: source scan + compile-command mode check, D4. Documentation, OpenSpec config and architecture rule synchronization, D5. Verification, facts, archive, Decisions, Design (+4 more)

### Community 1813 - "Requirements"
Cohesion: 0.13
Nodes (14): com/compiled-units Specification, Purpose, Requirement: A com transport header may depend on the transport and keeps its bodies inline, Requirement: A com vocabulary header carries neither the transport nor the JSON parser, Requirement: The group of every com header is declared and checked, Requirements, Scenario: A transport header is not reported, Scenario: A vocabulary header that includes the transport fails (+6 more)

### Community 1815 - "Design"
Cohesion: 0.20
Nodes (9): Context, D1 — Target the `.cpp` error paths, not the headers, D2 — Test in the existing `tests/app/` binaries, D3 — Trigger `FileRead::Failed` without relying on permissions, Decisions, Design, Goals / Non-Goals, Open Questions (+1 more)

### Community 1817 - "HardwareEvent"
Cohesion: 0.12
Nodes (12): HardwareEvent, domain_epoch, domain_id, hardware_event_code, hardware_sequence, has_event_code, has_sequence, has_ticks (+4 more)

### Community 1819 - "ClaimRegistry"
Cohesion: 0.17
Nodes (5): ClaimRegistry, manifest_, verified_, std::formatter<nexigen::phm::ClaimRegistry>, to_string()

### Community 1820 - "StopReason"
Cohesion: 0.04
Nodes (45): Ответственность, Причины остановки и коды выхода, Using nexigen::app::TelemetryCore, Shutdown дренит дважды, Использование nexigen::app::TelemetryCore, Необходимая подготовка, Один процесс — один владелец сигналов, Политика — единственное, что ты выбираешь (+37 more)

### Community 1821 - "ADR 0064: Scenario traceability wave 1 — truthful annotations and staged module floors"
Cohesion: 0.18
Nodes (10): ADR 0064: Scenario traceability wave 1 — truthful annotations and staged module floors, Alternatives rejected, Baseline, Context, D1. Truthful wave-1 bindings, D2. Generator and ratchet enforcement, D3. Ratchet, spec and documentation, Decision (+2 more)

### Community 1822 - "Decisions"
Cohesion: 0.15
Nodes (12): Context, D1 — Order work by uncovered-line mass, D2 — Hardware is the accepted tail, not an exclusion, D3 — Raise the aggregate floor once, at the end, D4 — Tools: cover logic, not just more glue, D5 — Extract cold child-setup and pure suite helpers, D6 — A module floor is per configuration, Decisions (+4 more)

### Community 1823 - "Requirement: One or more event inputs and an optional event output"
Cohesion: 0.12
Nodes (15): ADDED Requirements, MODIFIED Requirements, RENAMED Requirements, Requirement: App exposes loss and output-channel configuration, Requirement: One or more event inputs and an optional event output, Scenario: Callback work stays on the run thread, Scenario: Idle input still observes stop, Scenario: Input is delivered to the callback (+7 more)

### Community 1824 - "Requirement: Archived fact mismatches require a valid amendment"
Cohesion: 0.15
Nodes (12): ADDED Requirements, MODIFIED Requirements, Requirement: Active changes require expected-facts.tsv in static gates, Requirement: Archived fact mismatches require a valid amendment, Scenario: Active change without expected-facts fails the static gate, Scenario: Malformed active expected-facts fails with path and error, Scenario: Missing or incomplete amendment fails, Scenario: Substring reference does not count (+4 more)

### Community 1825 - "Design"
Cohesion: 0.15
Nodes (12): Context, D1. Release status decides the strategy, D2. Budget rows are per module and shrink-only, D3. Removal order and the compat test, D4. Surface budgets follow, D5. Documentation of what disappears, Decisions, Design (+4 more)

### Community 1826 - "Requirement: Runnable minimal infrastructure example"
Cohesion: 0.13
Nodes (14): MODIFIED Requirements, Requirement: Command-line options initialize the infrastructure, Requirement: Initialization follows a fixed order, Requirement: Runnable minimal infrastructure example, Scenario: Example exercises logging, metrics and tracing, Scenario: Example reports failures, Scenario: Example stops and flushes, Scenario: Example uses a direct main flow (+6 more)

### Community 1828 - "Tasks"
Cohesion: 0.07
Nodes (24): mono_anchor_ns_for_test(), reanchor(), set_test_state(), write_all(), 1. Worker batch boundary, 2. FileSink batching, 3. Iceoryx2 batch coalescing, 4. Throughput benchmark (+16 more)

### Community 1829 - "span"
Cohesion: 0.29
Nodes (9): read_i32(), read_le_signed(), read_le_unsigned(), read_u16(), read_u32(), read_varint(), valid_file_descriptor(), valid_flatbuffer_schema() (+1 more)

### Community 1830 - "Requirement: Session manifest records the run identity"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: Session manifest records the run identity, Scenario: run_id round-trips, Scenario: session names its run, Scenario: unscoped session has an empty run_id, Spec Delta

### Community 1831 - "format"
Cohesion: 0.01
Nodes (73): env(), env_u64(), fail_status(), has_directory_option(), initialize_infrastructure(), prepare_command_line(), prepare_standalone(), print_error() (+65 more)

### Community 1832 - "Decisions"
Cohesion: 0.20
Nodes (10): D1: Repeat suppression is opt-in (`false` by default), D2: One anti-spam policy reaches every sink; the throttle stays independent, D3: Suppression counters live on the meter, not in the shard layout, D4: `App` late-binds an immutable counter table after the metric provider starts, D5: Logger meter identity and capacity, D6: Configuration changes are additive and serialized, D7: Measurement gates, D8: The policy contract includes the meter-binding hook (+2 more)

### Community 1833 - "Tasks"
Cohesion: 0.18
Nodes (10): 1. Build scaffolding and the `RateLimited` error code, 2. `log_level.hpp` + level control + the concept, 3. `log_record.hpp` + the shared hot-path pipeline, 4. `null_logger.hpp` and `console_logger.hpp`, 5. FileLogger cold units (`src/logging/`), 6. `file_logger.hpp` assembly, 7. `composite_logger.hpp` + subsystem documentation, 8. Cross-mode integration verification (+2 more)

### Community 1834 - "Requirement: Budget validation"
Cohesion: 0.29
Nodes (6): MODIFIED Requirements, Requirement: Budget validation, Scenario: A budgeted group name that cannot fit the metric is rejected, Scenario: A relative cgroup root is rejected, Scenario: A short CPU period is rejected, Spec Delta

### Community 1835 - "Sample"
Cohesion: 0.20
Nodes (7): Sample, blob, bytes, count, name, seq, words

### Community 1836 - "ADDED Requirements"
Cohesion: 0.22
Nodes (8): ADDED Requirements, Requirement: Per-suite service naming, Requirement: Producers publish their payload schema, Scenario: a producer announces its schema, Scenario: a run-scoped producer publishes on its run's service, Scenario: an unscoped producer keeps the default name, Scenario: the recorder captures the announced schema, Spec Delta

### Community 1838 - "Requirement: Background writer CPU core affinity"
Cohesion: 0.15
Nodes (12): MODIFIED Requirements, Requirement: Background writer CPU core affinity, Requirement: File logger vocabulary diagnostic strings, Scenario: Best-effort failure remains non-fatal and visible, Scenario: Config dump is complete, Scenario: Config thread spec round-trips, Scenario: CPU above 63 is supported, Scenario: Drop snapshot renders (+4 more)

### Community 1839 - "Design"
Cohesion: 0.13
Nodes (14): Context, D1. Canonical matrix manifest `quality/test-matrix.tsv`, D2. Sequential runner `scripts/run-test-matrix.sh` + `cmake/run_test_matrix.py`, D3. `scripts/validate.sh`: sequential, `-j 64`, missing tree is red, D4. Fast contract test and CTest/traceability wiring, D5. Docs, evidence, spec delta and archive facts, Decisions, Design (+6 more)

### Community 1841 - "Decisions"
Cohesion: 0.17
Nodes (11): Context, D1 — Target header tree, D2 — Entity headers keep the serialization mandate, D3 — Helper ownership, D4 — Umbrella headers, not consumer churn, D5 — No behavior change, Decisions, Design (+3 more)

### Community 1842 - "Requirement: Async loggers expose flush failure diagnostics"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: Async loggers expose flush failure diagnostics, Scenario: Sink failure names its code, Scenario: Successful flush clears the diagnostic, Scenario: Timeout is readable, Spec Delta

### Community 1844 - "Requirement: Daemon reports storage failures"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: Daemon reports storage failures, Scenario: Clean shutdown remains zero, Scenario: Skipped lines alone keep the clean status, Scenario: Storage failure makes graceful shutdown non-zero, Scenario: Unwritable output path is visible, Scenario: Write failure is not silent, Spec Delta

### Community 1845 - "Requirement: Pinning the calling thread by core mask"
Cohesion: 0.15
Nodes (12): core/affinity Specification, Purpose, Requirement: Pinning the calling thread by core mask, Requirement: Querying the calling thread's affinity, Requirement: Single implementation behind module shims, Requirements, Scenario: Audit finds one implementation and four forwarders, Scenario: Each thread pins only itself (+4 more)

### Community 1846 - "BusMeterRegistry"
Cohesion: 0.15
Nodes (5): BusMeterRegistry, capacity, max_bus_name_length, reserved_, BusMeterRegistry::to_string()

### Community 1847 - "Tasks"
Cohesion: 0.29
Nodes (6): 1. Add the mixin, 2. Adopt the mixin in the three library types, 3. Contract and location verification, 4. Verification, Tasks, Workflow follow-up

### Community 1848 - "Requirement: NMT, heartbeat, and EMCY frames decode into structured events"
Cohesion: 0.33
Nodes (6): Requirement: NMT, heartbeat, and EMCY frames decode into structured events, Scenario: Boot-up, Scenario: EMCY, Scenario: Heartbeat, Scenario: NMT command, Scenario: SYNC is not EMCY

### Community 1849 - "Requirement: PDO configuration follows successful OD writes"
Cohesion: 0.33
Nodes (6): Requirement: PDO configuration follows successful OD writes, Scenario: COB-ID write changes the route, Scenario: Defaults come from the dictionary, Scenario: Disabled COB-ID, Scenario: Mapping write changes the active mapping, Scenario: Rejected write keeps the configuration

### Community 1851 - "Requirement: SDO frames decode and segmented transfers assemble"
Cohesion: 0.33
Nodes (6): Requirement: SDO frames decode and segmented transfers assemble, Scenario: Abort and timeout, Scenario: Expedited transfer, Scenario: Interleaved nodes, Scenario: Oversized transfer, Scenario: Segmented transfer

### Community 1852 - "StdoutToDevNull"
Cohesion: 0.33
Nodes (3): StdoutToDevNull, devnull_, saved_

### Community 1853 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1854 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. ChronoProvider two-phase lifecycle, 2. Infrastructure integration, 3. App settings integration, 4. Example and test policies, 5. Verification, Tasks, Workflow follow-up

### Community 1855 - "SignalingDrainConsumer"
Cohesion: 0.13
Nodes (4): SignalingDrainConsumer, attached_, entered_, test_metered_duplicate_loss()

### Community 1856 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1863 - "EmbeddedTimeBaseGuard"
Cohesion: 0.20
Nodes (4): EmbeddedTimeBase, EmbeddedTimeBaseDeleter, EmbeddedTimeBaseGuard, base_

### Community 1867 - "Requirement: Machine declares capacity"
Cohesion: 0.33
Nodes (5): ADDED Requirements, Requirement: Machine declares capacity, Scenario: Machine capacity round-trips, Scenario: Zero capacity means the host default, Spec Delta

### Community 1868 - "4. Модули"
Cohesion: 0.07
Nodes (27): log_service_options(), Context, D1. One shared options definition, split across the COM boundary, D2. Capacity numbers, D3. Safe overflow is opted in by the log service only, D4. Config fields are validated, not authoritative, D5. First participant defines the service; incompatibility is loud, D6. No new concurrency primitives (+19 more)

### Community 1869 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1870 - "Requirement: The JSON-free property is listed and checked"
Cohesion: 0.12
Nodes (15): core/json-free-vocabulary Specification, Purpose, Requirement: Hot-path vocabulary headers are JSON-free, Requirement: The JSON-free property is listed and checked, Requirement: The serialization mandate header does not include the result header, Requirements, Scenario: A clean listed header passes, Scenario: A forward-declared JSON pair is allowed (+7 more)

### Community 1871 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1877 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1878 - "Использование nexigen::app::Application"
Cohesion: 0.12
Nodes (15): 1. Минимальное standalone-приложение, 2. Циклическое приложение, 3. Приложение под надзором, 4. Приложение только с консолью, `create` делает всё холодным, за один вызов, fail-fast, Supervision опционален и гейтится окружением, База времени по умолчанию — `External`, Два режима run (+7 more)

### Community 1879 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1880 - "RecordingMeterFixture"
Cohesion: 0.12
Nodes (10): MeterFixture, config, meter, provider, sink, RecordingMeterFixture, config, meter (+2 more)

### Community 1881 - "ApplicationStateReporter"
Cohesion: 0.11
Nodes (6): ApplicationStateReporter, app_name_, notifier_, std::formatter<nexigen::sm::ApplicationStateReporter>, to_string(), RootLifecycleClient::RootLifecycleClient()

### Community 1882 - "What Changes"
Cohesion: 0.10
Nodes (22): D3. Transport seam `src/hub/http_server.cpp` and `http_transport` helpers, D3. Transport seam `src/hub/http_server.cpp` and `http_transport` helpers, Capabilities, Impact, Modified Capabilities, Proposal, What Changes, Why (+14 more)

### Community 1885 - "Requirement: Consumer sink contract"
Cohesion: 0.18
Nodes (10): MODIFIED Requirements, Requirement: Consumer sink contract, Scenario: Batch-aware sink receives the batch boundary, Scenario: Delivery uses on_event, Scenario: Failure report is cleared and draining continues, Scenario: Flush uses the shared name, Scenario: Sink event failure is surfaced by the next flush, Scenario: Sink is checked at compile time (+2 more)

### Community 1887 - "RecordingMetricSink"
Cohesion: 0.14
Nodes (7): RecordingMetricSink, batches, last_counter, last_records, started_, starts, RecordingSinkGuard

### Community 1888 - "runtime_metrics_test.cpp"
Cohesion: 0.18
Nodes (14): check_metric(), ExpectedMetric, kind, name, unit, suite_runtime_metrics(), test_bus_meter_rejects_invalid(), test_bus_meter_release_and_capacity() (+6 more)

### Community 1889 - "discovery_test.cpp"
Cohesion: 0.20
Nodes (9): Context, D1 — Resolve the runner log path as `<artifacts_path>/<suite_id>/runner.jsonl`, D2 — Align the test fixture with the real runner layout, Decisions, Design, Goals / Non-Goals, Migration Plan, Open Questions (+1 more)

### Community 1891 - "Decisions"
Cohesion: 0.20
Nodes (9): Context, D1 — Extract steps as free functions in the file's anonymous namespace, D2 — Preserve lifetime boundaries exactly, D3 — `main` stays a numbered narrative, D4 — Verification is output equality, not code review, Decisions, Design, Goals / Non-Goals (+1 more)

### Community 1892 - "Decisions"
Cohesion: 0.12
Nodes (16): D10 — Chrono worker logger start guard: reject with `Conflict`, D1 — Identity anchor is `proc_start_ticks`, recorded at spawn, compared from `/proc`, D2 — `waitpid` outcome model: `status_valid`, D3 — Failed starts reap the supervisor: bounded blocking wait, D4 — Env values are NUL-screened on the CLI path, D5 — Spam config: per-field atomics (honest "race-free", not "wait-free-linearized"), D6 — Delete `SpscShardRing`/`SpscShardPool` headers and their specs, D7 — `claim_slot()` TLS cache 4→8 with no-burn overflow (+8 more)

### Community 1893 - "SignalWatcher"
Cohesion: 0.13
Nodes (7): SignalWatcher, impl_, test_session_requires_time_base(), P2 — низкие (сборка, вывод, дрейф API), TODO, Анализ кода (2026-11-03), Слои модулей — follow-up после `layering-contracts`

### Community 1895 - "Requirements"
Cohesion: 0.12
Nodes (16): Requirement: Build, tests and quality metadata follow the move, Requirement: CAN tool support lives in tools/can-support, Requirement: Docs and decision records record the move, Requirement: HW no longer depends on app and ranks 3, Requirements, Scenario: Architecture diagram places hw by rank 3, Scenario: Backlog and changelog close the follow-up, Scenario: COM-free and COM configurations build the support layer (+8 more)

### Community 1897 - "Decisions"
Cohesion: 0.14
Nodes (13): Context, D1. Extend `cmake/check_architecture_docs.py` instead of adding a new gate, D2. Canonical generated facts region and `--write`, D3. Authority parsing for module-table metadata, D4. Diagram edge parity, D5. Document cleanup scope, D6. Tests and wiring, D7. Documentation and decision record (+5 more)

### Community 1898 - "ADDED Requirements"
Cohesion: 0.17
Nodes (11): ADDED Requirements, Purpose, Requirement: Backoff sleeps grow geometrically to the ceiling, Requirement: Poll ceiling is clamped to a supported range, Requirement: Timer slack is widened on the worker thread, Requirement: WorkerTuning defines the idle-backoff policy, Scenario: Defaults match the documented policy, Scenario: Requests outside the range are clamped (+3 more)

### Community 1899 - "formatter<std::string_view>"
Cohesion: 0.17
Nodes (7): std::formatter<nexigen::recorder::GapMarkerPayload>, std::formatter<nexigen::recorder::GapReason>, std::formatter<nexigen::recorder::RecordType>, std::formatter<nexigen::recorder::SegmentFileKind>, std::formatter<nexigen::recorder::VideoCodecTag>, std::formatter<nexigen::recorder::VideoFrameRef>, std::formatter<nexigen::tools::can::CanClient<Policy>>

### Community 1900 - "Decision"
Cohesion: 0.17
Nodes (11): A static parser, not a configured build tree, Adapter ownership caveat, ADR 0017 — Link-graph gate and the all-options-on model, Consequences, Context, Decision, Exported-package effect, Reachability: all of a module's targets, then primary targets only (+3 more)

### Community 1901 - "MeterHolder"
Cohesion: 0.17
Nodes (6): MeterHolder, config, meter, provider, sink, zero_interval_config()

### Community 1903 - "Iceoryx2Policy"
Cohesion: 0.03
Nodes (75): ADR 0004 — Application identity is a manifest-driven 16-byte code, Alternatives considered, Consequences, Context, Decision, References, Using nexigen::app::Application, Iceoryx2Policy (+67 more)

### Community 1905 - "Decisions"
Cohesion: 0.13
Nodes (14): Context, D1 — PHM/SM: `WorkerThread` + stop_token + два поля манифеста, D2 — `app::SignalWatcher`: `WorkerThread` + `Settings::signal_thread`, D4 — logd main: `main_thread` с fallback на legacy CpuSet, D5 — `probe_thread_spec`: один helper вместо двух копий, D6 — Политика fallback (вариант A), D7 — Совместимость, D8 — Тесты (+6 more)

### Community 1906 - "Requirement: Long and short option forms are supported"
Cohesion: 0.12
Nodes (15): ADDED Requirements, MODIFIED Requirements, Requirement: App name option, Requirement: App name round-trips through serialization, Requirement: Long and short option forms are supported, Scenario: App name accepts all value forms, Scenario: App name is parsed, Scenario: App name survives a JSON round-trip (+7 more)

### Community 1907 - "NullSink"
Cohesion: 0.14
Nodes (8): NullSink, std::formatter<nexigen::chrono::NullSink>, to_string(), 1. Remove the dead provider, 3. Remove the dead fit_window field, 4. Verification, Tasks, Workflow follow-up

### Community 1908 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1909 - "TimeBaseHistoryWriter"
Cohesion: 0.12
Nodes (8): TimeBaseHistoryWriter, fd_, Context, Scenario: Tracing sink loads from the settings file, Requirement: Sink object reads the file-sink keys, Scenario: Metrics sink loads from the local file, Requirement: Tracing sink reads the file-sink keys, Scenario: Tracing sink loads from the settings file

### Community 1910 - "NullExecutionManagerMetricSink"
Cohesion: 0.14
Nodes (8): ExecutionManagerMetrics::metric_name(), ExecutionManagerMetrics::publish(), ExecutionManagerMetrics::start(), ExecutionManagerMetrics::to_string(), GroupCounter, counter, group, NullExecutionManagerMetricSink

### Community 1911 - "MeterHolder"
Cohesion: 0.17
Nodes (6): MeterHolder, config, meter, provider, sink, zero_interval_config()

### Community 1912 - "Requirement: Live-pool registration is unbounded"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: Live-pool registration is unbounded, Scenario: A destroyed pool is never touched by a stale TLS entry, Scenario: More than 64 live pools keep slot release, Scenario: Producer steady state stays registry-free, Spec Delta

### Community 1914 - "ADR 0068: Test-cycle performance and report-only wall-time budgets"
Cohesion: 0.17
Nodes (11): ADR 0068: Test-cycle performance and report-only wall-time budgets, Alternatives rejected, Context, D1. Baseline and top-20 measurement, D2. Test-only fixture and wait optimizations, D3. Report-only wall-time budgets, D4. Spec delta and documentation, D5. Residual floors (+3 more)

### Community 1915 - "Requirement: Realtime viewer tooling is measured"
Cohesion: 0.15
Nodes (12): ADDED Requirements, MODIFIED Requirements, Requirement: Realtime viewer tooling is measured, Requirement: Viewer-enabled COM coverage uses its own aggregate scope, Scenario: A viewer below its floor fails, Scenario: Com-viewers aggregate floor is enforced, Scenario: Excluded GUI layer is declared, Scenario: Partial viewer coverage configuration fails clearly (+4 more)

### Community 1916 - "Tasks"
Cohesion: 0.40
Nodes (4): 1. Shared naming helper, 2. Producer schema publication, 3. Verification, Tasks

### Community 1917 - "Design"
Cohesion: 0.15
Nodes (12): Context, D1. Gate first, exclusion last, D2. One rule per case, in this order, D3. Reuse the ownership map, D4. Self-containment test builds one TU per installed header, D5. Deprecation is informational, not a compatibility copy, Decisions, Design (+4 more)

### Community 1919 - "Requirement: COB-ID routes follow the predefined set and EDS overrides"
Cohesion: 0.40
Nodes (5): Requirement: COB-ID routes follow the predefined set and EDS overrides, Scenario: Conflict, Scenario: Custom route, Scenario: Default route, Scenario: Extended identifier

### Community 1920 - "ADR 0051 — Single definitions-support registry"
Cohesion: 0.18
Nodes (10): ADR 0051 — Single definitions-support registry, Consequences, Context, D1. A strict five-column TSV is the single declaration, D2. CMake installs from the registry; root CMake keeps headroom, D3. Every consumer reads the registry and fails closed, D4. Tests, wiring and documentation, Decision (+2 more)

### Community 1921 - "http_routes_test.cpp"
Cohesion: 0.29
Nodes (7): count_occurrences(), encoded_id(), request_text(), test_http_request_frames(), test_http_route_responses(), test_http_route_sse_and_errors(), test_http_routes()

### Community 1922 - "TimestampMode"
Cohesion: 0.15
Nodes (13): Entry, name, value, EnumTraits<nexigen::canview::TimestampMode>, entries, from_json(), from_string(), TimestampMode (+5 more)

### Community 1923 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Application binary, 2. Manifest and settings assets, 3. Driver and cleanup scripts, 4. Documentation, 5. Verification, Tasks, Workflow follow-up

### Community 1927 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1928 - "Requirement: EDS and DCF files produce immutable dictionaries"
Cohesion: 0.40
Nodes (5): Requirement: EDS and DCF files produce immutable dictionaries, Scenario: Limits are enforced, Scenario: Malformed line is diagnosed, Scenario: One dictionary is shared, Scenario: Valid dictionary is parsed

### Community 1930 - "ADDED Requirements"
Cohesion: 0.12
Nodes (16): ADDED Requirements, Requirement: Build, tests and quality metadata follow the move, Requirement: CAN tool support lives in tools/can-support, Requirement: Docs and decision records record the move, Requirement: HW no longer depends on app and ranks 3, Scenario: Architecture diagram places hw by rank 3, Scenario: Backlog and changelog close the follow-up, Scenario: COM-free and COM configurations build the support layer (+8 more)

### Community 1931 - "logger_core_test.cpp"
Cohesion: 0.38
Nodes (9): core_base(), exercise_common(), suite_logger_core(), test_console_core_parity(), test_file_core_parity(), test_metered_core_binding(), test_non_async_types_unchanged(), test_startup_diagnostics() (+1 more)

### Community 1933 - "CaptureSink"
Cohesion: 0.11
Nodes (11): CaptureSink, names, values, ConcurrentMeter, last, meter, has_counter(), main() (+3 more)

### Community 1934 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 1935 - "ViewKind"
Cohesion: 0.15
Nodes (13): Entry, name, value, EnumTraits<nexigen::canview::ViewKind>, entries, from_json(), from_string(), to_json() (+5 more)

### Community 1936 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1937 - "Requirements"
Cohesion: 0.12
Nodes (16): Purpose, Requirement: Current state publication, Requirement: LSM-bound TriggerIn execution, Requirement: Prepare-for-transition handshake, Requirement: Recovery acknowledgement channel, Requirement: TriggerIn request service, Requirements, Scenario: Acknowledgement reaches the PHM daemon (+8 more)

### Community 1938 - "Requirement: EMCY and SDO abort codes have canonical names"
Cohesion: 0.40
Nodes (5): Requirement: EMCY and SDO abort codes have canonical names, Scenario: Known abort code, Scenario: Known EMCY code, Scenario: Unknown abort code, Scenario: Unknown EMCY code

### Community 1939 - "Requirement: Records distinguish frames, bus silence, and synthetic losses"
Cohesion: 0.40
Nodes (5): Requirement: Records distinguish frames, bus silence, and synthetic losses, Scenario: BusIdle is stored but hidden by default, Scenario: Invalid frame is retained, Scenario: Remote frame with requested length, Scenario: Synthetic record is not a frame

### Community 1940 - "Design"
Cohesion: 0.17
Nodes (11): Context, D1. `enum_traits` → `enum_engine` is part of every conversion, D2. Per-module commits with their own ceilings, D4. Ceilings follow measurement, not the projection, D5. Sample and tests, Decisions, Design, Goals / Non-Goals (+3 more)

### Community 1941 - "Proposal"
Cohesion: 0.22
Nodes (8): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, Urgency, What Changes, Why

### Community 1942 - "Design"
Cohesion: 0.20
Nodes (9): Context, D1 — Read Mull's machine report, then re-measure, D2 — Raise the floor to the target, not the measured value, D3 — Fix-on-failure if any module is genuinely below 65 %, Decisions, Design, Goals / Non-Goals, Open Questions (+1 more)

### Community 1943 - "Requirement: New protocol values are canonical and serializable"
Cohesion: 0.40
Nodes (5): Requirement: New protocol values are canonical and serializable, Scenario: Configuration round-trip, Scenario: Event round-trip, Scenario: Monitor diagnostics, Scenario: NMT command round-trip

### Community 1944 - "Requirement: PDO payloads unpack bit-exactly"
Cohesion: 0.40
Nodes (5): Requirement: PDO payloads unpack bit-exactly, Scenario: Bit-packed signal, Scenario: Byte-aligned signals, Scenario: Payload shorter than mapping, Scenario: Unknown mapped object

### Community 1945 - "CanMessageOrigin"
Cohesion: 0.14
Nodes (12): CanMessageOrigin, ExternalDevice, LocalTransmit, Unknown, Entry, name, value, EnumTraits<nexigen::wire::can::CanMessageOrigin> (+4 more)

### Community 1946 - "Tasks"
Cohesion: 0.12
Nodes (13): Signal, sequence, value, D5: Error gate is a fixed-size, single-writer array, 1. Scaffolding, 2. Public vocabulary, 3. Metrics registration, 4. Error gate (+5 more)

### Community 1947 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 1948 - "LogServiceShape"
Cohesion: 0.15
Nodes (9): LogServiceShape, buffer_depth, history, max_nodes, max_publishers, max_subscribers, safe_overflow, query_log_service_shape() (+1 more)

### Community 1949 - "ADDED Requirements"
Cohesion: 0.14
Nodes (13): ADDED Requirements, Purpose, Requirement: Request arbitration, Requirement: Startup and shutdown sequencing, Requirement: State machines execution, Requirement: Transition result vocabulary, Scenario: Higher priority wins, Scenario: Invalid transition is rejected (+5 more)

### Community 1950 - "Requirement: Diagnostic strings expose startup and skips"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: Diagnostic strings expose startup and skips, Scenario: Failed initialization renders the reason, Scenario: File and console render skip counts, Scenario: Successful initialization omits startup, Spec Delta

### Community 1951 - "color_manager.cpp"
Cohesion: 0.17
Nodes (8): level_count, ColorManager::default_levels(), ColorManager::to_string(), from_json(), hsv(), level_index(), to_json(), to_string()

### Community 1953 - "Requirement: Installable header and library tree"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: Installable header and library tree, Scenario: Archives are installed, Scenario: Detail headers are not installed, Scenario: Every installed header compiles on its own, Scenario: Headers are installed, Scenario: No source file is installed under include, Spec Delta

### Community 1954 - "BestMedians"
Cohesion: 0.16
Nodes (12): BestMedians, copy, copy_stats, direct, direct_stats, event_stats, with_event, LatencyStats (+4 more)

### Community 1956 - "FrameSource"
Cohesion: 0.09
Nodes (12): D6 — Frame pipeline and concurrency contract, 1. Named video streams — transport (A), 2. Recorder — multi-stream named capture (B), 3. Viewer skeleton (C), 4. Viewer model — registry, sources, decode, config, 5. Viewer backend — capture, replay, resources, 6. Viewer UI — panes and scripted tests, 7. Integration and cross-cutting quality (+4 more)

### Community 1957 - "Design"
Cohesion: 0.17
Nodes (9): Context, Coverage tiers, Design, Full eight-cell matrix, Goals / Non-Goals, Recorded evidence, Risks / Trade-offs, Targeted, packaging, static and archive checks (+1 more)

### Community 1958 - "SegmentFooter"
Cohesion: 0.18
Nodes (11): SegmentFooter, channel_count, end_mono_ns, footer_crc32c, magic, magic_end, rec_bytes_written, reserved (+3 more)

### Community 1960 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. The checker, 2. Tests and registration, 3. Fix the documents, 4. Wire the gate and the rule, 5. Prove it bites, 6. Close out, Tasks

### Community 1961 - "Design"
Cohesion: 0.15
Nodes (12): Context, D1 — Action sink boundary, D2 — Transition rule, D3 — JSON shape, D4 — Manifest integration, D5 — No concurrency, Decisions, Design (+4 more)

### Community 1967 - "CobIdConflict"
Cohesion: 0.16
Nodes (8): CobIdConflict, can_id, channel_id, kept_slot, rejected_slot, service, from_json(), to_json()

### Community 1968 - "Fuzz targets"
Cohesion: 0.29
Nodes (6): Build, Corpus layout, Fuzz targets, Nightly matrix and status, Replay the committed corpus, Reproduce a crash

### Community 1969 - "Requirement: Suite manifest is validated before launch"
Cohesion: 0.17
Nodes (12): Requirement: Suite manifest is validated before launch, Scenario: CPU above 63 is not rejected merely for its width, Scenario: CPU index outside the online set is rejected, Scenario: Duplicate application identity is rejected, Scenario: Duplicate identifier is rejected, Scenario: Identifier longer than sixteen bytes is rejected, Scenario: Identifier with forbidden characters is rejected, Scenario: Invalid settings paths are rejected (+4 more)

### Community 1970 - "operator new"
Cohesion: 0.60
Nodes (3): arena_exhausted(), operator delete(), operator new()

### Community 1972 - "MODIFIED Requirements"
Cohesion: 0.15
Nodes (12): MODIFIED Requirements, Requirement: Construction overloads and default-clock fallback, Requirement: Hot-path and layout guarantees, Requirement: RAII scope measurement, Scenario: Destination construction is unambiguous, Scenario: Guard is not transferable, Scenario: Guard lifecycle allocates nothing, Scenario: Out-reference destination receives the elapsed value (+4 more)

### Community 1973 - "check_viewer_duplication.py"
Cohesion: 0.38
Nodes (9): is_text(), main(), parse_exceptions(), relative_files(), run(), scan(), self_test(), viewer_roots() (+1 more)

### Community 1974 - "ExecutionTimeMonitor::Impl"
Cohesion: 0.15
Nodes (6): ExecutionTimeMonitor::Impl, metrics_, probes_, tracker_, ExecutionTimeMonitor::initialize(), ExecutionTimeMonitor::tick_jitter_record()

### Community 1976 - "SpamProtectionConfig"
Cohesion: 0.03
Nodes (79): Анти-спам: две ступени, которые надо включить, SpamProtectionConfig, bypass_min_level, enable_repeat_suppression, max_messages_per_sec_per_shard, repeat_suppression_window_ms, to_string(), Requirement: SpamProtectionConfig defines anti-spam quotas (+71 more)

### Community 1977 - "SyncFaults"
Cohesion: 0.15
Nodes (11): SyncFaults, coarse_waits, eintr_hits, fail_clock, fail_eventfd, fail_notify, fail_send, publish_tid (+3 more)

### Community 1988 - "video_stream_service"
Cohesion: 0.19
Nodes (7): is_safe_id(), is_safe_id_char(), is_safe_stream_name(), video_stream_service(), video_stream_service_for_env(), parse_video_stream_config_descriptor(), VideoStreamConfigDescriptor::set_stream_name()

### Community 1989 - "explicit_histogram_test.cpp"
Cohesion: 0.16
Nodes (18): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why, suite_explicit_histogram() (+10 more)

### Community 1990 - "ADDED Requirements"
Cohesion: 0.11
Nodes (18): ADDED Requirements, Purpose, Requirement: Compile-time access gating, Requirement: Instrument conformance is pinned, Requirement: Metric concept core surface, Requirement: Readable metric concept, Scenario: Conformance assertions compile, Scenario: Conforming instrument satisfies the concept (+10 more)

### Community 2031 - "Requirement: Full test matrix runs sequentially and records complete results"
Cohesion: 0.15
Nodes (12): ADDED Requirements, Requirement: Full test matrix runs sequentially and records complete results, Requirement: Local heavy validation runs sequentially and fails on missing trees, Scenario: All eight cells run one at a time, Scenario: CI tier is sequential, Scenario: Default parallelism is 64, Scenario: Evidence covers every cell, Scenario: Failures and incomplete matrix are red (+4 more)

### Community 2032 - "nexigen-cpp — анализ кода"
Cohesion: 0.17
Nodes (12): 1. Общие сведения, 2. Архитектура, 4.1. Критические, 4.2. Высокие / средние, 4. Проблемы (по убыванию тяжести), 5. Код-смеллы, 6. Тесты: пробелы, коррелирующие с багами, 7. Гигиена репозитория (+4 more)

### Community 2033 - "StreamEntry"
Cohesion: 0.05
Nodes (25): ViewerController::entries(), std::formatter<nexigen::videoview::StreamEntry>, StreamEntry, alias, bitstream, codec, duplicate, first_event_ns (+17 more)

### Community 2034 - "Requirement: Full-write failure observer"
Cohesion: 0.33
Nodes (5): ADDED Requirements, Requirement: Full-write failure observer, Scenario: Default observer leaves file sinks unchanged, Scenario: Observer sees the failing errno, Spec Delta

### Community 2035 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Minimal example, 2. Build and docs, 3. Verification, Tasks, Workflow follow-up

### Community 2036 - "Design"
Cohesion: 0.17
Nodes (11): Context, D1: Presence flags are a result of successful parsing, D2: Initialization is guarded before any side effect, D3: Tests pin both startup paths, D4: Scope boundary, Decisions, Design, Goals / Non-Goals (+3 more)

### Community 2037 - "Snippets (canonical)"
Cohesion: 0.14
Nodes (13): Chan merge, Explicit bucket search, Exponential index (no log/pow per record), Gauge set = reassign, not delta, Harvest + change detection, Inventory, Lock order in collect_now, nexigen::metrics — implementation fragments (deep-dive edition) (+5 more)

### Community 2038 - "CompositeMetricSink"
Cohesion: 0.18
Nodes (3): CompositeMetricSink, std::formatter<nexigen::metrics::CompositeMetricSink<Sinks...>>, to_string()

### Community 2039 - "Requirement: Long and short option forms are supported"
Cohesion: 0.13
Nodes (14): ADDED Requirements, MODIFIED Requirements, Requirement: App identifier round-trips through serialization, Requirement: Long and short option forms are supported, Scenario: App identifier accepts all value forms, Scenario: Formatter matches the diagnostic text, Scenario: Identifier survives a JSON round-trip, Scenario: Invalid identifier JSON is ignored (+6 more)

### Community 2040 - "StateStorage<ConcurrencyPolicy::MultiThreaded, Reset>"
Cohesion: 0.19
Nodes (5): StateStorage<ConcurrencyPolicy::MultiThreaded, Reset>, shard_, write_lock_, StateStorage<ConcurrencyPolicy::SingleThreaded, Reset>, cell_

### Community 2041 - "LogDaemonConfig"
Cohesion: 0.03
Nodes (59): LogDaemonConfig, batch_flush_interval_ms, bg_cpu_affinity, log_directory, main_thread, max_archive_files, max_file_size_mb, min_log_level_storage (+51 more)

### Community 2042 - "Requirement: Expected change facts are checked against computed facts"
Cohesion: 0.17
Nodes (11): ADDED Requirements, Requirement: Archived fact mismatches require a valid amendment, Requirement: Expected change facts are checked against computed facts, Scenario: Active baseline mismatch fails, Scenario: Active change baseline matches, Scenario: Archived change after values match, Scenario: Missing or incomplete amendment fails, Scenario: Missing or malformed expected-facts fails closed (+3 more)

### Community 2043 - "Language"
Cohesion: 0.14
Nodes (13): Application runtime, Diagnostics, Error and status vocabulary, Health management (PHM), Language, Logging, Metrics, nexigen (+5 more)

### Community 2044 - "LossInfo"
Cohesion: 0.15
Nodes (10): LossInfo, actual_sequence, actual_timestamp_domain, actual_timestamp_ns, expected_sequence, lost_count, new_epoch, old_epoch (+2 more)

### Community 2045 - "Decisions"
Cohesion: 0.14
Nodes (13): Context, D1. The module is called `runtime`, rank 1, D2. Namespace stays `nexigen::core` in this change, D3. What is compiled and what stays inline, D4. Worker-thread JSON is split, not moved, D5. Path migration without shims, D6. Closure budget covers the new headers, Decisions (+5 more)

### Community 2046 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2047 - "Tasks"
Cohesion: 0.40
Nodes (4): 1. Unify the apply_to contract, 2. Verification, Tasks, Workflow follow-up

### Community 2049 - "CanMonitorFilter"
Cohesion: 0.14
Nodes (11): CanMonitorFilter, channel, errors_only, has_id, has_kind, has_origin, id, json (+3 more)

### Community 2053 - "ADR 0035 — Out-of-line JSON wave 4: core, sm, runtime, diagnostics"
Cohesion: 0.17
Nodes (11): ADR 0035 — Out-of-line JSON wave 4: core, sm, runtime, diagnostics, Baseline, Consequences, Coverage, Final ladder (ADR 0032 table, completed), Header cost, Measurements after wave 4, Non-Goals (+3 more)

### Community 2054 - "Tasks"
Cohesion: 0.05
Nodes (35): ADDED Requirements, Requirement: Stamp source diagnostic string, Requirement: Stamp source dump content, Scenario: Calibrated source reports its anchors, Scenario: Uncalibrated source is identifiable, Spec Delta, Capabilities, Impact (+27 more)

### Community 2055 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Fuzzable HTTP parser, 2. Fault injection, 3. Analyzer depth, 4. Documentation, 5. Verification, Tasks, Workflow follow-up

### Community 2058 - "Tasks"
Cohesion: 0.22
Nodes (8): 1. Clock_id and domain declaration, 2. Chrono_snapshot value type, 3. ChronoSink concept and sinks, 4. ChronoProvider, 5. Chrono_settings loader, 6. Integration and verification, Tasks, Workflow follow-up

### Community 2059 - "Requirement: Channel configuration and limits"
Cohesion: 0.20
Nodes (9): MODIFIED Requirements, Requirement: Channel configuration and limits, Scenario: Defaults match the event contract, Scenario: History cannot exceed the queue, Scenario: Invalid limits are rejected, Scenario: Invalid publisher limit is rejected, Scenario: Service limits follow the configuration, Scenario: Two publishers share one service (+1 more)

### Community 2062 - "Decisions"
Cohesion: 0.14
Nodes (13): D1. Canonical COM coverage tier enables all three viewers headless, D2. `Coverage.cmake` selects and validates the aggregate scope, D3. Ratchet rows and ADR 0057, D4. `logview` coverage plan (target ≥ 88.0 %), D5. `videoview` coverage plan (target ≥ 88.0 %), D6. `tools` coverage plan (target ≥ 94.0 % in both non-COM and COM), D7. Spec delta, docs, traceability, facts and archive, D8. Verification plan (+5 more)

### Community 2066 - "Tasks"
Cohesion: 0.20
Nodes (9): 1. Layering gate and baseline, 2. Small relocations that clear the foreign-`detail` and `metrics` → `hub` edges, 3. Pre-move safety net for payloads, 4. `contracts` module — batch 1: exec payloads, 5. `contracts` module — batch 2: phm recovery payloads, 6. `contracts` module — batch 3: sm payloads, 7. Close the gate and record the decision, Tasks (+1 more)

### Community 2067 - "GapMarkerPayload"
Cohesion: 0.14
Nodes (12): GapMarkerPayload, first_lost_seq, lost_count, reason, reserved0, reserved1, IndexEntry, channel_mask (+4 more)

### Community 2068 - "Requirement: Console truncation preserves UTF-8 boundaries"
Cohesion: 0.33
Nodes (5): ADDED Requirements, Requirement: Console truncation preserves UTF-8 boundaries, Scenario: Cyrillic message is cut at a code-point boundary, Scenario: Truncated metadata does not split a sequence, Spec Delta

### Community 2071 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2072 - "Requirement: CANopen vocabulary is canonical and serializable"
Cohesion: 0.50
Nodes (4): Requirement: CANopen vocabulary is canonical and serializable, Scenario: Enum round-trip, Scenario: Hostile JSON, Scenario: Value round-trip

### Community 2073 - "Спецификация требований к модулю State Management (SM) — Часть 1"
Cohesion: 0.18
Nodes (10): 1. Введение и область применения, 2. Инициализация, запуск и жизненный цикл (Startup & Lifecycle), 3. Логика управления состояниями и арбитраж (State Machine & Arbitration), 4. Взаимодействие с подсистемами платформы (Platform Integration), 5. Внешние интерфейсы и публикация статусов (IPC via iceoryx2), 6. Ограничение ресурсов, привязка потоков и приоритеты (Resources, Thread Affinity & Priorities), 7. Логирование, аудит и сбор метрик (Logging, Auditing & Telemetry), 8. Конфигурация (State Management Manifest) (+2 more)

### Community 2074 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Verify the archive state, 2. Restore `latency-budget` and undo the premature spec sync, 3. Synchronize `TODO.md`, 4. Docs facts and changelog, 5. Close out, Tasks, Workflow follow-up

### Community 2075 - "argparse"
Cohesion: 0.08
Nodes (26): is_false_positive(), main(), main(), run(), scan(), self_test(), canonical_header(), find_definitions() (+18 more)

### Community 2076 - "Requirement: Console truncation is counted and reported"
Cohesion: 0.33
Nodes (5): ADDED Requirements, Requirement: Console truncation is counted and reported, Scenario: Long line is counted without blocking the producer, Scenario: Long message is written truncated and reported once, Spec Delta

### Community 2077 - "Requirement: Find searches visible order without filtering"
Cohesion: 0.40
Nodes (5): Requirement: Find searches visible order without filtering, Scenario: Cyclic navigation, Scenario: Overwrite find, Scenario: Trace find, Scenario: Zero matches

### Community 2078 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2079 - "WorkerTuning"
Cohesion: 0.06
Nodes (30): WorkerTuning, backoff_floor_us, default_poll_interval_us, default_spin_budget, max_poll_interval_us, min_poll_interval_us, poll_interval_us, spin_budget (+22 more)

### Community 2081 - "Entry"
Cohesion: 0.20
Nodes (8): Color, Green, Red, Entry, name, value, EnumTraits<verify_enum::Color>, entries

### Community 2082 - "Requirement: Meter binding fans out to every member"
Cohesion: 0.18
Nodes (10): MODIFIED Requirements, Requirement: Meter binding fans out to every member, Requirement: Meter binding keeps the first member failure, Scenario: Counter-free members accept the binding, Scenario: Diagnostics survive binding, Scenario: Empty composite succeeds, Scenario: Every member receives the meter, Scenario: First failure wins (+2 more)

### Community 2084 - "Decisions"
Cohesion: 0.14
Nodes (13): D1 — Extend existing suites; no new executables, D2 — Settings loaders: valid + invalid per key, D3 — JSON writers: drive escaping through sinks, D4 — Sinks: success and failure paths, D5 — App branches, D7 — Measurement loop, D8 — Documented unreachable exceptions, Decisions (+5 more)

### Community 2085 - "Requirement: Named video stream services"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: Named video stream services, Scenario: Each stream uses its own service, Scenario: Invalid name is rejected, Scenario: The descriptor carries the name, Spec Delta

### Community 2087 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Baseline and audits, 2. contracts becomes compiled (unlocks the app family), 3. hw (unlocks the metrics configs), 4. recorder, logging, hub, phm, 6. Record and close, Tasks, Workflow follow-up

### Community 2089 - "CommandLineOptions"
Cohesion: 0.11
Nodes (18): CommandLineOptions, app_id, app_name, help, log_level, settings_dir, to_string(), D3. Directory-to-path mapping (+10 more)

### Community 2090 - "Decision"
Cohesion: 0.15
Nodes (12): ADR 0030 — Header cost metrics: the ratio becomes a reference; JSON reach and closure carry the targets, Baseline, Consequences, Context, D1. The ratio keeps a ceiling but loses its dated target, D2. `json_reach_share` carries the JSON target, D3. `header_closure_over_50` carries the concentration target, D4. Sampled include cost is measured, not gated per commit (+4 more)

### Community 2091 - "ADR 0002 — Telemetry handle lifetime spans the Infrastructure object"
Cohesion: 0.29
Nodes (6): ADR 0002 — Telemetry handle lifetime spans the Infrastructure object, Alternatives considered, Consequences, Context, Decision, References

### Community 2092 - "PublishResult"
Cohesion: 0.15
Nodes (9): heap_in_use(), pin_to_lowest_core(), PublishResult, heap_delta_bytes, loan_with_header, ok, producer_try_push, send_copy (+1 more)

### Community 2094 - "Документация компонента — рецепт"
Cohesion: 0.29
Nodes (6): Артефакты (именование), Аудитория и grounding, Документация компонента — рецепт, Пайплайн, Регенерация .doc, Что добывать (checklist)

### Community 2096 - "ADDED Requirements"
Cohesion: 0.14
Nodes (13): ADDED Requirements, Requirement: A failed start reaps the supervisor child, Requirement: Identity is verified before signals are sent, Requirement: Supervisor environment rejects NUL in values, Requirement: Unreapable child errors do not fabricate success, runner/process-supervision delta spec, Scenario: ECHILD during the SIGKILL leg reports unknown, Scenario: Failed handshake leaves no zombie (+5 more)

### Community 2098 - ".has_requests"
Cohesion: 0.14
Nodes (16): Application semantics, Diagnostics, Fallback selection (variant A), Platform thread fields, Quick start, See also, Thread management and CPU placement, WorkerThread (+8 more)

### Community 2099 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2101 - "Requirement: EM publishes process lifecycle"
Cohesion: 0.14
Nodes (13): MODIFIED Requirements, Requirement: EM publishes process lifecycle, Requirement: Process lifecycle notification, Requirement: Process lifecycle vocabulary, Scenario: Exhausted budget publishes Failed once, Scenario: Failed is distinguished from Terminated, Scenario: Hostile JSON leaves the event unchanged, Scenario: Lifecycle event round-trips (+5 more)

### Community 2102 - "Design"
Cohesion: 0.18
Nodes (10): Context, D1: Target remaining failure branches, not synthetic line hits, D2: Clang-tidy profile with documented exclusions, D3: Fix findings in production code, not by suppressions, Decisions, Design, Goals / Non-Goals, Migration Plan (+2 more)

### Community 2103 - "ADDED Requirements"
Cohesion: 0.14
Nodes (13): ADDED Requirements, Requirement: EM publishes process lifecycle, Requirement: Lifecycle event performance, Requirement: Process lifecycle notification, Requirement: Process lifecycle vocabulary, Scenario: Hostile JSON leaves the event unchanged, Scenario: Lifecycle event round-trips, Scenario: Lifecycle state round-trips (+5 more)

### Community 2108 - "CaptureSink"
Cohesion: 0.14
Nodes (7): CaptureSink, seen_, EngineMode, Degraded, Idle, Running, to_string()

### Community 2109 - "app_suite_test.cpp"
Cohesion: 0.13
Nodes (14): check_attempt_settings_documents(), check_background_cpu_application_settings(), check_suite_exit_document(), cpu_is_set(), dummy_control_factory(), first_allowed_cpu(), read_metadata(), test_cgroup_budgets() (+6 more)

### Community 2110 - "Requirement: Log daemon configuration JSON is strict"
Cohesion: 0.14
Nodes (13): logging/config-json Specification, Purpose, Requirement: Log daemon configuration JSON is strict, Requirement: Logger configuration JSON ignores unknown keys and non-objects, Requirements, Scenario: Malformed CPU array rejects the document, Scenario: Malformed daemon scalar rejects the document, Scenario: Malformed main thread spec rejects the document (+5 more)

### Community 2111 - "Decisions"
Cohesion: 0.18
Nodes (10): Context, D1 — Accessors return `core::Result<T*>`, D2 — Binding only in configuration mode, D4 — Memory and ordering, D5 — Migration and docs, Decisions, Design, Goals / Non-Goals (+2 more)

### Community 2112 - "Requirements"
Cohesion: 0.18
Nodes (10): Purpose, Requirement: Update completion and cancellation, Requirement: Update lock blocks TriggerIn, Requirements, Scenario: Cancel restores the previous state, Scenario: Complete restores the target, Scenario: Locked group rejects a trigger, Scenario: Other groups still switch (+2 more)

### Community 2113 - "Requirement: History is bounded and absolutely numbered"
Cohesion: 0.40
Nodes (5): Requirement: History is bounded and absolutely numbered, Scenario: Default history capacity, Scenario: Eviction keeps identity, Scenario: Large history capacity, Scenario: No runtime growth

### Community 2114 - "Decisions"
Cohesion: 0.14
Nodes (13): Context, D1. `FILE_SET HEADERS` on every target, with `BASE_DIRS include`, D2. The gate parses `target_sources(... FILE_SET HEADERS ...)`, D3. Ownership baseline for the transition, D4. Per-module `CMakeLists.txt`, root becomes orchestration, D5. Subdivision inside `exec` and `com`, D6. Install switches to file sets, Decisions (+5 more)

### Community 2116 - "Requirement: CPU core affinity"
Cohesion: 0.14
Nodes (13): MODIFIED Requirements, Requirement: CPU core affinity, Requirement: Provider configuration serialization, Scenario: Configuration formats, Scenario: Configuration JSON round-trip, Scenario: Configuration renders diagnostics, Scenario: CPU above 63 is supported, Scenario: Disabled harvesting applies nothing (+5 more)

### Community 2117 - "Tasks"
Cohesion: 0.22
Nodes (8): 1. Archive the finished changes, 2. Coverage: shared modules (both trees count the same sources), 3. Coverage: COM tree, 4. Raise the floors and close the two changes, 5. Recorded header cost, 7. The `diagnostics` decision, 8. Close out, Tasks

### Community 2118 - "RecordingSink"
Cohesion: 0.20
Nodes (4): find_record(), RecordingSink, count, records

### Community 2120 - "Design"
Cohesion: 0.29
Nodes (6): Context, Decisions, Design, Goals / Non-Goals, Risks, Verification

### Community 2122 - "MODIFIED Requirements"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: Host capacity is resolved from the host or the manifest, Requirement: Memory budgets are admitted against host memory, Scenario: A manifest override wins, Scenario: A memory budget within capacity is admitted, Scenario: Host capacity is the default, Scenario: Memory budgets over capacity are rejected, Spec Delta

### Community 2123 - "Decision"
Cohesion: 0.18
Nodes (10): A future post-release move, ADR 0021 — A compatibility shim is a recorded, dated measure, Consequences, Context, Decision, Release status at the time of the decision, Removal order, Strategy: immediate removal (+2 more)

### Community 2124 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2125 - "Proposal"
Cohesion: 0.29
Nodes (6): Capabilities, Impact, Modified Capabilities, Proposal, What Changes, Why

### Community 2126 - "nexigen-cpp — обзор проекта и инфраструктуры"
Cohesion: 0.14
Nodes (13): 1. Ключевые ограничения, 2. Архитектура: модули, 4.1 Сборка, 4.2 Тесты, 4.3 Гейты качества, 4.4 CI, 4.5 Процесс и знания, 4. Инженерная инфраструктура (+5 more)

### Community 2127 - "nexigen-exec application suites"
Cohesion: 0.18
Nodes (11): Application fields, Commands, Execution manager logging, Execution manager thread affinity, Limitations, nexigen-exec application suites, Restart and impact policy, Runtime artifacts (+3 more)

### Community 2128 - "Design"
Cohesion: 0.17
Nodes (11): Context, D1: Strict document-level semantics, D2: A status-returning entry point carries the reason, D4: The tool fails fast with the field name, D5: Tests cover the parser and the process boundary, Decisions, Design, Goals / Non-Goals (+3 more)

### Community 2129 - "Requirement: Invalid input degrades to best effort"
Cohesion: 0.29
Nodes (6): MODIFIED Requirements, Requirement: Invalid input degrades to best effort, Scenario: Malformed tracing JSON keeps defaults, Scenario: Out-of-range value is rejected, Scenario: Zero max_tracers is rejected, Spec Delta

### Community 2130 - "Decisions"
Cohesion: 0.12
Nodes (15): Context, D1 — Canonical monotonic-raw domain, offset derived at the edge, D2 — Service lives directly in `nexigen::chrono`, D3 — Snapshot record is a 16-byte value type, D4 — Single self-pinning background worker, D5 — Concurrency and memory layout, D6 — Offset sampling skew, D7 — Sink contract mirrors metrics/tracing (+7 more)

### Community 2137 - "Tasks"
Cohesion: 0.22
Nodes (8): 1. Build scaffolding, 2. `result.hpp` — error model, 3. `timestamp.hpp` — monotonic nanoseconds, 4. `spsc_ring_buffer.hpp` — layout and single-thread semantics, 5. `spsc_ring_buffer.hpp` — multithreaded contract, 6. Integration verification across build modes, Tasks, Workflow follow-up

### Community 2141 - "ADR 0050 — Metrics meter/provider declaration surfaces and installed `metrics/detail/meter_impl.hpp`"
Cohesion: 0.20
Nodes (9): ADR 0050 — Metrics meter/provider declaration surfaces and installed `metrics/detail/meter_impl.hpp`, Context, D2. `metric_provider.hpp` is a declaration surface over opaque `MetricProviderImpl`, D3. Telemetry floor reduction and include hygiene, D4. Packaging, installation, layering and probes, D5. Closure and cost results, Decision, Rejected alternatives (+1 more)

### Community 2144 - "StartReport"
Cohesion: 0.25
Nodes (6): StartReport, error, pid, Requirement: `start_suite` is split into validation, conflict check, and supervisor launch, Scenario: Already-running suite is detected, Scenario: Invalid manifest returns before any fork

### Community 2145 - "EventGapTracker"
Cohesion: 0.25
Nodes (7): EventGap, first_lost_sequence, lost_count, EventGapTracker, epoch_, last_sequence_, valid_

### Community 2146 - "Requirement: Meter counters for accepted and dropped records"
Cohesion: 0.18
Nodes (10): MODIFIED Requirements, Requirement: Meter counters for accepted and dropped records, Scenario: Accepted record increments the counter, Scenario: Counter creation failure fails initialization, Scenario: Each drop cause has its own counter, Scenario: Multi-threaded producers count without a race, Scenario: Null meter removes counter code, Scenario: Snapshot and counters agree (+2 more)

### Community 2147 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. The gate, 2. Scenario tests, 3. Delete the dead rows, 4. The spec, 5. The records, 6. Close out, Tasks

### Community 2148 - "StateDependentStartupConfig"
Cohesion: 0.06
Nodes (35): startup_configs_equal(), StateDependentStartupConfig, args, dependencies, env, restart_attempts, restart_delay_s, startup_timeout_ms (+27 more)

### Community 2149 - "Decisions"
Cohesion: 0.14
Nodes (13): Context, D1. Pin the analyzer to the PyPI wheel `clang-tidy==19.1.0.1` (LLVM 19.1.0), D2. Baseline grammar: counted `(path, check)` rows, D3. Growth fails, shrink is the only edit (ADR 0012 rule, implemented), D4. Check-family reasons, D5. Regeneration is an explicit mode, D6. One version, three call sites, D7. No layout, atomic, allocation or observability surface (+5 more)

### Community 2151 - "ThrottleTracker"
Cohesion: 0.08
Nodes (16): Delta, advance_usec, advanced, entered, recovered, tracked, Entry, group (+8 more)

### Community 2154 - "Design"
Cohesion: 0.15
Nodes (12): Context, D1 — Format detection, D2 — Minimal XML reader, D3 — ARXML profile, D4 — CLI integration, D5 — No hot-path or concurrency impact, Decisions, Design (+4 more)

### Community 2155 - "DroppedStats"
Cohesion: 0.13
Nodes (14): DroppedStats, buffer_full, rate_limited, slot_exhausted, throttled, to_string(), D1 — Granularity rule, D2 — Target file tree (~33 headers) (+6 more)

### Community 2158 - "Requirements"
Cohesion: 0.15
Nodes (12): exec/deterministic-execution Specification, Purpose, Requirement: Deterministic configuration conversion set, Requirement: Deterministic cycle clock, Requirement: Deterministic pseudo-random sequence, Requirements, Scenario: Client renders its cycle, Scenario: Config round-trips (+4 more)

### Community 2163 - "Requirement: Endpoint counters from the meter"
Cohesion: 0.22
Nodes (9): Requirement: Endpoint counters from the meter, Scenario: Counter concurrency follows the meter, Scenario: Counters leave through the metric sink, Scenario: Counters track endpoint activity, Scenario: Default meter disables counters, Scenario: Event duplicates are counted, Scenario: Meter is endpoint-scoped, Scenario: Meter is the last template argument (+1 more)

### Community 2164 - "LapSnapshot"
Cohesion: 0.05
Nodes (45): Entry, name, value, EnumTraits<nexigen::diagnostics::StopwatchState>, entries, from_string(), StopwatchState, Idle (+37 more)

### Community 2166 - "Requirement: Filters compose per view"
Cohesion: 0.40
Nodes (5): Requirement: Filters compose per view, Scenario: Errors-only, Scenario: ID filter does not hide gaps, Scenario: Identifier mask, Scenario: Incremental rebuild

### Community 2167 - "com_vocabulary_test.cpp"
Cohesion: 0.14
Nodes (3): test_message_concept(), test_safe_id_and_video_naming(), test_schema_announcer_distinct_types()

### Community 2168 - "ADR 0010 — Honest coverage baseline and the one sanctioned floor decrease"
Cohesion: 0.40
Nodes (4): ADR 0010 — Honest coverage baseline and the one sanctioned floor decrease, Consequences, Context, Decision

### Community 2170 - "read_status"
Cohesion: 0.30
Nodes (9): both_apps_running(), check_shared_restart_attempt_files(), cpu_budget(), pinned_cpu_budget(), restart_state_matches(), suite_failed_with_exit(), test_admission_control(), test_shared_suite_restart_artifacts() (+1 more)

### Community 2172 - "SseHub"
Cohesion: 0.07
Nodes (29): Context, append_chunked(), SseHub::SseHub(), Discovery, parse_since(), Session, last_heartbeat_ns, last_tree_revision (+21 more)

### Community 2173 - "RecordingMetricSink"
Cohesion: 0.16
Nodes (5): find_metric_record(), RecordingMetricSink, capacity, count, records

### Community 2174 - "Decisions"
Cohesion: 0.15
Nodes (12): Context, D1. Rename `docs/runner-suite.md` to `docs/exec-suite.md`, D2. Source of truth for every README section, D4. Keep historical records frozen, D5. Backlog and quality prose derive from commands, not memory, D6. Verification is automated where the gate already exists, D7. Follow-up contracts (separate changes), Decisions (+4 more)

### Community 2184 - "Design"
Cohesion: 0.18
Nodes (10): Context, D1. Registry schema and validation contract, D2. CMake helper and root slimming, D3. Consumers: layering gate, install-surface test, packaging smoke, docs, D4. Verification, facts and archive, Decisions, Design, Goals / Non-Goals (+2 more)

### Community 2185 - "Design"
Cohesion: 0.18
Nodes (10): Context, D1. Append-only amendment instead of rewriting history, D2. Annotate every stale facts claim in archived prose, D3. Process rule in `docs/agents/quality-gates.md`, D4. Facts and verification, Decisions, Design, Goals / Non-Goals (+2 more)

### Community 2187 - "Design"
Cohesion: 0.18
Nodes (10): Context, D1. `expected-facts.tsv` schema (change-local, strict), D2. Command contract and phase classification, D3. Amendment correctness contract, D4. Tests, docs and facts update, Decisions, Design, Goals / Non-Goals (+2 more)

### Community 2188 - "Decisions"
Cohesion: 0.17
Nodes (11): D1 — Shared field vocabulary as free functions in `include/nexigen/core/detail/json_field.hpp`, D2 — Range-checked unsigned reads replace unchecked `get<T>()`, D3 — Decomposition shape: flat `from_json` + per-type sub-parsers in the defining unit, D5 — Daemon entry points: per-tool staging, no new shared runner, D6 — Gate widening and CTest wiring, D7 — Verification mechanics, Decisions, Design (+3 more)

### Community 2189 - "ADR 0013 — The remaining module floors and their dated targets"
Cohesion: 0.40
Nodes (4): ADR 0013 — The remaining module floors and their dated targets, Consequences, Context, Decision

### Community 2190 - "RecordingMeterFixture"
Cohesion: 0.07
Nodes (14): test_loss_counters(), find_metric_record(), MeterFixture, meter, provider, sink, RecordingMeterFixture, meter (+6 more)

### Community 2191 - "ResourceGuardConfig"
Cohesion: 0.15
Nodes (11): Requirement: The shared viewer vocabulary follows the serialization contract, Scenario: Diagnostics render the guard and the splash image, Scenario: Enum names round-trip through text, formatter and JSON, Scenario: Hostile enum JSON is ignored, ResourceGuardConfig, cpu_limit_percent, entry_windows, exit_ratio (+3 more)

### Community 2192 - "ConsoleTraceSink"
Cohesion: 0.11
Nodes (7): ConsoleTraceSink, fd_, len_, line_, line_capacity, std::formatter<nexigen::tracing::ConsoleTraceSink>, to_string()

### Community 2195 - "Requirement: Daemon subscribes and drains log frames"
Cohesion: 0.29
Nodes (6): MODIFIED Requirements, Requirement: Daemon subscribes and drains log frames, Scenario: Frame arrives and is processed, Scenario: Idle daemon costs zero CPU, Scenario: Real daemon receives a published frame end-to-end, Spec Delta

### Community 2198 - "Requirement: Nanosecond UTC timestamps via calibrated clocks"
Cohesion: 0.33
Nodes (5): MODIFIED Requirements, Requirement: Nanosecond UTC timestamps via calibrated clocks, Scenario: File timestamps track wall time, Scenario: Order within file matches monotonic order, Spec Delta

### Community 2199 - "Requirement: Monotonic nanosecond stamping"
Cohesion: 0.33
Nodes (5): MODIFIED Requirements, Requirement: Monotonic nanosecond stamping, Scenario: Stamps are non-decreasing per producer, Scenario: Stamps reflect real elapsed time, Spec Delta

### Community 2200 - "SharedNodeProvider"
Cohesion: 0.05
Nodes (40): SharedNodeProvider, Context, D1 — Default provider preserves the singleton, D2 — Optional provider parameter, D3 — Null provider is a status, D4 — Diagnostics generalize over the provider, Decisions, Design (+32 more)

### Community 2201 - "DatasetInfo"
Cohesion: 0.03
Nodes (82): Экспорт на выходе, DatasetField, count, element_size, name, offset, stride, type (+74 more)

### Community 2202 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2205 - "ViewerTelemetry"
Cohesion: 0.08
Nodes (16): ViewerTelemetry::decode_latency_ns(), ViewerTelemetry::dropped(), ViewerTelemetry::handoff_depth(), ViewerTelemetry::received(), ViewerTelemetry::rejections(), ViewerTelemetry::to_string(), ViewerTelemetry::transport_errors(), std::formatter<nexigen::videoview::ViewerTelemetry> (+8 more)

### Community 2209 - "PdoDecodeResult"
Cohesion: 0.07
Nodes (26): Entry, name, value, EnumTraits<nexigen::canopen::PdoDecodeStatus>, entries, from_string(), PdoDecodeResult, count (+18 more)

### Community 2210 - "ADR 0066: Scenario traceability wave 2 — four capabilities bound truthfully and staged module floors raised"
Cohesion: 0.18
Nodes (10): ADR 0066: Scenario traceability wave 2 — four capabilities bound truthfully and staged module floors raised, Alternatives rejected, Baseline, Context, D2. Generator, ratchet and map, D3. Docs and spec, Decision, Residual debt and next waves (+2 more)

### Community 2211 - "CanChannelConfig"
Cohesion: 0.05
Nodes (46): CanChannelConfig, bit_rate, channel_id, driver_channel, drop_oldest, fd_enabled, heartbeat_interval_ns, name (+38 more)

### Community 2212 - "Requirement: Spec emptiness and fallback are explicit"
Cohesion: 0.22
Nodes (8): ADDED Requirements, Requirement: Spec emptiness and fallback are explicit, Scenario: A default spec requests nothing, Scenario: Empty primary inherits the fallback, Scenario: Every individual attribute counts as a request, Scenario: Neither argument is mutated, Scenario: Primary wins when it requests anything, Spec Delta

### Community 2213 - "StateGauge"
Cohesion: 0.09
Nodes (9): MeterPasskey, StateGauge, storage_, StateShard, seq, value, std::formatter<nexigen::metrics::StateGauge<Concurrency, Access, Reset>>, to_json() (+1 more)

### Community 2214 - "Design"
Cohesion: 0.33
Nodes (5): Context, D1 — Delete the dead compile definition, Decisions, Design, Risks / Trade-offs

### Community 2215 - "Decisions"
Cohesion: 0.17
Nodes (11): 1. `validate_start_options` decomposition, 2. `run_instance_supervisor` decomposition, 3. `Runner::stop` decomposition, 4. Keep helpers internal, 5. Test through the public API, Context, Decisions, Design (+3 more)

### Community 2216 - "ADR 0031 — Out-of-line JSON for the core vocabulary"
Cohesion: 0.15
Nodes (12): ADR 0031 — Out-of-line JSON for the core vocabulary, Baseline and prototype, Consequences, Context, D1. The vocabulary headers declare; the core library defines, D2. `nexigen_core` becomes a static library, D3. The JSON-free list checks the parser, not the forward declaration, D4. The metric follows the measurement; 40 % becomes a program (+4 more)

### Community 2220 - "ADDED Requirements"
Cohesion: 0.17
Nodes (11): ADDED Requirements, Requirement: Deterministic configuration conversion set, Requirement: Deterministic cycle clock, Requirement: Deterministic pseudo-random sequence, Scenario: Client renders its cycle, Scenario: Config round-trips, Scenario: Cycle index advances once per wait, Scenario: Different seed diverges (+3 more)

### Community 2221 - "GroupProbe"
Cohesion: 0.15
Nodes (11): ADR 0062: Compile surface wave 4 — app/synchro/exec support declaration surfaces, Context, D2. Synchro — compiled metric registration, inline hot path, D3. Exec — monitor declaration surface and runtime-state trim, Decision, Prototype, Verification, ExecutionTimeMonitor::to_string() (+3 more)

### Community 2222 - "Минимальные задержки: пошаговое руководство"
Cohesion: 0.15
Nodes (13): 0. Сначала договоритесь, что измеряете, 10. Сводка, 11. Чек-лист, 12. Как воспроизвести, 1. Собирайте Release, а не Debug (×7), 2. Не опрашивайте — просыпайтесь по событию, 3. Предзаймите чанк — держите `loan` вне горячего пути, 4. Спин вместо блокировки — если нужен последний рычаг (+5 more)

### Community 2223 - "Tasks"
Cohesion: 0.22
Nodes (8): 1. Baseline and keeper list, 2. core (8 conversions, 4 keepers), 3. sm (4 conversions, no keepers), 4. runtime (1 conversion, 2 keepers), 5. diagnostics (1 conversion), 7. Record the programme's end, Tasks, Workflow follow-up

### Community 2225 - "HttpServer"
Cohesion: 0.08
Nodes (7): SuiteTickBenchmark::SuiteTickBenchmark(), SuiteTickBenchmark, impl_, manifest, suite, HttpServer, impl_

### Community 2226 - "Requirement: Variable-size payload publication"
Cohesion: 0.33
Nodes (5): ADDED Requirements, Requirement: Variable-size payload publication, Scenario: a variable-length sample round-trips, Scenario: an oversized sample is rejected, Spec Delta

### Community 2232 - "Tasks"
Cohesion: 0.22
Nodes (8): 1. ThreadSpec helpers, 2. WorkerThread, 3. Provider migrations, 4. Build and test infrastructure, 5. Documentation, 6. Integration verification, Tasks, Workflow follow-up

### Community 2233 - "TelemetryCoreRuntime"
Cohesion: 0.15
Nodes (3): TelemetryCore<Policy, TracerCapacity, TracerThreads>::chrono(), TelemetryCoreRuntime, impl_

### Community 2234 - "Decisions"
Cohesion: 0.15
Nodes (12): Context, D1 — Reserved `MachineFG` vocabulary lives in `nexigen_exec`, D2 — The EM owns the initial transition, D3 — `Off` is EM-owned, D4 — Query service, D6 — Readiness reporting for platform processes, Decisions, Design (+4 more)

### Community 2236 - "Requirement: Suite manifest source format"
Cohesion: 0.33
Nodes (5): ADDED Requirements, Requirement: Suite manifest source format, Scenario: ARXML source is normalized, Scenario: JSON source is unchanged, Spec Delta

### Community 2237 - "Requirement: The JSON-share ceiling follows the measured split"
Cohesion: 0.11
Nodes (18): core/json-declarations Specification, Purpose, Requirement: A vocabulary header declares JSON without the parser, Requirement: ADL and output are unchanged, Requirement: The core library compiles the JSON definitions, Requirement: The JSON-share ceiling follows the measured split, Requirements, Scenario: Core is a compiled target (+10 more)

### Community 2238 - "Design"
Cohesion: 0.15
Nodes (12): Context, D1: Reuse the existing pending write error, D2: A skipped line is an `on_event` failure, D3: Rotation open failures latch but still write to the old file, D4: Tests exercise the fixed-scratch and rotation paths directly, D5: Scope boundary, Decisions, Design (+4 more)

### Community 2239 - "Decision"
Cohesion: 0.18
Nodes (10): ADR 0020 — The installed public surface is the package contract, Build budget, Consequences, Context, Decision, Deprecation is informational, One rule per migration case, Self-containment is tested, not assumed (+2 more)

### Community 2242 - "Tasks"
Cohesion: 0.29
Nodes (6): 1. The definitions header, 2. Consumers switch to the definitions header, 3. Delete the wrapper, retire the public implementation header, gate the rule, 4. Record and close, Tasks, Workflow follow-up

### Community 2243 - "Requirement: JSON-lines file sink"
Cohesion: 0.17
Nodes (11): MODIFIED Requirements, Requirement: JSON-lines file sink, Scenario: Batch becomes one JSON line, Scenario: Flush persists pending data, Scenario: JSON strings are escaped, Scenario: Legacy lines remain readable, Scenario: Monotonic instant is the source of truth, Scenario: Multiple batches append (+3 more)

### Community 2244 - "RecordingLsmSink"
Cohesion: 0.20
Nodes (6): RecordingLsmSink, calls, fail_publish, fail_requests, test_root_lifecycle_client(), test_root_lifecycle_timeouts()

### Community 2245 - "run_suite"
Cohesion: 0.36
Nodes (8): run_consumer_suite(), run_generator_suite(), run_integration_suite(), main(), run_protocol_suite(), run_runner_suite(), run_schedule_tracker_suite(), run_suite()

### Community 2247 - "RecordType"
Cohesion: 0.22
Nodes (9): RecordType, ChannelDeclare, ComPayload, GapMarker, LogFrame, MetricFrame, SpanFrame, TimeSync (+1 more)

### Community 2248 - "ADDED Requirements"
Cohesion: 0.22
Nodes (8): ADDED Requirements, Purpose, Requirement: ex_stopwatch demonstrates loop tick budgeting, Requirement: ex_stopwatch is buildable, runnable, and a CTest smoke test, Scenario: Example runs to exit zero, Scenario: Example seeds its own data and needs no harness, Scenario: Tick budget run prints per-tick timing, Spec Delta

### Community 2251 - "Tasks"
Cohesion: 0.20
Nodes (9): 1. Leaf enums (settings vocabulary), 2. settings_io, 3. shard_pool, 4. thread_management — leaf enums, 5. thread_management — structs/classes, 6. Single-entity confirmation, 7. Include-site updates, 8. Verification (+1 more)

### Community 2252 - "ADDED Requirements"
Cohesion: 0.17
Nodes (11): ADDED Requirements, Purpose, Requirement: Drop count crosses the process boundary, Requirement: Iceoryx2 logger diagnostics, Requirement: Worker publishes frames off the hot path, Scenario: A frame reaches a subscriber, Scenario: Logger renders its state, Scenario: Overflow is reported in the next frame (+3 more)

### Community 2253 - "Proposal"
Cohesion: 0.20
Nodes (9): Capabilities, Impact, Measured before/after (prototype, 2026-12-11), Modified Capabilities, New Capabilities, Proposal, What Changes, What the numbers say (+1 more)

### Community 2254 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2255 - "Decisions"
Cohesion: 0.17
Nodes (11): Context, D1. Keep P3-40 open; an archive directory is not evidence of implementation, D2. Restore the archived change verbatim, D3. Remove only the prematurely synced requirements from the main latency spec, D4. `TODO.md` wording: precise state, preserved history, unchanged checkbox semantics, D5. Facts refresh and changelog, Decisions, Design (+3 more)

### Community 2259 - "combine"
Cohesion: 0.11
Nodes (18): fsync_fd(), open_output(), combine(), D3 — `sink_io`: three small free functions, sinks keep their public shapes, 1. `core::sink_pack` — fan-out scaffold (additive), 2. `core::sink_io` — fd plumbing (additive), 3. Composite fan-out migration (chrono / metrics / tracing), 4. File-sink migration (metrics / tracing ×2 / chrono) (+10 more)

### Community 2260 - "Tasks"
Cohesion: 0.20
Nodes (9): 1. Suite vocabulary headers, 2. Instance vocabulary headers, 3. `StartOptions` / `Runner` split, 4. Detail helper headers, 5. Deduplicate helpers, 6. Complete the enum split, 7. Hygiene, 8. Verification (+1 more)

### Community 2261 - "Requirement: Overwrite presents one row per CAN key"
Cohesion: 0.33
Nodes (6): Requirement: Overwrite presents one row per CAN key, Scenario: Changed bytes fade, Scenario: Gap resets statistics, Scenario: Latest state per key, Scenario: Period statistics, Scenario: Row capacity is bounded

### Community 2262 - "Design: Extract ChildProcess Class"
Cohesion: 0.18
Nodes (10): 1. Thin wrapper, not a reimplementation, 2. Ownership of the attempt counter, 3. Public value-type fields, 4. `RuntimeApp` becomes a type alias, Context, Decisions, Design: Extract ChildProcess Class, Goals / Non-Goals (+2 more)

### Community 2263 - "Requirement: Subscriber receive"
Cohesion: 0.18
Nodes (10): MODIFIED Requirements, Requirement: Subscriber receive, Requirement: Zero-copy publication, Scenario: Custom header is written before send and read after receive, Scenario: Loan and send delivers the message, Scenario: Loan without send returns the slot, Scenario: Received sample is the published value, Scenario: Released sample returns to the pool (+2 more)

### Community 2264 - "Design"
Cohesion: 0.22
Nodes (8): Context, D1 — Extract five private phase helpers from `run_loop`, D2 — Preserve ordering and the `continue` semantics exactly, Decisions, Design, Goals / Non-Goals, Migration Plan, Risks / Trade-offs

### Community 2266 - "resolve_start"
Cohesion: 0.06
Nodes (31): StartResolution, realigned, start_time_ns, Final archive fact correction, Post-Archive Amendment: quick-hygiene-closeout, Successor archive correction (2026-12-21 enforce-archived-facts), Tidy baseline accounting, Context (+23 more)

### Community 2267 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2268 - "Proposal: Strengthen the JSON Field-Extraction Vocabulary Rule"
Cohesion: 0.20
Nodes (9): Affected code (follow-up implementation, not this change), Breaking changes, Capabilities, Impact, Modified Capabilities, New Capabilities, Performance, Proposal: Strengthen the JSON Field-Extraction Vocabulary Rule (+1 more)

### Community 2270 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 2271 - "Proposal"
Cohesion: 0.22
Nodes (8): Capabilities, Impact, Measured classification (2026-12-12), Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2272 - "UnrecoverableState"
Cohesion: 0.23
Nodes (4): to_string(), UnrecoverableState, project_hook_, terminator_

### Community 2273 - "uint64_t"
Cohesion: 0.03
Nodes (73): HostClockSource, self, HostClockState, tsc_is_clocksource, tsc_synchronized, Context, D1 — Bracket each counter read with two canonical reads, D2 — Keep the tightest of a bounded number of attempts (+65 more)

### Community 2274 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Honest scoring reader, 2. Re-baseline the gate, 3. Core survivors, 4. Chrono survivors, 5. Integration, Tasks, Workflow follow-up

### Community 2275 - "NamedFlag"
Cohesion: 0.25
Nodes (4): CanErrorFlags::to_string(), NamedFlag, flag, name

### Community 2276 - "Requirement: The JSON-free property is listed and checked"
Cohesion: 0.20
Nodes (9): MODIFIED Requirements, Purpose, Requirement: The JSON-free property is listed and checked, Scenario: A clean listed header passes, Scenario: A forward-declared JSON pair is allowed, Scenario: A listed header that reaches JSON fails, Scenario: A stale list entry fails, Scenario: The check runs with the other static gates (+1 more)

### Community 2277 - "Requirement: Merge precedence is file then environment"
Cohesion: 0.15
Nodes (13): ADDED Requirements, Requirement: Merge precedence is file then environment, Requirement: Runnable single-file settings example, Requirement: Settings source is explicit, Scenario: Absent environment keeps the file value, Scenario: Absent everywhere keeps default, Scenario: Caller supplies the path, Scenario: Empty path yields defaults (+5 more)

### Community 2278 - "NamedFlag"
Cohesion: 0.25
Nodes (4): CanFrameFlags::to_string(), NamedFlag, flag, name

### Community 2279 - "Requirement: Installable header and library tree"
Cohesion: 0.20
Nodes (9): MODIFIED Requirements, Purpose, Requirement: Installable header and library tree, Scenario: Archives are installed, Scenario: Detail headers are not installed, Scenario: Every installed header compiles on its own, Scenario: Headers are installed, Scenario: No source file is installed under include (+1 more)

### Community 2281 - "Tasks"
Cohesion: 0.22
Nodes (8): 1. Fact extraction and canonical facts region, 2. Facts regions in the covered documents and stale-prose cleanup, 3. Module table metadata parity, 4. Diagram edge parity, 5. Scenario tests and process documentation, 6. Verification and closure, Tasks, Workflow follow-up

### Community 2282 - "Decisions"
Cohesion: 0.08
Nodes (21): `OBS-HOT-MET` — metrics-first hot path, RegistrationFailure, code, instrument, to_string(), Context, D10: Document the project-wide embedding scenarios, D11: Trace spans and PHM/SM correlation are deferred (+13 more)

### Community 2283 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2284 - "ADDED Requirements"
Cohesion: 0.20
Nodes (9): ADDED Requirements, Purpose, Requirement: Word binaries are manual release-checklist artifacts, Requirement: Word export helper is reproducible and self-tested, Scenario: Missing LibreOffice modifies no target, Scenario: Release documentation identifies the manual step, Scenario: Self-test is a registered quality test, Scenario: Self-test runs without LibreOffice (+1 more)

### Community 2285 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Baseline, 2. Group A — mechanical (22 → 16), 3. Group B — structural (16 → 13), 4. Measure, budget, verify, 5. Record and close, Tasks, Workflow follow-up

### Community 2286 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2287 - "Requirement: Installable header and library tree"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Purpose, Requirement: Installable header and library tree, Scenario: Archives are installed, Scenario: Detail headers are not installed, Scenario: Every installed header compiles on its own, Scenario: Headers are installed, Spec Delta

### Community 2288 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2289 - "Decisions"
Cohesion: 0.20
Nodes (9): Context, D1. App COM target: ≥ 96.7 %, D2. Dated file floors: ≥ 99.0 % each, D3. `com` residual triage, D4. Ratchet, artifacts and verification, Decisions, Design, Goals / Non-Goals (+1 more)

### Community 2290 - "quality/docs-export Specification"
Cohesion: 0.20
Nodes (9): Purpose, quality/docs-export Specification, Requirement: Word binaries are manual release-checklist artifacts, Requirement: Word export helper is reproducible and self-tested, Requirements, Scenario: Missing LibreOffice modifies no target, Scenario: Release documentation identifies the manual step, Scenario: Self-test is a registered quality test (+1 more)

### Community 2291 - "SpanRecord"
Cohesion: 0.03
Nodes (105): SpanRecord, attribute_count, attributes, column, end, file_name, flag_ended_explicit, flags (+97 more)

### Community 2292 - "can_open_log_policy.cpp"
Cohesion: 0.26
Nodes (7): CanOpenLogPolicy::to_string(), CanOpenLogPolicy::validate(), from_json(), read_bounded(), read_level(), to_json(), valid_level()

### Community 2293 - "bus_meter_registry.cpp"
Cohesion: 0.31
Nodes (5): BusMeterRegistry::release(), BusMeterRegistry::reserve(), BusMeterRegistry::reserved_count(), valid_bus_name(), valid_version()

### Community 2294 - "Tasks"
Cohesion: 0.07
Nodes (26): Actual closure counts and duplicate-heading discrepancy, Final archive fact correction, Follow-up spec cleanup, Post-Archive Amendment: scenario-traceability-wave2, Post-follow-up facts, Successor archive correction (2026-12-21 enforce-archived-facts), Context, D1. Truthful binding protocol and test placement (+18 more)

### Community 2295 - "Requirement: The heatmap is derived from bounded history"
Cohesion: 0.33
Nodes (6): Requirement: The heatmap is derived from bounded history, Scenario: Click-to-record, Scenario: Column cap, Scenario: Estimated bus load, Scenario: Measured bus load, Scenario: Missing bitrate

### Community 2297 - "Design"
Cohesion: 0.29
Nodes (6): Context, Decisions, Design, Goals / Non-Goals, Risks, Verification

### Community 2298 - "Design"
Cohesion: 0.15
Nodes (12): Context, D1. Classification is rule-driven, not taste-driven, D2. Demotion is not a rename: the includer must change, D3. The budget is two numbers, both shrink-only, D4. A list for what cannot yet be demoted, D5. Documentation drift is reconciled with custom-policy-definitions, Decisions, Design (+4 more)

### Community 2299 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2300 - "Proposal"
Cohesion: 0.29
Nodes (6): Capabilities, Impact, Modified Capabilities, Proposal, What Changes, Why

### Community 2301 - "Requirement: Quickstart application stays within the line budget"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Purpose, Requirement: Quickstart application stays within the line budget, Scenario: Main body is small, Scenario: Missing app id is rejected, Scenario: Standalone run does not need chronod, Spec Delta

### Community 2302 - "Tasks"
Cohesion: 0.20
Nodes (9): 1. Runner: identity gate before kill (P1-5), 2. Runner: waitpid outcome honesty + failed-start reaping (P1-6, P1-14), 3. Logging: spam config race + dead SPSC pair + TLS pool cache (P1-9, P1-7, P1-10), 4. Metrics: get_meter serialization (P1-8), 5. Tracing: int8 slot invariant (P1-11), 6. Chrono: start guard (P1-12), 7. Hub: IPv6 listen + CLI loopback fix (P1-13), 8. Full verification matrix (+1 more)

### Community 2303 - "CPU binding, schedulers, and thread priorities in nexigen::exec"
Cohesion: 0.08
Nodes (22): Platform controls and least privilege, Платформенные ограничения и least privilege, Child RT priority (opt-in), CPU binding, schedulers, and thread priorities in nexigen::exec, EM thread placement: control thread pinned and real-time, Key points, Manifest examples, Resource group: cgroup CPU budget + default affinity (+14 more)

### Community 2304 - "Proposal"
Cohesion: 0.17
Nodes (10): Amendment, Final archive fact correction, Post-archive fact correction, Successor archive correction (2026-12-21 enforce-archived-facts), Capabilities, Impact, Modified Capabilities, Proposal (+2 more)

### Community 2306 - "Proposal"
Cohesion: 0.22
Nodes (8): Capabilities, Impact, Measured effect, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2307 - "ADR 0049 — Baseline-backed build-budget governance"
Cohesion: 0.33
Nodes (5): ADR 0049 — Baseline-backed build-budget governance, Consequences, Context, Rejected alternatives, Verification references

### Community 2308 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Decompose `ShardPool::claim_slot`, 2. Decompose `Producer::emit`, 3. Verification, Tasks, Workflow follow-up

### Community 2310 - "Requirement: COM builds use one documented RTTI mode and production code stays RTTI-free"
Cohesion: 0.22
Nodes (8): ADDED Requirements, Requirement: COM builds use one documented RTTI mode and production code stays RTTI-free, Scenario: COM build uses one RTTI mode, Scenario: COM-free build enforces no RTTI, Scenario: Documentation and OpenSpec agree with the build, Scenario: Production code cannot use RTTI constructs, Scenario: Tests may opt in only for ABI pins, Spec Delta

### Community 2311 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Baseline and rank table, 2. Module skeleton and targets, 3. Move and compile the runtime bodies, 4. Migrate includers, 5. Budget, record, close, Tasks, Workflow follow-up

### Community 2312 - "Decisions"
Cohesion: 0.20
Nodes (9): Context, D1. Exact selected slice and ownership, D2. Production fixes preserve behavior and API, D3. Analyzer fixes in tests keep test intent, D4. Baseline regeneration and documentation, Decisions, Design, Goals / Non-Goals (+1 more)

### Community 2313 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2314 - "Design"
Cohesion: 0.29
Nodes (6): Context, Decisions, Design, Goals / Non-Goals, Risks, Verification

### Community 2315 - "ADDED Requirements"
Cohesion: 0.40
Nodes (4): ADDED Requirements, Requirement: Complexity of decomposed functions stays within the project target, Scenario: Post-refactor lizard report, Spec Delta

### Community 2317 - "ADDED Requirements"
Cohesion: 0.40
Nodes (4): ADDED Requirements, Requirement: Complexity of decomposed functions stays within the project target, Scenario: Post-refactor lizard report, Spec Delta

### Community 2318 - "execution_manager_logging_test.cpp"
Cohesion: 0.14
Nodes (26): capture_stderr(), contains(), cpu_is_set(), EnvGuard, had, name, saved, first_allowed_cpu() (+18 more)

### Community 2320 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Target table and parser, 2. The rules, 3. Wire the gate and document it, 4. Repair the declarations, 5. Record and close, Tasks, Workflow follow-up

### Community 2321 - "Requirement: Producer-announced payload schema"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: Producer-announced payload schema, Scenario: a late consumer learns the schema, Scenario: a producer publishes its schema, Scenario: the schema names the type, Spec Delta

### Community 2324 - "Proposal"
Cohesion: 0.07
Nodes (23): Amendment, Final archive fact correction, Post-archive fact correction, Subsequent archive fact correction, Successor archive correction (2026-12-21 enforce-archived-facts), Context, D1. Exact amendment content for `disambiguate-remaining-scenario-headings`, D2. Close-out process rule in `docs/agents/quality-gates.md` (+15 more)

### Community 2325 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2327 - "json_format_test.cpp"
Cohesion: 0.18
Nodes (8): ParsedLogLine, has_boot, has_mono, timestamp, read_log_line(), test_json_scenario_field_shape(), test_legacy_log_line_reader(), test_logging_json_rejections()

### Community 2328 - "Design"
Cohesion: 0.25
Nodes (7): Context, D1 — `serialization_mandate.hpp` kept intact, D2 — `thread_management.hpp` becomes a free-function utility, Decisions, Design, Risks / Trade-offs, Target file tree (~20 headers)

### Community 2330 - "PodPayload"
Cohesion: 0.21
Nodes (11): test_wave1_method_and_server_edges(), wave1_method_exchange(), wave1_method_second_pending(), MethodRequest, id, MethodResponse, value, PodPayload (+3 more)

### Community 2335 - ".intern"
Cohesion: 0.06
Nodes (26): Context, D1 — A process-wide relaxed counter in `detail/`, Decisions, Design, Goals / Non-Goals, Risks / Trade-offs, Capabilities, Impact (+18 more)

### Community 2336 - "Decision"
Cohesion: 0.22
Nodes (8): ADR 0070: Mutation wave 1 — behavior tests and raised module floors, Context, D1. Deterministic behavior tests in existing suites only, D2. Evidence mapping, D3. Measured result and ratchet, D4. Residual survivors and rejected alternatives, Decision, Verification

### Community 2337 - "Спецификация требований к демону логирования (LogDaemon)"
Cohesion: 0.25
Nodes (7): 1. Введение и область применения, 2. Жизненный цикл и системное окружение (Lifecycle & Infrastructure), 3. Маршрутизация и раздельная фильтрация по приемникам (Sink-Specific Filtering), 4. Сохранение на диск и кольцевая ротация (Storage Management), 5. Сетевая трансляция и динамическое управление (Network Sinks & Control), 6. Конфигурация (LogDaemon Manifest), Спецификация требований к демону логирования (LogDaemon)

### Community 2340 - "Design"
Cohesion: 0.15
Nodes (12): Context, D1. Opaque state plus forward-declared pointer types, D2. Explicit instantiation per built-in policy, D3. Custom policies include the definitions unit, D4. `fprintf` moves out of the library, D5. Closure budget as a static gate, Decisions, Design (+4 more)

### Community 2341 - "Tasks"
Cohesion: 0.50
Nodes (3): 1. Remove the dead macro definition, 2. Verification, Tasks

### Community 2345 - "recd_schema_smoke.sh"
Cohesion: 0.60
Nodes (3): recd_schema_smoke.sh script, wait_for_log(), wait_for_service()

### Community 2346 - "Tasks"
Cohesion: 0.22
Nodes (8): 1. Baseline and scaffolding, 2. Decompose `validate_start_options`, 3. Decompose `run_instance_supervisor`, 4. Decompose `Runner::stop`, 5. Extend unit tests, 6. Verification and quality gates, Tasks, Workflow follow-up

### Community 2347 - "nexigen-videoview/main.cpp"
Cohesion: 0.10
Nodes (4): ensure_thread_names(), main(), monotonic_now_ns(), run()

### Community 2348 - ".harvest_status"
Cohesion: 0.13
Nodes (15): D5 — Status storage and memory orders, Requirement: Provider diagnostics binding, Scenario: A bound callback receives provider events, Scenario: Status is pollable without I/O, Scenario: Unbound provider stays silent, 3. Metric provider diagnostics, MODIFIED Requirements, Requirement: Provider diagnostics binding (+7 more)

### Community 2349 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2350 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 2351 - "Tasks"
Cohesion: 0.22
Nodes (8): 1. Directory relocation, 2. Namespace and string sweep, 3. Build system, 4. Spec capability relocation, 5. Grep gate, 6. Full gate, Tasks, Workflow follow-up

### Community 2352 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 2353 - "Tasks"
Cohesion: 0.22
Nodes (8): 1. Readiness reporting, 2. Dependency-ordered startup, 3. Function Groups, 4. SafeState priority, 5. Recovery policy and crash cleanup, 6. Tests, 7. Gates, Tasks

### Community 2354 - "resource_guard.cpp"
Cohesion: 0.21
Nodes (5): ResourceGuard::observe(), ResourceGuard::recompute_due(), ResourceGuard::to_string(), ResourceGuardConfig::to_string(), to_string()

### Community 2355 - "Tasks"
Cohesion: 0.29
Nodes (6): 1. Release status and budget, 2. Remove the subdivision shims, 3. Remove the contracts shims, 4. Surface, records, close, Tasks, Workflow follow-up

### Community 2356 - "2. Where does a type go"
Cohesion: 0.17
Nodes (11): 10. Exceptions and baselines, 11. Pre-implementation checklist, 1. Dependency direction, 2. Where does a type go, 3. `detail/` and shared utilities, 4. Optional dependencies and gating, 5. Hot path and cold path, 6. Duplication and isolation (+3 more)

### Community 2357 - "Requirement: Coverage denominator is the built source set"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: Coverage denominator is the built source set, Scenario: An unbuilt file is not scored, Scenario: An undeclared exclusion is rejected, Scenario: An unexecuted file scores zero, Scenario: Exclusion is visible, Scenario: Product floors remain product-only, Scenario: Tool-colocated tests are reported separately

### Community 2358 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 2359 - "Requirement: Installable header and library tree"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: Installable header and library tree, Scenario: Archives are installed, Scenario: Detail headers are not installed, Scenario: Every installed header compiles on its own, Scenario: Headers are installed, Scenario: No source file is installed under include, Spec Delta

### Community 2361 - "Tasks"
Cohesion: 0.22
Nodes (8): 1. Recovery vocabulary and message formats, 2. Execution Manager: asynchronous restart, 3. Execution Manager: lifecycle event content, 4. State Manager: real actuation and acknowledgement, 5. Platform Health Management: routing, exhaustion, acknowledgement budget, 6. Integration verification, Tasks, Workflow follow-up

### Community 2363 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Fix the Mull parsing and re-measure, 2. Raise the floors and verify the gate, 3. Fix-on-failure (only if a module is under 65 %), 4. Close out quality-9-5, Tasks

### Community 2366 - "Requirement: Find searches visible order without filtering"
Cohesion: 0.40
Nodes (5): Requirement: Find searches visible order without filtering, Scenario: Cyclic navigation, Scenario: Overwrite find, Scenario: Trace find, Scenario: Zero matches

### Community 2369 - "Proposal"
Cohesion: 0.22
Nodes (8): Capabilities, Impact, Modified Capabilities, New Capabilities, Non-Goals, Proposal, What Changes, Why

### Community 2370 - "Decision"
Cohesion: 0.20
Nodes (9): ADR 0042 — Architecture facts parity in docs and README, Consequences, Context, D1. Extend the existing checker; compute one canonical fact set, D2. Generated facts region with explicit `--write`, D3. Module-table metadata parity, D4. Diagram edges equal the direct module include graph, D5. Documentation, tests and process (+1 more)

### Community 2371 - "Tasks"
Cohesion: 0.07
Nodes (23): Context, D1 — `Publisher::send_copy(const T&)` как тонкий проброс, а не новая абстракция, D2 — Телеметрия: один общий хелпер, тот же layout и порядок памяти, D3 — Слияние ошибок loan/send допустимо, потому что синки их уже не различают, D4 — Переводим только три hot-path синка, D5 — Требование `tracing/iceoryx2-trace-sink` не переписываем, D6 — Бенчмарк: отдельная ветка `(a2)`, а не замена `(a)`, D7 — Память и конкурентность (+15 more)

### Community 2373 - "Proposal"
Cohesion: 0.22
Nodes (8): Capabilities, Impact, Modified Capabilities, New Capabilities, Non-Goals, Proposal, What Changes, Why

### Community 2374 - "Requirement: The viewer captures read-only CAN channels"
Cohesion: 0.40
Nodes (5): Requirement: The viewer captures read-only CAN channels, Scenario: Eight live channels, Scenario: Ninth live channel is rejected, Scenario: No transmit service, Scenario: Publisher appears later

### Community 2392 - "Design"
Cohesion: 0.18
Nodes (10): Context, D1. Fresh serialized baseline before edits, D2. Raise floors only after measured behavior tests, D3. Behavior-test rules, D4. Measurement artifacts, ratchet and ADR, Decisions, Design, Goals / Non-Goals (+2 more)

### Community 2393 - "Tasks"
Cohesion: 0.22
Nodes (8): 1. Header ownership, 2. Ownership in the link check, 3. Per-module build definitions, 4. Subdivide `exec`, 5. Subdivide `com`, 6. Install from file sets, document, close, Tasks, Workflow follow-up

### Community 2394 - "Tasks"
Cohesion: 0.40
Nodes (4): 1. Confirm the four bullets are delivered, 2. Rewrite the layering section, 3. Close out, Tasks

### Community 2395 - "Requirement: Installable header and library tree"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: Installable header and library tree, Scenario: Archives are installed, Scenario: Detail headers are not installed, Scenario: Every installed header compiles on its own, Scenario: Headers are installed, Scenario: No source file is installed under include, Spec Delta

### Community 2396 - "Requirement: Payload type name identity"
Cohesion: 0.33
Nodes (5): ADDED Requirements, Requirement: Payload type name identity, Scenario: an event associates with its announced schema, Scenario: the transport and descriptor agree on the name, Spec Delta

### Community 2397 - "Requirement: Manifest launch settings reach each child"
Cohesion: 0.25
Nodes (8): Requirement: Manifest launch settings reach each child, Scenario: Arguments are passed exactly, Scenario: CPU affinity is restricted, Scenario: Environment additions are visible to the child, Scenario: Identity variables take precedence, Scenario: Idle timeout terminates the application, Scenario: Rejected affinity is a launch failure, Scenario: Resolved identifier is passed via argv

### Community 2398 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2399 - "Tasks"
Cohesion: 0.14
Nodes (12): Amendment, Final archive fact correction, Successor archive correction (2026-12-21 enforce-archived-facts), 0. Baseline and fresh uncovered inventory, 1. App COM coverage → ≥ 96.7 %, 2. File coverage targets → ≥ 99.0 %, 3. `com` residual audit, 4. Ratchet finalization, ADR and documentation (+4 more)

### Community 2400 - "Requirement: Machine declares capacity"
Cohesion: 0.33
Nodes (5): MODIFIED Requirements, Requirement: Machine declares capacity, Scenario: Host capacity round-trips, Scenario: Zero capacity means the host default, Spec Delta

### Community 2402 - "Спецификация требований к модулю Communication Management (nexigen::com) на базе iceoryx2"
Cohesion: 0.25
Nodes (7): 1. Введение и область применения, 2. Модель взаимодействия (Communication Patterns), 3. Динамический поиск сервисов (Service Discovery & Namespace), 4. Архитектурная абстракция и управление памятью (Zero-Copy & Memory Management), 5. Качество обслуживания и диагностика очередей (QoS & Diagnostics), 6. Конфигурация (Service Manifest), Спецификация требований к модулю Communication Management (nexigen::com) на базе iceoryx2

### Community 2403 - "Вынести `recorder/schema_layout.hpp` в будущий `wire::schema`"
Cohesion: 0.33
Nodes (5): Вынести `recorder/schema_layout.hpp` в будущий `wire::schema`, Комментарии, Контекст, Критерии готовности, Что сделать

### Community 2405 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 2406 - "Перенести `can_client`, `can_tool_options` и `eds_binding` в `tools`"
Cohesion: 0.33
Nodes (5): Комментарии, Контекст, Критерии готовности, Перенести `can_client`, `can_tool_options` и `eds_binding` в `tools`, Что сделать

### Community 2407 - "Requirement: The viewer captures read-only CAN channels"
Cohesion: 0.40
Nodes (5): Requirement: The viewer captures read-only CAN channels, Scenario: Eight live channels, Scenario: Ninth live channel is rejected, Scenario: No transmit service, Scenario: Publisher appears later

### Community 2408 - "Requirement: Installable header and library tree"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: Installable header and library tree, Scenario: Archives are installed, Scenario: Detail headers are not installed, Scenario: Every installed header compiles on its own, Scenario: Headers are installed, Scenario: No source file is installed under include, Spec Delta

### Community 2409 - "MetricRecord"
Cohesion: 0.02
Nodes (102): MetricRecord, access, concurrency, identity, kind, reset, reject_payload_access(), std::formatter<nexigen::metrics::MetricRecord> (+94 more)

### Community 2410 - "Requirement: UTC is an explicitly estimated presentation"
Cohesion: 0.40
Nodes (5): Requirement: UTC is an explicitly estimated presentation, Scenario: Anchor jump, Scenario: No fabricated timestamp, Scenario: Time base available, Scenario: Time base unavailable

### Community 2411 - "ADR 0057: Canonical viewer-enabled COM coverage tier and coverage tiers"
Cohesion: 0.25
Nodes (7): ADR 0057: Canonical viewer-enabled COM coverage tier and coverage tiers, Aggregate scope selection and validation, Canonical COM coverage tier includes the three headless viewers, Consequences, Coverage debt closure, Decision, Ratchet rows

### Community 2412 - "Tasks"
Cohesion: 0.29
Nodes (6): 1. `core::affinity` — the one implementation (additive), 2. Module shims (call sites unchanged), 3. Remove the four copy units, 4. Verification matrix (project rules), 5. Wrap-up, Tasks

### Community 2413 - "Requirement: probe_thread_spec checks a spec on a throwaway thread"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: probe_thread_spec checks a spec on a throwaway thread, Scenario: BestEffort partial application succeeds, Scenario: Probe thread does not outlive the call, Scenario: Required failure is returned, Spec Delta

### Community 2414 - "TelemetryCoreRuntime::Impl"
Cohesion: 0.22
Nodes (6): TelemetryCoreRuntime::begin_tick(), TelemetryCoreRuntime::chrono(), TelemetryCoreRuntime::detach_time_base(), TelemetryCoreRuntime::Impl, bootstrap_, time_base_

### Community 2416 - "Requirement: Every loss is visible and classified"
Cohesion: 0.40
Nodes (5): Requirement: Every loss is visible and classified, Scenario: Driver drop, Scenario: Hardware-sequence gap, Scenario: Ingress overflow, Scenario: Sequence status is not double-counted

### Community 2417 - "Using nexigen::app::TelemetryCore"
Cohesion: 0.17
Nodes (12): A complete example, Failure is rollback, not partial, One process, one signal owner, Prerequisites, Shutdown drains twice, Signals become a stop reason, The build order is a lifetime contract, The declaration order is the teardown order (+4 more)

### Community 2418 - "tracing_settings.cpp"
Cohesion: 0.08
Nodes (44): Context, D1 — Named constant `max_tracers_limit` in `tracer_provider_config.hpp`, D2 — Tie `TracerProvider::tracer_pool_capacity` to the constant, D3 — Rewrite `read_max_tracers` to one range check and one message, D4 — Point `apply_env_max_tracers` at the constant, Decisions, Design, Goals / Non-Goals (+36 more)

### Community 2422 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2423 - "Requirement: Recovery acknowledgement channel"
Cohesion: 0.33
Nodes (5): ADDED Requirements, Requirement: Recovery acknowledgement channel, Scenario: Acknowledgement reaches the PHM daemon, Scenario: No PHM subscriber is harmless, Spec Delta

### Community 2429 - "Requirement: Suite status reports aggregate and application state"
Cohesion: 0.29
Nodes (7): Requirement: Suite status reports aggregate and application state, Scenario: Degraded and failed suites are distinguishable, Scenario: JSON output matches text output, Scenario: Running suite reports every application, Scenario: Status is independent of the query route, Scenario: Stopped suite reports stopped, Scenario: Unknown suite has no record

### Community 2430 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Suite types and manifest, 2. Launch options for a single instance, 3. Suite metadata and startup, 4. Restart and impact policy, 5. CLI and documentation, 6. Integration verification, Tasks

### Community 2432 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2433 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2434 - "MODIFIED Requirements"
Cohesion: 0.25
Nodes (7): MODIFIED Requirements, Requirement: Per-thread shard ownership, Requirement: Pre-allocated provider memory, Scenario: Recording runs allocation-free, Scenario: Threads beyond the pool drop visibly, Scenario: Up to 32 producer threads get exclusive shards, Spec Delta

### Community 2435 - "VideoWriter"
Cohesion: 0.08
Nodes (12): Sink, VideoWriter, header_written_, kAlignment, Requirement: Consumer sink contract, Scenario: Batch-aware sink receives the batch boundary, Scenario: Delivery uses on_event, Scenario: Failure report is cleared and draining continues (+4 more)

### Community 2437 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Baseline and seams, 2. Scenario resolution, 3. Reporting, 4. Process orchestration, 5. Behavior and quality verification, Tasks, Verification note

### Community 2438 - "Design"
Cohesion: 0.25
Nodes (7): Context, Decisions, Design, Goals / Non-Goals, Migration Plan, Open Questions, Risks / Trade-offs

### Community 2439 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2440 - "VideoDrain"
Cohesion: 0.07
Nodes (21): Stream, announced_config, channel, config, last_epoch, service, stream_name, subscriber (+13 more)

### Community 2441 - "Design"
Cohesion: 0.25
Nodes (7): Context, Decisions, Design, Goals / Non-Goals, Migration Plan, Open Questions, Risks / Trade-offs

### Community 2442 - "Requirement: AccessDenied transition result"
Cohesion: 0.33
Nodes (5): ADDED Requirements, Requirement: AccessDenied transition result, Scenario: AccessDenied round-trips, Scenario: Existing results keep their values, Spec Delta

### Community 2443 - "Tasks"
Cohesion: 0.29
Nodes (6): 1. Baseline the measurement, 2. Raise the module floors, 3. Raise the COM module and branch floors, 4. Verify, 5. Close out, Tasks

### Community 2444 - "Tasks"
Cohesion: 0.40
Nodes (4): 1. Mutation runtime budget (8.2), 2. Aggregate-gate local/CI parity (13.2), 3. Close out quality-9-5, Tasks

### Community 2445 - "ExecutionManagerMetricSink"
Cohesion: 0.09
Nodes (9): ExecutionManagerMetricSink, to_string(), Iceoryx2ExecutionManagerMetricSink, config_, node_, sink_, started_, make_metric_sink() (+1 more)

### Community 2446 - ".validate"
Cohesion: 0.18
Nodes (10): D2. Configuration validation before allocation, 2. Provider configuration validation, Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes (+2 more)

### Community 2447 - "SyncConsumerImpl"
Cohesion: 0.06
Nodes (31): SyncConsumer<Logger>::attached_to_set(), SyncConsumer<Logger>::check_sync_loss(), SyncConsumer<Logger>::check_timeout(), SyncConsumer<Logger>::consume_activation(), SyncConsumer<Logger>::create(), SyncConsumer<Logger>::drain(), SyncConsumer<Logger>::next_wait_timeout(), SyncConsumer<Logger>::on_any_phase() (+23 more)

### Community 2448 - "Requirement: PHM manifest carries background thread specs"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: PHM manifest carries background thread specs, Scenario: Empty specs preserve inherited attributes, Scenario: Empty storage spec inherits the background fallback, Scenario: Storage spec overrides the background fallback, Scenario: Thread specs round-trip through JSON, Spec Delta

### Community 2449 - "Requirement: Position snapshots for barrier targeting"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: Position snapshots for barrier targeting, Scenario: Consumer position advances on pop, Scenario: Producer position advances on push, Scenario: Third thread observes a snapshot, Spec Delta

### Community 2450 - "Tasks"
Cohesion: 0.29
Nodes (6): 1. Intrusive live-pool registry, 2. Tests, 3. Documentation, 4. Integration verification, Tasks, Workflow follow-up

### Community 2451 - "RunConfig"
Cohesion: 0.04
Nodes (68): lowest_allowed_cpu(), parse_cpu(), pin_current_thread(), raw_monotonic_ns(), verify_clock(), notify_and_drain(), Payload, bytes (+60 more)

### Community 2452 - "Requirement: The application header declares the facade and does not define the runtime"
Cohesion: 0.25
Nodes (7): MODIFIED Requirements, Requirement: The application header declares the facade and does not define the runtime, Scenario: Standalone inclusion cost drops, Scenario: The adapter's standalone include cost drops, Scenario: The facade's transitive closure stays within budget, Scenario: The header carries no runtime body, Spec Delta

### Community 2454 - "honest-tidy-baseline — measurements (task 1.1–1.3)"
Cohesion: 0.29
Nodes (6): 1.1 The pin, 1.2 Pinned LLVM 19.1.0, `--scope all`, 1.3 LLVM 19.1.0 vs LLVM 21.1.8 on the same database, honest-tidy-baseline — measurements (task 1.1–1.3), Measurement database, The 242 rows added by `extract-wire-module`

### Community 2455 - "check_consumer"
Cohesion: 0.29
Nodes (8): RejectingBindLogger, check_consumer(), check_generator(), check_runner(), configure_grid(), formatter_roundtrip(), main(), unique_service()

### Community 2456 - "check_layering.py"
Cohesion: 0.09
Nodes (25): allowed_for_com(), load_manifest(), main(), parse_manifest(), _resolve_manifest(), self_test(), _validate_adr(), _validate_header_path() (+17 more)

### Community 2457 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Canonical matrix manifest and sequential runner, 2. Contract tests and traceability wiring, 3. Make `scripts/validate.sh` sequential and `-j 64` honest, 4. Docs, changelog and closure evidence, 5. Verification, spec validation and archive, Tasks, Workflow follow-up

### Community 2458 - "Decisions"
Cohesion: 0.17
Nodes (11): Context, D2: Frame-UTC hour selection and safe hour switch, D3: Size rotation and archive retention, D4: Storage errors are visible, D6: Tests pin the write path, Decisions, Design, Goals / Non-Goals (+3 more)

### Community 2459 - "Requirement: Capabilities are bound to tests and scenario binding ratchets"
Cohesion: 0.25
Nodes (7): MODIFIED Requirements, Requirement: Capabilities are bound to tests and scenario binding ratchets, Scenario: Dangling test identifier fails, Scenario: Declared target is reached, Scenario: Per-module staged floor falls, Scenario: Scenario share falls, Scenario: Unmapped capability fails

### Community 2460 - "src/recorder/crc32c_fast.hpp"
Cohesion: 0.40
Nodes (3): crc32c(), crc32c_aarch64(), crc32c_sse42()

### Community 2461 - "Requirement: Meter counters for started and dropped spans"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: Meter counters for started and dropped spans, Scenario: Each drop cause has its own counter, Scenario: Null meter removes counter code, Scenario: Rate-limited drops stay in the snapshot, Scenario: Snapshot and counters agree, Scenario: Started span increments the counter, Spec Delta

### Community 2462 - "Requirement: CANopen vocabulary is diagnosable and serializable"
Cohesion: 0.40
Nodes (5): Requirement: CANopen vocabulary is diagnosable and serializable, Scenario: Binding struct, Scenario: Decoded record, Scenario: NMT and service enums, Scenario: PDO signal

### Community 2463 - "recd_cli_test.sh"
Cohesion: 0.60
Nodes (3): expect_exit(), run_lifecycle(), recd_cli_test.sh script

### Community 2464 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 2465 - "Tasks"
Cohesion: 0.15
Nodes (11): Amendment, Final archive fact correction, Successor archive correction (2026-12-21 enforce-archived-facts), 0. Baseline and annotation rules, 1. Add truthful wave-1 scenario bindings, 2. Extend scenario map gate for staged module floors, 3. Ratchet, spec, ADR and docs, 4. Verification and archive (+3 more)

### Community 2466 - "Requirement: COB-ID routing is per channel"
Cohesion: 0.40
Nodes (5): Requirement: COB-ID routing is per channel, Scenario: Conflict, Scenario: Custom COB-ID, Scenario: Default TPDO, Scenario: Extended frame

### Community 2467 - "Design"
Cohesion: 0.25
Nodes (7): Context, Decisions, Design, Goals / Non-Goals, Migration Plan, Open Questions, Risks / Trade-offs

### Community 2468 - "Decisions"
Cohesion: 0.17
Nodes (11): D1. Compiled definitions in a static `nexigen_core`, D2. The headers keep the engine, not the glue, D3. No migration because the definition is linked, D4. Metric and target follow measurement, D5. Packaging wording, D6. Verifiable side effects, Decisions, Design (+3 more)

### Community 2469 - "Requirement: Dynamic PDO remapping is passive and bounded"
Cohesion: 0.40
Nodes (5): Requirement: Dynamic PDO remapping is passive and bounded, Scenario: COB-ID change, Scenario: Evicted snapshot, Scenario: Failed write, Scenario: Mapping write

### Community 2470 - "Tasks"
Cohesion: 0.29
Nodes (6): 1. Gate and baseline, 2. Migration, module by module, 3. Public surface and install, 4. Record and close, Tasks, Workflow follow-up

### Community 2471 - "Requirement: EDS and DCF files are loaded into shared dictionaries"
Cohesion: 0.40
Nodes (5): Requirement: EDS and DCF files are loaded into shared dictionaries, Scenario: File changes on disk, Scenario: Malformed line, Scenario: One dictionary, several bindings, Scenario: Oversized file

### Community 2472 - "TimelineSink"
Cohesion: 0.15
Nodes (7): Edge, child, parent, find_span(), main(), report(), TimelineSink

### Community 2473 - "Design"
Cohesion: 0.10
Nodes (20): CounterCell, generation, value, StateCell, generation, value, Context, D1. Module-level sticky flag `detail::change_detection_active` (+12 more)

### Community 2474 - "Requirement: Capabilities are bound to tests and scenario binding ratchets"
Cohesion: 0.20
Nodes (9): MODIFIED Requirements, Requirement: Capabilities are bound to tests and scenario binding ratchets, Scenario: Dangling test identifier fails, Scenario: Declared target is reached, Scenario: Duplicate scenario heading fails, Scenario: Per-module staged floor falls, Scenario: Scenario share falls, Scenario: Unmapped capability fails (+1 more)

### Community 2476 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2478 - "Tasks"
Cohesion: 0.17
Nodes (10): Amendment, Final archive fact correction, Successor archive correction (2026-12-21 enforce-archived-facts), 1. App declaration surfaces, 2. Synchro support metric registration, 4. Sample 41 → 48, measurements and ADR 0062, 5. Documentation, traceability and close-out, Amendment reference (+2 more)

### Community 2479 - "abi"
Cohesion: 0.29
Nodes (7): container, if, name, runs-on, steps, timeout-minutes, abi

### Community 2480 - "Requirement: MetricsDaemon HTTP thread is configurable"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: MetricsDaemon HTTP thread is configurable, Scenario: Empty HTTP spec inherits the background spec, Scenario: Explicit HTTP spec wins, Scenario: HTTP spec round-trips through JSON, Scenario: Shutdown joins the HTTP thread, Spec Delta

### Community 2482 - "Requirement: NMT state is tracked"
Cohesion: 0.40
Nodes (5): Requirement: NMT state is tracked, Scenario: Boot-up, Scenario: Heartbeat, Scenario: NMT command, Scenario: Stale heartbeat

### Community 2488 - "Requirement: PDO payloads are unpacked from mapping"
Cohesion: 0.40
Nodes (5): Requirement: PDO payloads are unpacked from mapping, Scenario: Bit-packed PDO, Scenario: Byte-aligned PDO, Scenario: Length mismatch, Scenario: Unknown object

### Community 2489 - "Design"
Cohesion: 0.25
Nodes (7): Context, Decisions, Design, Goals / Non-Goals, Migration Plan, Open Questions, Risks / Trade-offs

### Community 2490 - "Requirement: SDO transfers are decoded"
Cohesion: 0.40
Nodes (5): Requirement: SDO transfers are decoded, Scenario: Abort, Scenario: Expedited read response, Scenario: Oversized transfer, Scenario: Segmented transfer

### Community 2495 - "Decisions"
Cohesion: 0.17
Nodes (11): Context, Current test measurements, D2. Preserve floors with product tests, not denominator tweaks, D3. Split `tests/com` monoliths without test semantic drift, D4. Stabilize logging/synchro flakes at the root cause, D5. Documentation and verification, Decisions, Design (+3 more)

### Community 2496 - "MODIFIED Requirements"
Cohesion: 0.29
Nodes (6): MODIFIED Requirements, Requirement: Stamp source diagnostic string, Requirement: Stamp source dump content, Scenario: Calibrated source reports its anchors, Scenario: Uncalibrated source is identifiable, Spec Delta

### Community 2497 - "Requirement: Quickstart application stays within the line budget"
Cohesion: 0.29
Nodes (6): MODIFIED Requirements, Requirement: Quickstart application stays within the line budget, Scenario: Main body is small, Scenario: Missing app id is rejected, Scenario: Standalone run does not need chronod, Spec Delta

### Community 2498 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Vocabulary and manifest types, 2. Process table and readiness, 3. Transition engine, 4. Execution dependencies, 5. Documentation and verification, 6. Verification follow-ups, Tasks

### Community 2499 - "Техническая спецификация: Компонент генерации синхронизирующих событий (SyncGenerator)"
Cohesion: 0.20
Nodes (9): 1. Назначение и эксплуатационные требования, 2.1. Выравнивание точки старта ($T_{start}$), 2.2. Расчет планового времени фаз (Zero-Drift), 2. Математика временной сетки и расписания, 4. Спецификация логирования, 5. Спецификация метрик, 6. Обработка нештатных ситуаций, Ключевые требования (+1 more)

### Community 2502 - "4.6 Независимые представления (`LV-VIEW`)"
Cohesion: 0.20
Nodes (10): 4.6 Независимые представления (`LV-VIEW`), LV-VIEW-01. Представления — независимые dock-окна, LV-VIEW-02. Изоляция состояния, LV-VIEW-03. `All` и source-представления, LV-VIEW-04. Диалог клонирования, LV-VIEW-05. `LIVE`-клон, LV-VIEW-06. `PAUSED`-клон — ограниченный снимок, LV-VIEW-07. Пределы и персистентность (+2 more)

### Community 2504 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2505 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2512 - "recovery_test.sh"
Cohesion: 0.53
Nodes (4): recovery_test.sh script, start_sm(), stop_all(), wait_ready()

### Community 2513 - "root_lifecycle_test.sh"
Cohesion: 0.53
Nodes (4): root_lifecycle_test.sh script, start_mock(), stop_all(), wait_ready()

### Community 2516 - "RecordingSink"
Cohesion: 0.17
Nodes (4): RecordingSink, capacity, count, records

### Community 2520 - "Requirement: Security error code"
Cohesion: 0.33
Nodes (5): ADDED Requirements, Requirement: Security error code, Scenario: Existing error values are stable, Scenario: SecurityError round-trips, Spec Delta

### Community 2522 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2523 - "MODIFIED Requirements"
Cohesion: 0.40
Nodes (4): MODIFIED Requirements, Requirement: Transition result vocabulary, Scenario: TransitionResult round-trips, Spec Delta

### Community 2524 - "MODIFIED Requirements"
Cohesion: 0.40
Nodes (4): MODIFIED Requirements, Requirement: Transition result vocabulary, Scenario: TransitionResult round-trips, Spec Delta

### Community 2525 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2527 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2528 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2529 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2530 - "ADDED Requirements"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Purpose, Requirement: Event payload contract, Scenario: Empty payload is supported, Scenario: Non-POD payload is a compile error, Scenario: POD payload is accepted, Spec Delta

### Community 2531 - "Requirement: Message capacity explicit presence is tracked"
Cohesion: 0.29
Nodes (6): MODIFIED Requirements, Requirement: Message capacity explicit presence is tracked, Scenario: Default message capacity is not flagged, Scenario: Explicit message capacity is flagged, Scenario: Rejected message capacity is not flagged, Spec Delta

### Community 2532 - "checkpoint_test.sh"
Cohesion: 0.60
Nodes (3): run_phmd(), checkpoint_test.sh script, stop_phmd()

### Community 2533 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2534 - "Requirement: The link check uses the owning target"
Cohesion: 0.29
Nodes (6): MODIFIED Requirements, Requirement: The link check uses the owning target, Scenario: A sibling adapter no longer satisfies a primary header, Scenario: A source include still uses the module's links, Scenario: An adapter header is satisfied by its own links, Spec Delta

### Community 2541 - "Requirement: Binding changes reindex history"
Cohesion: 0.50
Nodes (4): Requirement: Binding changes reindex history, Scenario: Binding added after capture, Scenario: Binding removed, Scenario: Dynamic mapping does not reindex

### Community 2543 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Bounded flush wait and diagnostics, 2. Abandoned-target supersede, 3. Tests, 4. Documentation, 5. Integration verification, Tasks, Workflow follow-up

### Community 2544 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2546 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2547 - "Requirement: CANopen presentation is explicit"
Cohesion: 0.50
Nodes (4): Requirement: CANopen presentation is explicit, Scenario: Criticality mode, Scenario: Inspector details, Scenario: Node colour

### Community 2548 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Core primitives, 2. Verified load, 3. Manifest verification, 4. Fault log integrity, 5. Documentation and verification, Tasks, Workflow follow-up

### Community 2549 - "Requirement: EDS bindings are keyed by channel and node"
Cohesion: 0.50
Nodes (4): Requirement: EDS bindings are keyed by channel and node, Scenario: Bind node, Scenario: Binding limit, Scenario: Duplicate pair

### Community 2551 - "ADR 0022 — Custom policies are delivered as a definitions-support header"
Cohesion: 0.33
Nodes (5): ADR 0022 — Custom policies are delivered as a definitions-support header, Consequences, Context, Decision, Measured compile time

### Community 2552 - "Requirement: Offline CANopen decoding is reproducible"
Cohesion: 0.50
Nodes (4): Requirement: Offline CANopen decoding is reproducible, Scenario: Hash mismatch, Scenario: Matching EDS offline, Scenario: Missing EDS offline

### Community 2553 - "nexigen-metricsd/cli_test.sh"
Cohesion: 0.83
Nodes (3): expect_exit(), cli_test.sh script, write_config()

### Community 2563 - "Proposal"
Cohesion: 0.20
Nodes (8): Capabilities, Impact, Modified Capabilities, New Capabilities, Non-Goals, Proposal, What Changes, Why

### Community 2564 - "Requirements"
Cohesion: 0.20
Nodes (9): MED-001: Strict Dependency Isolation & Build Gating, MED-002: Hardware-Agnostic All-Intra Video Encoder, MED-003: Zero-Copy DMA-BUF Hardware Ingestion, MED-004: Zero-Reencode Container Muxer (`.mp4` / `.mkv`), MED-005: C++23 & `nexigen-cpp` Mandate Compliance, Metadata, Overview, Requirements (+1 more)

### Community 2594 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Throttling detection, 2. Reporting (metric + log), 3. Wiring and integration, 4. Quality gates, 5. Verification follow-ups, 6. Verification round 2 follow-ups, Tasks

### Community 2595 - "REMOVED Requirements"
Cohesion: 0.33
Nodes (5): logging/spsc-shard-pool delta spec, REMOVED Requirements, Requirement: Pre-allocated shard pool, Requirement: Shard Draining and pool return, Requirement: Thread-local slot registration and pool exhaustion

### Community 2597 - "Requirement: Meter and provider headers are declaration surfaces with installed definitions support"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: Meter and provider headers are declaration surfaces with installed definitions support, Scenario: Declaration headers stay lightweight, Scenario: Meter creation uses installed support, Scenario: Provider behavior and allocation contract stay unchanged, Scenario: Support header is packaged in both COM modes, Spec Delta

### Community 2598 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2599 - "can_tool_cli_test.sh"
Cohesion: 0.52
Nodes (5): expect_exit(), expect_hw_fail_fast(), expect_unknown_option(), can_tool_cli_test.sh script, wait_for_log()

### Community 2606 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2607 - "Requirement: Single implementation behind module shims"
Cohesion: 0.33
Nodes (5): MODIFIED Requirements, Requirement: Single implementation behind module shims, Scenario: Audit finds one implementation and four forwarders, Scenario: Existing call sites and suites unchanged, Spec Delta

### Community 2608 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2651 - "Requirements"
Cohesion: 0.25
Nodes (7): com/event-system Specification, Purpose, Requirement: Event-system diagnostics and serialization, Requirements, Scenario: Enums round-trip, Scenario: Runtime objects render diagnostics, Scenario: Value structs serialize

### Community 2666 - "ColorManager"
Cohesion: 0.23
Nodes (3): ColorManager, levels_, suite_colors()

### Community 2667 - "check_build_budget.py"
Cohesion: 0.10
Nodes (23): api_headers(), closure_over(), compare_baseline(), enforce_shrink_only(), fan_in(), _is_shim(), load_baseline(), main() (+15 more)

### Community 2668 - "Requirement: Consumer sink contract"
Cohesion: 0.20
Nodes (9): MODIFIED Requirements, Requirement: Consumer sink contract, Scenario: Delivery uses on_event, Scenario: Failure report is cleared and draining continues, Scenario: Flush uses the shared name, Scenario: Sink event failure is surfaced by the next flush, Scenario: Sink is checked at compile time, Scenario: Start and stop are part of the contract (+1 more)

### Community 2669 - "Requirement: Event header and timestamp provenance"
Cohesion: 0.25
Nodes (8): Requirement: Event header and timestamp provenance, Scenario: Application code travels with the header, Scenario: Canonical projection is optional, Scenario: Header layout is pinned, Scenario: Optional hardware fields are explicit, Scenario: Sixteen-byte identifier travels whole, Scenario: Software event time is host-domain, Scenario: Timestamp domains are distinguished

### Community 2674 - "check_traceability.py"
Cohesion: 0.44
Nodes (8): capabilities(), main(), parse(), run(), scan(), self_test(), tests_from_cmake(), tests_from_ctest()

### Community 2677 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2680 - "Requirement: Inline diagnostic JSON delegates to compiled definitions"
Cohesion: 0.40
Nodes (4): ADDED Requirements, Requirement: Inline diagnostic JSON delegates to compiled definitions, Scenario: Newly parser-free headers are enforced, Scenario: Template JSON stays parser-free

### Community 2681 - "Requirement: Export is asynchronous and atomic"
Cohesion: 0.33
Nodes (6): Requirement: Export is asynchronous and atomic, Scenario: Cancel, Scenario: Concurrent export, Scenario: Evicted before enqueue, Scenario: Success, Scenario: UI remains responsive

### Community 2683 - "ADR 0032 — Out-of-line JSON for the module vocabulary"
Cohesion: 0.18
Nodes (10): ADR 0032 — Out-of-line JSON for the module vocabulary, Baseline, Consequences, Context, Corrected ladder, D1. Declare with `json_fwd`, compile in the module, D3. No companion `*_json.hpp`, D4. Wave order is measured, not chosen (+2 more)

### Community 2684 - "Requirement: Effective log level applies to each application"
Cohesion: 0.33
Nodes (6): Requirement: Effective log level applies to each application, Scenario: Absent level preserves settings, Scenario: Application level overrides the suite, Scenario: Effective level beats settings and environment, Scenario: Generated logging settings carry the level, Scenario: Suite level applies by default

### Community 2685 - "EmptyPayload"
Cohesion: 0.43
Nodes (3): EmptyPayload, std::formatter<nexigen::com::EmptyPayload>, to_string()

### Community 2692 - "REMOVED Requirements"
Cohesion: 0.50
Nodes (3): REMOVED Requirements, Requirement: Batch is internal to virtual driver links, Spec Delta

### Community 2695 - "Requirement: resource.json captures start-time metadata"
Cohesion: 0.29
Nodes (6): MODIFIED Requirements, Requirement: resource.json captures start-time metadata, runner/instance-lifecycle delta spec, Scenario: proc_start_ticks is serializable round-trip, Scenario: resource.json is present after start, Scenario: resource.json uses the same names as the telemetry-layout contract

### Community 2697 - "logging_test_support.hpp"
Cohesion: 0.01
Nodes (165): Policy, BuiltInIceoryx2Policy, ChannelConfig, ConsolePolicy, Counter, EventHeader, EventProducer, ExplicitBucketHistogram (+157 more)

### Community 2699 - "Spec Delta"
Cohesion: 0.18
Nodes (10): ADDED Requirements, MODIFIED Requirements, Purpose, Requirement: Background writer uses the shared idle-backoff policy, Requirement: File logger vocabulary diagnostic strings, Scenario: A raised ceiling reduces wake-ups further, Scenario: Config dump is complete, Scenario: Drop snapshot renders (+2 more)

### Community 2702 - "Design"
Cohesion: 0.29
Nodes (6): Context, Decisions, Design, Goals / Non-Goals, Open Questions, Risks / Trade-offs

### Community 2703 - "Design"
Cohesion: 0.29
Nodes (6): Context, Decisions, Design, Goals / Non-Goals, Migration Plan, Risks / Trade-offs

### Community 2704 - "Tasks"
Cohesion: 0.29
Nodes (6): 1. Manifest and error vocabulary, 2. Resource groups and trusted startup, 3. Access control, 4. Deterministic execution, 5. Verification and docs, Tasks

### Community 2711 - "Requirement: Channel configuration and limits"
Cohesion: 0.29
Nodes (7): Requirement: Channel configuration and limits, Scenario: Defaults match the event contract, Scenario: History cannot exceed the queue, Scenario: Invalid limits are rejected, Scenario: Invalid publisher limit is rejected, Scenario: Service limits follow the configuration, Scenario: Two publishers share one service

### Community 2712 - "Requirement: Event production and publish outcome"
Cohesion: 0.29
Nodes (7): Requirement: Event production and publish outcome, Scenario: Empty payload is published, Scenario: Failed send does not consume a sequence, Scenario: Hardware metadata is preserved, Scenario: Notify failure is distinct from publish failure, Scenario: Producer stamps the application code, Scenario: Publish consumes one transport sequence

### Community 2713 - "Requirement: Transport loss detection and callbacks"
Cohesion: 0.29
Nodes (7): Requirement: Transport loss detection and callbacks, Scenario: Duplicate is dropped, Scenario: First sample establishes the baseline, Scenario: Gap reports the exact loss, Scenario: Producer restart is reported, Scenario: Statistics reflect every outcome, Scenario: Unexpected sequence reset is recovered

### Community 2726 - "Design"
Cohesion: 0.20
Nodes (9): Context, D1 — Field-by-field update on `out`, drop the staging default, D2 — `app_id` is assigned only on a valid, present value, Decisions, Design, Goals / Non-Goals, Migration Plan, Open Questions (+1 more)

### Community 2729 - "Decisions"
Cohesion: 0.22
Nodes (8): Context, D1. Time-trace audit and target selection, D2. App/synchro/exec declaration boundaries, D4. Budgets, measurements, ADR and close-out, Decisions, Design, Goals / Non-Goals, Verification

### Community 2733 - "Спецификация требований к клиентской библиотеке трассировки (nexigen::trace SDK)"
Cohesion: 0.33
Nodes (5): 1. Введение и область применения, 2. Инструментация кода и профилирование (RAII Spans & Instant Events), 3. Сквозная трассировка конвейеров данных через iceoryx2 (End-to-End Causality), 4. Модель памяти и гарантии реального времени (Zero-Copy & RT Guarantees), Спецификация требований к клиентской библиотеке трассировки (nexigen::trace SDK)

### Community 2735 - "Requirement: Records distinguish frames, bus silence, and synthetic losses"
Cohesion: 0.40
Nodes (5): Requirement: Records distinguish frames, bus silence, and synthetic losses, Scenario: BusIdle is stored but hidden by default, Scenario: Invalid frame is retained, Scenario: Remote frame with requested length, Scenario: Synthetic record is not a frame

### Community 2736 - "Tasks: Extract ChildProcess Class"
Cohesion: 0.33
Nodes (5): 1. ChildProcess class (thin wrapper over Runner), 2. Suite supervisor integration, 3. Tests, 4. Verification, Tasks: Extract ChildProcess Class

### Community 2738 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 2740 - "ApplicationImpl"
Cohesion: 0.05
Nodes (3): ApplicationImpl, state_, ApplicationImplState

### Community 2746 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Fix the shutdown path, 2. Regression test, 3. Verification, Tasks, Workflow follow-up

### Community 2747 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Manifest and child policy, 2. Documentation and verification, 3. Review follow-up, Tasks, Workflow follow-up

### Community 2748 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Manifest and validation, 2. Preparation and child join, 3. Documentation, matrix, and verification, Tasks, Workflow follow-up

### Community 2749 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Manifest and launch options, 2. Child credential drop, 3. Documentation and verification, Tasks, Workflow follow-up

### Community 2750 - "Requirement: Machine Manifest loading"
Cohesion: 0.33
Nodes (5): ADDED Requirements, Requirement: Machine Manifest loading, Scenario: ARXML machine loads, Scenario: Malformed machine is rejected, Spec Delta

### Community 2751 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Canonical COM coverage tier and scope enforcement, 2. Logview coverage debt (target ≥ 88.0 %), 3. Videoview coverage debt (target ≥ 88.0 %), 4. Tools coverage debt (target ≥ 94.0 % non-COM and COM), 5. Ratchet finalization, spec, docs and ADR, Tasks, Workflow follow-up

### Community 2752 - "Requirement: Event production and publish outcome"
Cohesion: 0.33
Nodes (6): Requirement: Event production and publish outcome, Scenario: Empty payload is published, Scenario: Failed send does not consume a sequence, Scenario: Hardware metadata is preserved, Scenario: Notify failure is distinct from publish failure, Scenario: Publish consumes one transport sequence

### Community 2753 - "com_services_test.cpp"
Cohesion: 0.36
Nodes (4): test_method(), test_method_out_of_order(), test_method_roundtrip(), test_method_timeout()

### Community 2755 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Worker event-failure latch, 2. Iceoryx2 semantics and diagnostics, 3. Tests, 4. Verification and docs, Tasks

### Community 2757 - "Design"
Cohesion: 0.33
Nodes (5): Context, Decisions, Design, Goals / Non-Goals, Risks / Trade-offs

### Community 2759 - "Requirement: Hardware gateway ingress"
Cohesion: 0.33
Nodes (6): Requirement: Hardware gateway ingress, Scenario: Driver does not convert ticks, Scenario: FPGA metadata crosses the gateway, Scenario: ISR path is allocation-free, Scenario: Non-monotonic hardware sequence is trace-only, Scenario: Source reset follows ring quiescence

### Community 2760 - "Requirement: Multi-publisher sequence tracking"
Cohesion: 0.33
Nodes (6): Requirement: Multi-publisher sequence tracking, Scenario: Gaps stay per publisher, Scenario: Interleaved publishers do not restart, Scenario: New publisher establishes its own baseline, Scenario: One publisher restarts, Scenario: Single-publisher channel is unchanged

### Community 2761 - "Requirement: Wait-set consumers consume fired listener activations"
Cohesion: 0.33
Nodes (6): Requirement: Wait-set consumers consume fired listener activations, Scenario: Activation consumption failure is surfaced, Scenario: Fired consumer activation is consumed, Scenario: Idle wait after traffic does not spin, Scenario: Wake activation is consumed, Scenario: Wake flag is authoritative

### Community 2768 - "Requirement: Bit activity is bounded"
Cohesion: 0.50
Nodes (4): Requirement: Bit activity is bounded, Scenario: Classic key, Scenario: FD key, Scenario: Sparse window

### Community 2769 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 2770 - "EventProducerFaults"
Cohesion: 0.40
Nodes (4): EventProducerFaults, fail_loan, fail_notify, fail_send

### Community 2771 - "Tasks"
Cohesion: 0.40
Nodes (4): 1. Drift reconciliation (design D2), 2. Bulk deletion of the identical duplicates (design D3), 3. Verification gates (design D5), Tasks

### Community 2772 - "Requirement: Channel configuration and limits"
Cohesion: 0.40
Nodes (5): Requirement: Channel configuration and limits, Scenario: Defaults match the event contract, Scenario: History cannot exceed the queue, Scenario: Invalid limits are rejected, Scenario: Service limits follow the configuration

### Community 2773 - "Requirement: Event channel factory"
Cohesion: 0.40
Nodes (5): Requirement: Event channel factory, Scenario: Consumer creates no publisher, Scenario: Minimal channel uses defaults, Scenario: Producer creates no subscriber, Scenario: std::function callbacks are accepted

### Community 2774 - "Requirement: Event header and timestamp provenance"
Cohesion: 0.40
Nodes (5): Requirement: Event header and timestamp provenance, Scenario: Header layout is pinned, Scenario: Optional hardware fields are explicit, Scenario: Software event time is host-domain, Scenario: Timestamp domains are distinguished

### Community 2775 - "Requirement: Hardware gateway ingress"
Cohesion: 0.40
Nodes (5): Requirement: Hardware gateway ingress, Scenario: FPGA metadata crosses the gateway, Scenario: ISR path is allocation-free, Scenario: Non-monotonic hardware sequence is trace-only, Scenario: Source reset follows ring quiescence

### Community 2776 - "Requirement: Producer epoch and source restart"
Cohesion: 0.40
Nodes (5): Requirement: Producer epoch and source restart, Scenario: Consumer reports producer restart, Scenario: Normal publication keeps the epoch, Scenario: Second publisher is rejected, Scenario: Source reset starts a new lifecycle

### Community 2777 - "Tasks"
Cohesion: 0.40
Nodes (4): 1. Header and producer, 2. Recorder, 3. Validation, Tasks

### Community 2778 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Argument pack normalization and layout, 2. Drop accounting, 3. Tests, 4. Verification and docs, Tasks

### Community 2779 - "Tasks"
Cohesion: 0.40
Nodes (4): 1. Document the one-shot bind_meter contract, 2. Verification, Tasks, Workflow follow-up

### Community 2780 - "Tasks"
Cohesion: 0.40
Nodes (4): 1. Machine capacity model, 2. Admission validation, 3. Integration and quality gates, Tasks

### Community 2782 - "Requirement: Event channel factory"
Cohesion: 0.40
Nodes (5): Requirement: Event channel factory, Scenario: Consumer creates no publisher, Scenario: Minimal channel uses defaults, Scenario: Producer creates no subscriber, Scenario: std::function callbacks are accepted

### Community 2783 - "Requirement: Producer epoch and source restart"
Cohesion: 0.40
Nodes (5): Requirement: Producer epoch and source restart, Scenario: Consumer reports producer restart, Scenario: Normal publication keeps the epoch, Scenario: Second publisher is rejected, Scenario: Source reset starts a new lifecycle

### Community 2784 - "Requirement: Cross-channel timebase is configurable"
Cohesion: 0.50
Nodes (4): Requirement: Cross-channel timebase is configurable, Scenario: Default mode, Scenario: Divergent clocks warning, Scenario: Shared mode

### Community 2786 - "Design"
Cohesion: 0.20
Nodes (9): Context, D1 — Explicit identifiers in the generated manifest, D2 — Compiled tags stay as the standalone fallback, D3 — Comments and documentation describe precedence, Decisions, Design, Goals / Non-Goals, Migration Plan (+1 more)

### Community 2787 - "Decisions"
Cohesion: 0.20
Nodes (9): Context, D1. Baseline and top-20 measurement, D2. Fixture and wait optimizations, D3. Report-only wall-time budgets, D4. Spec delta, ADR and docs, D5. Verification, Decisions, Design (+1 more)

### Community 2789 - "Requirement: Single configurable suite application executable"
Cohesion: 0.29
Nodes (6): MODIFIED Requirements, Requirement: Single configurable suite application executable, Scenario: Default worker mode runs to exit zero, Scenario: Failure to initialize is visible, Scenario: Self-contained and harness-free, Spec Delta

### Community 2790 - "VideoCodecTag"
Cohesion: 0.18
Nodes (11): VideoCodecTag, Av1, H264, H265, JpegXs, RawBayer8, RawBgr24, RawNv12 (+3 more)

### Community 2792 - "Requirement: Failure impact restarts the whole suite"
Cohesion: 0.33
Nodes (6): Requirement: Failure impact restarts the whole suite, Scenario: Exhausted suite budget fails the suite, Scenario: Failure application crash restarts every application, Scenario: Failure application ignores its own retry budget, Scenario: Suite restart budget is shared, Scenario: Suite restart creates new attempt files for every application

### Community 2793 - "Requirement: Event-system diagnostics and serialization"
Cohesion: 0.50
Nodes (4): Requirement: Event-system diagnostics and serialization, Scenario: Enums round-trip, Scenario: Runtime objects render diagnostics, Scenario: Value structs serialize

### Community 2794 - "Requirement: Event payload contract"
Cohesion: 0.50
Nodes (4): Requirement: Event payload contract, Scenario: Empty payload is supported, Scenario: Non-POD payload is a compile error, Scenario: POD payload is accepted

### Community 2797 - "Design"
Cohesion: 0.18
Nodes (10): Context, D2. `can_fault_seed_smoke`: diagnose with retained artifacts, fix the boundary, keep the strict claim, D3. Remove both rows in the same change and make the empty table first-class, D4. Spec delta: formalize re-admission and the empty quarantine table, D5. Facts, archive and verification, Decisions, Design, Goals / Non-Goals (+2 more)

### Community 2804 - "Requirement: Time-base manifest binding"
Cohesion: 0.29
Nodes (7): Requirement: Time-base manifest binding, Scenario: Absent binding disables the gate, Scenario: Binding names the daemon and the segment, Scenario: Malformed segment is rejected, Scenario: Segment defaults from the suite id, Scenario: Segment without a process is rejected, Scenario: Unknown daemon process is rejected

### Community 2805 - "core_test.cpp"
Cohesion: 0.03
Nodes (73): `core` (`+9` kills, baseline 135/159 → 144/159 = 90.6), 5. `SCHED_FIFO` — убрать очередь планировщика, См. также, 6. tests/chrono/chrono_test.cpp and tests/core/core_test.cpp, 3. Daemon entry points (P3), 🛠️ Core Components, Coverage target, Formatting (+65 more)

### Community 2806 - "Decisions"
Cohesion: 0.18
Nodes (10): Context, D1. `check_archived_changes(root, facts)` in the default gate, D2. Amendment acceptance is reused, not duplicated, D3. Static-gate integration and docs, D4. Tests and self-test, D5. Spec delta and ADR, Decisions, Design (+2 more)

### Community 2807 - "SignalWatcher::Impl"
Cohesion: 0.22
Nodes (7): Body, owner, SignalWatcher::Impl, dispatch, fd, target, worker_

### Community 2810 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 2818 - "MachineFunctionGroup"
Cohesion: 0.27
Nodes (6): MachineFunctionGroup, id, name, states, from_json(), to_json()

### Community 2820 - "Requirement: CANopen state is bounded"
Cohesion: 0.67
Nodes (3): Requirement: CANopen state is bounded, Scenario: EDS budget, Scenario: SDO buffer

### Community 2821 - "Design"
Cohesion: 0.22
Nodes (8): D1 — Drop summaries are synthesized by the worker, never pushed into foreign rings, D2 — Runner handshake: EOF means exec succeeded, Decisions, Design, Goals / Non-Goals, Migration Plan, Open Questions, Risks / Trade-offs

### Community 2823 - "Tasks"
Cohesion: 0.18
Nodes (9): Amendment, Final archive fact correction, Successor archive correction (2026-12-21 enforce-archived-facts), 2. Tracing parser-free record, tracer and sink headers, 5. Spec, JSON-free list, docs and traceability, 6. Verification, archive and facts, Amendment reference, Tasks (+1 more)

### Community 2825 - "Decisions"
Cohesion: 0.07
Nodes (25): Amendment, Final archive fact correction, Post-archive fact correction, Subsequent archive fact correction, Subsequent archive fact correction, Successor archive correction (2026-12-21 enforce-archived-facts), Context, D1. Duplicate-heading gate in `cmake/gen_scenario_map.py` (+17 more)

### Community 2834 - "Decisions"
Cohesion: 0.20
Nodes (9): D2. Header-cost protocol v1, D3. Release-bar header-cost parsing, D4. Incremental build-budget measurement protocol, D5. Artifacts, tests and governance, Decisions, Design, Goals / Non-Goals, Verification (+1 more)

### Community 2835 - "Requirement: Supervisor tick latency is reported as a p99.9 histogram"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: Supervisor tick latency is reported as a p99.9 histogram, Scenario: Duplicate or failed registration fails startup, Scenario: Recording is wait-free and allocation-free, Scenario: The benchmark harness does not duplicate the metric, Scenario: Tick snapshots expose p99.9, Spec Delta

### Community 2836 - "Proposal"
Cohesion: 0.22
Nodes (8): Capabilities, Impact, Modified Capabilities, New Capabilities, Non-Goals, Proposal, What Changes, Why

### Community 2847 - "Kalman2"
Cohesion: 0.11
Nodes (10): Kalman2, drift_q20_, last_dt_ns_, p00_, p01_, p11_, Kalman2Config, measurement_ns2 (+2 more)

### Community 3234 - "recd_video_smoke.sh"
Cohesion: 0.60
Nodes (3): recd_video_smoke.sh script, wait_for_service(), wait_for_session()

### Community 3333 - "Requirement: Export is asynchronous and atomic"
Cohesion: 0.33
Nodes (6): Requirement: Export is asynchronous and atomic, Scenario: Concurrent export, Scenario: Evicted before enqueue, Scenario: Export cancellation removes the partial file, Scenario: Success, Scenario: UI remains responsive

### Community 3361 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 3363 - "Tasks"
Cohesion: 0.17
Nodes (10): Amendment, Final archive fact correction, Successor archive correction (2026-12-21 enforce-archived-facts), 1. App/synchro/exec declaration boundaries, 2. Public >50 closure audit and virtual CAN driver decision, 3. Measurements, budgets and ADR 0065, 4. Documentation, verification and archive, Amendment reference (+2 more)

### Community 3364 - "Requirement: Memory is preallocated and bounded"
Cohesion: 0.50
Nodes (4): Requirement: Memory is preallocated and bounded, Scenario: Capacity from budget, Scenario: Sixteen MiB mode, Scenario: View allocation failure

### Community 3368 - "check_fuzz_status.py"
Cohesion: 0.42
Nodes (6): check(), main(), parse_time(), run(), scan(), self_test()

### Community 3371 - "D1. `exec` stays rank 6 with ordered sub-area targets and an INTERFACE umbrella"
Cohesion: 0.20
Nodes (9): ADR 0046 — `exec` sub-area targets, out-of-line tracker, split runtime TUs and `TelemetryCore` declaration surface, Consequences, Context, D1. `exec` stays rank 6 with ordered sub-area targets and an INTERFACE umbrella, D2. `telemetry_core.hpp` follows the declaration-surface pattern, D3. Application supervision ownership is a named detail helper, D4. Definitions support, packaging and install surface, Decision (+1 more)

### Community 3372 - "EnumTraits<nexigen::contracts::StateResult>"
Cohesion: 0.22
Nodes (8): Entry, name, value, EnumTraits<nexigen::contracts::StateResult>, entries, fallback, from_string(), to_string()

### Community 3373 - ".send"
Cohesion: 0.20
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 3374 - "Decisions"
Cohesion: 0.09
Nodes (19): Capabilities, Impact, Proposal, What Changes, Why, Context, D1. `nexigen::runtime` and its sub-namespaces, D2. Vocabulary stays in `core`, including the enum specialisations (+11 more)

### Community 3376 - "cstddef"
Cohesion: 0.02
Nodes (123): to_string(), PdoSnapshot, CanOpenRegistry, to_string(), from_json(), to_json(), allocation_counter_arm(), allocation_counter_disarm() (+115 more)

### Community 3377 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Modified Capabilities, Proposal, Why

### Community 3383 - "UiState"
Cohesion: 0.02
Nodes (95): CanOpenReindexer, default_chunk, router_, scan_, start_, target_, UiState, bind_channel (+87 more)

### Community 3558 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 3559 - "Design"
Cohesion: 0.22
Nodes (8): Context, D1 — Use `Transfer-Encoding: chunked` and frame every SSE write, Decisions, Design, Goals / Non-Goals, Migration Plan, Open Questions, Risks / Trade-offs

### Community 3564 - "nexigen-logview/cli.cpp"
Cohesion: 0.17
Nodes (20): next_value(), parse_cli(), parse_flag(), parse_numeric_option(), parse_option(), parse_outcome(), parse_string_option(), parse_u64() (+12 more)

### Community 3565 - "KindInfo"
Cohesion: 0.22
Nodes (7): KindInfo, MetricProviderConfig, object_size, 1. Shared kind registry header, 3. Provider uses the shared table, 4. Verification, Tasks

### Community 3566 - "event_time_source.cpp"
Cohesion: 0.38
Nodes (3): event_now_ns(), make_event_epoch(), next_event_set_id()

### Community 3633 - "TracerProvider<ShardCapacity, MaxThreads>::consume_loop"
Cohesion: 0.20
Nodes (4): Body, self, TracerProvider<ShardCapacity, MaxThreads>::consume_loop(), Context

### Community 3634 - "mutation-nightly"
Cohesion: 0.33
Nodes (6): mutation-nightly, container, if, name, runs-on, timeout-minutes

### Community 3635 - "Requirement: LSM configuration names its Function Group"
Cohesion: 0.33
Nodes (5): ADDED Requirements, Requirement: LSM configuration names its Function Group, Scenario: Function Group round-trips, Scenario: Missing group fails validation, Spec Delta

### Community 3637 - "🧪 Runnable Examples"
Cohesion: 0.06
Nodes (27): std::formatter<nexigen::metrics::HistogramSnapshot>, Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why (+19 more)

### Community 3639 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 3640 - "Requirement: Shutdown is graceful"
Cohesion: 0.50
Nodes (4): Requirement: Shutdown is graceful, Scenario: Export during shutdown, Scenario: Missing publisher is not a failure, Scenario: SIGTERM

### Community 3641 - "Requirement: HTTP server separates routing, SSE hub and transport seams"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: HTTP server separates routing, SSE hub and transport seams, Scenario: Routing seam is socket-free and directly tested, Scenario: SSE seam owns session protocol without sockets, Scenario: Transport behavior and budgets are preserved, Spec Delta

### Community 3649 - "ADR 0037 — `diagnostics` stays a leaf public module"
Cohesion: 0.22
Nodes (8): ADR 0037 — `diagnostics` stays a leaf public module, Consequences, Context, Decision, References, Revisit criterion, Why Ca = 0 is the expected state, Why not merge it into `chrono`

### Community 3650 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Baseline and artifact check, 2. Implement `--check-change-facts`, 3. Tests, documentation and traceability, 4. Verification, archive and close-out, Tasks

### Community 3652 - "is_root_function_group"
Cohesion: 0.27
Nodes (4): is_root_function_group(), root_function_group_initial_state(), root_function_group_states(), validate_root_function_group()

### Community 3653 - "Requirement: ex_stopwatch_histogram records measured scopes into a histogram"
Cohesion: 0.33
Nodes (5): MODIFIED Requirements, Requirement: ex_stopwatch_histogram records measured scopes into a histogram, Scenario: Bucket bounds reflect the measured envelope, Scenario: Every tick produces exactly one histogram sample, Spec Delta

### Community 3654 - "Requirement: Logger self-metrics are bound after the metric provider starts"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: Logger self-metrics are bound after the metric provider starts, Scenario: Direct logger construction without a meter still works, Scenario: Harvest contains the logger counters, Scenario: Logger counter capacity failure fails startup, Scenario: Records before binding are not counted, Spec Delta

### Community 3655 - "Requirement: JSON-file records carry the complete metric payload"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: JSON-file records carry the complete metric payload, Scenario: Added fields survive a JSON parse, Scenario: Histogram record is complete, Scenario: Scalar and state records stay compatible, Scenario: Statistics record is complete, Spec Delta

### Community 3660 - "Requirement: Meter instrument creation"
Cohesion: 0.20
Nodes (9): MODIFIED Requirements, Requirement: Meter instrument creation, Scenario: Counter and gauge creation, Scenario: Histogram creation parameters, Scenario: Instrument types are distinct, Scenario: Invalid histogram parameters, Scenario: State gauge creation, Scenario: Unit is declared and stored (+1 more)

### Community 3666 - "Requirement: Installable header and library tree"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: Installable header and library tree, Scenario: Archives are installed, Scenario: Detail headers are not installed, Scenario: Every installed header compiles on its own, Scenario: Headers are installed, Scenario: No source file is installed under include, Spec Delta

### Community 3672 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Modified Capabilities, Proposal, What Changes

### Community 3673 - "Requirement: Build-budget ceilings are shrink-only against the committed baseline"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: Build-budget ceilings are shrink-only against the committed baseline, Scenario: Recorded decision permits relaxation, Scenario: Shrink-only and stale ceilings remain enforced, Scenario: Silent relaxation is rejected, Spec Delta

### Community 3675 - "Requirement: CANopen vocabulary is diagnosable and serializable"
Cohesion: 0.40
Nodes (5): Requirement: CANopen vocabulary is diagnosable and serializable, Scenario: Binding struct, Scenario: Decoded record, Scenario: NMT and service enums, Scenario: PDO signal

### Community 3676 - "Requirement: COB-ID routing is per channel"
Cohesion: 0.40
Nodes (5): Requirement: COB-ID routing is per channel, Scenario: Conflict, Scenario: Custom COB-ID, Scenario: Default TPDO, Scenario: Extended frame

### Community 3677 - "Requirement: Dynamic PDO remapping is passive and bounded"
Cohesion: 0.40
Nodes (5): Requirement: Dynamic PDO remapping is passive and bounded, Scenario: COB-ID change, Scenario: Evicted snapshot, Scenario: Failed write, Scenario: Mapping write

### Community 3678 - "Requirement: EDS and DCF files are loaded into shared dictionaries"
Cohesion: 0.40
Nodes (5): Requirement: EDS and DCF files are loaded into shared dictionaries, Scenario: File changes on disk, Scenario: Malformed line, Scenario: One dictionary, several bindings, Scenario: Oversized file

### Community 3679 - "Requirement: NMT state is tracked"
Cohesion: 0.40
Nodes (5): Requirement: NMT state is tracked, Scenario: Boot-up, Scenario: Heartbeat, Scenario: NMT command, Scenario: Stale heartbeat

### Community 3680 - "Requirement: PDO payloads are unpacked from mapping"
Cohesion: 0.40
Nodes (5): Requirement: PDO payloads are unpacked from mapping, Scenario: Bit-packed PDO, Scenario: Byte-aligned PDO, Scenario: Length mismatch, Scenario: Unknown object

### Community 3681 - "Requirement: SDO transfers are decoded"
Cohesion: 0.40
Nodes (5): Requirement: SDO transfers are decoded, Scenario: Abort, Scenario: Expedited read response, Scenario: Oversized transfer, Scenario: Segmented transfer

### Community 3683 - "Requirement: The heatmap is derived from bounded history"
Cohesion: 0.33
Nodes (6): Requirement: The heatmap is derived from bounded history, Scenario: Click-to-record, Scenario: Column cap, Scenario: Estimated bus load, Scenario: Measured bus load, Scenario: Missing bitrate

### Community 3686 - "real-cgroup"
Cohesion: 0.33
Nodes (6): real-cgroup, if, name, runs-on, steps, timeout-minutes

### Community 3687 - "StreamKind"
Cohesion: 0.07
Nodes (28): Entry, name, value, EnumTraits<nexigen::hub::StreamKind>, entries, fallback, from_string(), StreamKind (+20 more)

### Community 3688 - "CpuStat"
Cohesion: 0.16
Nodes (10): CpuStat, nr_throttled, throttled_usec, std::formatter<nexigen::exec::detail::CpuStat>, to_string(), ExecutionTimeMonitor::sample(), parse_cpu_stat(), parse_unsigned() (+2 more)

### Community 3689 - "check_active_changes"
Cohesion: 0.11
Nodes (16): check_active_changes(), Context, D1. Active `before == computed` inside `check_active_changes`, D2. Structured amendment fact entries, D3. Tests and docs, Decisions, Design, Goals / Non-Goals (+8 more)

### Community 3691 - "ADDED Requirements"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Purpose, Requirement: OverflowPolicy enum controls full-ring behavior, Requirement: Runtime reconfiguration is wait-free, Scenario: Overflow policy values are serializable, Scenario: Runtime reconfiguration never blocks producers, Spec Delta

### Community 3692 - "Requirement: Cross-channel timebase is configurable"
Cohesion: 0.50
Nodes (4): Requirement: Cross-channel timebase is configurable, Scenario: Default mode, Scenario: Divergent clocks warning, Scenario: Shared mode

### Community 3693 - "Requirement: Binding changes reindex history"
Cohesion: 0.50
Nodes (4): Requirement: Binding changes reindex history, Scenario: Binding added after capture, Scenario: Binding removed, Scenario: Dynamic mapping does not reindex

### Community 3694 - "Requirement: CANopen presentation is explicit"
Cohesion: 0.50
Nodes (4): Requirement: CANopen presentation is explicit, Scenario: Criticality mode, Scenario: Inspector details, Scenario: Node colour

### Community 3695 - "Requirement: EDS bindings are keyed by channel and node"
Cohesion: 0.50
Nodes (4): Requirement: EDS bindings are keyed by channel and node, Scenario: Bind node, Scenario: Binding limit, Scenario: Duplicate pair

### Community 3696 - "Requirement: Offline CANopen decoding is reproducible"
Cohesion: 0.50
Nodes (4): Requirement: Offline CANopen decoding is reproducible, Scenario: Hash mismatch, Scenario: Matching EDS offline, Scenario: Missing EDS offline

### Community 3697 - "serialization_test.cpp"
Cohesion: 0.20
Nodes (13): accessor_aborts(), test_metric_value(), test_serialization(), test_serialization_event(), test_serialization_format(), test_serialization_histogram(), test_serialization_identity(), test_serialization_record() (+5 more)

### Community 3711 - "Proposal"
Cohesion: 0.29
Nodes (6): Capabilities, Impact, Modified Capabilities, Proposal, What Changes, Why

### Community 3793 - "Requirement: Overwrite selection and export are key-based"
Cohesion: 0.50
Nodes (4): Requirement: Overwrite selection and export are key-based, Scenario: All frames for selected keys, Scenario: Select all visible, Scenario: Selection survives a new frame

### Community 3796 - "Requirement: Quarantine re-admission requires a clean 1,000-run loop"
Cohesion: 0.33
Nodes (5): ADDED Requirements, Requirement: Quarantine re-admission requires a clean 1,000-run loop, Scenario: An empty quarantine table is valid, Scenario: Re-admission requires a fixed test and clean loop, Spec Delta

### Community 3798 - "viewers"
Cohesion: 0.33
Nodes (6): viewers, container, name, runs-on, steps, timeout-minutes

### Community 3800 - "Requirement: Filters compose per view"
Cohesion: 0.40
Nodes (5): Requirement: Filters compose per view, Scenario: Errors-only, Scenario: ID filter does not hide gaps, Scenario: Identifier mask, Scenario: Incremental rebuild

### Community 3801 - "Requirement: UTC is an explicitly estimated presentation"
Cohesion: 0.40
Nodes (5): Requirement: UTC is an explicitly estimated presentation, Scenario: Anchor jump, Scenario: No fabricated timestamp, Scenario: Time base available, Scenario: Time base unavailable

### Community 3802 - "ADDED Requirements"
Cohesion: 0.20
Nodes (9): ADDED Requirements, Purpose, Requirement: Checkpoint emission, Requirement: Health channel diagnostics, Requirement: Health status notification, Scenario: Channel renders its state, Scenario: Channel transition reaches the daemon, Scenario: Checkpoint is emitted with an id (+1 more)

### Community 3807 - "Requirement: History is bounded and absolutely numbered"
Cohesion: 0.40
Nodes (5): Requirement: History is bounded and absolutely numbered, Scenario: Default history capacity, Scenario: Eviction keeps identity, Scenario: Large history capacity, Scenario: No runtime growth

### Community 3808 - "coverage"
Cohesion: 0.33
Nodes (6): container, name, runs-on, steps, timeout-minutes, coverage

### Community 3809 - "Requirement: Views have independent scopes and state"
Cohesion: 0.40
Nodes (5): Requirement: Views have independent scopes and state, Scenario: Channel scopes are isolated, Scenario: Default workspace, Scenario: Node view is scope-bound, Scenario: Orphaned node view

### Community 3815 - "Tasks"
Cohesion: 0.22
Nodes (8): 0. Baseline and fresh mutation measurement, 1. Behavior tests for `com` survivors, 2. Behavior tests for `chrono` survivors, 3. Behavior tests for `core` survivors, 4. Final measurement, ratchet and documentation, 5. Verification and archive, Tasks, Workflow follow-up

### Community 3817 - "latency-nightly"
Cohesion: 0.33
Nodes (6): latency-nightly, if, name, runs-on, steps, timeout-minutes

### Community 3818 - "Requirement: JsonFileTraceSink JSONL output"
Cohesion: 0.20
Nodes (9): MODIFIED Requirements, Requirement: JsonFileTraceSink JSONL output, Scenario: Attribute values serialize by their packed type, Scenario: Legacy lines remain readable, Scenario: Monotonic instants are the source of truth, Scenario: One parseable JSON object per span per line, Scenario: Open and write failures are visible, Scenario: Timestamps render in UTC ISO-8601 shape (+1 more)

### Community 3820 - "ScenarioArgs"
Cohesion: 0.15
Nodes (23): drive(), LifecycleChannel, event, publisher, main(), make_name(), open_claimer(), open_lifecycle() (+15 more)

### Community 3821 - "metric_frame_test.cpp"
Cohesion: 0.53
Nodes (5): suite_metric_frame(), test_metric_frame(), test_metric_frame_diagnostics(), test_metric_frame_layout(), test_metric_frame_serialization()

### Community 3822 - "release-bar"
Cohesion: 0.33
Nodes (6): release-bar, if, name, runs-on, steps, timeout-minutes

### Community 3823 - "Requirement: Constexpr policy names"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: Constexpr policy names, Scenario: AccessPolicy name mapping, Scenario: ConcurrencyPolicy name mapping, Scenario: MetricKind name mapping, Scenario: ResetPolicy name mapping, Scenario: Unknown values render safely, Spec Delta

### Community 3825 - "Design"
Cohesion: 0.33
Nodes (5): Context, Design, Goals / Non-Goals, Risks, Verification

### Community 3832 - "tidy"
Cohesion: 0.33
Nodes (6): tidy, container, name, runs-on, steps, timeout-minutes

### Community 3833 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 3835 - "Requirement: Log frame is a fixed zero-copy frame"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: Log frame is a fixed zero-copy frame, Scenario: Frame carries the metadata fields, Scenario: Frame layout is fixed and pointer-free, Scenario: Payload capacity is bounded, Scenario: Sixteen-byte identifier travels whole, Scenario: Unknown wire version is rejected, Spec Delta

### Community 3836 - "Requirement: Import is bounded and fault-tolerant"
Cohesion: 0.40
Nodes (5): Requirement: Import is bounded and fault-tolerant, Scenario: Cancel, Scenario: Malformed line, Scenario: Oversized line, Scenario: Partial last line

### Community 3838 - "Requirement: Background core pool is declared per suite and per application"
Cohesion: 0.40
Nodes (5): Requirement: Background core pool is declared per suite and per application, Scenario: Absent field means no background pinning, Scenario: Background pool round-trips through the manifest, Scenario: Per-application override wins, Scenario: Suite pool is inherited by every application

### Community 3841 - "Requirement: Degrade and not-impact levels bound the damage"
Cohesion: 0.40
Nodes (5): Requirement: Degrade and not-impact levels bound the damage, Scenario: Degrade exhaustion degrades the suite, Scenario: Neither level restarts the suite, Scenario: Not-impact exhaustion leaves the suite running, Scenario: Not-impact retries never change suite state

### Community 3842 - "Proposal"
Cohesion: 0.29
Nodes (6): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes

### Community 3843 - "Proposal"
Cohesion: 0.29
Nodes (6): Capabilities, Impact, Modified Capabilities, Proposal, What Changes, Why

### Community 3844 - "supply-chain"
Cohesion: 0.29
Nodes (7): supply-chain, container, if, name, runs-on, steps, timeout-minutes

### Community 3846 - "Decisions"
Cohesion: 0.20
Nodes (9): Context, D1. Inherit the shared non-polymorphic pack, D2. Keep the level tree in the logging module, D3. Keep default-only construction and `initialize` orchestration, D4. Use the shared first-failure combination for `flush`, D5. Remove residual hand-written scaffolding, Decisions, Design (+1 more)

### Community 3847 - "SchedulingPolicy"
Cohesion: 0.04
Nodes (60): Source-breaking spelling: runtime types move to `nexigen::runtime`, Unreleased — runtime-namespace, ADR 0026 — The runtime module owns `nexigen::runtime`, Consequences, Context, Decision, Module layering, 4.1a `runtime` — потоки, worker'ы и очереди (+52 more)

### Community 3849 - "Requirement: Settings files are digest-verified before launch"
Cohesion: 0.40
Nodes (5): Requirement: Settings files are digest-verified before launch, Scenario: A changed settings file starts nothing, Scenario: An absent section keeps plain behavior, Scenario: Malformed entries are rejected, Scenario: Matching settings start the suite

### Community 3852 - "Decisions"
Cohesion: 0.20
Nodes (9): Context, D1 — Header-inline the enum serializers, mirroring `app/stop_reason.hpp`, D2 — Function inventory & budget (the contract), D3 — Order: serialization first, then CCN by file locality, D4 — No new concurrent or atomic state, Decisions, Design, Goals / Non-Goals (+1 more)

### Community 3855 - "can_decode_smoke.sh"
Cohesion: 0.60
Nodes (3): can_decode_smoke.sh script, wait_for_decode(), wait_for_log()

### Community 3860 - "Tasks"
Cohesion: 0.40
Nodes (4): 1. Baseline and amendment record, 2. Document the archive-integrity rule, 3. Verification and closure, Tasks

### Community 3863 - "Design"
Cohesion: 0.33
Nodes (5): Context, Decisions, Design, Goals / Non-Goals, Risks / Trade-offs

### Community 3865 - "Tasks"
Cohesion: 0.29
Nodes (6): 0. Baseline and mapping, 1. Add truthful wave-3 scenario bindings, 2. Ratchet, ADR and documentation, 3. Verification and archive, Tasks, Workflow follow-up

### Community 3866 - "Requirement: A user-defined policy is supported through a documented definitions unit"
Cohesion: 0.20
Nodes (9): MODIFIED Requirements, Purpose, Requirement: A user-defined policy is supported through a documented definitions unit, Scenario: A custom policy instantiates in the user's TU, Scenario: No header includes a source file, Scenario: Omitting the definitions unit is a diagnosable error, Scenario: The definitions are included once per instantiation, Scenario: The implementation header is not public API (+1 more)

### Community 3868 - "MODIFIED Requirements"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: Loss and diagnostics are observable, Requirement: Status subscriptions expose channel health, Scenario: Diagnostics name the failing declaration, Scenario: Per-channel counters are independent, Scenario: Status is delivered separately, Scenario: Status loss is reported, Spec Delta

### Community 3881 - "Tasks"
Cohesion: 0.29
Nodes (6): 1. Ring and shard targets, 2. AsyncWorker barrier, 3. Logger behavior and documentation, 4. Integration verification, Tasks, Workflow follow-up

### Community 3884 - "MODIFIED Requirements"
Cohesion: 0.40
Nodes (4): MODIFIED Requirements, Requirement: Complexity of decomposed functions stays within the project target, Scenario: Post-refactor lizard report, Spec Delta

### Community 3885 - "CliLogTarget"
Cohesion: 0.11
Nodes (16): Context, Decisions, Design, Goals / Non-Goals, Risks / Trade-offs, 1. Surface the apply report, 2. Report-based diagnostics at call sites, 3. Tests and validation (+8 more)

### Community 3888 - "Requirement: Import is bounded and fault-tolerant"
Cohesion: 0.40
Nodes (5): Requirement: Import is bounded and fault-tolerant, Scenario: Cancel, Scenario: Malformed line, Scenario: Oversized line, Scenario: Partial last line

### Community 3901 - "Tasks"
Cohesion: 0.29
Nodes (6): 1. Shared closure helper, 2. The two causal metrics, 3. Sampled include cost, 4. Docs, records, close, Tasks, Workflow follow-up

### Community 3907 - "Proposal"
Cohesion: 0.20
Nodes (9): Capabilities, Impact, Measured effect, Modified Capabilities, New Capabilities, Proposal, Prototype (measured 2026-12-12), What Changes (+1 more)

### Community 3917 - "Requirement: A user-defined policy is supported through a documented definitions unit"
Cohesion: 0.20
Nodes (9): ADDED Requirements, MODIFIED Requirements, Requirement: A user-defined policy is supported through a documented definitions unit, Scenario: A custom policy instantiates in the user's TU, Scenario: No header includes a source file, Scenario: Omitting the definitions unit is a diagnosable error, Scenario: The definitions are included once per instantiation, Scenario: The implementation header is not public API (+1 more)

### Community 3918 - "D3. Exec: monitor declaration surface and runtime-state include trim"
Cohesion: 0.20
Nodes (9): Context, D1. App: `ApplicationSupervision` declaration surface + telemetry helper out-of-line, D2. Synchro: compiled metric registration, inline increment hot path, D3. Exec: monitor declaration surface and runtime-state include trim, D4. Budgets, sample set, measurements and ADR 0062, Decisions, Design, Goals / Non-Goals (+1 more)

### Community 3920 - "Design"
Cohesion: 0.29
Nodes (6): Context, Decisions, Design, Goals / Non-Goals, Risks, Verification

### Community 3921 - "Requirement: Three self-contained application executables"
Cohesion: 0.33
Nodes (5): MODIFIED Requirements, Requirement: Three self-contained application executables, Scenario: Default bounded mode exits zero, Scenario: Harness-free startup, Spec Delta

### Community 3922 - "Requirement: Two self-contained application executables"
Cohesion: 0.33
Nodes (5): MODIFIED Requirements, Requirement: Two self-contained application executables, Scenario: Default bounded mode exits zero, Scenario: Self-contained and harness-free, Spec Delta

### Community 3923 - "Requirements"
Cohesion: 0.20
Nodes (9): phm/health-channel Specification, Purpose, Requirement: Checkpoint emission, Requirement: Health channel diagnostics, Requirement: Health status notification, Requirements, Scenario: Channel renders its state, Scenario: Channel transition reaches the daemon (+1 more)

### Community 3924 - "run_id_from_env"
Cohesion: 0.36
Nodes (5): Decision, run_id_from_env(), run_scoped_service(), Scenario: The COM-optional helpers stay inline, Scenario: The COM-optional helpers stay inline

### Community 3925 - "Proposal"
Cohesion: 0.29
Nodes (6): Capabilities, Impact, Modified Capabilities, Proposal, What Changes, Why

### Community 3926 - "Proposal"
Cohesion: 0.29
Nodes (6): Capabilities, Impact, New Capabilities, Proposal, What Changes, Why

### Community 3927 - "Proposal"
Cohesion: 0.29
Nodes (6): Capabilities, Impact, Modified Capabilities, Proposal, What Changes, Why

### Community 3928 - "Proposal"
Cohesion: 0.29
Nodes (6): Capabilities, Impact, Modified Capabilities, Proposal, What Changes, Why

### Community 3930 - "Requirement: Consumer and runner headers are declaration surfaces with installed definitions support"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: Consumer and runner headers are declaration surfaces with installed definitions support, Scenario: Consumer and runner declarations stay lightweight, Scenario: Consumer and runner use installed support, Scenario: Support is COM-only and behaviour is preserved, Spec Delta

### Community 3931 - "Requirement: The generator header is a declaration surface with installed definitions support"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: The generator header is a declaration surface with installed definitions support, Scenario: Generator creation uses installed support, Scenario: Generator declaration stays lightweight, Scenario: Generator support is COM-only and observable, Spec Delta

### Community 3932 - "Tasks"
Cohesion: 0.17
Nodes (10): Amendment, Final archive fact correction, Successor archive correction (2026-12-21 enforce-archived-facts), 0. Baseline and scope, 1. Production-critical bugprone fixes, 2. Analyzer families in tests, 3. Baseline and documentation, 4. Verification and archive (+2 more)

### Community 3952 - "Tasks: Consolidate the JSON Field-Extraction Vocabulary"
Cohesion: 0.22
Nodes (8): read_number(), 1. Extend the canonical vocabulary, 2. Migrate the four consumers off `exec::detail::read_*`, 3. Remove the duplicate readers, 4. Verification, Correctly scoped local helpers (not duplication), Final consolidation + enforcement, Tasks: Consolidate the JSON Field-Extraction Vocabulary

### Community 3953 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 3954 - "Tasks"
Cohesion: 0.22
Nodes (8): 1. Vocabulary base (core + chrono mechanical), 2. Concepts and configuration, 3. Thin Provider (authority + issuer), 4. ChronoWorker (periodic daemon wrapper), 5. Downstream compile parity, 6. Full gate, Tasks, Workflow follow-up

### Community 3955 - "Requirement: Manifest and config deserialization uses a shared field vocabulary"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: Manifest and config deserialization uses a shared field vocabulary, Scenario: Enum fields are read through the shared reader, Scenario: Missing field leaves the destination untouched, Scenario: Object and array composition keep the current semantics, Scenario: The field vocabulary has a single definition site, Scenario: Wrong-typed field is ignored, Spec Delta

### Community 3956 - "MODIFIED Requirements"
Cohesion: 0.29
Nodes (6): MODIFIED Requirements, Requirement: Runnable simple settings example, Scenario: Example creates its own inputs, Scenario: Failures are visible, Scenario: Logger initializes from the merged files, Spec Delta

### Community 3959 - "Design"
Cohesion: 0.08
Nodes (21): Context, D1 — Add the missing IIFE wrapper parenthesis, Decisions, Design, Goals / Non-Goals, Migration Plan, Open Questions, Risks / Trade-offs (+13 more)

### Community 3960 - "Requirement: COM builds use one documented RTTI mode and production code stays RTTI-free"
Cohesion: 0.33
Nodes (6): Requirement: COM builds use one documented RTTI mode and production code stays RTTI-free, Scenario: COM build uses one RTTI mode, Scenario: COM-free build enforces no RTTI, Scenario: Documentation and OpenSpec agree with the build, Scenario: Production code cannot use RTTI constructs, Scenario: Tests may opt in only for ABI pins

### Community 3961 - "com"
Cohesion: 0.40
Nodes (5): name, runs-on, steps, timeout-minutes, com

### Community 3962 - "coverage-com"
Cohesion: 0.40
Nodes (5): name, runs-on, steps, timeout-minutes, coverage-com

### Community 3963 - "4. Функциональные требования"
Cohesion: 0.25
Nodes (8): 4.7 Офлайн-режим и конфигурация (`LV-OFF`), 4.9 Командная строка (`LV-CLI`), 4. Функциональные требования, LV-OFF-01. Сохранение выбранных записей, LV-OFF-02. Открытие сохранённого или чужого журнала, LV-OFF-03. Честность загрузочных сессий, LV-OFF-04. Безопасная персистентность конфигурации, LV-OFF-05. Офлайн-запуск

### Community 3964 - "Tasks"
Cohesion: 0.22
Nodes (8): 1. Baseline, 2. tracing (20 converted, 4 keepers), 3. metrics (16 converted, 2 keepers), 4. synchro (15 converted, no keepers), 5. app (14 converted, 2 keepers), 7. Record and close, Tasks, Workflow follow-up

### Community 3965 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Module scaffold and build target, 2. StopwatchState enum and serialization contract, 4. ScopedStopwatch RAII guard, 5. Runnable example and README, 6. Full verification matrix, Tasks, Workflow follow-up

### Community 3966 - "Requirement: Meter counters for provider failures"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: Meter counters for provider failures, Scenario: Calibration failure increments the counter, Scenario: Exhausted bank increments the counter, Scenario: Null meter removes counter code, Scenario: Snapshot failure increments the counter, Spec Delta

### Community 3968 - "Requirement: Log service capacity is a shared contract"
Cohesion: 0.22
Nodes (8): ADDED Requirements, MODIFIED Requirements, Requirement: Log service capacity is a shared contract, Scenario: A third logging application connects, Scenario: Existing incompatible service is rejected, Scenario: Publisher installs the shared service shape, Scenario: Slow subscriber does not fail the publisher, Spec Delta

### Community 3969 - "Проработать логирование и сбор метрик в компонентах CANopen"
Cohesion: 0.22
Nodes (7): Comments, Resolution, Контекст, Критерии готовности проработки, Открытые вопросы, Проработать логирование и сбор метрик в компонентах CANopen, Что нужно проработать

### Community 3970 - "Requirement: Canonical JSONL starts with a session header"
Cohesion: 0.50
Nodes (4): Requirement: Canonical JSONL starts with a session header, Scenario: Channel metadata is available offline, Scenario: EDS binding metadata is available offline, Scenario: Header identifies the format

### Community 3971 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 3972 - "Requirement: CSV and TXT are export-only tabular formats"
Cohesion: 0.50
Nodes (4): Requirement: CSV and TXT are export-only tabular formats, Scenario: CSV import is rejected, Scenario: CSV quoting, Scenario: TXT missing value

### Community 3973 - "Requirement: HTTP server separates routing, SSE hub and transport seams"
Cohesion: 0.50
Nodes (4): Requirement: HTTP server separates routing, SSE hub and transport seams, Scenario: Routing seam is socket-free and directly tested, Scenario: SSE seam owns session protocol without sockets, Scenario: Transport behavior and budgets are preserved

### Community 3974 - "Requirement: Full test matrix runs sequentially and records complete results"
Cohesion: 0.33
Nodes (6): Requirement: Full test matrix runs sequentially and records complete results, Scenario: All eight cells run one at a time, Scenario: Evidence covers every cell, Scenario: Failures and incomplete matrix are red, Scenario: Release uses production flags and latency gates, Scenario: Sanitizer cells use their CI settings

### Community 3975 - "Decisions"
Cohesion: 0.05
Nodes (39): Context, D1 — LTO via `INTERPROCEDURAL_OPTIMIZATION_<CONFIG>`, D3 — Scratch-overflow loss counters in the JSON-line sinks, D4 — `Gauge<MultiThreaded>::set` assigns, not adds, D5 — Composite parity: `CompositeLogger::flush` returns the first error, D6 — `SignalWatcher::start` guards double start, D8 — `.gitignore` gains `build-*/`, Decisions (+31 more)

### Community 3976 - "Requirement: Every loss is visible and classified"
Cohesion: 0.40
Nodes (5): Requirement: Every loss is visible and classified, Scenario: Driver drop, Scenario: Hardware-sequence gap, Scenario: Ingress overflow, Scenario: Sequence status is not double-counted

### Community 3977 - "Requirement: Compile-cost decisions separate graph metrics from timing"
Cohesion: 0.33
Nodes (5): ADDED Requirements, Requirement: Compile-cost decisions separate graph metrics from timing, Scenario: Graph metrics remain the decision authority, Scenario: Interleaved warmup measurement records spread, Scenario: Noisy timing is inconclusive

### Community 3978 - "SpanContext"
Cohesion: 0.02
Nodes (148): 4.6 `tracing` — трассировка, Ключевые типы, Ответственность, 11. Configuration, 12. Failure model and troubleshooting, 13. Rules of thumb, 1. The model, 2. Quick start (+140 more)

### Community 3979 - "Design"
Cohesion: 0.33
Nodes (5): Context, Decisions, Design, Goals / Non-Goals, Risks / Trade-offs

### Community 3980 - "D1. Add `char app_id[4]` at offset 64"
Cohesion: 0.25
Nodes (7): Context, D1. Add `char app_id[4]` at offset 64, D2. The producer stamps the code, D3. The recorder prefers the header code, Decisions, Design, Risks / Trade-offs

### Community 3981 - "Requirement: Export selection is explicit"
Cohesion: 0.50
Nodes (4): Requirement: Export selection is explicit, Scenario: All frames for keys, Scenario: Overwrite selection, Scenario: Trace selection

### Community 3982 - "Requirement: Harvest change-detection publishing"
Cohesion: 0.22
Nodes (8): ADDED Requirements, Requirement: Harvest change-detection publishing, Scenario: Changed instruments are published, Scenario: Default preserves full publication, Scenario: Delivery lock contract is preserved, Scenario: Published and omitted counts are reported, Scenario: Unchanged instruments are omitted, Spec Delta

### Community 3983 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Drift gate implementation, 2. Fixtures, static wiring and documentation, 3. Verification, Tasks, Workflow follow-up

### Community 3987 - "Requirement: Hardware time is authoritative"
Cohesion: 0.50
Nodes (4): Requirement: Hardware time is authoritative, Scenario: Estimated UTC export, Scenario: Hardware-only export, Scenario: No fabricated UTC

### Community 3988 - "Requirement: RT priority capability is opt-in"
Cohesion: 0.25
Nodes (7): MODIFIED Requirements, Requirement: RT priority capability is opt-in, Scenario: A failed capability drop starts nothing, Scenario: Opt-in keeps the capability, Scenario: The default drops CAP_SYS_NICE, Scenario: The opt-in cannot target a non-root uid, Spec Delta

### Community 3989 - "Requirement: Legacy CLI output is importable"
Cohesion: 0.50
Nodes (4): Requirement: Legacy CLI output is importable, Scenario: Legacy frame line, Scenario: Legacy status line, Scenario: Missing bitrate

### Community 3990 - "Design"
Cohesion: 0.22
Nodes (8): Context, D1. Close each task in place with evidence, D2. Process documentation, D3. Facts and verification, Decisions, Design, Goals / Non-Goals, Risks / Trade-offs

### Community 3991 - "Tasks"
Cohesion: 0.22
Nodes (8): 1. Split `exec` into sub-area targets, 2. Out-of-line tracker and split the two large exec units, 3. Split `app/telemetry_core.hpp`, 4. Split the application runtime supervision body, 6. Architecture model, specs, ADR and close out, 7. Verification, Tasks, Workflow follow-up

### Community 3992 - "Requirement: Archived changes with expected-facts are verified in static gates"
Cohesion: 0.22
Nodes (8): ADDED Requirements, Requirement: Archived changes with expected-facts are verified in static gates, Scenario: Legacy archive without expected-facts remains accepted, Scenario: Malformed archived expected-facts fails closed, Scenario: Stale archived change without amendment fails the static gate, Scenario: Valid amendment passes the static gate, Scenario: Write mode refuses while archived facts drift, Spec Delta

### Community 3993 - "Requirement: Active prose documentation is checked for link and path drift"
Cohesion: 0.22
Nodes (8): MODIFIED Requirements, Requirement: Active prose documentation is checked for link and path drift, Scenario: Article drift is in scope, Scenario: Broken local Markdown link fails, Scenario: Clean active documentation passes, Scenario: Missing backticked source path fails, Scenario: Nested article and safety drift are in scope, Spec Delta

### Community 3994 - "Amendment"
Cohesion: 0.09
Nodes (20): Amendment, Final archive fact correction, Post-archive fact correction, Subsequent archive fact correction, Subsequent archive fact correction, Subsequent archive fact correction, Subsequent archive fact correction, Successor archive correction (2026-12-21 enforce-archived-facts) (+12 more)

### Community 3995 - "Requirement: Quickstart application stays within the line budget"
Cohesion: 0.18
Nodes (10): examples/app-quickstart Specification, Purpose, Requirement: Quickstart activity is recordable through iceoryx2, Requirement: Quickstart application stays within the line budget, Requirements, Scenario: Input drives the output, Scenario: Main body is small, Scenario: Missing app id is rejected (+2 more)

### Community 3997 - "Requirement: CLI and configuration are explicit and safe"
Cohesion: 0.40
Nodes (5): Requirement: CLI and configuration are explicit and safe, Scenario: Corrupted configuration, Scenario: Empty configuration, Scenario: Help, Scenario: Invalid argument

### Community 3998 - "Requirement: CLI and configuration are explicit and safe"
Cohesion: 0.40
Nodes (5): Requirement: CLI and configuration are explicit and safe, Scenario: Corrupted configuration, Scenario: Empty configuration, Scenario: Help, Scenario: Invalid argument

### Community 3999 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 4000 - "Requirement: View tabs have editable titles"
Cohesion: 0.40
Nodes (5): Requirement: View tabs have editable titles, Scenario: Clone with a custom title, Scenario: Empty title is rejected, Scenario: Rename keeps view state and docking, Scenario: Same-named clones stay distinct

### Community 4001 - "VideoSubscription"
Cohesion: 0.53
Nodes (4): to_string(), VideoSubscription, raw, service

### Community 4002 - "Design"
Cohesion: 0.29
Nodes (6): Context, Decisions, Design, Goals / Non-Goals, Risks, Verification

### Community 4003 - "Requirement: Reusable schema announcer"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: Reusable schema announcer, Scenario: a late consumer learns the schema, Scenario: a producer owns a reusable announcer, Scenario: an unscoped producer does not announce, Scenario: the announcer is payload-type-agnostic, Spec Delta

### Community 4004 - "Tasks"
Cohesion: 0.06
Nodes (27): Amendment, Final archive fact correction, Post-archive fact correction, Subsequent archive fact correction, Subsequent archive fact correction, Subsequent archive fact correction, Successor archive correction (2026-12-21 enforce-archived-facts), Context (+19 more)

### Community 4005 - "Requirement: Definitions-support headers are declared in one registry"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: Definitions-support headers are declared in one registry, Scenario: Installed set follows the COM mode, Scenario: Invalid registry fails fast, Scenario: One registry drives all consumers, Spec Delta

### Community 4006 - "Requirement: Records are typed"
Cohesion: 0.50
Nodes (4): Requirement: Records are typed, Scenario: Frame record, Scenario: Gap record, Scenario: Status record

### Community 4007 - "message_non_pod_negative.cpp"
Cohesion: 0.22
Nodes (5): HasVirtual, OwnsContainer, values, OwnsString, name

### Community 4008 - "Decision"
Cohesion: 0.25
Nodes (7): ADR 0061: Test architecture hygiene — COM test split, product-only coverage, flake root causes, Baseline, Context, D1. Split `tests/com` monoliths without semantic drift, D3. Preserve floors with focused product tests, D5. Documentation and verification, Decision

### Community 4009 - "Header compilation audit — compiled-module JSON pairs"
Cohesion: 0.25
Nodes (7): Audit command, Follow-up candidates (not in this change), Header compilation audit — compiled-module JSON pairs, Result, Rule, Verification for future moves, What this change moved

### Community 4012 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Measured distribution (2026-12-12), Modified Capabilities, New Capabilities, Proposal, Why

### Community 4013 - "PayloadView"
Cohesion: 0.29
Nodes (6): PayloadKind, Json, Opaque, PayloadView, kind, text

### Community 4014 - "Requirement: Channels have a stable name and numeric identity"
Cohesion: 0.50
Nodes (4): Requirement: Channels have a stable name and numeric identity, Scenario: Duplicate profile is rejected, Scenario: Mismatched channel id is rejected, Scenario: Service name derives from the channel name

### Community 4015 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Failure-demo mode, 2. Trace-shape self-verification, 3. Help smoke test and integration, Tasks, Workflow follow-up

### Community 4016 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 4017 - "OtherPayload"
Cohesion: 0.40
Nodes (4): OtherPayload, a, b, c

### Community 4018 - "TestHeader"
Cohesion: 0.40
Nodes (3): TestHeader, seq, value

### Community 4020 - "Requirement: Contracts depend only on core and payload concepts"
Cohesion: 0.25
Nodes (7): MODIFIED Requirements, Requirement: Contracts depend only on core and payload concepts, Scenario: A forbidden dependency fails the layering gate, Scenario: Contracts compile without COM, Scenario: Contracts target links only core, Scenario: Lower rank permits every existing consumer, Spec Delta

### Community 4021 - "Requirement: A module may expose ordered sub-area targets inside its rank"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: A module may expose ordered sub-area targets inside its rank, Scenario: A same-module downward include passes, Scenario: A same-module upward include fails, Scenario: Configure baseline records the new targets, Scenario: Sub-area targets are in the ownership, export and install graphs, Spec Delta

### Community 4023 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 4024 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Measure the pinned tool against the current tree, 2. Pin the toolchain, 3. Rewrite the baseline grammar and matching, 4. Regenerate and review the baseline, 5. Documentation and decision record, 6. Verify and close, Tasks

### Community 4026 - "Design"
Cohesion: 0.25
Nodes (7): D1 — Fix the off-by-one and make the destination size explicit, Decisions, Design, Goals / Non-Goals, Migration Plan, Open Questions, Risks / Trade-offs

### Community 4028 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 4029 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Verify the status mismatch, 2. Edit TODO.md surgically, 3. Changelog and verification, Tasks, Workflow follow-up

### Community 4030 - "Proposal"
Cohesion: 0.29
Nodes (6): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, Why

### Community 4031 - "Requirement: Build-budget ceilings are shrink-only against the committed baseline"
Cohesion: 0.50
Nodes (4): Requirement: Build-budget ceilings are shrink-only against the committed baseline, Scenario: Recorded decision permits relaxation, Scenario: Shrink-only and stale ceilings remain enforced, Scenario: Silent relaxation is rejected

### Community 4036 - "ConsoleLoggerConfig"
Cohesion: 0.04
Nodes (52): ConsoleLoggerConfig, background_cpus, initial_level, spam_protection, worker_poll_interval_us, ADDED Requirements, MODIFIED Requirements, Requirement: Console logger diagnostic strings (+44 more)

### Community 4037 - "Requirement: Simulation suite declares manifest application identifiers"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: Simulation suite declares manifest application identifiers, Scenario: Generated manifest carries explicit identifiers, Scenario: Standalone run keeps the compiled fallback, Scenario: Suite telemetry uses the manifest identifier, Spec Delta

### Community 4042 - "views_test.cpp"
Cohesion: 0.12
Nodes (26): BindingTable, slot, FrameSpec, can_id, channel, data, dlc, kind (+18 more)

### Community 4044 - "Requirement: Report application state"
Cohesion: 0.29
Nodes (6): MODIFIED Requirements, Requirement: Report application state, Scenario: Application reports running, Scenario: Reporter is reachable from COM-gated consumers, Scenario: Unreported application stays starting, Spec Delta

### Community 4047 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 4058 - "CollectedEvents"
Cohesion: 0.08
Nodes (21): CollectedEvents, epoch_changes, events, first_cycle_of_new_epoch, first_sequence, first_sequence_of_new_epoch, has_previous, last_absolute (+13 more)

### Community 4063 - "Requirement: Capabilities are bound to tests and scenario binding ratchets"
Cohesion: 0.29
Nodes (7): Requirement: Capabilities are bound to tests and scenario binding ratchets, Scenario: Dangling test identifier fails, Scenario: Declared target is reached, Scenario: Duplicate scenario heading fails, Scenario: Per-module staged floor falls, Scenario: Scenario share falls, Scenario: Unmapped capability fails

### Community 4066 - "OfflineFrameSource"
Cohesion: 0.04
Nodes (47): collect_ref(), OfflineFrameSource::pause(), OfflineFrameSource::play(), OfflineFrameSource::playing(), OfflineFrameSource::stream_name(), matches_stream(), OfflineFrameSource, channel_id_ (+39 more)

### Community 4067 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 4068 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 4074 - "Requirement: Meter counters for started and dropped spans"
Cohesion: 0.25
Nodes (7): ADDED Requirements, Requirement: Meter counters for started and dropped spans, Scenario: Each drop cause has its own counter, Scenario: Null meter removes counter code, Scenario: Snapshot and counters agree, Scenario: Started span increments the counter, Spec Delta

### Community 4079 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Shared fixed-text helper, 2. Settings vocabulary reuse, 4. Logging test sanitizer, 5. Docs/spec sync, 6. Integration verification, Tasks, Workflow follow-up

### Community 4097 - "Requirement: Maintainability and vocabulary budgets are enforced"
Cohesion: 0.40
Nodes (5): Requirement: Maintainability and vocabulary budgets are enforced, Scenario: Fan-in ceiling, Scenario: Foundational set is capped, Scenario: Header-ratio ceiling, Scenario: Overloaded term without a glossary entry

### Community 4102 - "runner_payload"
Cohesion: 0.47
Nodes (4): runner_now_ns(), runner_payload(), test_run_once_events(), test_run_stops_promptly()

### Community 4105 - "Requirement: Status exposes capture and model health"
Cohesion: 0.50
Nodes (4): Requirement: Status exposes capture and model health, Scenario: Memory is visible, Scenario: Overload is visible, Scenario: Rebuild is visible

### Community 4111 - "Requirement: Restarts follow abnormal termination only"
Cohesion: 0.29
Nodes (7): Requirement: Restarts follow abnormal termination only, Scenario: Abnormal exit triggers a delayed retry, Scenario: Exhausted per-application retries mark the application failed, Scenario: Normal exit does not restart, Scenario: Operator stop does not restart, Scenario: PHM restart bypasses the normal-exit rule, Scenario: Retries create new artifact files

### Community 4132 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Modified Capabilities, Proposal, What Changes

### Community 4141 - "Requirement: The UI routes actions to the focused view"
Cohesion: 0.50
Nodes (4): Requirement: The UI routes actions to the focused view, Scenario: Left-panel shortcut, Scenario: No focus, Scenario: Pause focused view

### Community 4144 - "Design"
Cohesion: 0.29
Nodes (6): Context, Design, Goals / Non-Goals, Migration Plan, Open Questions, Risks / Trade-offs

### Community 4145 - "Tasks"
Cohesion: 0.25
Nodes (7): 2. Console escaping branches, 3. Chrome header-write failure, 4. Iceoryx2 startup and accounting branches, 5. TraceDaemon startup error branches, 6. Verification matrix, Tasks, Workflow follow-up

### Community 4152 - "ex_stopwatch.cpp"
Cohesion: 0.60
Nodes (3): expect(), main(), work_units()

### Community 4179 - "application_ports.hpp"
Cohesion: 0.29
Nodes (3): IEventConsumer, InputAttachment, OutputAttachment

### Community 4184 - "Requirement: Each attempt writes to a new artifact directory"
Cohesion: 0.50
Nodes (4): Requirement: Each attempt writes to a new artifact directory, Scenario: Control files stay in the instance directory, Scenario: First attempt uses attempt-0001, Scenario: Restart creates the next attempt directory

### Community 4187 - "ExecutionManagerMetricSinkFactory"
Cohesion: 0.50
Nodes (4): ExecutionManagerMetricSinkFactory, install_execution_manager_metric_sink_factory(), execution_manager_metric_sink_factory(), set_execution_manager_metric_sink_factory()

### Community 4201 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 4211 - "Requirement: Flaky tests are quarantined, not retried"
Cohesion: 0.50
Nodes (4): Requirement: Flaky tests are quarantined, not retried, Scenario: Expired quarantine is rejected, Scenario: Flake-rate ceiling, Scenario: Retry masking is rejected

### Community 4212 - "Requirement: Fuzzing covers parser and wire-format surfaces"
Cohesion: 0.50
Nodes (4): Requirement: Fuzzing covers parser and wire-format surfaces, Scenario: A crash fails the gate, Scenario: Every target runs, Scenario: Thirty days clean satisfies the bar

### Community 4213 - "Requirement: Local heavy validation runs sequentially and fails on missing trees"
Cohesion: 0.50
Nodes (4): Requirement: Local heavy validation runs sequentially and fails on missing trees, Scenario: CI tier is sequential, Scenario: Default parallelism is 64, Scenario: Missing configured tree fails

### Community 4214 - "Requirement: Static analysis covers the maintained tree"
Cohesion: 0.50
Nodes (4): Requirement: Static analysis covers the maintained tree, Scenario: A finding fails the gate, Scenario: Clean tree passes, Scenario: Nightly sanitizer finding fails

### Community 4215 - "Requirement: Supply chain artifacts are gated"
Cohesion: 0.50
Nodes (4): Requirement: Supply chain artifacts are gated, Scenario: ABI break fails, Scenario: High-severity finding fails, Scenario: SBOM is produced

### Community 4216 - "canview_core.cpp"
Cohesion: 0.08
Nodes (28): Context, CanOpenStats, CanOpenStats::to_string(), append_canopen_summary(), CanopenIngest, node_index, result, channel_name() (+20 more)

### Community 4217 - "MODIFIED Requirements"
Cohesion: 0.25
Nodes (7): MODIFIED Requirements, REMOVED Requirements, Requirement: Environment overrides are documented and typed, Requirement: Worker thread settings normalize legacy affinity, Scenario: Interval override parses nanoseconds, Scenario: Invalid override is a diagnostic, Spec Delta

### Community 4224 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 4225 - "Requirement: Trace presents chronological records"
Cohesion: 0.50
Nodes (4): Requirement: Trace presents chronological records, Scenario: Auto-scroll follows new records, Scenario: Manual scroll disables following, Scenario: Two time columns

### Community 4228 - "Requirement: Local and CI verdicts agree"
Cohesion: 0.67
Nodes (3): Requirement: Local and CI verdicts agree, Scenario: Drift is rejected, Scenario: Parity holds

### Community 4229 - "Proposal"
Cohesion: 0.29
Nodes (6): Capabilities, Impact, Modified Capabilities, Proposal, What Changes, Why

### Community 4230 - "Requirement: Quarantine re-admission requires a clean 1,000-run loop"
Cohesion: 0.67
Nodes (3): Requirement: Quarantine re-admission requires a clean 1,000-run loop, Scenario: An empty quarantine table is valid, Scenario: Re-admission requires a fixed test and clean loop

### Community 4240 - "Requirement: Definitions-support headers are declared in one registry"
Cohesion: 0.50
Nodes (4): Requirement: Definitions-support headers are declared in one registry, Scenario: Installed set follows the COM mode, Scenario: Invalid registry fails fast, Scenario: One registry drives all consumers

### Community 4246 - "Requirement: Capture failures are isolated"
Cohesion: 0.50
Nodes (4): Requirement: Capture failures are isolated, Scenario: All channels fail, Scenario: One channel fails, Scenario: Restart

### Community 4251 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 4255 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Baseline and prototype record, 2. Compile the core definitions, 3. Make the vocabulary headers JSON-free, 4. Tests, coverage and gates, 5. Budget, records, close, Tasks, Workflow follow-up

### Community 4256 - "Tasks"
Cohesion: 0.25
Nodes (7): 1. Baseline and prototype record, 2. Extraction without behavior change, 3. Declaration surface and explicit instantiation, 4. No printing from library headers, 5. Budget, re-measure and close, Tasks, Workflow follow-up

### Community 4257 - "Tasks"
Cohesion: 0.29
Nodes (6): 1. Registry manifest and shared parser, 2. CMake install helper and root CMake slimming, 3. Switch layering, install-surface and packaging consumers to the registry, 4. Verification, facts and archive, Tasks, Workflow follow-up

### Community 4258 - "Requirement: Channels have a stable name and numeric identity"
Cohesion: 0.50
Nodes (4): Requirement: Channels have a stable name and numeric identity, Scenario: Duplicate profile is rejected, Scenario: Mismatched channel id is rejected, Scenario: Service name derives from the channel name

### Community 4259 - "Requirement: Memory is preallocated and bounded"
Cohesion: 0.50
Nodes (4): Requirement: Memory is preallocated and bounded, Scenario: Capacity from budget, Scenario: Sixteen MiB mode, Scenario: View allocation failure

### Community 4260 - "Requirement: Suite metadata lives in a deterministic suite directory"
Cohesion: 0.50
Nodes (4): Requirement: Suite metadata lives in a deterministic suite directory, Scenario: Another process can operate from the suite directory, Scenario: Metadata writes are atomic, Scenario: Suite directory is created on start

### Community 4261 - "Tasks"
Cohesion: 0.29
Nodes (6): 1. Baseline and artifact check, 2. Enforce active expected-facts in normal gate, 3. Tighten amendment reference matching, 4. Tests, documentation and traceability, 5. Verification, archive and facts, Tasks

### Community 4262 - "Requirement: Record and batch snapshot serialization"
Cohesion: 0.25
Nodes (8): Requirement: Record and batch snapshot serialization, Scenario: Batch JSON round-trip, Scenario: Record JSON round-trip, Scenario: Resolved window carries UTC, Scenario: Snapshot diagnostics render, Scenario: State record JSON round-trip, Scenario: Unit round-trips, Scenario: Unresolved window is explicit

### Community 4263 - "Requirement: Resource guard protects the host"
Cohesion: 0.50
Nodes (4): Requirement: Resource guard protects the host, Scenario: CPU pressure, Scenario: Recovery, Scenario: Storm

### Community 4264 - "Requirement: Shutdown is graceful"
Cohesion: 0.50
Nodes (4): Requirement: Shutdown is graceful, Scenario: Export during shutdown, Scenario: Missing publisher is not a failure, Scenario: SIGTERM

### Community 4265 - "Requirement: Time presentation keeps hardware time authoritative"
Cohesion: 0.50
Nodes (4): Requirement: Time presentation keeps hardware time authoritative, Scenario: Cross-channel delta is not fabricated, Scenario: Per-ID delta, Scenario: T0 is channel-bound

### Community 4266 - "Requirement: Test-cycle wall-time budgets are documented and report-only"
Cohesion: 0.33
Nodes (5): ADDED Requirements, Requirement: Test-cycle wall-time budgets are documented and report-only, Scenario: Budget overrun is reported without failing, Scenario: Budget report self-test validates the contract without a build, Spec Delta

### Community 4267 - "4.1 Захват (`LV-CAP`)"
Cohesion: 0.29
Nodes (7): 4.1 Захват (`LV-CAP`), LV-CAP-01. Подключение к сервису журнала, LV-CAP-02. Проверка версии формата, LV-CAP-03. Приём не блокирует UI, LV-CAP-04. Потери видимы, LV-CAP-05. Наблюдаемость транспорта, LV-CAP-06. Разделение счётчиков

### Community 4268 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 4269 - "4.8 Ресурсы и ECO (`LV-RES`)"
Cohesion: 0.29
Nodes (7): 4.8 Ресурсы и ECO (`LV-RES`), LV-RES-01. Жёсткий бюджет памяти, LV-RES-02. Бюджеты индексов и снимков, LV-RES-03. Работа UI нарезана по времени, LV-RES-04. ECO защищает хост, LV-RES-05. Фоновые потоки низкоприоритетные и размещаемые, LV-RES-06. Асинхронный экспорт

### Community 4270 - "Requirement: Suite types follow the serialization contract"
Cohesion: 0.50
Nodes (4): Requirement: Suite types follow the serialization contract, Scenario: Hostile suite JSON is ignored, Scenario: Impact and state enums round-trip through text and JSON, Scenario: Manifest and status structures round-trip

### Community 4271 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 4279 - "Proposal"
Cohesion: 0.20
Nodes (8): Amendment, Successor archive correction (2026-12-21 enforce-archived-facts), Capabilities, Impact, Modified Capabilities, Proposal, What Changes, Why

### Community 4280 - "Tasks"
Cohesion: 0.29
Nodes (6): 1. Add the unit to the metric identity, 2. Thread the unit through creation, 3. Serialize and render the unit, 4. Verify, Tasks, Workflow follow-up

### Community 4281 - "Tasks"
Cohesion: 0.29
Nodes (6): 1. Logging: flush barrier crosses no ring ownership (P0-1), 2. Runner: exec-correct handshake (P0-2), 4. Full verification matrix, Tasks, Workflow follow-up, test_drop_visibility()

### Community 4284 - "Requirement: Canonical JSONL starts with a session header"
Cohesion: 0.50
Nodes (4): Requirement: Canonical JSONL starts with a session header, Scenario: Channel metadata is available offline, Scenario: EDS binding metadata is available offline, Scenario: Header identifies the format

### Community 4292 - "CloneOptions"
Cohesion: 0.33
Nodes (6): CloneOptions, bookmarks, filter, selection, t0, table_time

### Community 4293 - "Design"
Cohesion: 0.33
Nodes (5): Context, Decisions, Design, Goals / Non-Goals, Risks / Trade-offs

### Community 4294 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 4295 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Export helper, 2. Regenerate Russian Word exports, 3. Verification, Tasks, Workflow follow-up

### Community 4298 - "publish_ready"
Cohesion: 0.29
Nodes (5): E2eInfra, make_e2e_infra(), publish_ready(), test_e2e_records_and_resolution(), test_e2e_time_base_loss()

### Community 4306 - "CounterBlock"
Cohesion: 0.29
Nodes (4): CounterBlock, buffer_full_ctx, slot_exhausted_ctx, started_ctx

### Community 4309 - "Requirement: Log level accepts canonical enumerator names"
Cohesion: 0.29
Nodes (6): MODIFIED Requirements, Requirement: Log level accepts canonical enumerator names, Scenario: Every canonical level is accepted, Scenario: Omitted level records no override, Scenario: Unknown level is rejected, Spec Delta

### Community 4311 - "Tasks"
Cohesion: 0.29
Nodes (6): 1. Logging, 2. Tracing, 3. Chrono, 4. Collector e2e and CI, Tasks, Workflow follow-up

### Community 4312 - "Proposal"
Cohesion: 0.25
Nodes (7): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal, What Changes, Why

### Community 4315 - "Requirement: CSV and TXT are export-only tabular formats"
Cohesion: 0.50
Nodes (4): Requirement: CSV and TXT are export-only tabular formats, Scenario: CSV import is rejected, Scenario: CSV quoting, Scenario: TXT missing value

### Community 4319 - "Requirement: Export selection is explicit"
Cohesion: 0.50
Nodes (4): Requirement: Export selection is explicit, Scenario: All frames for keys, Scenario: Overwrite selection, Scenario: Trace selection

### Community 4321 - "snapshot_format.cpp"
Cohesion: 0.05
Nodes (70): D1. Metrics — declaration-only JSON and compiled classification helper, MetricValue, MetricValueVariant, std::formatter<nexigen::metrics::MetricValue>, to_string(), metrics/snapshot-format, metrics/snapshot-format, D1. Type-preserving double formatting for the gauge value (+62 more)

### Community 4322 - "Design: Consolidate the JSON Field-Extraction Vocabulary"
Cohesion: 0.29
Nodes (6): 1. Canonical target: `core::detail` + `core::mandate`, 2. Migration mapping, 4. `read_i32` → `read_signed` is a strict widening, Decisions, Design: Consolidate the JSON Field-Extraction Vocabulary, Migration Plan

### Community 4323 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 4324 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Baseline and verification evidence, 2. Close the five archived task tails, 3. Document the archive-tail rule, 4. Verify, archive and refresh facts, Tasks

### Community 4325 - "Requirement: Hardware time is authoritative"
Cohesion: 0.50
Nodes (4): Requirement: Hardware time is authoritative, Scenario: Estimated UTC export, Scenario: Hardware-only export, Scenario: No fabricated UTC

### Community 4328 - "Requirement: Offline replay reconstructs derived views"
Cohesion: 0.50
Nodes (4): Requirement: Offline replay reconstructs derived views, Scenario: Live status is unavailable, Scenario: Offline CANopen, Scenario: Offline heatmap

### Community 4329 - "Design"
Cohesion: 0.29
Nodes (6): Context, Design, Goals / Non-Goals, Migration Plan, Open Questions, Risks / Trade-offs

### Community 4343 - "Requirement: Records are typed"
Cohesion: 0.50
Nodes (4): Requirement: Records are typed, Scenario: Frame record, Scenario: Gap record, Scenario: Status record

### Community 4344 - "Proposal"
Cohesion: 0.29
Nodes (6): Capabilities, Impact, Modified Capabilities, Proposal, What Changes, Why

### Community 4345 - "Design"
Cohesion: 0.29
Nodes (6): D1. Metrics: declaration-only JSON and compiled classification helper, D2. Tracing: compiled enum and diagnostic-template helpers, Decisions, Design, Goals / Non-Goals, Verification

### Community 4346 - "run_daemon"
Cohesion: 0.29
Nodes (6): load_config(), main(), Options, config_path, parse_args(), run_daemon()

### Community 4352 - "Decision"
Cohesion: 0.20
Nodes (9): ADR 0065: Compile surface wave 5 — time-trace audit, compiled runtime/support boundaries and public closure floor, Context, D1. App — compiled telemetry runtime and application support boundary, D2. Synchro — direct endpoint creation, inline hot path, D3. Exec — opaque execution-manager metrics surface, D5. Budgets, measurements and residual floors, Decision, Time-trace audit (+1 more)

### Community 4353 - "REMOVED Requirements"
Cohesion: 0.29
Nodes (6): REMOVED Requirements, Requirement: Hot-path safety of timestamps, Requirement: Monotonic clock sourcing, Requirement: Nanosecond timestamp value type, Requirement: Timestamp arithmetic, Spec Delta

### Community 4357 - "Requirement: Wrappers require a protection profile"
Cohesion: 0.29
Nodes (6): ADDED Requirements, MODIFIED Requirements, Requirement: Wrappers require a protection profile, Scenario: Protected profiles are accepted, Scenario: Wrapper creation with None is rejected, Spec Delta

### Community 4358 - "Requirement: The canonical payload form is hexadecimal"
Cohesion: 0.50
Nodes (4): Requirement: The canonical payload form is hexadecimal, Scenario: Canonical output, Scenario: Legacy array input, Scenario: Spaced hex input

### Community 4359 - "EventPayload"
Cohesion: 0.50
Nodes (3): EventPayload, sequence, value

### Community 4361 - "Requirement: CLI contract"
Cohesion: 0.29
Nodes (7): Requirement: CLI contract, Scenario: Extract needs a selection, Scenario: Help is successful, Scenario: Info needs a dataset, Scenario: Invalid arguments fail, Scenario: List is available, Scenario: Unsupported format is controlled

### Community 4366 - "Requirement: Logger policies check compile-time capacities"
Cohesion: 0.29
Nodes (6): ADDED Requirements, Requirement: Logger policies check compile-time capacities, Scenario: Console policy rejects excess capacities, Scenario: File policy uses the logger's message capacity, Scenario: Iceoryx2 policy rejects excess capacities, Spec Delta

### Community 4367 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal

### Community 4368 - "Proposal"
Cohesion: 0.29
Nodes (6): Capabilities, Impact, Modified Capabilities, Proposal, What Changes, Why

### Community 4369 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Manifest identity, 2. Comments and documentation, 3. Integration verification, Tasks, Workflow follow-up

### Community 4370 - "Proposal"
Cohesion: 0.29
Nodes (6): Capabilities, Impact, Modified Capabilities, Proposal, What Changes, Why

### Community 4371 - "Requirement: CPU core affinity"
Cohesion: 0.29
Nodes (7): Requirement: CPU core affinity, Scenario: CPU above 63 is supported, Scenario: Disabled harvesting applies nothing, Scenario: Harvester affinity is applied, Scenario: Invalid mask is visible, Scenario: Required failure prevents harvesting, Scenario: Zero mask leaves affinity alone

### Community 4372 - "Requirement: Harvest change-detection publishing"
Cohesion: 0.29
Nodes (7): Requirement: Harvest change-detection publishing, Scenario: Changed instruments are published, Scenario: Default preserves full publication, Scenario: Delivery lock contract is preserved, Scenario: Diagnostic counter changes are published, Scenario: Published and omitted counts are reported, Scenario: Unchanged instruments are omitted

### Community 4373 - "Requirement: Meter instrument creation"
Cohesion: 0.29
Nodes (7): Requirement: Meter instrument creation, Scenario: Counter and gauge creation, Scenario: Histogram creation parameters, Scenario: Instrument types are distinct, Scenario: Invalid histogram parameters, Scenario: State gauge creation, Scenario: Unit is declared and stored

### Community 4374 - "Requirement: Provider diagnostics binding"
Cohesion: 0.29
Nodes (7): Requirement: Provider diagnostics binding, Scenario: A bound callback receives provider events, Scenario: Configuration binding succeeds, Scenario: Live rebinding is rejected, Scenario: Sealed provider rejects binding, Scenario: Status is pollable without I/O, Scenario: Unbound provider stays silent

### Community 4375 - "operator new"
Cohesion: 0.33
Nodes (5): body, run_suite(), operator delete(), operator new(), run_suite()

### Community 4377 - "Requirement: CLI contract"
Cohesion: 0.29
Nodes (7): Requirement: CLI contract, Scenario: Extract needs a selection, Scenario: Help is successful, Scenario: Info needs a dataset, Scenario: Invalid arguments fail, Scenario: List is available, Scenario: Unsupported format is controlled

### Community 4378 - "loss_count"
Cohesion: 0.33
Nodes (3): Application<Policy>::log_input_loss(), ApplicationImplState<Policy>::log_input_loss(), loss_count()

### Community 4379 - "4.2 История (`LV-HIS`)"
Cohesion: 0.33
Nodes (6): 4.2 История (`LV-HIS`), LV-HIS-01. Ёмкость из бюджета памяти, LV-HIS-02. Абсолютная идентичность записи, LV-HIS-03. Вытеснение старейших, LV-HIS-04. Пауза замораживает представление, а не приём, LV-HIS-05. Принятые и синтетические записи различимы

### Community 4380 - "4.3 Фильтрация, поиск, выделение (`LV-FLT`)"
Cohesion: 0.33
Nodes (6): 4.3 Фильтрация, поиск, выделение (`LV-FLT`), LV-FLT-01. Фильтры компонуются и не удаляют данные, LV-FLT-02. Инкрементальный индекс видимых записей, LV-FLT-03. Find не фильтрует, LV-FLT-04. Выделение привязано к записи, LV-FLT-05. Закладки уровня записи

### Community 4394 - "4.4 Время и дельты (`LV-TIM`)"
Cohesion: 0.33
Nodes (6): 4.4 Время и дельты (`LV-TIM`), LV-TIM-01. Режимы штампа времени, LV-TIM-02. Режимы дельты, LV-TIM-03. Аномальные дельты, LV-TIM-04. Один якорь T0, LV-TIM-05. Порядок прихода сохраняется

### Community 4398 - "LapSnapshot"
Cohesion: 0.06
Nodes (34): Capabilities, `diagnostics`: измерение интервалов, Горячий и холодный путь, Ключевые типы, Контракты и границы, Ответственность, Связи, Читать дальше (+26 more)

### Community 4408 - "Requirements"
Cohesion: 0.29
Nodes (6): Purpose, recorder/telemetry-capture Specification, Requirement: Export compatibility, Requirements, Scenario: Extract needs only the session, Scenario: Three datasets are listable

### Community 4409 - "Requirement: The release bar is ten named gates"
Cohesion: 0.67
Nodes (3): Requirement: The release bar is ten named gates, Scenario: All gates green, Scenario: One gate red

### Community 4415 - "Покрыть тестом пустое состояние toolbar в nexigen-canview"
Cohesion: 0.33
Nodes (5): Comments, Resolution, Контекст, Покрыть тестом пустое состояние toolbar в nexigen-canview, Что сделать

### Community 4418 - "Design"
Cohesion: 0.33
Nodes (5): Context, Decisions, Design, Goals / Non-Goals, Risks / Trade-offs

### Community 4424 - "phm_test.cpp"
Cohesion: 0.05
Nodes (44): ProcessLifecycleEvent::to_string(), PosixWatchdogDevice::disarm(), PosixWatchdogDevice::feed(), PosixWatchdogDevice::open(), PosixWatchdogDevice::set_timeout(), write_all(), drain_lifecycle(), lifecycle_order_ok() (+36 more)

### Community 4458 - "test_rt_capability"
Cohesion: 0.07
Nodes (27): Unreleased — disambiguate-scenario-headings, ADR 0067: Disambiguate duplicate scenario headings and complete wave-2 bindings, Alternatives rejected, Context, D1. Rename the duplicate headings only, D2. Bind the two newly distinct scenarios, D3. Ratchet rows, D4. Documentation and archive (+19 more)

### Community 4471 - "Design"
Cohesion: 0.25
Nodes (6): Context, D1. Drain the listener at the start of every callback, D2. No counter or callback expansion, Decisions, Design, Risks / Trade-offs

### Community 4472 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 4473 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Modified Capabilities, New Capabilities, Proposal

### Community 4474 - "RootLifecycleClient::request_state"
Cohesion: 0.43
Nodes (3): remaining_budget(), RootLifecycleClient::initial_transition_result(), RootLifecycleClient::request_state()

### Community 4475 - "event_system_vocabulary_test.cpp"
Cohesion: 0.33
Nodes (5): check_enum_roundtrip(), test_enum_roundtrip_table(), test_multi_publisher_sequence_tracker(), test_sequence_tracker(), test_value_serialization()

### Community 4476 - "FakeClock"
Cohesion: 0.29
Nodes (5): fake_lookup(), FakeClock, available, base_ns, drift

### Community 4477 - "Entry"
Cohesion: 0.33
Nodes (5): Entry, name, value, EnumTraits<SettingsSource>, entries

### Community 4478 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Harness scaffold, 2. Measurement variants, 3. Verification matrix, Tasks, Workflow follow-up

### Community 4479 - "Requirement: Descriptors are generated from the type definition"
Cohesion: 0.25
Nodes (7): Purpose, recorder/schema-codegen Specification, Requirement: Descriptors are generated from the type definition, Requirements, Scenario: a generated descriptor matches the struct layout, Scenario: a struct change updates the descriptor, Scenario: generated descriptors round-trip through the recorder

### Community 4480 - "Entry"
Cohesion: 0.33
Nodes (5): Entry, name, value, EnumTraits<nexigen::viewer::EcoTrigger>, entries

### Community 4481 - "Tasks"
Cohesion: 0.40
Nodes (4): 2. Synchronize active docs and specs, 3. Changelog, verification and archive, Tasks, Workflow follow-up

### Community 4482 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Reproduce, 2. Isolate the root cause, 4. Verify, Tasks, Workflow follow-up

### Community 4484 - "Requirement: Hot-path error logging follows episode policy"
Cohesion: 0.33
Nodes (6): Requirement: Hot-path error logging follows episode policy, Scenario: A code change logs immediately, Scenario: A forced repeat is emitted after the threshold, Scenario: First error opens an episode and logs, Scenario: Recovery is logged after the hold interval, Scenario: Repeated error is suppressed inside the interval

### Community 4485 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Storage-aware exit status, 2. Documentation, 3. Integration verification, Tasks, Workflow follow-up

### Community 4486 - "Design"
Cohesion: 0.33
Nodes (5): Context, Design, Goals / Non-Goals, Migration Plan, Risks / Trade-offs

### Community 4487 - "OverrunWarnings"
Cohesion: 0.50
Nodes (3): OverrunWarnings, episodes, slots

### Community 4489 - "Tasks"
Cohesion: 0.33
Nodes (5): 1. Migrate the capture loggers, 2. Migrate the template logger, 3. Verification, Tasks, Workflow follow-up

### Community 4490 - "Proposal"
Cohesion: 0.33
Nodes (5): Capabilities, Impact, Proposal, What Changes, Why

### Community 4492 - "Tasks"
Cohesion: 0.33
Nodes (5): 0. Prototype, measurements and contract design, 2. Telemetry floor, budgets and packaging, 3. ADR, docs, verification and archive, Tasks, Workflow follow-up

### Community 4493 - "Requirement: Offline replay reconstructs derived views"
Cohesion: 0.50
Nodes (4): Requirement: Offline replay reconstructs derived views, Scenario: Live status is unavailable, Scenario: Offline CANopen, Scenario: Offline heatmap

### Community 4494 - "Requirement: The canonical payload form is hexadecimal"
Cohesion: 0.50
Nodes (4): Requirement: The canonical payload form is hexadecimal, Scenario: Canonical output, Scenario: Legacy array input, Scenario: Spaced hex input

### Community 4495 - "Requirement: Overwrite presents one row per CAN key"
Cohesion: 0.33
Nodes (6): Requirement: Overwrite presents one row per CAN key, Scenario: Changed bytes fade, Scenario: Gap resets statistics, Scenario: Latest state per key, Scenario: Period statistics, Scenario: Row capacity is bounded

### Community 4496 - "Requirement: Runnable composite logger example"
Cohesion: 0.33
Nodes (6): Requirement: Runnable composite logger example, Scenario: Both accessor forms address the same sink, Scenario: Composite diagnostics render, Scenario: Global level control fans out, Scenario: Heterogeneous sinks receive the same record, Scenario: Per-sink configuration stays independent

### Community 4497 - "Requirement: Event channel capture"
Cohesion: 0.25
Nodes (8): Requirement: Event channel capture, Scenario: Channel names the application, Scenario: Channel names the payload type, Scenario: Epoch change is not a gap, Scenario: Event is recorded with header and payload, Scenario: Event transport gap is recorded, Scenario: Missing application code falls back to the service, Scenario: Unknown event service is skipped

### Community 4498 - "Requirement: Legacy CLI output is importable"
Cohesion: 0.50
Nodes (4): Requirement: Legacy CLI output is importable, Scenario: Legacy frame line, Scenario: Legacy status line, Scenario: Missing bitrate

### Community 4499 - "Requirement: Pre-allocated aligned metric registry"
Cohesion: 0.33
Nodes (6): Requirement: Pre-allocated aligned metric registry, Scenario: Capacity exhaustion is reported, Scenario: Configured capacity is honored for every kind, Scenario: Invalid names are rejected, Scenario: No allocation during creation or harvest, Scenario: Storage is cache-line aligned

### Community 4500 - "ApplicationConsumerSet::Impl"
Cohesion: 0.33
Nodes (3): ApplicationConsumerSet::Impl, set, ApplicationConsumerSet::initialize()

### Community 4501 - "Requirement: Gates are not lowered without a decision record"
Cohesion: 0.67
Nodes (3): Requirement: Gates are not lowered without a decision record, Scenario: Recorded decision is accepted, Scenario: Silent lowering is rejected

### Community 4502 - "Requirement: Mutation score is measured on the critical modules"
Cohesion: 0.67
Nodes (3): Requirement: Mutation score is measured on the critical modules, Scenario: All modules meet the floor, Scenario: Low score is rejected

### Community 4503 - "Requirement: Time-base history persistence"
Cohesion: 0.33
Nodes (6): Requirement: Time-base history persistence, Scenario: Daemon downtime is a gap, Scenario: Every change is recorded, Scenario: Every second is snapshotted, Scenario: History travels with the session, Scenario: Unresolvable instant is reported

### Community 4504 - "Requirement: Meter counters for started and dropped spans"
Cohesion: 0.33
Nodes (6): Requirement: Meter counters for started and dropped spans, Scenario: Each drop cause has its own counter, Scenario: Null meter removes counter code, Scenario: Rate-limited drops stay in the snapshot, Scenario: Snapshot and counters agree, Scenario: Started span increments the counter

### Community 4511 - "gen_scenario_map.py"
Cohesion: 0.13
Nodes (19): annotations(), build(), evaluate(), main(), module_shares(), ratchet(), scenarios(), self_test() (+11 more)

### Community 4515 - "Amendment"
Cohesion: 0.50
Nodes (3): Amendment, Final archive fact correction, Successor archive correction (2026-12-21 enforce-archived-facts)

### Community 4516 - "Amendment"
Cohesion: 0.50
Nodes (3): Amendment, Final archive fact correction, Successor archive correction (2026-12-21 enforce-archived-facts)

### Community 4517 - "Amendment"
Cohesion: 0.50
Nodes (3): Amendment, Final archive fact correction, Successor archive correction (2026-12-21 enforce-archived-facts)

### Community 4518 - "Amendment"
Cohesion: 0.50
Nodes (3): Amendment, Final archive fact correction, Successor archive correction (2026-12-21 enforce-archived-facts)

### Community 4519 - "nexigen-cpp ⚡"
Cohesion: 0.33
Nodes (6): 🚀 Key Architectural Features, 📄 License, nexigen-cpp ⚡, 📡 `nexigen::diagnostics` API, 📡 `nexigen::tracing` API, Repository facts (generated)

### Community 4520 - "Requirement: Import renumbers records locally"
Cohesion: 0.67
Nodes (3): Requirement: Import renumbers records locally, Scenario: Repeated import, Scenario: Single file

### Community 4522 - "Requirement: Video extraction to elementary streams"
Cohesion: 0.40
Nodes (5): Requirement: Video extraction to elementary streams, Scenario: Frame integrity is checked, Scenario: H.265 elementary stream, Scenario: MP4/MKV is explicitly deferred, Scenario: RAW or JPEG XS extraction

### Community 4523 - "Requirement: Views have independent scopes and state"
Cohesion: 0.40
Nodes (5): Requirement: Views have independent scopes and state, Scenario: Channel scopes are isolated, Scenario: Default workspace, Scenario: Node view is scope-bound, Scenario: Orphaned node view

### Community 4524 - "Requirement: Background harvesting and collection period"
Cohesion: 0.40
Nodes (5): Requirement: Background harvesting and collection period, Scenario: Configured period is honored, Scenario: Harvest snapshots are consistent, Scenario: Manual collection is deterministic, Scenario: Zero interval disables background collection

### Community 4525 - "Requirement: Meter and provider headers are declaration surfaces with installed definitions support"
Cohesion: 0.40
Nodes (5): Requirement: Meter and provider headers are declaration surfaces with installed definitions support, Scenario: Declaration headers stay lightweight, Scenario: Meter creation uses installed support, Scenario: Provider behavior and allocation contract stay unchanged, Scenario: Support header is packaged in both COM modes

### Community 4526 - "Requirement: Provider diagnostic transitions"
Cohesion: 0.40
Nodes (5): Requirement: Provider diagnostic transitions, Scenario: A failing harvest degrades once, Scenario: Quiescence is reported last, Scenario: Recovery is reported, Scenario: Start is reported once

### Community 4527 - "Requirement: Perfetto gap objects"
Cohesion: 0.40
Nodes (5): Requirement: Perfetto gap objects, Scenario: Clean dataset has no gap objects, Scenario: Every gap is emitted, Scenario: Gap appears in Perfetto output, Scenario: Gap keeps its position

### Community 4528 - "Requirement: Video extraction to elementary streams"
Cohesion: 0.40
Nodes (5): Requirement: Video extraction to elementary streams, Scenario: Frame integrity is checked, Scenario: H.265 elementary stream, Scenario: MP4/MKV is explicitly deferred, Scenario: RAW or JPEG XS extraction

### Community 4529 - "Requirement: Embedded schema and channel registry"
Cohesion: 0.40
Nodes (5): Requirement: Embedded schema and channel registry, Scenario: A segment is self-describing, Scenario: Declarations carry no external references, Scenario: Schema change creates a new channel, Scenario: Unknown schema is explicit

### Community 4530 - "Requirement: Session manifest and segment triplet"
Cohesion: 0.40
Nodes (5): Requirement: Session manifest and segment triplet, Scenario: New session creates the triplet and manifest, Scenario: Rotation updates the manifest, Scenario: Session is bound to a boot epoch, Scenario: Unclosed segment is visible

### Community 4531 - "Requirement: Time and sequence mapping"
Cohesion: 0.40
Nodes (5): Requirement: Time and sequence mapping, Scenario: Capture time survives storage, Scenario: Channel declares its native domain, Scenario: Publisher restart is an epoch, Scenario: UTC is derived, not invented

### Community 4532 - "Requirement: Blocking collection without polling"
Cohesion: 0.40
Nodes (5): Requirement: Blocking collection without polling, Scenario: Disabled stream has no attachment, Scenario: Idle collector does not poll, Scenario: Publication wakes the collector, Scenario: SIGTERM stops within one interval

### Community 4533 - "Requirement: Instrumentation counters are recorded as metrics"
Cohesion: 0.40
Nodes (5): Requirement: Instrumentation counters are recorded as metrics, Scenario: Collector does not synthesize counters, Scenario: Component counters appear in the session, Scenario: Counter values survive a publisher restart, Scenario: Counters are visible without a session

### Community 4534 - "Requirement: Loss becomes a gap record"
Cohesion: 0.40
Nodes (5): Requirement: Loss becomes a gap record, Scenario: Drop delta produces a gap at its position, Scenario: Recovery writes the gap once, Scenario: Transport gap produces a gap, Scenario: Zero delta writes no gap

### Community 4535 - "🧪 Runnable Examples"
Cohesion: 0.40
Nodes (5): Command-line settings example: example and cleanup, 🧪 Runnable Examples, Simulation suite example: supervised crash and recovery, Suite demonstration: example and cleanup, Two-application integration example: example and cleanup

### Community 4538 - "Requirement: Integrity verification"
Cohesion: 0.50
Nodes (4): Requirement: Integrity verification, Scenario: Clean session verifies, Scenario: Record CRC mismatch, Scenario: Video CRC mismatch

### Community 4539 - "Requirement: JSONL and Perfetto output"
Cohesion: 0.50
Nodes (4): Requirement: JSONL and Perfetto output, Scenario: Gap object is explicit, Scenario: JSONL includes common fields, Scenario: Perfetto spans

### Community 4540 - "Requirement: MCAP output"
Cohesion: 0.50
Nodes (4): Requirement: MCAP output, Scenario: Opaque encoding is preserved, Scenario: Telemetry becomes MCAP, Scenario: UTC timestamps

### Community 4541 - "Requirement: On-demand conversion only"
Cohesion: 0.50
Nodes (4): Requirement: On-demand conversion only, Scenario: Live-follow is not offered, Scenario: One invocation converts and exits, Scenario: Unclosed session is explicit

### Community 4542 - "Requirement: Per-dataset information"
Cohesion: 0.50
Nodes (4): Requirement: Per-dataset information, Scenario: Info does not read payloads, Scenario: Telemetry dataset information, Scenario: Video dataset information

### Community 4543 - "Requirement: Schema-driven decoding"
Cohesion: 0.50
Nodes (4): Requirement: Schema-driven decoding, Scenario: Built-in frame decodes, Scenario: Registered opaque channel decodes, Scenario: Unknown schema is an error

### Community 4544 - "Requirement: Self-contained decoding"
Cohesion: 0.50
Nodes (4): Requirement: Self-contained decoding, Scenario: Convert a copied session, Scenario: Missing metadata is explicit, Scenario: No external lookup

### Community 4545 - "Requirement: Time-range and channel selection"
Cohesion: 0.50
Nodes (4): Requirement: Time-range and channel selection, Scenario: Channel filter, Scenario: Empty selection is explicit, Scenario: Indexed time window

### Community 4546 - "Requirement: Capture failures are isolated"
Cohesion: 0.50
Nodes (4): Requirement: Capture failures are isolated, Scenario: All channels fail, Scenario: One channel fails, Scenario: Restart

### Community 4547 - "Requirement: Resource guard protects the host"
Cohesion: 0.50
Nodes (4): Requirement: Resource guard protects the host, Scenario: CPU pressure, Scenario: Recovery, Scenario: Storm

### Community 4548 - "Requirement: Time presentation keeps hardware time authoritative"
Cohesion: 0.50
Nodes (4): Requirement: Time presentation keeps hardware time authoritative, Scenario: Cross-channel delta is not fabricated, Scenario: Per-ID delta, Scenario: T0 is channel-bound

### Community 4549 - "Tasks"
Cohesion: 0.50
Nodes (3): 2. Documentation, 3. Verification, Tasks

### Community 4550 - "Requirement: Execution Manager health heartbeat"
Cohesion: 0.50
Nodes (4): Requirement: Execution Manager health heartbeat, Scenario: A deployment without the channel is unaffected, Scenario: A missing heartbeat expires the EM, Scenario: The EM heartbeat reaches PHM

### Community 4551 - "Requirement: Bit activity is bounded"
Cohesion: 0.50
Nodes (4): Requirement: Bit activity is bounded, Scenario: Classic key, Scenario: FD key, Scenario: Sparse window

### Community 4552 - "Requirement: Status exposes capture and model health"
Cohesion: 0.50
Nodes (4): Requirement: Status exposes capture and model health, Scenario: Memory is visible, Scenario: Overload is visible, Scenario: Rebuild is visible

### Community 4553 - "Requirement: The UI routes actions to the focused view"
Cohesion: 0.50
Nodes (4): Requirement: The UI routes actions to the focused view, Scenario: Left-panel shortcut, Scenario: No focus, Scenario: Pause focused view

### Community 4554 - "Requirement: Trace presents chronological records"
Cohesion: 0.50
Nodes (4): Requirement: Trace presents chronological records, Scenario: Auto-scroll follows new records, Scenario: Manual scroll disables following, Scenario: Two time columns

### Community 4555 - "Requirement: Meter and counter model the core concepts"
Cohesion: 0.50
Nodes (4): Requirement: Meter and counter model the core concepts, Scenario: Concept conformance is pinned, Scenario: Factory errors match the concept contract, Scenario: Metrics has no telemetry dependency

### Community 4556 - "Requirement: Provider configuration serialization"
Cohesion: 0.50
Nodes (4): Requirement: Provider configuration serialization, Scenario: Configuration formats, Scenario: Configuration JSON round-trip, Scenario: Configuration renders diagnostics

### Community 4557 - "Requirement: Provider shutdown"
Cohesion: 0.50
Nodes (4): Requirement: Provider shutdown, Scenario: Clean shutdown drains the sink, Scenario: Handles do not outlive the provider, Scenario: Quiesced provider is not drained again

### Community 4558 - "Requirement: Integrity verification"
Cohesion: 0.50
Nodes (4): Requirement: Integrity verification, Scenario: Clean session verifies, Scenario: Record CRC mismatch, Scenario: Video CRC mismatch

### Community 4559 - "Requirement: JSONL and Perfetto output"
Cohesion: 0.50
Nodes (4): Requirement: JSONL and Perfetto output, Scenario: Gap object is explicit, Scenario: JSONL includes common fields, Scenario: Perfetto spans

### Community 4560 - "Requirement: MCAP output"
Cohesion: 0.50
Nodes (4): Requirement: MCAP output, Scenario: Opaque encoding is preserved, Scenario: Telemetry becomes MCAP, Scenario: UTC timestamps

### Community 4561 - "Requirement: On-demand conversion only"
Cohesion: 0.50
Nodes (4): Requirement: On-demand conversion only, Scenario: Live-follow is not offered, Scenario: One invocation converts and exits, Scenario: Unclosed session is explicit

### Community 4562 - "Requirement: Per-dataset information"
Cohesion: 0.50
Nodes (4): Requirement: Per-dataset information, Scenario: Info does not read payloads, Scenario: Telemetry dataset information, Scenario: Video dataset information

### Community 4563 - "Requirement: Schema-driven decoding"
Cohesion: 0.50
Nodes (4): Requirement: Schema-driven decoding, Scenario: Built-in frame decodes, Scenario: Registered opaque channel decodes, Scenario: Unknown schema is an error

### Community 4564 - "Requirement: Self-contained decoding"
Cohesion: 0.50
Nodes (4): Requirement: Self-contained decoding, Scenario: Convert a copied session, Scenario: Missing metadata is explicit, Scenario: No external lookup

### Community 4565 - "Requirement: Time-range and channel selection"
Cohesion: 0.50
Nodes (4): Requirement: Time-range and channel selection, Scenario: Channel filter, Scenario: Empty selection is explicit, Scenario: Indexed time window

### Community 4566 - "Requirement: Crash recovery"
Cohesion: 0.50
Nodes (4): Requirement: Crash recovery, Scenario: Clean footer validates, Scenario: Missing index is rebuilt, Scenario: Truncated tail yields a prefix

### Community 4567 - "Requirement: Preallocated allocation-free write path"
Cohesion: 0.50
Nodes (4): Requirement: Preallocated allocation-free write path, Scenario: Buffers are sized at start, Scenario: Single writer owns the stream, Scenario: Steady state does not allocate

### Community 4568 - "Requirement: Record framing and CRC-32C"
Cohesion: 0.50
Nodes (4): Requirement: Record framing and CRC-32C, Scenario: CRC uses the accelerated path, Scenario: Header and payload are validated, Scenario: Torn record is rejected

### Community 4569 - "Requirement: Rotation and retention"
Cohesion: 0.50
Nodes (4): Requirement: Rotation and retention, Scenario: Circular retention keeps the active segment, Scenario: Low disk stops rotation cleanly, Scenario: Record never spans segments

### Community 4570 - "Requirement: Self-contained session portability"
Cohesion: 0.50
Nodes (4): Requirement: Self-contained session portability, Scenario: Copy session and converter only, Scenario: Missing decoding metadata is an error, Scenario: Time calibration travels with the session

### Community 4571 - "Requirement: Session manifest records the run identity"
Cohesion: 0.50
Nodes (4): Requirement: Session manifest records the run identity, Scenario: run_id round-trips, Scenario: session names its run, Scenario: unscoped session has an empty run_id

### Community 4572 - "Requirement: Sparse timestamp index"
Cohesion: 0.50
Nodes (4): Requirement: Sparse timestamp index, Scenario: Index entry bounds an interval, Scenario: Out-of-order event times are tolerated, Scenario: Time-range lookup uses the index

### Community 4573 - "Requirement: TimeSnapshot record"
Cohesion: 0.50
Nodes (4): Requirement: TimeSnapshot record, Scenario: Snapshot is a first-class record, Scenario: Snapshot resolves a stored event, Scenario: Snapshot schema is self-contained

### Community 4574 - "Requirement: No fabricated loss coverage"
Cohesion: 0.50
Nodes (4): Requirement: No fabricated loss coverage, Scenario: Contiguous metric frames report nothing, Scenario: First sample after connect is not a gap, Scenario: Idle publisher is not a gap

### Community 4575 - "Requirement: Per-application channel identity"
Cohesion: 0.50
Nodes (4): Requirement: Per-application channel identity, Scenario: Different payload schema gets a new channel, Scenario: Each application gets its own channel, Scenario: Restart does not fragment the dataset

### Community 4576 - "Requirement: Schema-carrying event capture"
Cohesion: 0.50
Nodes (4): Requirement: Schema-carrying event capture, Scenario: every dataset is schema-decodable, Scenario: payloads decode into fields, Scenario: schema arrives before the first record

### Community 4577 - "Requirement: Session lifecycle and clean shutdown"
Cohesion: 0.50
Nodes (4): Requirement: Session lifecycle and clean shutdown, Scenario: Crash is visible, Scenario: Retention deletes only closed segments, Scenario: SIGTERM closes the session

### Community 4578 - "Requirement: Suite-scoped capture"
Cohesion: 0.50
Nodes (4): Requirement: Suite-scoped capture, Scenario: empty run_id keeps the defaults, Scenario: records come only from subscribed services, Scenario: run_id selects the run's services

### Community 4579 - "Requirement: Suite-wide single-writer capture"
Cohesion: 0.50
Nodes (4): Requirement: Suite-wide single-writer capture, Scenario: Disabled stream produces no dataset, Scenario: No enabled stream is rejected, Scenario: Two applications share one session

### Community 4580 - "operator new"
Cohesion: 0.50
Nodes (3): arena_exhausted(), operator delete(), operator new()

### Community 4582 - "Requirement: Session inspection"
Cohesion: 0.67
Nodes (3): Requirement: Session inspection, Scenario: Inspect does not scan video bytes, Scenario: Inspect reports the registry

### Community 4583 - "Requirement: View counts are bounded"
Cohesion: 0.67
Nodes (3): Requirement: View counts are bounded, Scenario: Ninth LIVE view, Scenario: Seventeenth PAUSED view

### Community 4584 - "Requirement: Provider configuration is validated before allocation"
Cohesion: 0.67
Nodes (3): Requirement: Provider configuration is validated before allocation, Scenario: Overflowing capacities are rejected, Scenario: Valid capacities are accepted

### Community 4585 - "Requirement: Dataset selection and extraction"
Cohesion: 0.67
Nodes (3): Requirement: Dataset selection and extraction, Scenario: Extract one dataset, Scenario: Unknown dataset is rejected

### Community 4586 - "Requirement: Session inspection"
Cohesion: 0.67
Nodes (3): Requirement: Session inspection, Scenario: Inspect does not scan video bytes, Scenario: Inspect reports the registry

### Community 4587 - "Requirement: COM-free storage boundary"
Cohesion: 0.67
Nodes (3): Requirement: COM-free storage boundary, Scenario: Build without COM or media, Scenario: Converter uses the same reader

### Community 4588 - "Requirement: Byte-verbatim frame storage"
Cohesion: 0.67
Nodes (3): Requirement: Byte-verbatim frame storage, Scenario: Payload length equals the frame size, Scenario: Span event time is the span start

### Community 4589 - "Requirement: Collector configuration serialization"
Cohesion: 0.67
Nodes (3): Requirement: Collector configuration serialization, Scenario: Configuration round-trips, Scenario: Hostile JSON is non-throwing

### Community 4590 - "Requirement: Opt-in configuration without changing existing defaults"
Cohesion: 0.67
Nodes (3): Requirement: Opt-in configuration without changing existing defaults, Scenario: Custom service names are honoured, Scenario: Defaults stay untouched

### Community 4591 - "Requirement: Session time binding and calibration"
Cohesion: 0.67
Nodes (3): Requirement: Session time binding and calibration, Scenario: Rotation keeps UTC resolvable, Scenario: Session names its boot

## Knowledge Gaps
- **6401 isolated node(s):** `Emcy`, `Heartbeat`, `Nmt`, `Rpdo`, `SdoRequest` (+6396 more)
  These have ≤1 connection - possible missing edges or undocumented components. (Counts symbols only; 31945 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)
- **2152 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `LogLevel` connect `LogLevel` to `execution_manager_logging.cpp`, `ADDED Requirements`, `check_capacity`, `logview_model_test.cpp`, `Decisions`, `Proposal`, `execution_manager.cpp`, `Decisions`, `ADDED Requirements`, `SuiteManifest`, `LogFrame`, `LoggerOptions`, `.prepare`, `RuntimeSuite`, `LogRecord`, `SpamProtection`, `ChronoWorker`, `observability_test_support.cpp`, `FieldDescriptor`, `Логирование в nexigen: бюджет, запись и контракт`, `color_manager.cpp`, `SettingsSource`, `format`, `ADR 0031 — Out-of-line JSON for the core vocabulary`, `CommandLineOptions`, `SpanKind`, `format_param_t`, `Decisions`, `Requirements`, `CliLogTarget`, `ProviderConfig`, `ex_spsc_ring_buffer.cpp`, `2. README.md sync`, `log_daemon_test.cpp`, `from_json`, `Producer`, `Спецификация программы `nexigen-logview``, `🧪 Runnable Examples`, `CompositeLogger`, `LoggerCore`, `SpamProtectionConfig`, `Requirement: The JSON-share ceiling follows the measured split`, `ErrorCode`, `Design`, `Proposal`, `ConsoleLoggerConfig`, `NullLogger`, `command_line.cpp`, `CanOpenLogPolicy`, `DatasetInfo`, `ADDED Requirements`, `ADDED Requirements`, `Requirements`, `Minimap`, `Requirements`, `ErrorGate`, `from_json`, `FileLoggerConfig`, `Requirement: Log level accepts canonical enumerator names`, `ADDED Requirements`, `Iceoryx2LoggerConfig`, `logview_controls.cpp`, `ADDED Requirements`, `ImportStats`, `Requirements`, `Requirement: Runnable console logger example`, `Requirement: Logger concept core surface`, `ColorManager`, `TODO.md`, `Tasks`, `format_json_line`, `can_open_log_policy.cpp`, `LogDaemonConfig`, `ThrottleConfig`?**
  _High betweenness centrality (0.027) - this node is a cross-community bridge._
- **Are the 11 inferred relationships involving `LogViewModel` (e.g. with `2.2 Компоненты` and `Context`) actually correct?**
  _`LogViewModel` has 11 INFERRED edges - model-reasoned connections that need verification._
- **What connects `Emcy`, `Heartbeat`, `Nmt` to the rest of the system?**
  _6401 weakly-connected nodes found - possible documentation gaps or missing edges._
- **Should `CoDecoded` be split into smaller, more focused modules?**
  _Cohesion score 0.024606299212598427 - nodes in this community are weakly interconnected._
- **Why does `CanMessage` connect `CanMessage` to `CoDecoded`, `CanMonitorFilter`, `NmtState`, `CanOpenDecoder`, `SdoAssembler`, `EdsDictionary`, `can_transmitter.cpp`, `Application`, `LogRecord`, `CanMessageOrigin`, `VendorCanDriver`, `CanView`, `EmcyEvent`, `FieldDescriptor`, `PdoDecodeResult`, `monitor.cpp`, `Monitor`, `CanIngressRecord`, `.send`, `cstdint`, `capture_test.cpp`, `cstddef`, `ImportResult`, `2. Where does a type go`, `HeatmapWindow`, `VirtualCanDriver::Impl`, `OverwriteRow`, `CoSignal`, `VcanDriver`, `AnchorEstimator`, `CanMessageKind`, `CanChannelStatus`, `CanRecordRing`, `nexigen-cpp — обзор проекта и инфраструктуры`, `CanFrameFlags`, `CanErrorFlags`, `canview_session.cpp`, `FilterCriteria`, `can_bridge_test.cpp`, `span`, `BitActivity`, `VisibleIndex`, `.decode`, `VirtualChannel`, `CanDriverCapabilities`, `Requirements`, `CanRecordView`, `nexigen-canview/backend/capture_thread.cpp`, `EventSequenceTracker`, `CanTimestampSource`, `CanPublisher`, `canview_core.cpp`, `Language`?**
  _High betweenness centrality (0.022) - this node is a cross-community bridge._
- **Should `SdoAssembler` be split into smaller, more focused modules?**
  _Cohesion score 0.030246452576549662 - nodes in this community are weakly interconnected._
- **Why does `MetricRecord` connect `MetricRecord` to `ResetPolicy`, `logging_test_support.hpp`, `StatisticsSnapshot`, `LogFrame`, `HistogramSnapshot`, `metric_mapping_test.cpp`, `MetricBatchSnapshot`, `ExplicitBucketHistogram`, `layout_bytes`, `Requirements`, `JsonFileMetricSink`, `NullMetricSink`, `ADDED Requirements`, `Requirement: Readable metric concept`, `Requirements`, `ADDED Requirements`, `DescriptiveStatistics`, `MetricFrame`, `RunIdentity`, `Tasks`, `ADDED Requirements`, `Requirement: JSON-file records carry the complete metric payload`, `Approach`, `snapshot_format.cpp`, `Design`, `Requirements`, `MetricAggregator`, `Requirements`, `Tasks`?**
  _High betweenness centrality (0.014) - this node is a cross-community bridge._