# ADR 0066: Scenario traceability wave 2 — four capabilities bound truthfully and staged module floors raised

- **Status:** Accepted
- **Date:** 2026-12-20
- **Change:** `scenario-traceability-wave2`
- **Decision:** Bind the complete scenario sets of `com/publish-subscribe`,
  `app/application`, `exec/process-supervision` and `app/runtime` with truthful
  `@scenario` annotations in existing tests only, raise the global
  `traceability.scenario` floor and add/raise module floors to the actual
  measured shares without lowering or removing any existing row.
- **Follow-up:** `disambiguate-scenario-headings` (ADR 0067, 2026-12-20)
  renamed the two duplicate headings, added the two remaining canonical
  annotations and raised the current totals to 433 / 4 348 = 9.96 % with
  floors global 9.95, `com` 37.05 and `exec` 20.26; the archived wave-2
  closure remains recorded here and in `amendment.md`.
- **Gates:** `python3 cmake/gen_scenario_map.py --self-test`,
  `python3 cmake/gen_scenario_map.py --root . --check` (and `--root .` map
  regeneration), `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_complexity.py --threshold 15`,
  `scripts/run-quality-gates.sh`, `openspec validate
  scenario-traceability-wave2 --strict`, affected suite binaries/scripts,
  canonical coverage tiers (`--tier coverage` / `--tier coverage-com`) and the
  full sequential eight-cell `scripts/run-test-matrix.sh -j 64`.

## Context

### Baseline

Baseline on clean `HEAD d7819fe` (2026-12-20, after
`quick-hygiene-closeout`): 19 modules, 620 headers (567 public + 53 detail),
249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 524 requirements,
4 348 scenarios, 64 ADRs, 344 archived changes. `quality/scenario-map.tsv`
held **173 data rows / 173 unique annotations** (3.98 %, floor 3.97):
`core/result` 24, `canopen/decoders` 9, `exec/instance-lifecycle` 15,
`synchro` 98 and `hw/can/transport` 27. Module totals were `app` 267,
`com` 197 and `exec` 459.

### Wave-2 capabilities and exact-count finding

| Capability | Module | Spec `Scenario:` headings | Unique `(capability, scenario)` keys | Baseline bound | Added map rows | Final bound |
|---|---|---:|---:|---:|---:|---:|
| `com/publish-subscribe` | `com` | 73 | 72 | 0 | 72 | 72 |
| `app/application` | `app` | 72 | 72 | 0 | 72 | 72 |
| `exec/process-supervision` | `exec` | 78 | 77 | 0 | 77 | 77 |
| `app/runtime` | `app` | 37 | 37 | 0 | 37 | 37 |
| **Total** | | **260** | **258** | **0** | **258** | **258** |

Two specifications contain a verbatim duplicate heading:
`com/publish-subscribe` has `a late consumer learns the schema` twice (under
producer-announced payload schema and event-producer schema announcer), and
`exec/process-supervision` has `A failed drop starts nothing` twice (UID/GID
drop and capability drop). `gen_scenario_map.py` counts every heading in the
denominator but deduplicates rows by `(capability, scenario)`, and the
one-canonical-annotation rule forbids duplicate bindings. The achievable
unique bound count is therefore **431** (not 433), because 173 + 72 + 72 + 77
+ 37 = 431 and the two duplicated occurrences remain inherently unaddressable
by a string-keyed scenario map. The truthful measured shares and truncated
floors are used below; no generator change, spec text change, duplicate
annotation or false binding was introduced to force the predicted number.

Per-module measured shares and ratchet floors (share displayed to two decimals;
floor truncated down to two decimals; target 100.0 dated 2027-03-31):

