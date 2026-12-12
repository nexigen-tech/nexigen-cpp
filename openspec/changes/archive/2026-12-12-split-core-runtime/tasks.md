# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "All trees" means
`build-verify` (Debug), `build-release-com`, `build-asan-com`, `build-tsan-com`,
`build-verify-clang`, and one `NEXIGEN_ENABLE_COM=OFF` tree. The allocation-trap and latency
gates are the behavior oracle for the hot path.

## 1. Baseline and rank table

- [x] 1.1 Record the baseline in the ADR draft: `thread_management` 0.39 s / 70 includers, `worker_thread` 1.04 s / 13, `affinity` 0.38 s / 14, `shard_pool` 0.42 s / 4, `spsc_ring_buffer` 0.15 s / 20, `worker_tuning` 0.38 s / 7, and the per-header closure; verify each row names the compiler, flags and date and reproduces within ±10 %.
- [x] 1.2 Add `runtime` to `cmake/layering.tsv` at rank 1 and renumber every higher row; add `nexigen_runtime` to `cmake/link-targets.tsv` as a primary target of `runtime`; verify both gates pass on the unchanged tree (no includes moved yet) and fail if a module keeps an edge that the new ranks forbid.

## 2. Module skeleton and targets

- [x] 2.1 Create `include/nexigen/runtime/`, `src/runtime/CMakeLists.txt` with the target, file sets, links (`nexigen::core`) and PCH; add the module to the export list; verify the configure succeeds and the packaging test passes with an empty runtime header set.
- [x] 2.2 Add the runtime headers as re-export stubs at the new paths that include the old `core/` headers, so includers can migrate before the bodies move; verify all trees build with the stubs and the layering gate reports `core` no longer owning these headers once they are in the runtime file set.

## 3. Move and compile the runtime bodies

- [x] 3.1 Move `affinity.hpp` into `runtime/` and compile its definitions into `src/runtime/affinity.cpp` (it has no templates); verify its standalone time is ≤ 0.15 s and the affinity tests pass.
- [x] 3.2 Move `thread_management.hpp` and `thread_management_json.hpp`; compile the non-template functions and statics into `src/runtime/thread_management.cpp`, keeping the two templates inline; verify ≤ 0.20 s standalone, all trees build and the 70 includers compile.
- [x] 3.3 Split `worker_thread`'s JSON into `runtime/worker_thread_json.hpp`, move `worker_thread.hpp` and compile its non-template members; verify `runtime/worker_thread.hpp` standalone is ≤ 0.25 s with no `nlohmann` in its preprocessed output, and the JSON tests still pass through the `_json` header.
- [x] 3.4 Move `spsc_ring_buffer.hpp`, `shard_pool.hpp` and `worker_tuning.hpp` without changing their bodies; verify the allocation-trap and latency gates pass unchanged and the ring-buffer tests pass.

## 4. Migrate includers

- [x] 4.1 Update `chrono`, `logging`, `metrics`, `tracing` includers (the largest groups) to the new paths; verify all trees build, the TSC and producer latency gates pass and no old path remains in these modules.
- [x] 4.2 Update `phm`, `sm`, `synchro`, `app`, `exec`, `tools`, `tests`, `examples`, `benchmarks`; verify the full suite passes in all trees and the packaging consumer builds.
- [x] 4.3 Delete the temporary re-export stubs, verify no file includes them, and confirm the layering and link gates are green with the final include graph.

## 5. Budget, record, close

- [x] 5.1 Add `runtime/thread_management.hpp`, `runtime/worker_thread.hpp` and `runtime/affinity.hpp` to `cmake/header-closure-budget.tsv` with their measured closures; verify the gate passes and fails when a closure grows.
- [x] 5.2 Re-measure the group 1 numbers and record before/after in the ADR, including the full-build saving and the statement that `spsc_ring_buffer`/`shard_pool` stay inline; verify the ADR names the gate so the traceability check accepts it.
- [x] 5.3 Update `docs/architecture.md` (module list and rank diagram), `docs/agents/architecture-rules.md` (rank 1 row, runtime rule), `GLOSSARY.md` / `GLOSSARY_RUS.md`; run `cmake/check_vocabulary.py` and verify it passes.
- [x] 5.4 Run `openspec validate split-core-runtime --strict`, `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier coverage` and `tests/packaging/smoke_test.sh`; verify all green, the coverage floors hold for the new module (a floor row is added), and `quality/build-budget.tsv` reflects the new module list.

## Workflow follow-up

- Archive the change after review (`openspec archive split-core-runtime`); archiving syncs `core/runtime-boundary` into `openspec/specs/`.
- Decide the namespace question (`nexigen::core` vs `nexigen::runtime`) after one cycle.
