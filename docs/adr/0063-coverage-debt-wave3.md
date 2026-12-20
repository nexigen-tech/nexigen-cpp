# ADR 0063: Coverage debt wave 3 — COM app, dated file targets and COM residual triage

- **Status:** Accepted
- **Date:** 2026-12-20
- **Change:** `coverage-debt-wave3`
- **Decision:** Close the dated COM `app` target and the three dated file rows
  with deterministic tests in existing suites, raise the measured product-only
  viewer/tool/COM floors, and record the remaining `com` defensive lines by
  path/line/reason without adding exclusions or lowering any floor.

## Context

Baseline facts on the current tree (2026-12-20, after
`compile-surface-wave4` and `scenario-traceability-wave1` archived): 19
modules, 620 headers (567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI
tools, 198 capabilities, 1 524 requirements, 4 348 scenarios, 61 ADRs and 341
archived changes. No coverage exclusions were added and no floor, target or
build budget was lowered. `cmake/coverage-exclusions.tsv` stayed at 7 files /
14 lines.

The baseline was measured sequentially with `-j 64` on the canonical trees
(before any test edit):

- `scripts/validate.sh --tier coverage --j 64` (non-COM Debug, fault injection,
  gcov): 50/50 tests passed; **26 944 / 27 882 = 96.6 %** lines (branch
  **15 245 / 17 644 = 86.4 %**), test-only 1 file / 1 328 lines (4.5 %); CTest
  258.69 s, coverage step 279 s. `tools` 1 584 / 1 619 = 97.8 %,
  `hw` 197 / 197 = 100.0 %.
- `NEXIGEN_ICEORYX2_SOURCE_DIR=$PWD/build-release-com/_deps/iceoryx2-src
  scripts/validate.sh --tier coverage-com --j 64` (COM viewer-enabled Debug,
  fault injection, MCAP, three headless viewers): 156/156 tests passed;
  **47 066 / 49 386 = 95.3 %** lines (branch **25 290 / 30 109 = 84.0 %**),
  test-only 29 files / 7 604 lines (13.3 %); configure 7 s, CTest 543.31 s,
  coverage step 613 s. `app` **1 885 / 1 985 = 95.0 %** (branch 991 / 1 192 =
  83.1 %), `com` **2 672 / 2 750 = 97.2 %** (branch 1 092 / 1 239 = 88.1 %),
  `phm` 1 167 / 1 206 = 96.8 %, `canview` 3 654 / 4 071 = 89.8 %, `logview`
  2 889 / 3 163 = 91.3 %, `videoview` 1 349 / 1 453 = 92.8 %, `tools`
  4 771 / 5 075 = 94.0 %, `tools-hw` 110 / 110 = 100.0 %.
- Fresh pre-edit COM `app` gcov per-file uncovered inventory (100 uncovered
lines across 15 files; four additional files were branch-only with 0 uncovered
lines):

| File (COM `app` baseline) | Uncovered lines |
|---|---:|
| `include/nexigen/app/detail/application_impl_definitions.hpp` | 31 |
| `include/nexigen/app/detail/telemetry_core_impl.hpp` | 18 |
| `src/app/settings_bootstrap.cpp` | 12 |
| `src/app/telemetry_core.cpp` | 6 |
| `include/nexigen/app/application_templates.hpp` | 5 |
| `include/nexigen/app/detail/application_instruments_definitions.hpp` | 5 |
| `include/nexigen/app/application_events.hpp` | 4 |
| `include/nexigen/app/detail/application_impl_state.hpp` | 4 |
| `src/app/supervision_settings.cpp` | 4 |
| `include/nexigen/app/bootstrap_diagnostics.hpp` | 3 |
| `include/nexigen/app/application_create_error.hpp` | 2 |
| `include/nexigen/app/detail/iceoryx2_policy_impl.hpp` | 2 |
| `include/nexigen/app/embedded_time_base.hpp` | 2 |
| `include/nexigen/app/detail/policies_impl.hpp` | 1 |
| `src/app/command_line.cpp` | 1 |
| **Total** | **100** |

The baseline fresh per-file gcov for the three dated file targets was already
line-complete:
  `include/nexigen/phm/claim_publisher.hpp` **31 / 31 = 100.0 %** (branch
  14 / 14), `include/nexigen/phm/supervised_entity.hpp` **72 / 72 = 100.0 %**
  (branch 37 / 42), `src/chrono/time_sync_monitor.cpp` **55 / 55 = 100.0 %**
  (branch 36 / 40). The dated floors dated back to
  `0010-honest-coverage-baseline.md`; the rows were closed and additionally the
  reachable branch gaps were exercised.

Dated ratchet rows at baseline: `coverage.module.com app` 94.8 / 96.7
(target date 2027-03-31), `coverage.file claim_publisher.hpp` 82.8 / 99.0,
`supervised_entity.hpp` 94.4 / 99.0, `time_sync_monitor.cpp` 98.2 / 99.0
(all dated 2027-03-31). Product-only baseline viewer/tool floors were
`canview` 89.2, `logview` 88.0, `videoview` 88.0, `tools` 94.0 (COM and
non-COM), `tools-hw` 100.0; `coverage.total com-viewers` 95.2, `coverage.module.com
tools` 94.0, `coverage.branch com` 87.3.

## Decision

### D1. COM `app` closes with existing app/COM tests

The 100 uncovered lines in the fresh COM `app` gcov were 51 reachable
production branches plus 49 defensive/invariants. Deterministic assertions were
added to existing app suites (`tests/app/app_runtime_test.cpp`,
`tests/app/telemetry_core_test.cpp`, `tests/app/app_settings_test.cpp`,
`tests/app/command_line_test.cpp`, `tests/app/policies_test.cpp`); no new
targets, sleeps, assertions removed or production changes were introduced.

Covered test/file mapping:

- **`Application` bootstrap, error formatting and embedded guard** —
  `app_runtime_test.cpp` (`test_app_create_error_and_embedded_guard`,
  `test_app_parse_error_with_settings`): `ApplicationCreateError::to_string`
  message branch, `--settings` parser failure, embedded time-base segment
  conflict rollback (`ApplicationCreateError::SystemError`), plus the
  `EmbeddedTimeBase` constructor failure return.
- **Meter and instrument capacity gates** — `test_app_meter_capacity_gates`:
  `max_meters=1` leaves only the logging meter, so `counter`/`gauge`/`histogram`
  exercise `ensure_meter()` failure, record the `meter` diagnostic and return
  null without touching the transport.
- **Input loss callbacks** — `test_app_explicit_loss_callback` and
  `test_app_default_loss_callback`: one baseline event establishes each
  subscriber, six events overflow a four-slot queue, and the next drain invokes
  both the explicit `OnLoss` callback and the default logger-backed
  `Application::log_input_loss -> ApplicationImpl::log_input_loss ->
  ApplicationImplState::log_input_loss -> loss_count` path.
- **Consumer creation failure** — `test_app_consumer_create_failure`:
  a pre-existing listener consumes the single event-listener slot, causing
  `add_input` to record `event consumer could not be created` and `run()` to
  refuse with `InvalidArgument`.
- **Supervision setup failures and claim success** —
  `test_supervision_setup_failures` and `test_supervision_claim_configuration`:
  over-long health and trigger service names map transport
  `InvalidArgument`; a long application name fails at the readiness reporter
  with a valid external base; fault injection at
  `Phm_checkpoint_channel` surfaces entity creation failure; a valid claim
  pair completes `ClaimConfig` construction and first claim.
- **TelemetryCore emplace/domain/signal/shutdown edges** —
  `telemetry_core_test.cpp` (`test_infrastructure_emplace_and_domain_edges`,
  `test_infrastructure_tracing_quiesce_failure`,
  `test_watcher_default_report_and_ignored_signal`,
  `test_infrastructure_bootstrap_write_failure`): policies whose emplace hook
  does not construct its optional (logger/metrics/trace), nine required
  domains rejected and one copied into the client, failing trace-sink flush
  logged at quiescence, default watcher report accessor, pending SIGUSR1
  drained-and-ignored before SIGTERM dispatch, and a bootstrap write error on
  `/dev/full`. `test_app_diagnostic_gate` also exercises the cyclic
  `run(Tick)` diagnostic gate; `test_app_after_shutdown_and_type_mismatch`
  exercises `logger()` after shutdown.
- **Policy/settings edges** — `policies_test.cpp` FilePolicy logger with an
  empty root directory (`logging::apply_to` rejection);
  `app_settings_test.cpp` Supervision Claim JSON missing interval, unsigned
  interval, and mistyped interval; `command_line_test.cpp` two-diagnostic
  `CommandLineError::to_string` separator.

Measured COM `app`: **1 937 / 1 985 = 97.6 %** lines (baseline 1 885 / 1 985 =
95.0 %, **+52 covered lines**; branch 1 039 / 1 198 = 86.7 %). The target
≥ 96.7 % is met with no exclusion. Remaining 48 app lines are defensive
invariants or resource/allocation failures recorded in the residual section.

### D2. Dated file targets

The three fresh file rows were already 100.0 % lines; tests were still extended
for the reachable branch gaps without touching production headers/sources:

- `tests/phm/phm_test.cpp`: repeated cached Function Group read and switching
  to a second published group in `SupervisedEntity::current_group_state`.
- `tests/chrono/chrono_test.cpp`: negative step beyond `max_step_ns` takes the
  `GoingBackwards` branch and skips the rate evaluation.
- `include/nexigen/phm/claim_publisher.hpp` had all 14 branches covered.

After tests: `claim_publisher.hpp` **31 / 31 = 100.0 %** (branch 14 / 14),
`supervised_entity.hpp` **72 / 72 = 100.0 %** (branch 39 / 42),
`time_sync_monitor.cpp` **55 / 55 = 100.0 %** (branch 37 / 40). The three
dated file rows are closed at a 100.0 floor/target with date `-`.

### D3. `com` residual audit

The baseline 78 uncovered `com` lines were reduced to **70** by extending
`tests/com/event_system_waitset_test.cpp` with
`test_consumer_set_invalid_status`: a pre-existing notifier or listener
consumes the single wake event slot, creating a typed invalid
`EventConsumerSet` and covering the guarded `attach`, `detach`, `drain_all`,
`wait`, `wait_for` and notifier/listener creation error arms. Covered lines:
`include/nexigen/com/event/event_consumer_set.hpp:73,107,125,237,343,344,348,349`
(+8 lines; no new target).

Measured COM `com`: **2 680 / 2 750 = 97.5 %** lines (recorded measured floor
97.4), branch **1 103 / 1 239 = 89.0 %** (floor 87.3 unchanged). No exclusion
was added; the remaining 70 lines are listed below as defensive/OS/transport
failure arms or invariants. Reachable `Com_*` injection seams remain absent by
design, and faking fault hooks in production code would change the contract.

### D4. Ratchet and documentation

`quality/ratchet.tsv` was updated only in the upward direction (measured
truncated to tenths so each floor stays at or below the measured fraction):

| Row | Before | After |
|---|---|---|
| `coverage.module.com app` | 94.8 / 96.7 / 2027-03-31 / `-` | 97.5 / 97.5 / `-` / `0063-coverage-debt-wave3.md` |
| `coverage.file include/nexigen/phm/claim_publisher.hpp` | 82.8 / 99.0 / 2027-03-31 / 0010 | 100.0 / 100.0 / `-` / 0063 |
| `coverage.file include/nexigen/phm/supervised_entity.hpp` | 94.4 / 99.0 / 2027-03-31 / 0010 | 100.0 / 100.0 / `-` / 0063 |
| `coverage.file src/chrono/time_sync_monitor.cpp` | 98.2 / 99.0 / 2027-03-31 / 0010 | 100.0 / 100.0 / `-` / 0063 |
| `coverage.module com` | 97.1 / 97.1 / `-` / 0058 | 97.4 / 97.4 / `-` / 0063 |
| `coverage.module canview` | 89.2 / 89.2 / `-` / `-` | 89.7 / 89.7 / `-` / 0063 |
| `coverage.module logview` | 88.0 / 88.0 / `-` / 0057 | 91.3 / 91.3 / `-` / 0063 |
| `coverage.module videoview` | 88.0 / 88.0 / `-` / 0057 | 92.8 / 92.8 / `-` / 0063 |
| `coverage.module tools` | 94.0 / 94.0 / `-` / 0057 | 97.8 / 97.8 / `-` / 0063 |

All other rows are untouched: `coverage.module.com tools` remains 94.0
(measured 4 771 / 5 075 = 94.009 %), `coverage.total com-viewers` stays 95.2
(measured 47 126 / 49 385 = 95.4 %), `coverage.branch com` stays 87.3
(measured 89.0 %), and all non-viewer modules/floors/exclusions are unchanged.
`tests/quality/validate_script_test.py` assertions were updated for the raised
scope gates. `docs/agents/quality-gates.md`, `docs/architecture.md`,
`docs/project-brief.md`, `docs/project-overview.md`,
`docs/project-overview-rus.md` (+ regenerated `.doc`),
`quality/traceability.tsv`, `CHANGELOG.md` and the OpenSpec change facts were
updated. No production file, public header, module, target, packaging row,
exclusion or budget changed.

## Residual `com` lines (70)

All path:line entries are defensive/OS/transport failure arms with no
deterministic seam in existing `com` suites (or invariants the types guarantee
before the guard):

- `include/nexigen/com/e2e/e2e_server.hpp:101` — receive transport error return
  (`E2eServer::serve_once`).
- `include/nexigen/com/e2e/e2e_subscriber.hpp:132` — receive transport error
  return (`E2eSubscriber::receive`).
- `include/nexigen/com/event/event.hpp:119,275,300` — `EventNotifier::notify`,
  `EventListener::blocking_wait`, `EventListener::try_wait` mapped transport
  failures (real sleep/wait errors; tests only fault the wrapper seam).
- `include/nexigen/com/event/event_consumer.hpp:93,108,125,138` — subscriber
  receive, listener activation consume, initial drain and blocking wait
  transport errors.
- `include/nexigen/com/event/event_consumer_set.hpp:142` — compiler line
  attribution of the `while (true)` header; the loop body and exit paths are
  covered; `:156,189,190,192` — waitset run error/timeout-variant mapping
  (current transport reports timeout as a normal return handled by
  `finish_wait`, not as `Error::Timeout`); `:258,259` — wake listener
  `try_wait` transport failure; `:287` — stale activation not matching an
  attached slot (transport activation invariant); `:324,325` — internal wait
  set creation failure; `:329,330` — reactor capacity below
  `MaxConsumers + 1` (fixed epoll capacity); `:337,338` — generated
  `Nexigen/EventSet/Wake/<pid>/<n>` name rejected (valid by construction);
  `:353,354` — internal wake guard attach failure after successful
  waitset/notifier/listener creation.
- `include/nexigen/com/event/event_producer.hpp:141,158` — `event_now_ns`
  `clock_gettime` failure in `publish_now`/`publish`; `:260,261,273,274` —
  real `Publisher::loan_uninit`/`send` failures (the test-only fault hooks take
  the synthetic error arms above them).
- `include/nexigen/com/field/field.hpp:107,111` — writer/entry creation after
  the blackboard service was created; `:281,285` — reader/entry creation after
  the blackboard was opened (transport/internal layout invariants).
- `include/nexigen/com/pubsub/client.hpp:157` — pending response receive
  transport failure in `Client::call`.
- `include/nexigen/com/pubsub/node.hpp:49` — `iox2::NodeBuilder` create
  failure (`Node::create` OS/transport resource error).
- `include/nexigen/com/pubsub/pending_response.hpp:116` — receive transport
  failure.
- `include/nexigen/com/pubsub/publisher.hpp:282,283,285,334` — `send` transport
  failure and its failed-publish counter; `send_copy(payload, header)` loan
  failure (custom-header loan failure in the pinned iceoryx2 C++ wrapper
  asserts on a null sample header, so exhausting it is not safe to exercise).
- `include/nexigen/com/pubsub/server.hpp:88,217` — response send / request
  receive transport errors.
- `include/nexigen/com/pubsub/subscriber.hpp:225` — receive transport failure.
- `include/nexigen/com/pubsub/variable_publisher.hpp:201,202,204` — variable
  send transport failure and failed-publish counter.
- `include/nexigen/com/pubsub/variable_subscriber.hpp:153` — variable receive
  transport failure.
- `include/nexigen/com/pubsub/waitset.hpp:59,79` — `iox2::WaitSetBuilder`
  creation failures (`create`/`create_without_signal_handling`); `:153` —
  interval attachment failure from the internal deadline queue/attachment
  limits (epoll capacity is host-sized and cannot be exhausted safely); `:283`
  — `to_status` mapping of transport `Error::Ok` signal-termination stops
  (tests avoid process-terminating signal paths).
- `src/com/event_time_source.cpp:16` — `clock_gettime(CLOCK_MONOTONIC_RAW)`
  failure returned as `Error::Unknown`.
- `src/com/pubsub/raw_subscriber.cpp:28,38,59,68,81,99,100,112,113,120,121,126,127,139,140,154`
  — defensive `iox2_*` C API failure returns in `RawSubscriber::create`/
  `receive` (service-name/config/details/node/builders/open/subscriber/
  receive), with release on each failure; no fault-injection seam exists in
  the raw C wrapper path.

## Residual `app` lines (48)

- `include/nexigen/app/application_events.hpp:203` — `attach_input` failure in
  `add_input` (defensive waitset attach failure after fresh consumer creation).
- `include/nexigen/app/application_templates.hpp:35,36,47` — cyclic `run(Tick)`
  drain/wait failure branches (same defensive wait failures).
- `include/nexigen/app/bootstrap_diagnostics.hpp:54` — `write(2)` `EINTR`
  retry (requires asynchronous signal interruption of the pre-logger write;
  `/dev/full` write error arm is covered).
- `include/nexigen/app/detail/application_impl_definitions.hpp:113,114` —
  `sigaction` SIGPIPE install failure (OS impossible for valid signal);
  `:119,120` — `com::Node::create` failure; `:126,127` — nothrow
  `make_telemetry_core` allocation failure; `:138,139` — event consumer set
  creation failure; `:159,160,164,165,170` — application run drain/wait
  failure; `:216,217` — `attach_input` before consumer-set initialization
  (private lifecycle invariant); `:220,221` — waitset attach failure;
  `:259,260` — application nothrow allocation failure.
- `include/nexigen/app/detail/application_impl_state.hpp:209` —
  `drain_inputs` before consumer-set initialization (private guard).
- `include/nexigen/app/detail/iceoryx2_policy_impl.hpp:41,66` — shared node
  creation failure and the unreachable `apply_to` failure for the Iceoryx2
  logger config (its `apply_to` cannot fail).
- `include/nexigen/app/detail/telemetry_core_impl.hpp:272,273` —
  `pthread_sigmask` failure; `:295` — signal watcher startup failure; `:339` —
  reentrant shutdown latch after `initialized_` guard; `:494` — time-base clock
  attach failure after client attach; `:540` — logging-meter binding invariant
  (`metrics_ && logger_`); `:569` — tracer worker initialization failure;
  `:577` — diagnostics binding before logger (private invariant); `:602` —
  shutdown-reason log without logger (private invariant); `:757,762,763` —
  `make_telemetry_core` nothrow allocation failures.
- `include/nexigen/app/embedded_time_base.hpp:68` — publish early return when
  `Timestamp::now()` fails (clock failure).
- `src/app/settings_bootstrap.cpp:298,299` — supervision impl nothrow
  allocation failure; `:348` — trigger client creation transport failure
  (conflicting service state).
- `src/app/supervision_settings.cpp:86` — `get_ptr` null after `is_string`
  (unreachable JSON invariant under the nlohmann API).
- `src/app/telemetry_core.cpp:53` — short signalfd read retry; `:93` —
  `signalfd` creation failure; `:98,99` — nothrow watcher impl allocation
  failure.

## Rejected alternatives

- **Adding exclusions or denominator tricks:** rejected; every added test
  exercises production branches, `cmake/coverage-exclusions.tsv` is unchanged
  at 7 files / 14 lines, and no test-only/source classification rule changed.
- **Lowering any floor/target or dropping a dated row without measuring:**
  rejected; all changed rows only rose or closed at measured values and
  `check_ratchet.py` validates them against `HEAD`.
- **Sleeps/retries/flake workarounds or new test binaries:** rejected; new
  assertions use existing test suites and deterministic synchronous setup
  (fault hooks only where already supported), with CCN ≤ 15.
- **Changing production code to add `Com_*` injection points or forcing
  OS/transport failure arms:** rejected; production/API/module/targets are
  unchanged, and the remaining lines are recorded here instead.
- **Forcing the custom-header `Publisher::send_copy` loan failure:** rejected
  because the pinned iceoryx2 C++ wrapper aborts on a null custom-header
  sample when a loan fails; recorded as a residual defensive arm rather than a
  test that crashes the process.

## Verification evidence

All canonical coverage and matrix runs were executed sequentially with
`-j 64` on 2026-12-20.

- **Final non-COM coverage tier** — `scripts/validate.sh --tier coverage --j 64`:
  50/50 tests passed, **26 961 / 27 883 = 96.7 %** lines (branch
  **15 271 / 17 645 = 86.5 %**), `app` 1 143 / 1 169 = 97.8 %,
  `tools` 1 584 / 1 619 = 97.8 %, `hw` 197 / 197 = 100.0 %, test-only 1 file /
  1 328 lines (4.5 %), excluded 2 files / 3 lines; CTest 401.26 s, coverage
  step 429 s.
- **Final COM viewer-enabled coverage tier** —
  `NEXIGEN_ICEORYX2_SOURCE_DIR=$PWD/build-release-com/_deps/iceoryx2-src
  scripts/validate.sh --tier coverage-com --j 64`: 156/156 tests passed,
  **47 126 / 49 385 = 95.4 %** lines (branch **25 355 / 30 115 = 84.2 %**),
  `app` **1 937 / 1 985 = 97.6 %** (branch 1 039 / 1 198 = 86.7 %), `com`
  **2 680 / 2 750 = 97.5 %** (branch 1 103 / 1 239 = 89.0 %), `phm`
  1 167 / 1 206 = 96.8 % (branch 566 / 644 = 87.9 %), `chrono` 2 910 / 3 015 =
  96.5 %, `canview` 3 653 / 4 071 = 89.7 %, `logview` 2 889 / 3 163 = 91.3 %,
  `videoview` 1 349 / 1 453 = 92.8 %, `tools` 4 771 / 5 075 = 94.0 %,
  `tools-hw` 110 / 110 = 100.0 %, test-only 29 files / 7 604 lines (13.3 %),
  excluded 7 files / 14 lines; configure 8 s, CTest 597.94 s, coverage step
  656 s. File gates: `claim_publisher.hpp` 31 / 31 = 100.0 %,
  `supervised_entity.hpp` 72 / 72 = 100.0 %, `time_sync_monitor.cpp`
  55 / 55 = 100.0 %.
- **Static and targeted verification** — `python3 cmake/check_ratchet.py --root .`
  accepts all 54 gates; `python3 cmake/check_complexity.py --threshold 15`
  passes (no function > 15); `python3 tests/quality/validate_script_test.py`
  4/4 OK; targeted `nexigen_app_tests` (1 147 checks, 0 failed),
  `nexigen_app_runtime_com_tests` (414 checks, 0 failed),
  `nexigen_app_policies_com_tests` (266 checks, 0 failed),
  `nexigen_phm_tests` (674 checks, 0 failed),
  `nexigen_chrono_tests` (1 716 checks, 0 failed),
  `nexigen_com_tests` (1 386 checks, 0 failed) and
  `nexigen_event_system_tests` (801 checks, 0 failed) pass. The canonical
  tiers' only pre-archive red was the expected active-change architecture-facts
  gate (the new ADR increments the current ADR count from 61 to 62 until
  archive); all other static gates passed (naming, safety traceability,
  layering, link graph, clang-format, result-value, complexity).
- **Post-archive gates and facts** —
  `openspec validate coverage-debt-wave3 --strict` passed (with skip_specs),
  the change archived as `2026-12-20-coverage-debt-wave3`, and
  `python3 cmake/check_architecture_docs.py --root . --write` updated 5 fact
  regions (a second `--write` updated 0);
  `--check-change-facts openspec/changes/archive/2026-12-20-coverage-debt-wave3`
  reports `ok (archived; after matches)`. `scripts/run-quality-gates.sh` is
  green across all gates (complexity ≤ 15, naming, result-value, safety
  traceability, ratchet 54 gates, flake policy, traceability 198 capabilities,
  vocabulary, build budget, definitions support, layering, architecture docs,
  docs links, detail privacy, link graph, JSON-free 242 headers, header
  closure 42 rows, com dependencies, header prints, public surface, module
  namespace, viewer duplication and RTTI policy), and
  `tests/quality/validate_script_test.py`
  passes 4/4. The paired Russian overview `.doc` was regenerated and
  `graphify update .` rebuilt the knowledge graph. `git diff --name-status`
  contains only the planned test, ratchet, documentation and graph artifact
  paths plus the archived OpenSpec change (no production header/source/tool/
  target/packaging/exclusion change).
- **Full sequential eight-cell test matrix** —
  `NEXIGEN_ICEORYX2_SOURCE_DIR=$PWD/build-release-com/_deps/iceoryx2-src
  scripts/run-test-matrix.sh -j 64`: all 8 cells PASS, zero failures, only the
  pre-existing named skips, after the archive cleared the active-change facts
  gate. Per-cell results (passed/total, skipped, wall): `debug-nocom` 131/133,
  2 (`can_vcan_smoke`, `nexigen_install_surface_test`), 121 s; `debug-com`
  239/240, 1 (`can_vcan_smoke`), 298 s; `release-nocom` 131/133, 2, 110 s;
  `release-com` 239/240, 1, 290 s; `tsan-nocom` 131/133, 2, 214 s; `tsan-com`
  239/240, 1, 580 s; `asan-nocom` 131/133, 2, 179 s; `asan-com` 239/240, 1,
  423 s. (The first matrix attempt stopped on the expected active-change
  `adrs` fact mismatch before archive: in `debug-nocom` 130 passed, 1 failed
  (`nexigen_architecture_docs_gate`) and 2 skipped.)

## Final ratchet / facts

`quality/ratchet.tsv` was validated by `cmake/check_ratchet.py` (54 gates
accepted, upward-only edits). After archive and regenerated docs, repository
facts are: modules 19, headers 620 (567 public + 53 detail), `source_cpp` 249,
CLI tools 20, capabilities 198, requirements 1 524, scenarios 4 348, ADRs 62,
archived changes 342. All 8 matrix cells and post-archive gate evidence are
recorded above.