| Scope | Bound / scenarios | Measured share | Floor |
|---|---:|---:|---:|
| `-` (global) | 431 / 4 348 | 9.91 % (9.9126 %) | **9.91** |
| `app` | 109 / 267 | 40.82 % (40.8240 %) | **40.82** |
| `com` | 72 / 197 | 36.55 % (36.5482 %) | **36.54** |
| `exec` | 92 / 459 | 20.04 % (20.0435 %) | **20.04** |
| `core` | 24 / 278 | 8.63 % | 8.63 (unchanged, ADR 0064) |
| `canopen` | 9 / 111 | 8.11 % | 8.10 (unchanged, ADR 0064) |
| `hw` | 27 / 370 | 7.30 % | 7.29 (unchanged, ADR 0064) |
| `synchro` | 98 / 98 | 100.0 % | 100.0 (unchanged, ADR 0064) |

Residual unbound scenarios: 4 348 − 431 = **3 917**. `tests/` holds 431
annotation lines / 431 unique bindings. No production code, header, public
API, runtime behavior, module rank, target, coverage exclusion, compile budget
or capability-binding row changed.

## Decision

### D1. Truthful wave-2 bindings

Annotation-to-test mapping (exact headings come from
`openspec/specs/<capability>/spec.md`; every annotation is adjacent to a real
assertion/test check; one canonical annotation per pair):

- **`com/publish-subscribe` (72 unique rows / 73 heading occurrences)** —
  `tests/com/com_pubsub_test.cpp` (36 annotations):
  `test_pub_sub_roundtrip` (`Loan and send delivers the message`, `Received
  sample is the published value`, `Existing zero-argument callers are
  unaffected`, `Existing callers keep the old defaults`, `Ports render their
  state`), `test_pub_sub_overflow` (`Slow subscriber cannot block the
  publisher`, `Counters track fill and loss`), `test_pub_sub_send_copy`
  (`Payload is delivered unchanged`, `Diagnostics stay consistent`,
  `Publication is allocation-free`, `Transport refusal is reported, not
  blocked`, `Lost-sample snapshot spans the call`), `test_pub_sub_type_mismatch`
  (`Mismatched layouts are rejected`), `test_variable_payload_roundtrip` (`a
  variable-length sample round-trips`, `an oversized sample is rejected`),
  `test_raw_subscriber_variable` (`Payload stays opaque`),
  `test_video_frame_schema` (`The descriptor carries the name`),
  `test_custom_header` (`Custom header is written before send and read after
  receive`, `Subscriber reads custom header`), `test_transport_header`
  (`Header round-trips`, `First sample is a baseline`, `Subscriber reports a
  gap`), `test_raw_subscriber` (`Subscriber matches the service type`, `Raw
  subscription does not allocate per sample`, `Unknown service is rejected`),
  new focused tests `test_loan_drop_returns_slot` (`Loan without send returns
  the slot`), `test_released_sample_returns_to_pool` (`Released sample returns
  to the pool`), `test_pool_follows_payload_type` (`Pool follows the payload
  type`), `test_subscriber_buffer_depth` (`A full publish burst survives`,
  `Buffer depth still works`), `test_zero_option_keeps_transport_default`
  (`Zero preserves the transport default`), `test_telemetry_sequence_headers`
  (`Header carries publisher identity`, `Sequence increments per send`),
  `test_publisher_restart_baseline` (`Publisher restart starts a new
  baseline`), `test_event` (`Existing event callers are unchanged`, `Listener
  wakes on publish`); `tests/com/com_failures_test.cpp` (6):
  `Default meter disables counters`, `Meter is the last template argument`,
  `test_com_mutation_event_limits` (`Event notifier limit is applied`), new
  `test_producer_loss_total` (`Producer loss total is carried`),
  `test_endpoint_activity_counters` (`Counters track endpoint activity`),
  `test_subscriber_counts_gap_three` (`Subscriber counts received and lost`);
  `tests/com/com_vocabulary_test.cpp` (15): `test_message_concept` (`POD
  payload is accepted`, `Alias resolves to the core concept`),
  `test_safe_id_and_video_naming` (`Each stream uses its own service`, `Invalid
  name is rejected`), `test_schema_publisher` (`a late consumer learns the
  schema`), `test_service_naming` (`an unscoped producer keeps the default
  name`, `a run-scoped producer publishes on its run's service`),
  `test_schema_announcer` (`a producer owns a reusable announcer`, `the schema
  names the type`), `test_schema_announcer_unscoped` (`an unscoped producer
  does not announce`), `test_schema_publisher_run_scoped` (`a producer
  publishes its schema`, `a producer announces its schema`),
  `test_compiled_vocabulary_surface` (`Header is diagnosed`), new
  `test_schema_announcer_distinct_types` (`the announcer is payload-type-
  agnostic`), new `test_schema_name_identity` (`the transport and descriptor
  agree on the name`); `tests/com/com_test_support.hpp` (1: `Non-telemetry
  services keep the default header`); `tests/com/event_system_transport_test.cpp`
  (3: `Event node limit is applied`, `Safe overflow and history settings are
  applied`, `Incompatible options are rejected`);
  `tests/com/event_system_vocabulary_test.cpp` (2: `Options round-trip`,
  `Hostile JSON is rejected safely`); `tests/com/event_system_waitset_test.cpp`
  (3: `Subscriber and publisher limits are applied`, `Event listener limit is
  applied`, `Event duplicates are counted`); `tests/com/neg/message_non_pod_negative.cpp`
  (1: `Non-POD payload is a compile error`); `tests/metrics/com_endpoint_counters_test.cpp`
  (3: `Counters leave through the metric sink`, `Meter is endpoint-scoped`,
  `Counter concurrency follows the meter`); `tests/tools/recd_schema_smoke.sh`
  (2: `the recorder captures the announced schema`, `an event associates with
  its announced schema`). Focused assertions were added for loan drop/release,
  payload-type pool sizing, burst buffer depth, zero-option default, telemetry
  sequence/identity, publisher restart baseline, armed allocation checks,
  producer loss total, endpoint/subscriber counters, schema type association
  and periodic/options/limits checks. The duplicate `a late consumer learns
  the schema` heading is bound once canonically in `test_schema_publisher`
  (the announcer test still verifies its late-consumer behavior without a
  duplicate annotation).
