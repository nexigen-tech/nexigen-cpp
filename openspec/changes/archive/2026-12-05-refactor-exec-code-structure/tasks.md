# Tasks

## 1. Collapse the enum serialization boilerplate

- [x] 1.1 Move `to_json`/`from_json` for `AppState`, `ProcessState`, `ProcessType`, `StateResult`, `SuiteState`, `TerminatedBy`, and `ImpactOnAppSuiteOperability` to `inline` definitions in their headers and delete the seven `src/exec/*_state.cpp` files; verify `scripts/build.sh build-verify-lto` compiles `nexigen_exec` and the app-suite/exec tests link
- [x] 1.2 Remove the seven `.cpp` files from the `src/exec/` CMake source list; verify the exec tests still register and pass

## 2. Decompose the 14–15 CCN functions (execution_manager)

- [x] 2.1 Split `ExecutionManager::start` (15) into validation / layout / launch phases; verify `check_complexity.py --threshold 15 src/exec` stays green and the exec e2e tests pass
- [x] 2.2 Split `launch_application_child` (15) into setup / exec phases, keeping the `O_CLOEXEC` status-byte handshake byte-identical; verify the child-process tests pass
- [x] 2.3 Split `resolve_start_layout` (14) and `resolve_stop_state` (14) into path/normalization and per-state helpers; verify the instance-lifecycle tests pass

## 3. Decompose the manifest cluster

- [x] 3.1 Split `suite_manifest::from_json` (15) into per-section `read_*` helpers, preserving read order; verify the manifest round-trip tests assert exact equality
- [x] 3.2 Split `validate_resource_groups` (15) into per-rule `check_*` helpers; verify the manifest validation tests pass
- [x] 3.3 Split `MachineManifest::validate` (14) into per-entry `check_*` helpers; verify the machine-manifest tests pass

## 4. Decompose the remaining 14s

- [x] 4.1 Split `StateClient::advance_transition` (14) into phases; verify the state-client tests pass
- [x] 4.2 Split `decode_entities` (manifest_accessor.cpp, 14) by entity kind; verify the manifest-accessor tests pass
- [x] 4.3 Split `ComControlHost::ComControlHost` (control_host_com.cpp, 14) into per-channel setup; verify the control-host smoke tests pass

## 5. Verification

- [x] 5.1 Run `check_complexity.py --threshold 15` (0 breaches) and `--threshold 12` (only the unchanged 13s and the smoke-test `main` above 12); verify the headroom report is clean
- [x] 5.2 Run `clang-format --dry-run --Werror` on every touched file; verify clean
- [x] 5.3 Build and pass 100% of unit tests under Debug, Release (`-O3 -march=native -flto` with latency gates), ThreadSanitizer (`-DNEXIGEN_ENABLE_TSAN=ON`), and AddressSanitizer (`-DNEXIGEN_ENABLE_ASAN=ON`); verify all four configurations are green

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Follow-up (out of scope here): decompose the large TUs (`suite_manifest`, `execution_manager`, `suite_supervisor`) and refactor `nexigen-exec/main.cpp` into a subcommand table.
