# ADR 0069: Scenario traceability wave 3 — four more capabilities bound truthfully and staged module floors raised

- **Status:** Accepted
- **Date:** 2026-12-21
- **Change:** `scenario-traceability-wave3`
- **Decision:** Bind the complete scenario sets of `exec/app-suite`,
  `metrics/metric-provider`, `com/event-system` and `logging/file-logger`
  with truthful `@scenario` annotations in existing tests only, raise/add the
  `traceability.scenario` global and module floors to the actual measured
  shares without lowering or removing any existing row.
- **Gates:** `python3 cmake/gen_scenario_map.py --self-test`,
  `python3 cmake/gen_scenario_map.py --root . --check` (and `--root .` map
  regeneration), `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_complexity.py --threshold 15`,
  `scripts/run-quality-gates.sh`, `openspec validate
  scenario-traceability-wave3 --strict`, affected suites in COM and COM-free
  builds, canonical coverage tiers (`--tier coverage` / `--tier coverage-com`)
  and the full sequential eight-cell `scripts/run-test-matrix.sh -j 64`.

## Context

### Baseline

Baseline on clean `HEAD 598e118` (2026-12-21, after
`archive-amendment-closeout`): 19 modules, 620 headers (567 public + 53
detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 525 requirements,
4 351 scenarios, 67 ADRs, 350 archived changes. `quality/scenario-map.tsv`
held **433 data rows / 433 unique annotations** at **433 / 4 351 = 9.95 %**
(floor 9.95), residual **3 918**; `quality/ratchet.tsv` held 61 accepted
gates. All 4 351 scenario headings were unique; duplicate headings fail
`gen_scenario_map.py`.

### Wave-3 capabilities

| Capability | Module | Scenarios | Baseline bound | Added map rows | Final bound |
|---|---|---:|---:|---:|---:|
| `exec/app-suite` | `exec` | 134 | 0 | 134 | 134 |
| `metrics/metric-provider` | `metrics` | 81 | 0 | 81 | 81 |
| `com/event-system` | `com` | 61 | 0 | 61 | 61 |
| `logging/file-logger` | `logging` | 62 | 0 | 62 | 62 |
| **Total** | | **338** | **0** | **338** | **338** |

Final measured shares and truncated floors (share displayed to two decimals;
floor truncated down to two decimals; target 100.0 dated 2027-03-31):

| Scope | Bound / scenarios | Measured share | Floor |
|---|---:|---:|---:|
| `-` (global) | 771 / 4 351 | 17.72 % (17.7201 %) | **17.72** (was 9.95) |
| `exec` | 227 / 459 | 49.46 % (49.4553 %) | **49.45** (was 20.26) |
| `com` | 134 / 197 | 68.02 % (68.0203 %) | **68.02** (was 37.05) |
| `metrics` | 81 / 342 | 23.68 % (23.6842 %) | **23.68** (new) |
| `logging` | 62 / 397 | 15.62 % (15.6171 %) | **15.61** (new) |
| `app` | 109 / 267 | 40.82 % | 40.82 (unchanged, ADR 0066) |
| `core` | 24 / 278 | 8.63 % | 8.63 (unchanged, ADR 0064) |
| `canopen` | 9 / 111 | 8.11 % | 8.10 (unchanged, ADR 0064) |
| `hw` | 27 / 370 | 7.30 % | 7.29 (unchanged, ADR 0064) |
| `synchro` | 98 / 98 | 100.0 % | 100.0 (unchanged, ADR 0064) |

Residual unbound scenarios: 4 351 − 771 = **3 580**. The ratchet grows from
61 to **63 gates** (two new module rows).

## Decision

### D1. Truthful binding protocol

Every `Scenario:` heading was read from `openspec/specs/<capability>/spec.md`
and mapped to the existing assertion/test or a new focused deterministic test
in an existing suite. `// @scenario <capability>#<exact heading>` (shell:
`# @scenario`) sits immediately above the checking assertion/test block; one
canonical annotation per `(capability, scenario)` pair; no comment-only
bindings; no duplicate headings or duplicate annotations. Metasets such as
`Existing app-suite tests pass unchanged` and `Post-refactor lizard report`
bind only beside real deterministic suite/complexity checks. New tests keep
test CCN ≤12 target (≤15 hard), use temp dirs/injected clocks/fakes/bounded
event waits, and add no fixed sleeps, retries, quarantine, timeout inflation or
production/header/`src/`/`tools/`/CMake edits.

Focused deterministic tests/assertions added where existing suites lacked an
explicit check:

- **`exec/app-suite` (134):** extended existing `app_suite_test.cpp`,
  `cli_test.sh`, `em_orchestration_test.cpp`,
  `execution_manager_logging_test.cpp`, `instance_io_test.cpp`,
  `registry_test.cpp`, `state_client_test.cpp`, `suite_control_test.cpp`,
  `suite_helpers_test.cpp`, `suite_supervisor_control_test.cpp`; new focused
  tests cover manifest schema/optional defaults, CPU >63 validation, suite
  metadata directory, delayed abnormal retry, shared suite-restart budget/
  attempt artifacts, degrade policy, exact argv, idle timeout, effective log
  level, attempt-2 settings paths, sticky/live status merge, settings digest
  launch, application settings launch failures, identifier reuse, suite
  serialization contract, atomic metadata visibility, group switch behavior,
  missing heartbeat expiry and PHM restart of exited applications.
- **`metrics/metric-provider` (81):** extended `metric_provider_test.cpp`,
  `meter_test.cpp`, `serialization_test.cpp`, `state_gauge_test.cpp`,
  `metric_concept_test.cpp`, `metrics_test_support.hpp` and both
  `compile_surface/meter_*` probes; new focused tests cover capacity/alignment/
  zero-allocation contracts, instrument creation/harvest fields, snapshot
  consistency, invalid names/parameters, manual collection/config round-trip/
  CPU >63, empty CPU set, disabled harvesting, harvest status, status polling,
  unbound silence, recovery, concurrent identical `get_meter`, counts, link/
  packaging support and shutdown allocation contract.
- **`com/event-system` (61):** extended `event_system_transport_test.cpp`,
  `event_system_vocabulary_test.cpp`, `event_system_waitset_test.cpp`,
  `event_system_test_support.hpp` and `neg/message_non_pod_negative.cpp`; new
  focused tests cover header layout/trivial copyability, timestamp domains and
  optional canonical projection, application code stamping, channel limit
  rejections/service limits, consumer stats, runtime diagnostics, exact gap
  callbacks, wake interruption with pending data, driver raw-tick preservation,
  consumer-set wake-on-any-consumer and multi-publisher gap/new baseline.
- **`logging/file-logger` (62):** extended `file_logger_test.cpp`,
  `rotation_test.cpp`, `enum_vocabulary_test.cpp`, `json_format_test.cpp`,
  `suppression_test.cpp`, `worker_test.cpp`, `producer_test.cpp`,
  `async_worker_test.cpp`, `logger_options_test.cpp` and the shared test
  allocation arena; new focused tests cover stalled-sink producer isolation,
  complete batch lines, within-limit traffic, shard-local throttle, config
  diagnostics/dump/anti-spam fields/JSON round-trip, hourly boundary rotation,
  size-rotation producer hitch, UTF-8/example JSONL/cold-path readback, exact
  field shape and allocation-free escaping, time-base authority, pinned/
  unpinned/best-effort/legacy/worker-thread placement and anti-spam/throttle
  independence.

Exact annotation-to-test mapping (all 338 headings, grouped by source file and
owning test/section):

### `exec/app-suite`

Files: `tests/exec/app_suite_test.cpp`, `tests/exec/cli_test.sh`, `tests/exec/em_orchestration_test.cpp`, `tests/exec/execution_manager_logging_test.cpp`, `tests/exec/instance_io_test.cpp`, `tests/exec/registry_test.cpp`, `tests/exec/state_client_test.cpp`, `tests/exec/suite_control_test.cpp`, `tests/exec/suite_helpers_test.cpp`, `tests/exec/suite_supervisor_control_test.cpp`

- `tests/exec/app_suite_test.cpp` :: `test_enums_and_serialization`: `Background pool round-trips through the manifest`
- `tests/exec/app_suite_test.cpp` :: `test_manifest_validation`: `Duplicate application identity is rejected`; `Duplicate identifier is rejected`; `Duplicate identifiers fail suite validation`; `Identifier longer than sixteen bytes is rejected`; `Identifier with forbidden characters is rejected`; `Unknown impact value is rejected`; `Invalid settings paths are rejected`; `CPU index outside the online set is rejected`; `Background pool within the application CPUs is accepted`; `Suite pool is inherited by every application`; `Background pool outside the application CPUs is rejected`; `Per-application override wins`; `Absent field means no background pinning`; `Background pool is a subset of a resource-group CPU set`; `Unknown log level is rejected`; `Unsafe identity or relative run directory is rejected`; `Unknown initial state is rejected`; `Off startup configuration is rejected`; `Cross-group state is rejected`; `Duplicate state is rejected`; `JSON source is unchanged`; `Binding names the daemon and the segment`; `Segment defaults from the suite id`; `Unknown daemon process is rejected`; `Segment without a process is rejected`; `Malformed segment is rejected`; `Absent binding disables the gate`
- `tests/exec/app_suite_test.cpp` :: `test_settings_digests`: `Malformed entries are rejected`
- `tests/exec/app_suite_test.cpp` :: `test_app_credentials`: `Explicit identifier overrides the application name`
- `tests/exec/app_suite_test.cpp` :: `test_admission_control`: `Validation failure starts nothing`
- `tests/exec/app_suite_test.cpp` :: `test_start_status_stop`: `An absent section keeps plain behavior`; `Running suite reports every application`; `First attempt uses attempt-0001`; `Four settings files are written`; `Suite supervisor is a separate process`; `Already-running suite is detected`; `Start returns while applications keep running`; `Graceful stop succeeds quickly`; `Stopped suite reports stopped`; `Stop terminates every application`; `Operator stop does not restart`; `Stop is idempotent`
- `tests/exec/app_suite_test.cpp` :: `test_suite_edge_paths`: `Unknown suite has no record`; `Invalid manifest returns before any fork`; `Manifest or supervisor failure fails start`
- `tests/exec/app_suite_test.cpp` :: `test_env_affinity_and_log_level`: `Environment additions are visible to the child`; `Identity variables take precedence`; `Resolved identifier is passed via argv`; `CPU affinity is restricted`; `Generated logging settings carry the level`
- `tests/exec/app_suite_test.cpp` :: `test_settings_precedence`: `Missing settings files keep defaults`; `Suite settings apply by default`; `External sink paths are overridden`; `Application directory replaces the suite directory`
- `tests/exec/app_suite_test.cpp` :: `test_not_impact_retries_new_attempts`: `Not-impact retries never change suite state`; `Exhausted per-application retries mark the application failed`; `Not-impact exhaustion leaves the suite running`; `Restart creates the next attempt directory`; `Retries create new artifact files`; `Control files stay in the instance directory`
- `tests/exec/app_suite_test.cpp` :: `test_failure_impact_restarts_suite`: `Exhausted suite budget fails the suite`; `Abnormal Failure-impact app triggers suite restart`; `Failure application ignores its own retry budget`; `Failure application crash restarts every application`
- `tests/exec/app_suite_test.cpp` :: `test_clean_exit_is_final`: `Normal exit does not restart`; `Normal app exit transitions to Exited`
- `tests/exec/app_suite_test.cpp` :: `test_required_affinity_failure`: `Rejected affinity is a launch failure`
- `tests/exec/app_suite_test.cpp` :: `test_forced_stop`: `Stop succeeds when the suite supervisor is gone`; `Forced stop writes terminal files`
- `tests/exec/app_suite_test.cpp` :: `test_root_function_group_validation`: `Existing manifest stays valid`
- `tests/exec/app_suite_test.cpp` :: `test_platform_controls_serialization`: `New fields round-trip`
- `tests/exec/app_suite_test.cpp` :: `test_platform_controls_validation`: `Duplicate resource group is rejected`; `Undeclared group reference is rejected`; `Port mapping to an unknown group is rejected`; `Trusted policy rejects a relative command`
- `tests/exec/app_suite_test.cpp` :: `test_arxml_manifest`: `ARXML source is normalized`
- `tests/exec/app_suite_test.cpp` :: `test_manifest_schema_contract`: `Complete manifest is accepted`; `Unknown fields are ignored`; `Optional fields default deterministically`
- `tests/exec/app_suite_test.cpp` :: `test_cpu_above_63_validation`: `CPU above 63 is not rejected merely for its width`
- `tests/exec/app_suite_test.cpp` :: `test_suite_metadata_directory`: `Suite directory is created on start`
- `tests/exec/app_suite_test.cpp` :: `test_abnormal_exit_delayed_retry`: `Abnormal exit triggers a delayed retry`; `App restart timer expires`
- `tests/exec/app_suite_test.cpp` :: `test_shared_suite_restart_artifacts`: `Suite restart budget is shared`; `Suite restart creates new attempt files for every application`
- `tests/exec/app_suite_test.cpp` :: `test_degrade_impact_policy`: `Degrade exhaustion degrades the suite`; `Degraded and failed suites are distinguishable`; `Neither level restarts the suite`
- `tests/exec/app_suite_test.cpp` :: `test_arguments_passed_exactly`: `Arguments are passed exactly`
- `tests/exec/app_suite_test.cpp` :: `test_effective_log_level_scenarios`: `Suite level applies by default`; `Application level overrides the suite`; `Effective level beats settings and environment`; `Absent level preserves settings`
- `tests/exec/app_suite_test.cpp` :: `test_idle_timeout_application`: `Idle timeout terminates the application`
- `tests/exec/app_suite_test.cpp` :: `test_attempt_settings_paths_for_attempt2`: `Sink paths point into the attempt directory`
- `tests/exec/app_suite_test.cpp` :: `test_suite_status_merge_and_live`: `Sticky Failed/Restarting states are preserved`; `Live running instance overrides unknown recorded state`
- `tests/exec/app_suite_test.cpp` :: `test_settings_digest_launch`: `Matching settings start the suite`; `A changed settings file starts nothing`
- `tests/exec/app_suite_test.cpp` :: `test_application_settings_failures`: `Unreadable settings file fails the launch`; `Invalid settings values fail the launch`
- `tests/exec/app_suite_test.cpp` :: `test_identifier_reuse_across_suites`: `Another suite may reuse the identifier`
- `tests/exec/app_suite_test.cpp` :: `test_suite_serialization_contract`: `Impact and state enums round-trip through text and JSON`; `Manifest and status structures round-trip`; `Hostile suite JSON is ignored`
- `tests/exec/app_suite_test.cpp` :: `test_launch_settings_path_resolution`: `Application path is resolved from the manifest directory`
- `tests/exec/app_suite_test.cpp` :: `test_application_tick_purity`: `No supervision work on application hot paths`
- `tests/exec/app_suite_test.cpp` :: `main`: `Existing app-suite tests pass unchanged`
- `tests/exec/cli_test.sh` :: `script section`: `JSON output matches text output`; `Status is independent of the query route`; `Another process can operate from the suite directory`; `Matching machine starts`
- `tests/exec/cli_test.sh` :: `# --- argument and manifest error contract (change raise-aggregate-coverage) ---`: `Mismatch refuses startup`; `A per-application launch failure does not fail start`; `Post-refactor lizard report`
- `tests/exec/em_orchestration_test.cpp` :: `test_function_group_registry`: `Groups render their states`
- `tests/exec/execution_manager_logging_test.cpp` :: `test_config_mapper`: `ExecutionManager name is optional`
- `tests/exec/instance_io_test.cpp` :: `test_atomic_metadata_visibility`: `Metadata writes are atomic`
- `tests/exec/registry_test.cpp` :: `test_startup_config_json`: `Startup configuration round-trips`
- `tests/exec/state_client_test.cpp` :: `test_transition_timeout`: `Initial-state transition failure is visible`
- `tests/exec/state_client_test.cpp` :: `test_group_switch_behavior`: `Group switch starts its processes`; `Process unchanged between states keeps running`; `Group switch stops its processes`
- `tests/exec/suite_control_test.cpp` :: `test_control_host`: `The EM heartbeat reaches PHM`
- `tests/exec/suite_control_test.cpp` :: `test_suite_control_path`: `A deployment without the channel is unaffected`; `Suite start enters the configured state`
- `tests/exec/suite_control_test.cpp` :: `test_recovery_handler`: `Unknown application is rejected`; `Watchdog action is rejected by the EM`
- `tests/exec/suite_control_test.cpp` :: `test_missing_heartbeat_expires_em`: `A missing heartbeat expires the EM`
- `tests/exec/suite_helpers_test.cpp` :: `test_active_state`: `Default initial state is the first non-Off state`; `RootFG starts in Startup`
- `tests/exec/suite_supervisor_control_test.cpp` :: `test_control_handlers`: `Restart request relaunches the application`
- `tests/exec/suite_supervisor_control_test.cpp` :: `test_phm_restart_exited_application`: `PHM restart bypasses the normal-exit rule`

### `metrics/metric-provider`

Files: `tests/metrics/compile_surface/meter_create_with_support.cpp`, `tests/metrics/compile_surface/meter_declaration_only.cpp`, `tests/metrics/meter_test.cpp`, `tests/metrics/metric_concept_test.cpp`, `tests/metrics/metric_provider_test.cpp`, `tests/metrics/metrics_test_support.hpp`, `tests/metrics/serialization_test.cpp`, `tests/metrics/state_gauge_test.cpp`

- `tests/metrics/compile_surface/meter_create_with_support.cpp` :: `main`: `Meter is the only instrument factory`; `Meter creation uses installed support`
- `tests/metrics/compile_surface/meter_declaration_only.cpp` :: `file-level / static_assert`: `Meter creation goes through the provider`; `Declaration headers stay lightweight`
- `tests/metrics/meter_test.cpp` :: `test_registry_full_capacity_zero_alloc`: `No allocation during creation or harvest`
- `tests/metrics/meter_test.cpp` :: `test_registry_slot_alignment`: `Storage is cache-line aligned`
- `tests/metrics/meter_test.cpp` :: `test_provider_handle_ownership_surface`: `Handles do not outlive the provider`
- `tests/metrics/metric_concept_test.cpp` :: `file-level / static_assert`: `Concept conformance is pinned`
- `tests/metrics/metric_provider_test.cpp` :: `test_capacity_limits`: `Configured capacity is honored for every kind`
- `tests/metrics/metric_provider_test.cpp` :: `test_config_validation`: `Overflowing capacities are rejected`; `Valid capacities are accepted`
- `tests/metrics/metric_provider_test.cpp` :: `test_delivery_outside_registry_lock`: `Creation proceeds during sink delivery`; `Overlapping collections keep both batches intact`
- `tests/metrics/metric_provider_test.cpp` :: `test_change_detection`: `Unchanged instruments are omitted`; `Changed instruments are published`; `Default preserves full publication`; `Diagnostic counter changes are published`
- `tests/metrics/metric_provider_test.cpp` :: `test_change_detection_delivery_lock`: `Delivery lock contract is preserved`
- `tests/metrics/metric_provider_test.cpp` :: `test_get_meter_harvest_race`: `get_meter races the harvester`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_config`: `Configuration renders diagnostics`; `Configuration formats`
- `tests/metrics/metric_provider_test.cpp` :: `metrics_fail_affinity`: `Required failure prevents harvesting`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_required_thread_failure`: `Invalid mask is visible`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_harvester_spacing`: `Configured period is honored`; `Harvester affinity is applied`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_harvester_manual`: `Zero interval disables background collection`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_harvester_control`: `Flush failure is propagated`; `Collection errors do not crash`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_quiesce`: `Final collection is delivered`; `Repeated quiescence is harmless`; `Storage stays alive and creation closes`; `Control plane closes after quiescence`; `Diagnostics remain available`; `Quiesced provider is not drained again`; `Sink failure still seals the provider`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_diagnostics`: `Start is reported once`; `A failing harvest degrades once`; `Quiescence is reported last`; `Configuration binding succeeds`; `A bound callback receives provider events`; `Live rebinding is rejected`; `Sealed provider rejects binding`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_utc_resolution`: `Resolved window carries UTC`; `Unresolved window is explicit`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_find_metric`: `Existing instrument is found`; `Missing instrument is reported`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_error_paths`: `Instrument types are distinct`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_instrument_harvest_contract`: `Meter identity is retained`; `Counter and gauge creation`; `State gauge creation`; `Histogram creation parameters`; `Unit is declared and stored`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_snapshot_consistency_contract`: `Harvest snapshots are consistent`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_capacity_exhaustion_contract`: `Capacity exhaustion is reported`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_invalid_names_contract`: `Invalid names are rejected`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_factory_error_contract`: `Factory errors match the concept contract`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_invalid_histogram_parameters_contract`: `Invalid histogram parameters`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_manual_collection_contract`: `Manual collection is deterministic`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_config_roundtrip_contract`: `Configuration JSON round-trip`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_cpu_above_63_contract`: `CPU above 63 is supported`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_empty_cpu_set_contract`: `Startup status reports success by default`; `Zero mask leaves affinity alone`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_disabled_harvesting_contract`: `Disabled harvesting applies nothing`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_harvest_status_contract`: `Harvest status reflects the last collection`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_status_poll_contract`: `Status is pollable without I/O`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_unbound_silence_contract`: `Unbound provider stays silent`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_recovery_contract`: `Recovery is reported`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_destruction_drain_contract`: `Clean shutdown drains the sink`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_quiesce_destruction_allocation_contract`: `Destruction does not drain twice`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_concurrent_identical_get_meter_contract`: `Concurrent identical get_meter hands out one meter`
- `tests/metrics/metric_provider_test.cpp` :: `test_change_detection_counts_contract`: `Published and omitted counts are reported`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_link_packaging_contract`: `Metrics has no telemetry dependency`; `Support header is packaged in both COM modes`
- `tests/metrics/metric_provider_test.cpp` :: `test_provider_allocation_shutdown_contract`: `Provider behavior and allocation contract stay unchanged`
- `tests/metrics/metrics_test_support.hpp` :: `header static_assert/helper`: `Direct construction is rejected`
- `tests/metrics/serialization_test.cpp` :: `test_serialization_record`: `Record JSON round-trip`
- `tests/metrics/serialization_test.cpp` :: `test_serialization_event`: `Batch JSON round-trip`; `Snapshot diagnostics render`
- `tests/metrics/serialization_test.cpp` :: `test_serialization`: `Passkey tag carries the diagnostic contract`
- `tests/metrics/serialization_test.cpp` :: `test_unit_roundtrip_contract`: `Unit round-trips`
- `tests/metrics/state_gauge_test.cpp` :: `test_state_gauge`: `State record JSON round-trip`

### `com/event-system`

Files: `tests/com/event_system_test_support.hpp`, `tests/com/event_system_transport_test.cpp`, `tests/com/event_system_vocabulary_test.cpp`, `tests/com/event_system_waitset_test.cpp`, `tests/com/neg/message_non_pod_negative.cpp`

- `tests/com/event_system_test_support.hpp` :: `header static_assert/helper`: `POD payload is accepted`; `Header layout is pinned`
- `tests/com/event_system_transport_test.cpp` :: `test_channel_roundtrip`: `Publish consumes one transport sequence`; `Sixteen-byte identifier travels whole`; `Software event time is host-domain`; `Normal publication keeps the epoch`; `Consumer reports producer restart`; `Single-publisher channel is unchanged`
- `tests/com/event_system_transport_test.cpp` :: `test_multi_publisher_channel`: `Interleaved publishers do not restart`; `One publisher restarts`
- `tests/com/event_system_transport_test.cpp` :: `test_empty_payload_and_hardware`: `Empty payload is supported`; `Hardware metadata is preserved`
- `tests/com/event_system_transport_test.cpp` :: `test_default_channel_and_std_function`: `Defaults match the event contract`; `std::function callbacks are accepted`; `Minimal channel uses defaults`; `Second publisher is rejected`
- `tests/com/event_system_transport_test.cpp` :: `test_empty_publish_overload_and_timeout`: `Empty payload is published`; `Timeout is a normal outcome`
- `tests/com/event_system_transport_test.cpp` :: `test_hardware_ring`: `FPGA metadata crosses the gateway`; `Source reset starts a new lifecycle`
- `tests/com/event_system_transport_test.cpp` :: `test_partial_hardware_flags`: `Optional hardware fields are explicit`
- `tests/com/event_system_transport_test.cpp` :: `test_source_reset_after_quiescence`: `Source reset follows ring quiescence`
- `tests/com/event_system_transport_test.cpp` :: `test_channel_port_isolation`: `Producer creates no subscriber`; `Consumer creates no publisher`
- `tests/com/event_system_transport_test.cpp` :: `test_hardware_sequence_is_trace_only`: `Non-monotonic hardware sequence is trace-only`
- `tests/com/event_system_transport_test.cpp` :: `test_allocation_free_hot_paths`: `ISR path is allocation-free`
- `tests/com/event_system_transport_test.cpp` :: `test_hardware_timestamp_domain_provenance`: `Timestamp domains are distinguished`
- `tests/com/event_system_transport_test.cpp` :: `test_canonical_projection_optional`: `Canonical projection is optional`
- `tests/com/event_system_transport_test.cpp` :: `test_application_code_travels_with_header`: `Application code travels with the header`
- `tests/com/event_system_transport_test.cpp` :: `test_producer_stamps_application_code`: `Producer stamps the application code`
- `tests/com/event_system_transport_test.cpp` :: `test_channel_limit_rejections`: `Invalid limits are rejected`; `Invalid publisher limit is rejected`; `History cannot exceed the queue`
- `tests/com/event_system_transport_test.cpp` :: `check_two_publisher_service`: `Two publishers share one service`
- `tests/com/event_system_transport_test.cpp` :: `test_channel_service_limits`: `Service limits follow the configuration`
- `tests/com/event_system_transport_test.cpp` :: `test_driver_preserves_raw_ticks`: `Driver does not convert ticks`
- `tests/com/event_system_vocabulary_test.cpp` :: `test_value_serialization`: `Value structs serialize`
- `tests/com/event_system_vocabulary_test.cpp` :: `check_enum_roundtrip`: `Enums round-trip`
- `tests/com/event_system_vocabulary_test.cpp` :: `test_sequence_tracker`: `First sample establishes the baseline`; `Duplicate is dropped`; `Producer restart is reported`; `Unexpected sequence reset is recovered`
- `tests/com/event_system_vocabulary_test.cpp` :: `test_consumer_stats_reflect_every_outcome`: `Statistics reflect every outcome`
- `tests/com/event_system_vocabulary_test.cpp` :: `test_runtime_object_diagnostics`: `Runtime objects render diagnostics`
- `tests/com/event_system_waitset_test.cpp` :: `test_consumer_set`: `Consumer modes are exclusive`
- `tests/com/event_system_waitset_test.cpp` :: `test_idle_wait_no_spin`: `Idle wait does not spin`; `Fired consumer activation is consumed`
- `tests/com/event_system_waitset_test.cpp` :: `test_fired_consumer_wait_no_spin`: `Idle wait after traffic does not spin`; `Wake activation is consumed`; `Wake flag is authoritative`
- `tests/com/event_system_waitset_test.cpp` :: `test_activation_failure_surfaced`: `Activation consumption failure is surfaced`
- `tests/com/event_system_waitset_test.cpp` :: `test_consumer_set_sixteen_full_capacity`: `Capacity is fixed`
- `tests/com/event_system_waitset_test.cpp` :: `test_consumer_wait_after_publication`: `Single consumer waits without a timeout`
- `tests/com/event_system_waitset_test.cpp` :: `test_failed_send_preserves_sequence`: `Failed send does not consume a sequence`
- `tests/com/event_system_waitset_test.cpp` :: `test_notify_failure_and_retry`: `Notify failure is distinct from publish failure`
- `tests/com/event_system_waitset_test.cpp` :: `test_consumer_set_wakes_on_single_consumer`: `Set wakes on any consumer`
- `tests/com/event_system_waitset_test.cpp` :: `test_wake_up_interrupts_wait_and_preserves_data`: `Wake-up interrupts the wait`
- `tests/com/event_system_waitset_test.cpp` :: `test_exact_gap_loss_callback`: `Gap reports the exact loss`
- `tests/com/event_system_waitset_test.cpp` :: `test_multi_publisher_gap_and_new_baseline`: `New publisher establishes its own baseline`; `Gaps stay per publisher`
- `tests/com/neg/message_non_pod_negative.cpp` :: `file-level / static_assert`: `Non-POD payload is a compile error`

### `logging/file-logger`

Files: `tests/logging/async_worker_test.cpp`, `tests/logging/enum_vocabulary_test.cpp`, `tests/logging/file_logger_test.cpp`, `tests/logging/json_format_test.cpp`, `tests/logging/logger_options_test.cpp`, `tests/logging/producer_test.cpp`, `tests/logging/rotation_test.cpp`, `tests/logging/suppression_test.cpp`, `tests/logging/worker_test.cpp`

- `tests/logging/async_worker_test.cpp` :: `test_producer_not_blocked_by_stalled_sink`: `Producer is never exposed to disk behavior`
- `tests/logging/enum_vocabulary_test.cpp` :: `test_enum_vocab`: `Schedule round-trips through JSON`; `Schedule formats directly`; `Invalid schedule JSON is rejected silently`
- `tests/logging/enum_vocabulary_test.cpp` :: `test_config_strings`: `Config thread spec round-trips`
- `tests/logging/enum_vocabulary_test.cpp` :: `test_file_config_diagnostics_wave3`: `Config dump renders the ceiling`; `Config dump is complete`; `Configuration is inspectable`; `File config diagnostics include anti-spam fields`; `Drop snapshot renders`
- `tests/logging/file_logger_test.cpp` :: `test_file_logger_happy_path`: `Flushed data is durable`; `No drops means no summary`
- `tests/logging/file_logger_test.cpp` :: `test_file_logger_batch_order`: `Accepted records land in the file`; `Flush drains the pending batch`
- `tests/logging/file_logger_test.cpp` :: `test_file_logger_write_failure`: `Flush surfaces write failure`
- `tests/logging/file_logger_test.cpp` :: `test_file_sink_skipped_line`: `Unrepresentable line is skipped and reported`; `Flush surfaces a skipped line`
- `tests/logging/file_logger_test.cpp` :: `test_file_sink_rotation_failure`: `Flush surfaces a rotation open failure`
- `tests/logging/file_logger_test.cpp` :: `test_file_logger_throttling`: `Over-limit burst is throttled`; `Drops are announced on resume`
- `tests/logging/file_logger_test.cpp` :: `test_file_logger_high_cpu`: `CPU above 63 is supported`; `No scheduler request is made`
- `tests/logging/file_logger_test.cpp` :: `test_file_logger_rotation`: `Background pool pins the file writer`; `Producers feel nothing at rotation`
- `tests/logging/file_logger_test.cpp` :: `test_file_logger_time_base_source`: `Order within file matches monotonic order`; `Uncalibrated instant is explicit`; `File timestamps track wall time`
- `tests/logging/file_logger_test.cpp` :: `test_file_logger_continuous_flush`: `Continuous production does not extend the barrier`
- `tests/logging/file_logger_test.cpp` :: `test_file_logger_batch_lines_complete`: `Batched write keeps every line complete`
- `tests/logging/file_logger_test.cpp` :: `test_file_logger_within_limit_passes`: `Within-limit traffic passes`
- `tests/logging/file_logger_test.cpp` :: `test_file_logger_size_rotation_producer_hitch`: `Producers observe no size-rotation hitch`
- `tests/logging/file_logger_test.cpp` :: `test_file_logger_utf8_line_round_trip`: `Non-ASCII payloads are preserved`
- `tests/logging/file_logger_test.cpp` :: `test_file_logger_utf8_example_message`: `UTF-8 messages survive the pipeline`
- `tests/logging/file_logger_test.cpp` :: `test_file_logger_example_jsonl_produced`: `Configured JSONL file is produced`
- `tests/logging/file_logger_test.cpp` :: `test_file_logger_example_cold_path_readback`: `Cold-path read-back verification`
- `tests/logging/file_logger_test.cpp` :: `test_file_sink_time_base_authority`: `Sink does not sample the wall clock`; `Monotonic instant is the source of truth`
- `tests/logging/file_logger_test.cpp` :: `test_file_logger_pinned_writer_mask`: `Pinned writer reports the configured mask`
- `tests/logging/file_logger_test.cpp` :: `test_file_logger_unpinned_inherited_placement`: `Unpinned configuration is valid`
- `tests/logging/json_format_test.cpp` :: `test_legacy_log_line_reader`: `Legacy lines remain readable`
- `tests/logging/json_format_test.cpp` :: `test_config_json_strict_dialect`: `File config JSON round-trips the policy`
- `tests/logging/json_format_test.cpp` :: `test_json_scenario_field_shape`: `Field order and shape are exact`
- `tests/logging/json_format_test.cpp` :: `test_json_escaping_allocation_free`: `Escaping is correct and allocation-free`
- `tests/logging/logger_options_test.cpp` :: `test_logger_options`: `Default config requests 100 MiB`
- `tests/logging/producer_test.cpp` :: `test_throttle_shard_local_accepted_path`: `Throttle adds no lock or loop`
- `tests/logging/rotation_test.cpp` :: `test_rotation`: `Zero allocation during rotation`
- `tests/logging/rotation_test.cpp` :: `test_hourly_files_switch_at_boundary`: `Rotation switches at the boundary`
- `tests/logging/rotation_test.cpp` :: `test_file_size_rotation`: `Flush covers the active segment`; `Limit reached starts the next segment`; `Zero disables size-based rotation`; `Explicit zero remains unlimited`; `Pre-existing content counts toward the limit`; `Segment naming preserves the extension`
- `tests/logging/suppression_test.cpp` :: `test_file_applies_policy`: `File logger applies the configured policy`
- `tests/logging/suppression_test.cpp` :: `test_default_file_config_anti_spam_policy`: `Default file config uses the default anti-spam policy`
- `tests/logging/suppression_test.cpp` :: `test_file_throttle_and_spam_are_independent`: `Anti-spam and throttle stay independent`
- `tests/logging/worker_test.cpp` :: `test_worker_idle_tuning`: `Idle writer wake-ups are bounded by the ceiling`; `A raised ceiling reduces wake-ups further`
- `tests/logging/worker_test.cpp` :: `test_file_writer_ignores_legacy_affinity_env`: `Legacy affinity is ignored by the file writer`
- `tests/logging/worker_test.cpp` :: `test_worker_thread_object_pins_nothing`: `Worker thread settings object is ignored`
- `tests/logging/worker_test.cpp` :: `test_file_logger_best_effort_affinity_failure`: `Affinity outcome is reported`; `Best-effort failure remains non-fatal and visible`



### D2. Ratchet rows and map regeneration

Updated only `traceability.scenario` rows in `quality/ratchet.tsv` (61 → 63
gates; `app`, `core`, `canopen`, `hw`, `synchro` rows kept byte-identical):

```
traceability.scenario	-	17.72	100.0	2027-03-31	0069-scenario-traceability-wave3.md
traceability.scenario	com	68.02	100.0	2027-03-31	0069-scenario-traceability-wave3.md
traceability.scenario	exec	49.45	100.0	2027-03-31	0069-scenario-traceability-wave3.md
traceability.scenario	metrics	23.68	100.0	2027-03-31	0069-scenario-traceability-wave3.md
traceability.scenario	logging	15.61	100.0	2027-03-31	0069-scenario-traceability-wave3.md
```

`python3 cmake/gen_scenario_map.py --root .` regenerates
`quality/scenario-map.tsv` to **771 data rows / 771 unique annotations**
(exec +134, metrics +81, com +61, logging +62), all source paths under
`tests/`, 0 duplicate annotation pairs and 0 duplicate scenario headings;
existing 433 non-wave-3 bindings remain bound.

### D3. Documentation sync

Updated `docs/agents/quality-gates.md` scenario-binding section,
`docs/architecture.md` traceability row, `docs/project-brief.md`,
`docs/project-overview.md`, `docs/project-overview-rus.md` (+ regenerated
`docs/project-overview-rus.doc` with `python3
scripts/regenerate-rus-docs.py`), `quality/traceability.tsv`
`quality/definition-of-done` note/tests and `CHANGELOG.md`. No spec delta:
`.openspec.yaml` keeps `skip_specs: true`; the main
`quality/definition-of-done` requirement already covers global and staged
module scenario floors and duplicate-heading rejection. No generator change.

### D4. Truthful-evidence notes

A few scenarios are bounded by the existing host/API surface without
production changes: `CPU above 63` validates preservation/conditional
acceptance on this 64-CPU host; `Rejected affinity is a launch failure` binds
the existing fault-injected required-affinity failure; `Required failure
prevents harvesting` binds the provider's existing fault-injected BestEffort
failure path (the config exposes no Required mode); `Handles do not outlive
the provider` pins the non-copyable/non-movable ownership surface because no
safe post-destruction handle call exists; `PHM restart bypasses the normal-exit
rule` asserts the relaunch-to-next-attempt behavior without claiming a
non-existent unchanged budget; `A changed settings file starts nothing`
asserts failure and no launch despite the current `SystemError` mapping;
example-oriented logging scenarios are verified through equivalent
`FileLogger`/config/readback tests in existing suites; `ISR path is
allocation-free` uses the allocation trap around the ring/publish/drain path
while transport isolation is structural.

## Alternatives rejected

- **Bulk annotate or bind without assertions** — rejected: comment-only or
  unverifying annotations would inflate the ratchet without evidence.
- **Add production fault points/APIs to make weak scenarios directly
  testable** — rejected: this wave is tests/annotations/ratchet/docs only.
- **Change generator/spec schema to force the planned count** — rejected: the
  measured 771 / 4 351 = 17.72 % matches the unique `(capability, scenario)`
  keys and no generator/spec change is needed.
- **Lower or remove an existing ratchet row** — rejected: floors only rise.

## Verification

Static gates: `gen_scenario_map.py --self-test` and `--root . --check`
(771 bound, all scopes within floors), `check_ratchet.py --root .` (63
gates), `check_traceability.py --root .`, `check_architecture_docs.py
--root .`, `check_docs_links.py --root .`, `check_vocabulary.py --root .`,
`check_complexity.py --threshold 15`, `scripts/run-quality-gates.sh`,
`report_test_cycle.py --self-test`, `openspec validate
scenario-traceability-wave3 --strict`, `openspec validate --archived --strict`.
Affected exec/metrics/com/logging suites passed sequentially in COM
(`build-release-com`, 27/27 selected tests) and COM-free (`build-verify`, 15/15
selected tests) builds with all 63 complexity-gate functions within budget and
new test functions at CCN ≤12. Canonical coverage tiers with `-j 64`:
`scripts/validate.sh --tier coverage` 202 s (coverage report 172.14 s vs
192 s budget, within), `--tier coverage-com` 348 s (coverage report 273.71 s
vs 309 s budget, within), both green with all floors/exclusions unchanged.
Full sequential eight-cell `scripts/run-test-matrix.sh -j 64`: all eight cells
PASS, zero failures, only existing named skips (`can_vcan_smoke`,
`nexigen_install_surface_test` in COM-free cells):

| Cell | Total | Passed | Failed | Skipped | Wall s | Budget s |
|---|---:|---:|---:|---:|---:|---:|
| `debug-nocom` | 135 | 133 | 0 | 2 | 91 | 101 within |
| `debug-com` | 242 | 241 | 0 | 1 | 174 | 194 within |
| `release-nocom` | 135 | 133 | 0 | 2 | 94 | 101 within |
| `release-com` | 242 | 241 | 0 | 1 | 174 | 190 within |
| `tsan-nocom` | 135 | 133 | 0 | 2 | 123 | 133 within |
| `tsan-com` | 242 | 241 | 0 | 1 | 213 | 225 within |
| `asan-nocom` | 135 | 133 | 0 | 2 | 107 | 114 within |
| `asan-com` | 242 | 241 | 0 | 1 | 201 | 225 within |

Report-only `report_test_cycle.py --root .`: all ten scopes within budget
(no budgets tightened/failed). Post-archive facts: modules 19, headers 620
(567+53), `source_cpp` 249, CLI tools 20, capabilities 198, requirements
1 525, scenarios 4 351 unchanged; ADRs 67 → 68, archived changes 350 → 351.