- **`app/application` (72)** — `tests/app/command_line_test.cpp` (7:
  `Valid options initialize from loaded settings`, `Existing settings overload
  still works`, `Loader failure skips initialization`, `Best-effort settings
  remain available`, `Caller can opt into degraded startup`, `Help options are
  not initialized`, `Missing directories are rejected`);
  `tests/app/policies_test.cpp` (2: `Policy types are validated at compile
  time`, `Stack construction is impossible`); `tests/app/self_metrics_test.cpp`
  (4: `Harvest contains the logger counters`, `Records before binding are not
  counted`, `Logger counter capacity failure fails startup`, new
  `test_direct_logger_without_meter` for `Direct logger construction without a
  meter still works`); `tests/app/stop_reason_test.cpp` (3: `Reason round-trips
  through JSON`, `Reason formats directly`, `SIGHUP reason formats and parses`);
  `tests/app/time_base_e2e_test.cpp` (3: `Every accepted record is flushed`,
  `Logger access is the application logging path`, `Tracer creation goes
  through the infrastructure`); `tests/app/telemetry_core_test.cpp` (53):
  initialization/order/rollback/diagnostics tests (`Logger is ready before
  providers start`, `Missing time base fails initialization`, `Attach failure
  reaches the bootstrap channel`, `Diagnostics are bound before providers
  start`, `Provider startup failures are logged`, `Failure rolls back partial
  initialization`, `Required worker-attribute failure starts no non-RT
  fallback`), lifecycle/signals/shutdown tests (`Best-effort partial
  application does not trigger rollback`, `Repeated initialization is
  idempotent`, `Signal stops the loop`, `Host can request a stop`, `First stop
  reason wins`, `Shutdown reason is logged once`, `Double shutdown is
  harmless`, `Shutdown releases signal ownership`, `Telemetry storage survives
  shutdown`, `Quiescence failures reach the log`, `Logger is quiesced last`,
  `Signals cannot terminate the process abruptly`, `SIGHUP cannot terminate
  the process abruptly`, `Workers inherit the blocked mask`, `Workers inherit
  the SIGHUP mask`), factory/handles/policy tests (`Factory returns heap
  ownership`, `Allocation failure is a status`, `Components outlive the
  providers`, `Logger and sinks receive the application name`, `Second
  infrastructure is rejected`, `Different policies still conflict`, `Failed
  initialization releases ownership`, `Metrics access exposes the provider`,
  `Metric creation goes through the infrastructure`, `Chrono access exposes the
  clock service`, `Factory access before initialization is rejected`, `Chrono
  access requires successful initialization`, `Control plane is closed after
  shutdown`, `Issued handles survive shutdown`, `Handles do not survive the
  infrastructure`, `Lost time base is a distinct reason`), and the example/
  CLI/recorder source contract tests (`Example exercises logging, metrics and
  tracing`, `Example uses a direct main flow`, `Example stops and flushes`,
  `Example reports failures`, `Inputs are prepared before parsing`, `Existing
  output directory is cleared`, `Command-line options drive initialization`,
  `Help prints usage without initializing`, `All four artifact kinds are
  written`, `Periodic collection runs every second`, `Several traces with
  nested spans`, `Trace shape is self-verified`, `Run is bounded`, `Failures
  are reported`, `Failure demo exercises a real failure path`).
