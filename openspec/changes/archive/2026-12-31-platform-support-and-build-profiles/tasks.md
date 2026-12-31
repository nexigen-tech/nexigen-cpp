# Tasks

## 1. Platform and profile documentation

- [x] 1.1 Add accepted ADR `docs/adr/0141-platform-support-and-build-profiles.md` and its `docs/adr/README.md` index row defining Tier 1 Linux x86-64, Tier 2 Linux ARM64 experimental, unsupported non-Linux platforms, the CMake 3.28/toolchain baseline, and the Base/Full/Stub profiles; verify `python3 cmake/check_architecture_docs.py --root .` passes.
- [x] 1.2 Add canonical `docs/platform-support.md` with the tier/toolchain/profile tables, producer-vs-consumer Rust/iceoryx2 distinction, orthogonal options and runtime prerequisites; link it from `README.md`, `docs/architecture.md`, `docs/project-overview.md`, `docs/project-overview-rus.md`, `AGENTS.md`, `openspec/config.yaml` and `mkdocs.yml`; verify `python3 cmake/check_docs_links.py --root .` passes.
- [x] 1.3 Correct stale active prose (Tier 1/Tier 2 ARM64 wording, COM-free `nexigen-chronod` claim, fixed CTest counts in `docs/project-brief.md`/`docs/project-overview.md`), update `CHANGELOG.md` and `docs/agents/quality-gates.md` platform/gate descriptions; verify architecture-docs, docs-links and documentation-integrity tests stay green.

## 2. `openspec/config.yaml` synchronization and mechanical check

- [x] 2.1 Replace the `cross-platform` claim and incomplete 7-module namespace map in `openspec/config.yaml` with the Tier 1/Tier 2/platform-profile context and the exact 18-module map (`app`, `canopen`, `chrono`, `com`, `contracts`, `core`, `diagnostics`, `exec`, `hw`, `logging`, `metrics`, `phm`, `recorder`, `runtime`, `sm`, `synchro`, `tracing`, `wire`), preserving all existing ADR/registry markers; verify existing quality tests that read `openspec/config.yaml` still pass.
- [x] 2.2 Extend `cmake/check_architecture_docs.py` with a compiler-free `check_platform_config` validation that parses the `openspec/config.yaml` namespace map without PyYAML, requires exact equality with `cmake/layering.tsv` modules, validates `include/nexigen/<module>/` paths, rejects missing/extra/duplicate/malformed rows and the `cross-platform` token, and is invoked by the normal gate; verify `python3 cmake/check_architecture_docs.py --root .` reports no platform-config errors on the synchronized tree.
- [x] 2.3 Update `cmake/check_architecture_docs.py --self-test` and `tests/quality/architecture_docs_gate_test.py` fixtures (plus affected fixture helpers) with valid, missing-module, extra-module, duplicate-row, malformed-row and `cross-platform` cases; verify the self-test and fixture suite pass with deterministic file/line/module diagnostics.

## 3. Fail-closed CMake Linux guard

- [x] 3.1 Add the early `if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")` `FATAL_ERROR` after `project(...)` in the root `CMakeLists.txt`, naming Linux-only support and the Tier 1 Linux x86-64 / Tier 2 Linux ARM64 experimental split; verify the guard is placed after `project()` and before module subdirectories, and that Linux x86-64 configure smoke for COM-free and COM+stub still succeeds.

## 4. Capability, tests and traceability

- [x] 4.1 Add capability `quality/platform-support` scenario tests in `tests/quality/platform_support_test.py` (<=500 lines) covering tier documentation consistency, fail-closed non-Linux guard text/behavior, Base/Full/Stub profile guarantees, config-map synchronization, negative config fixtures, existing config markers and active documentation truthfulness; register the test in both Python CTest branches with quality label, timeout 120 and skip-return-77 fallback, and verify it passes.
- [x] 4.2 Bind all `quality/platform-support` scenarios with `@scenario` annotations, add/update its `quality/traceability-risk.tsv` row (standard 100.0 bound) and `quality/traceability.tsv` entries, regenerate the scenario map/floor records and quality-gates numeric summary; verify `gen_scenario_map.py --root . --check`, `check_ratchet.py --root .`, `check_traceability.py --root .` and `check_quality_gates_docs.py` pass.
- [x] 4.3 Confirm no installed public header changed, no Doxygen header updates are required and `docs/architecture.md` Mermaid module graph remains accurate (document packaging/profile boundary without changing module ranks); verify `check_architecture_docs.py`, `check_module_namespace.py`, `check_link_graph.py` and installation/header gates pass.

## 5. Integration verification and records

- [x] 5.1 Run `scripts/run-quality-gates.sh`, strict OpenSpec validations (`openspec validate --specs --strict`, `--changes --strict`), packaging contract tests and COM-free/COM/stub packaging smoke tests; verify all pass with only existing named skips.
- [x] 5.2 Compile and pass 100% of unit tests under Debug, Release (`-O3 -march=native -flto` with latency gates), ThreadSanitizer (`-DNEXIGEN_ENABLE_TSAN=ON`) and AddressSanitizer (`-DNEXIGEN_ENABLE_ASAN=ON`); verify the sequential eight-cell matrix and both coverage tiers pass.
- [x] 5.3 Record the active change's `expected-facts.tsv` before values and verify `python3 cmake/check_architecture_docs.py --root . --check-change-facts openspec/changes/platform-support-and-build-profiles` passes before archive.

## Workflow follow-up

- Archive the change after review requirements are satisfied and run the archive fact-correction closeout workflow.
- Run `graphify update .` and verify the committed worktree is clean.
