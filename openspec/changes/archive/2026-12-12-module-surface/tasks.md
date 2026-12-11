# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "All trees" means
`build-verify` (Debug), `build-release-com`, `build-asan-com`, `build-tsan-com`,
`build-verify-clang`, and one `NEXIGEN_ENABLE_COM=OFF` tree. The configure-equivalence
checks are the behavior oracle for the build-system work.

## 1. Header ownership

- [x] 1.1 Add `FILE_SET HEADERS` with `BASE_DIRS include` to every `nexigen_*` target, listing its public headers; put `detail/` headers in a `PRIVATE` file set or as plain sources; verify the configure succeeds, the full suite passes, and the file-set FILES list covers every header under `include/nexigen/` exactly once (`comm -3` against `git ls-files`).
- [x] 1.2 Implement the ownership check in `cmake/check_link_graph.py` (parse `FILES` of every `target_sources(... FILE_SET ...)`, reject unowned/doubly-owned/wrong-module headers, fail loudly on `${...}`/`$<...>` inside `FILES`) with fixtures for each shape; verify it passes on the tree and fails on a fixture with an unowned and a doubly owned header.
- [x] 1.3 Add the adapter-ownership assertion to the self-test: `logging/iceoryx2_logger.hpp` and the three other adapter headers are owned by their `*_com` targets; verify the test fails if one is moved to the primary target.

## 2. Ownership in the link check

- [x] 2.1 Replace module-level reachability with owner-target resolution for `include/` files (propagating filter), keeping module granularity for `src/`, `tools/`, `tests/`, `examples/`; verify the gate reports the three daemon-config headers and nothing else new.
- [x] 2.2 Resolve each finding in the order of `design.md` D3 (move to the adapter file set, link the module, or a dated baseline row) and verify the gate is green; record the resolution in the ADR.
- [x] 2.3 Extend the link-graph self-test with the three new scenarios ("sibling adapter no longer satisfies a primary header", "adapter header satisfied by its own links", "source include still uses the module's links"); verify all pass.

## 3. Per-module build definitions

- [x] 3.1 Capture the configure baseline: dump every target's sources, include directories, definitions, link libraries and PCH (`cmake --build <dir> --target help` plus the compile database), and store it as a fixture for the equivalence check.
- [x] 3.2 Create `src/<module>/CMakeLists.txt` for the non-COM modules (`core` is INTERFACE, no sources) with their target, file sets, links, definitions and PCH; remove the corresponding blocks from the root and add `add_subdirectory` in rank order; verify the root `CMakeLists.txt` is ≤ 400 lines and the configure-equivalence fixture matches.
- [x] 3.3 Move the COM-gated modules (`com`, `phm`, `sm`, `synchro`, `state_client`, `exec_control`, `hw_can_com`, `*_com` adapters) into their subdirectories inside one `if(NEXIGEN_ENABLE_COM)` block; verify both COM configurations configure and the equivalence fixture matches.
- [x] 3.4 Run all trees and `ctest`; verify the full suite is green and `scripts/build.sh --list` still reports every tree.

## 4. Subdivide `exec`

- [x] 4.1 Group `include/nexigen/exec` into `suite/`, `instance/`, `process/`, `resource/`, `control/`, `state/` and move the files, leaving marked shims at the old paths; verify the layering gate passes, no repository file includes a shim, and all trees build.
- [x] 4.2 Move `src/exec/*.cpp` into the matching subdirectories and update the module's `CMakeLists.txt`; verify the compiled source set is unchanged (same file names, new directories) and the exec suite passes.

## 5. Subdivide `com`

- [x] 5.1 Group `include/nexigen/com` into `pubsub/`, `event/`, `field/`, `schema/`, `video/`, `e2e/` with shims at the old paths; verify the layering gate passes and the COM trees build.
- [x] 5.2 Move `src/com/*.cpp` into the matching subdirectories and update the module's `CMakeLists.txt`; verify the com suite and the CAN end-to-end tests pass in the COM trees.

## 6. Install from file sets, document, close

- [x] 6.1 Replace `install(DIRECTORY include/nexigen ...)` with `install(TARGETS ... FILE_SET HEADERS)` for every exported target; verify the installed tree equals the union of public file sets and that no private-file-set header is installed. Smoke-test verification is descoped to `install-public-surface`.
  - **Accepted regression (user decision, 2026-12-11):** the installed tree equals the 624 public file-set headers, but the smoke test stays red because 54 public headers still include their own `detail/` (not installed by design). `install-public-surface` owns that migration; no `PATTERN` or side install is added here.
- [x] 6.2 Emit the ownership map as JSON (`cmake/ownership.py` or a `--json` mode of the gate) for `install-public-surface` and other readers; verify the file lists every header with target, file set and module.
- [x] 6.3 Write the ADR (next free number; 0019 unless `split-application` has not landed) covering ownership as a CMake fact, the closed blind spot, the per-module split and its size, the subdivisions, the install change, and the shim removal follow-up; verify the ADR names the gate so the traceability check accepts it.
- [x] 6.4 Update `docs/agents/architecture-rules.md` (rule 1.3 references ownership; new rule: every header is owned; a facade/type lives in its module's file set), `docs/agents/quality-gates.md` (blind spot paragraph replaced by the ownership rule), `docs/architecture.md` (module layout with subdirectories), GLOSSARY; verify the vocabulary check passes.
- [x] 6.5 Run `openspec validate module-surface --strict`, `scripts/run-quality-gates.sh` and `scripts/validate.sh --tier coverage`; verify all green, the build budget and closure budget hold, and the coverage floors are unchanged.
  - **Resolution:** the clean-tree `app`/total gap came from example-only headers entering the denominator while the coverage run does not execute examples. `scripts/validate.sh --tier coverage` and the CI coverage job now configure `NEXIGEN_BUILD_EXAMPLES=OFF`, so the honest floors (app 96.7%, total 94.1%) hold without lowering the ratchet.

## Workflow follow-up

- Archive the change after review (`openspec archive module-surface`); archiving syncs `quality/target-ownership` into `openspec/specs/` and folds the narrowed reachability wording into `quality/link-graph`.
- Open `install-public-surface` next: it consumes the public/detail split produced here.
- Remove the subdivision shims after the documented window.
- Split `tests/CMakeLists.txt` per module as a separate change.