- **`exec/process-supervision` (77 unique rows / 78 heading occurrences)** —
  `tests/exec/execution_manager_test.cpp` (39): start/stop/session/log/
  truncation/identity/signal/timeout/trust/credentials/capability/fork/error
  and legacy/ECHILD/self-exit checks (`test_start_status_stop`,
  `test_failed_exec_visible`, `test_recycled_pid_identity`,
  `test_self_exit_status`, `test_log_truncation_on_restart`,
  `test_graceful_sigterm`, `test_execution_manager_session_isolation`,
  `test_idle_timeout`, `test_sigkill_after_grace`, `test_idle_timeout_sigkill`,
  `test_start_options`, `test_platform_controls_start`, `test_fault_injection`,
  `test_error_paths`, new `test_legacy_resource_anchor`,
  `test_echild_sigkill_unknown`, `test_memory_limit_failure`,
  `test_non_root_policy`, `test_child_credentials`, `test_rt_capability`,
  `main` for `Existing execution_manager supervision tests pass unchanged`);
  `tests/exec/app_suite_test.cpp` (16: manifest validation, credentials,
  environment/argv/affinity, restarted log files, empty CPU reset, time-base
  dependency/retry/gate and new `test_application_tick_purity`);
  `tests/exec/state_client_test.cpp` (5: dependency order/readiness, termination
  timeout, transition timeout logging/exhaustion); `tests/exec/suite_control_test.cpp`
  (8: reverse-order termination, lifecycle publication, new
  `test_recovery_restart_lifecycle`, recovery answers/rejection/action suite
  state); `tests/exec/suite_supervisor_control_test.cpp` (3: budget exhaustion/
  restart attempts/missing dependency); `tests/exec/cli_test.sh` (4:
  nonexistent binary, redirected streams, fast-exit deadline, lizard
  complexity report); `tests/exec/child_setup_test.cpp` (1: CPU affinity above
  63); `tests/exec/em_orchestration_test.cpp` (1: relaunch reuses
  identifiers). The duplicated `A failed drop starts nothing` heading is bound
  once while both setup-failure paths are asserted.
