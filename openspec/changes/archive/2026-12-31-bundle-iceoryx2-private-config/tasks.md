# Tasks

## 1. CMake baseline and iceoryx2 fetch

- [x] 1.1 Raise `cmake_minimum_required` to 3.28 in the root `CMakeLists.txt` and packaging CMake projects (`tests/packaging/consumer`, `tests/packaging/public_headers`, `tests/packaging/version_check`), and update the documented minimum in `docs/project-overview.md` and `openspec/config.yaml`; verify a fresh configure succeeds and the documented commands match the new minimum.
- [x] 1.2 Add `EXCLUDE_FROM_ALL` to `FetchContent_Declare(iceoryx2 ...)` in the root `CMakeLists.txt`; verify a COM iceoryx2 configure still builds `nexigen_com` and its dependencies and that the generated parent `cmake_install.cmake` no longer includes iceoryx2's install script.

## 2. Private bundled backend and installed config

- [x] 2.1 Define the build-tree imported interface target `nexigen::_com_backend_iceoryx2` wrapping `iceoryx2-cxx::static-lib-cxx` for the iceoryx2 backend and link `nexigen_com` to it with `PRIVATE` in `src/com/CMakeLists.txt`; verify the exported `nexigenTargets.cmake` references only `$<LINK_ONLY:nexigen::_com_backend_iceoryx2>` and `cmake/check_link_graph.py --root .` passes.
- [x] 2.2 Resolve the Rust FFI static archive path at configure time (failing configure if missing) and install `libiceoryx2_cxx.a` and `libiceoryx2_ffi_c.a` under `<libdir>/nexigen/private/` plus iceoryx2 `LICENSE-APACHE`, `LICENSE-MIT` and `NOTICE.md` files under `share/doc/nexigen/third-party/iceoryx2/`; verify a fresh `cmake --install` has those files and no iceoryx2 headers, `.so` libraries, `iceoryx2-*Config.cmake` files or `iceoryx2-cmake-modules` directory.
- [x] 2.3 Replace `@NEXIGEN_CONFIG_COM_DEPENDENCY@` in `cmake/nexigenConfig.cmake.in` with a generated block that defines `nexigen::_com_backend_iceoryx2` from the bundled archive paths and `${CMAKE_DL_LIBS};rt;m;Threads::Threads` before `nexigenTargets.cmake`, using `PATH_VARS CMAKE_INSTALL_LIBDIR` and no `find_dependency(iceoryx2-cxx)`; verify the iceoryx2 config has the private target, the stub config has no private target or iceoryx2 dependency, and a consumer links and runs with `iceoryx2-cxx` disabled from `find_package`.

## 3. Packaging and quality tests

- [x] 3.1 Update `tests/packaging/smoke_test.sh` to assert the absence of `find_dependency(iceoryx2-cxx)`, presence of bundled archives and license notices, absence of public iceoryx2 headers/shared libraries/CMake package files, and consumer configure/link/run with `iceoryx2-cxx` unavailable; annotate the new packaging scenarios and verify the COM iceoryx2, COM stub and COM-free smoke paths pass.
- [x] 3.2 Update `tests/quality/com_transport_backend_test.py` for the nexigen-owned wrapper link and regenerate `tests/quality/fixtures/configure-baseline-com.tsv`; verify the quality test, configure-equivalence check and packaging scenario annotations pass.
- [x] 3.3 Refresh generated traceability/scenario-map/quality-gates summary evidence for the new scenarios and verify `python3 cmake/gen_scenario_map.py --root . --check`, `python3 cmake/check_ratchet.py --root .`, `python3 cmake/check_traceability.py --root .` and the quality-gates docs gate pass.

## 4. Decision record and documentation

- [x] 4.1 Add the accepted ADR recording the private bundled iceoryx2 config, installed artifact layout, CMake 3.28 requirement and remaining static-link trade-off, and index it in `docs/adr/README.md`; verify `python3 cmake/check_architecture_docs.py --root .` passes.
- [x] 4.2 Update `docs/agents/architecture-rules.md` rule 4.6, `docs/architecture.md`, `docs/project-brief.md`, `docs/project-overview.md`, `README.md`, `AGENTS.md`, `CHANGELOG.md` and packaging/quality-gates prose; confirm no installed public header changed so no Doxygen header update is required, and verify docs/links/architecture gates pass.
- [x] 4.3 Verify the architecture Mermaid diagrams in `docs/architecture.md` remain accurate for the COM packaging boundary (no module graph change expected) and update them only if the documented packaging/COM flow changes.

## 5. Integration verification

- [x] 5.1 Run `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier ci`, both coverage tiers (`--tier coverage`, `--tier coverage-com`) and the packaging smoke in both COM backends; verify all pass with only existing named skips.
- [x] 5.2 Compile and pass 100% of unit tests under Debug, Release (`-O3 -march=native -flto` with latency gates), ThreadSanitizer (`-DNEXIGEN_ENABLE_TSAN=ON`) and AddressSanitizer (`-DNEXIGEN_ENABLE_ASAN=ON`); verify the full sequential eight-cell matrix passes with the expected skips.

## Workflow follow-up

- Archive the change after review requirements are satisfied and regenerate facts/ledger closeout per the repository closeout workflow.
- Run `graphify update .` and verify the committed worktree is clean.
