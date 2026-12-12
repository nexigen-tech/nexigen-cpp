# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "All trees" means
`build-verify` (Debug), `build-release-com`, `build-asan-com`, `build-tsan-com`,
`build-verify-clang`, and one `NEXIGEN_ENABLE_COM=OFF` tree. Pure rename: behavior must not
change, so the full suite, the allocation traps, the latency gates and the packaging test are
the oracle.

## 1. Baseline and gate

- [x] 1.1 Record the baseline in the ADR draft: qualified-use counts for `CpuSet` (192/74 files), `ThreadSpec` (149/75), `ThreadApplyReport` (65/44), `SpscRingBuffer` (34/25), `WorkerThread` (30/17), `ThreadApplyMode` (22/17), `SchedulingPolicy` (17/15), `ShardPool` (14/5), `WorkerTuning` (12/10), `ShardPoolState` (8/3), `WorkerBody` (3/4), `pin_self`/`self_affinity` (77), and the standalone cost of `runtime/thread_management.hpp` (0.15 s) and `runtime/worker_thread.hpp` (0.23 s); verify the numbers reproduce within ±10 %.
- [x] 1.2 Implement `cmake/check_module_namespace.py` (extract the namespace a header body opens, require `nexigen::<module>` or a sub-namespace, allow a listed exception) with a self-test; seed the exceptions file from the current tree and verify the gate passes before any rename.
- [x] 1.3 Wire the gate into `scripts/run-quality-gates.sh`, `.github/workflows/ci.yml` and a CTest entry with a self-test; verify the runner prints the gate line and the test reports skipped without Python.

## 2. Rename the declarations

- [x] 2.1 Open `namespace nexigen::runtime` in the runtime headers: change the namespace blocks in `thread_management.hpp`, `thread_management_json.hpp`, `thread_spec_settings_json.hpp`, `worker_thread.hpp`, `worker_thread_json.hpp`, `worker_thread_format.hpp`, `worker_tuning.hpp`, `shard_pool.hpp`, `spsc_ring_buffer.hpp`, and move `affinity.hpp` to `nexigen::runtime::affinity`; verify every header compiles standalone and the namespace gate reports `runtime` clean.
- [x] 2.2 Move the enum specialisations `EnumTraits<runtime::SchedulingPolicy>` and `EnumTraits<runtime::ThreadApplyMode>` so they stay in namespace `nexigen::core` while naming the runtime types; verify `enum_name`/`enum_value` and the enum round-trip tests pass.
- [x] 2.3 Update the six units under `src/runtime/` to `namespace nexigen::runtime` and the new sub-namespaces; verify the runtime library builds and `ctest -R "runtime|worker"` passes.

## 3. Migrate call sites

- [x] 3.1 `chrono`, `logging`, `metrics`, `tracing`: replace `core::CpuSet`, `core::ThreadSpec`, `core::WorkerThread`, `core::SpscRingBuffer`, `core::WorkerTuning`, `core::ThreadApplyReport` and the affinity calls with the `runtime::` spelling; verify all trees build and the TSC and producer latency gates pass.
- [x] 3.2 `phm`, `sm`, `synchro`, `app`, `exec`, `hw`, `hub`, `canopen`, `recorder`, `com`, `contracts`, `diagnostics`: same replacement; verify all trees build and the full `ctest` passes.
- [x] 3.3 `tools`, `tests`, `examples`, `benchmarks`: replace in the tool mains, the 34 test files and the examples; verify the full suite, the CLI smoke tests and the simulation suites pass.
- [x] 3.4 Confirm no source file still contains `core::ThreadSpec`, `core::CpuSet`, `core::WorkerThread`, `core::SpscRingBuffer`, `core::ShardPool`, `core::WorkerTuning`, `core::ThreadApplyMode`, `core::ThreadApplyReport`, `core::SchedulingPolicy`, `core::WorkerBody` or `core::affinity` (`git grep` must be empty) and that no `using core::` re-export for a runtime symbol remains.

## 4. Verify, document, close

- [x] 4.1 Re-measure `runtime/thread_management.hpp` and `runtime/worker_thread.hpp` standalone and compare with the baseline; verify the change is within ±5 % and the include graph is unchanged (`cmake/check_layering.py`, `check_link_graph.py` green).
- [x] 4.2 Run `tests/packaging/smoke_test.sh` and verify the installed consumer builds and runs, and that no installed header names `nexigen::core` for a runtime type.
- [x] 4.3 Write `docs/adr/0026-runtime-namespace.md` (decision, the deferral from ADR 0024, the no-alias rule, the namespace gate, the measured blast radius); verify the ADR names the gate so the traceability check accepts it.
- [x] 4.4 Update `docs/architecture.md` (module list and namespace mapping), `docs/agents/architecture-rules.md` (namespace matches module; runtime rule), `docs/agents/quality-gates.md` (new gate row), `CHANGELOG.md` (source-breaking spelling note), `GLOSSARY.md` / `GLOSSARY_RUS.md`; run `cmake/check_vocabulary.py` and verify it passes.
- [x] 4.5 Run `openspec validate runtime-namespace --strict`, `scripts/run-quality-gates.sh` and `scripts/validate.sh --tier coverage`; verify all green, the coverage floors hold and no baseline in `quality/` changed.

## Workflow follow-up

- Archive the change after review (`openspec archive runtime-namespace`); the change sets `skip_specs: true`, so nothing is synced into `openspec/specs/` and the archive only records the history.
- Decide whether the namespace gate should extend to `src/` after one cycle.