- **`app/runtime` (37)** — `tests/app/app_runtime_test.cpp` (32): mode
  serialization/formatting, identity/create/help/settings diagnostics,
  embedded/external/SIGPIPE/SIGHUP/shutdown/loss/output/subscription limits,
  cyclic tick and supervision gating, plus new focused tests
  `test_app_multiple_subscription_dispatch` (`Multiple subscriptions are
  accepted`, `Callback work stays on the run thread`) and
  `test_app_cyclic_run_time_base_lost` (`Cyclic tick observes stop and time
  base`); `tests/app/stop_reason_test.cpp` (1: `Exit code maps the stop
  reason`); `tests/app/telemetry_core_test.cpp` (4: background pool inheritance/
  run-thread isolation/empty-pool placement/SCHED_OTHER range).

No-false-binding rule: every annotation sits next to a deterministic assertion
or test check that verifies the exact heading; when no such check existed, a
focused deterministic test/assertion was added in the same existing suite or
existing probe/script. No comment-only annotations, no bulk annotation, no
production instrumentation, no new compiled target, no removed or renamed
existing test, and no CCN > 15 (target ≤ 12) were introduced.

### D2. Generator, ratchet and map

`cmake/gen_scenario_map.py` and its self-test are unchanged. `quality/ratchet.tsv`
updates only `traceability.scenario` rows (other rows, format and dates stay
unchanged; existing `core`, `canopen`, `hw`, `synchro` rows remain
byte-identical):

```
traceability.scenario	-	9.91	100.0	2027-03-31	0066-scenario-traceability-wave2.md
traceability.scenario	app	40.82	100.0	2027-03-31	0066-scenario-traceability-wave2.md
traceability.scenario	com	36.54	100.0	2027-03-31	0066-scenario-traceability-wave2.md
traceability.scenario	exec	20.04	100.0	2027-03-31	0066-scenario-traceability-wave2.md
```

