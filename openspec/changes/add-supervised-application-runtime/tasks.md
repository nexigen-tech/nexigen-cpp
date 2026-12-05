# Tasks

## 1. Rename the telemetry + time kernel (Infrastructure → TelemetryCore)

- [ ] 1.1 Rename `include/nexigen/app/infrastructure.hpp` → `telemetry_core.hpp` and `infrastructure_stop_reason.hpp` → `stop_reason.hpp`, and update the CMake source lists and every `#include`; verify `scripts/build.sh build-verify-lto` compiles the `nexigen_app` target
- [ ] 1.2 Rename the types `Infrastructure` → `TelemetryCore`, `InfrastructurePolicy` → `TelemetryCorePolicy`, `make_infrastructure` → `make_telemetry_core`, and `InfrastructureStopReason` → `StopReason` across headers and all references; verify `ctest -R nexigen_app_tests` passes
- [ ] 1.3 Unify the tracer-capacity defaults to `TracerCapacity = 256, TracerThreads = 8` and drop `Application`'s hard-coded `<256, 8>`; verify a template-default instantiation compiles and the app tests pass
- [ ] 1.4 Migrate in-tree consumers of the renamed kernel (CAN tools `tools/nexigen-can*`, `include/nexigen/hw/can/com/can_client.hpp`, tests, examples); verify `scripts/build.sh build-release-com` compiles all targets

## 2. Rename App → Application and add the cyclic run entry

- [ ] 2.1 Rename `include/nexigen/app/app.hpp` → `application.hpp` and the type `App` → `Application`; verify `ctest -R app_runtime_test` passes
- [ ] 2.2 Add `Application::run(tick)` — a cyclic entry that invokes `tick()` each iteration and drains subscriptions each cycle, observing stop and time-base state — alongside `run()`; verify the new cyclic-run unit tests pass
- [ ] 2.3 Migrate `App` consumers to `Application` (CAN tools, `can_client.hpp`, `examples/app/ex_app_quickstart`); verify those targets compile and their smoke tests pass

## 3. Add the supervision settings block

- [ ] 3.1 Add `include/nexigen/app/supervision_settings.hpp` with `SupervisionSettings` (checkpoint_service, health_service, claim, function_group, trigger_service, loaded, diagnostics) and its `to_string`/free `to_string`/`std::formatter`/`to_json`/`from_json`; verify the serialization scenarios pass (`to_json`/`from_json` round-trip and hostile-JSON leaves the value unchanged under `JSON_NOEXCEPTION=1`)
- [ ] 3.2 Add the `supervision` member to `app::Settings`, the `supervision` location (fixed name `supervision.json`) to `AppSettingsPaths`, and delegate to a supervision loader in `load_app_settings`; verify `load_app_settings` populates the supervision member and the settings tests pass
- [ ] 3.3 Map the fifth file in the command-line path (`-s <dir>` joins `supervision.json`); verify the command-line tests pass and `supervision.json` resolves with a trailing-slash directory without a double slash

## 4. Add optional supervision behavior to Application

- [ ] 4.1 Gate supervision on a non-empty `NEXIGEN_FUNCTION_GROUP` and expose `Application::supervised()`; verify an unsupervised `create` constructs no handles and a supervised one does
- [ ] 4.2 Implement convention-derived channel names (`Nexigen/PHM/<app_id>`, `Nexigen/PHM/<app_id>/health`, `Nexigen/SM/State/<group>`, `Nexigen/EM/State/<app_name>`, `Nexigen/SM/TriggerIn`) with the explicit-override resolution (non-empty field wins, else convention, else off); verify the name-resolution unit tests cover convention, override, and disabled cases
- [ ] 4.3 Construct the PHM `SupervisedEntity`, EM `ApplicationStateReporter`, and SM group-state reader + `TriggerRequest` client on the node inside `create`, failing fast and rolling back on any channel failure; verify a forced checkpoint-channel failure rolls back `create`
- [ ] 4.4 Expose `report_checkpoint`, `report_health`, `report_ready`, `group_state`, and `trigger`; verify they forward to the handles and that the tick path stays allocation-free under the allocation trap

## 5. Migrate examples, docs, and glossary

- [ ] 5.1 Rewrite `examples/app/ex_app_phm_heartbeat` to use `Application` supervision instead of the hand-wired node/`SupervisedEntity`; verify the example runs and reports checkpoints end-to-end
- [ ] 5.2 Update the `GLOSSARY.md`/`GLOSSARY_RUS.md` entries (`Infrastructure` → `TelemetryCore`, `App Runtime` → `Application`) and the `docs/architecture.md` Mermaid diagram; verify the docs name the new types and the diagram reflects the `Application` + `TelemetryCore` split
- [ ] 5.3 Update Doxygen comments (`/// @brief`, `@param`, `@return`, `@tparam`) in the affected `include/` headers; verify Doxygen builds without warnings

## 6. Full verification matrix

- [ ] 6.1 Build and pass 100% of unit tests under Debug, Release (`-O3 -march=native -flto` with latency gates), ThreadSanitizer (`-DNEXIGEN_ENABLE_TSAN=ON`), and AddressSanitizer (`-DNEXIGEN_ENABLE_ASAN=ON`); verify all four configurations are green

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Future work (deferred, not part of this change): run-scoping of channel names by `run_id`/`suite_id`; deriving the PHM manifest `service_name` from `app_id`.