`quality/scenario-map.tsv` regenerates to **431 data rows** (module rows:
`app` 109, `com` 72, `exec` 92, `core` 24, `canopen` 9, `hw` 27,
`synchro` 98), residual 3 917. No existing row was lowered or removed;
`check_ratchet.py --root .` accepts all **61 gates** (actual count; the
design's "59" was a stale estimate) including all six `traceability.scenario`
rows.

### D3. Docs and spec

No spec delta is needed: the main `quality/definition-of-done` requirement
already carries the global + staged module scenario floors from wave 1 and
`.openspec.yaml` keeps `skip_specs: true`. `docs/agents/quality-gates.md`
documents the wave-2 shares/floors/residual and duplicate-heading note;
`docs/architecture.md` traceability row, `docs/project-brief.md`,
`docs/project-overview.md`, paired `docs/project-overview-rus.md` (+
regenerated `.doc`), `quality/traceability.tsv` scenario note and
`CHANGELOG.md` carry the updated numbers and ADR 0066.

## Alternatives rejected

- **Bulk-annotate the residual 3 917 scenarios or claim coverage without
  assertions** — rejected: comments would claim behavior not checked, diluting
  traceability and hiding real gaps; wave 2 stays limited to four capabilities
  with real checks.
- **Annotate duplicate heading occurrences twice to force the predicted 433
  rows** — rejected: the map keys rows by `(capability, scenario)` and the
  no-duplicate rule exists to keep one canonical binding; duplicate annotations
  would be ignored by the generator and violate the binding protocol.
- **Edit the specs to rename one of the duplicate headings** — rejected:
  scenario text is normative and outside a test/traceability wave; the task's
  rule is to use actual measured shares and record the difference.
- **Lower/delete an existing floor, add an allowlist, or change the generator
  to count duplicates as separate bindings** — rejected: no floor was lowered,
  no exception list was added, and the generator schema/validation stays
  unchanged.
- **Automatic source parsing to infer annotations** — rejected: placement next
  to a checking assertion is a review responsibility and cannot be guessed
  from method names.

## Residual debt and next waves

3 917 of 4 348 scenarios remain unbound after wave 2. Next-wave candidates
(separate changes, same truthful mechanism): remaining `logging`, `metrics`,
`hw/can/viewer`, `exec/app-suite`, `chrono`, `tracing`, `recorder`, `sm`,
`phm`, `hub` and `quality` capabilities. Do not bulk-annotate in one wave;
reuse the staged module-floor ratchet and keep one canonical annotation per
scenario.

## Verification evidence

Static gates (sequential): `gen_scenario_map.py --self-test` passes;
`gen_scenario_map.py --root . --check` reports **431 bound scenarios / 9.91 %**
with global floor 9.91 and module shares within floors (`app` 40.82/40.82,
`com` 36.55/36.54, `exec` 20.04/20.04, `core` 8.63/8.63, `canopen` 8.11/8.10,
`hw` 7.30/7.29, `synchro` 100.00/100.00); `check_ratchet.py --root .` accepts
all 61 gates; `check_traceability.py --root .` accepts 198 capabilities;
`check_complexity.py --threshold 15` passes; `scripts/run-quality-gates.sh`,
`check_docs_links.py`, `check_architecture_docs.py --root .`,
`check_vocabulary.py` and `openspec validate scenario-traceability-wave2
--strict` are green in the final verification step.

Affected suites in the COM ASan build pass: 27/27 targeted tests, including
`nexigen_com_tests`, `nexigen_event_system_tests`, `nexigen_com_metrics_tests`,
`nexigen_app_tests`, `nexigen_app_runtime_com_tests`,
`nexigen_app_policies_com_tests`, `nexigen_app_suite_tests`,
`nexigen_app_compile_surface_tests`, `nexigen_exec_tests`,
`nexigen_exec_logging_tests`, `nexigen_child_setup_tests`,
`nexigen_child_process_tests`, `nexigen_em_orchestration_tests`,
`nexigen_suite_control_tests`, `nexigen_suite_supervisor_tests`,
`nexigen_state_client_tests`, `nexigen_exec_registry_tests`,
`nexigen_exec_time_budgets_tests`, `nexigen_recd_schema_smoke` and
`nexigen_run_cli_tests`, with all pre-existing assertions and CTest names
preserved.

Canonical coverage tiers run sequentially with `-j 64` and ADR present
(active expected-facts temporarily aligned to the added ADR for the active-tree
gate, then restored to the true 64 → 65 baseline before archive):
`scripts/validate.sh --tier coverage --j 64` passed 50/50 tests, **27 027 / 27 945
= 96.7 %** lines (branches 15 291 / 17 667 = 86.6 %, Test time 311.89 s,
coverage step 343 s); `NEXIGEN_ICEORYX2_SOURCE_DIR=build-release-com/_deps/iceoryx2-src
scripts/validate.sh --tier coverage-com --j 64` passed 156/156 tests,
**47 281 / 49 536 = 95.4 %** lines (branches 25 398 / 30 183 = 84.1 %, Test time
467.57 s, coverage-com step 540 s); all existing floors/exclusions stayed
unchanged and green. Full sequential eight-cell
`NEXIGEN_ICEORYX2_SOURCE_DIR=... scripts/run-test-matrix.sh -j 64` passed all
eight cells with zero failures and only existing named skips:
`debug-nocom` 134 total / 132 passed / 0 failed / 2 skipped (`can_vcan_smoke`,
`nexigen_install_surface_test`), wall 181 s; `debug-com` 241/240/0/1
(`can_vcan_smoke`), 311 s; `release-nocom` 134/132/0/2, 103 s; `release-com`
241/240/0/1, 281 s; `tsan-nocom` 134/132/0/2, 275 s; `tsan-com` 241/240/0/1,
528 s; `asan-nocom` 134/132/0/2, 142 s; `asan-com` 241/240/0/1, 406 s. No
generated logs/reports are committed.
