# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "All trees" means
`build-verify` (Debug), `build-release-com`, `build-asan-com`, `build-tsan-com`,
`build-verify-clang`, and one `NEXIGEN_ENABLE_COM=OFF` tree. The packaging smoke test and the
application examples are the acceptance tests.

## 1. The definitions target

- [ ] 1.1 Add `nexigen_app_definitions` (INTERFACE, `nexigen::app::definitions` alias) with `INTERFACE` sources `$<BUILD_INTERFACE:.../application.cpp>` and `$<INSTALL_INTERFACE:${CMAKE_INSTALL_LIBDIR}/nexigen/definitions/application_impl.cpp>`, link it to `nexigen_app`, and add it to the export set; verify the configure succeeds and the generated `nexigenTargets.cmake` contains the `INTERFACE_SOURCES` entry with an absolute install-prefix path.
- [ ] 1.2 Move the install of `src/app/application.cpp` from `include/nexigen/app/application_impl.cpp` to `${CMAKE_INSTALL_LIBDIR}/nexigen/definitions/application_impl.cpp`; verify `cmake --install` places it there and that no `.cpp` remains under `<prefix>/include/`.
- [ ] 1.3 Verify the built-in instantiation is untouched: the four `application_<policy>.cpp` units still build, and a program using `Application<ConsolePolicy>` links without any custom-policy target.

## 2. Consumers switch to the target

- [ ] 2.1 Switch `examples/app/ex_app_quickstart.cpp` and `examples/app/ex_app_phm_heartbeat.cpp` from including the wrapper to linking `nexigen::app::definitions` in their `CMakeLists.txt`; verify both build and produce identical output, and that neither includes a `.cpp`.
- [ ] 2.2 Switch `tests/packaging/consumer/custom_policy.cpp` and its `CMakeLists.txt` to the target; verify `tests/packaging/smoke_test.sh` builds and runs the custom-policy consumer against the installed prefix.

## 3. Delete the wrapper and retire the public implementation header

- [ ] 3.1 Delete `include/nexigen/app/application_impl_definitions.hpp`, move `application_impl.hpp` back to `include/nexigen/app/detail/application_impl.hpp`, and make the definitions unit include the detail path; verify the full suite builds and a repository-wide search for `application_impl_definitions` finds only the changelog and the ADR.
- [ ] 3.2 Move `application_impl.hpp` from the app public file set to a definitions-support file set that is installed but not counted as public; verify the installed public header count drops by one and `tests/packaging/public_headers` still passes.
- [ ] 3.3 Extend the static gate (in `cmake/check_layering.py` or `cmake/check_header_prints.py`) to fail when a header under `include/` includes a `.cpp`, `.cc` or `.c` file; verify it fails on a fixture and passes on the tree.

## 4. Record and close

- [ ] 4.1 Write the ADR (next free number after the `public-surface-consolidation` ADR if that lands first) covering: interface sources as the delivery mechanism, the definitions-support file set, the wrapper deletion while unreleased, and the header-includes-source rule; verify the ADR names the gate so the traceability check accepts it.
- [ ] 4.2 Update `CHANGELOG.md` (replacement for the wrapper, the new target, the moved install path) and `docs/agents/architecture-rules.md` (never include a source from a header; deliver template definitions as a target); verify the vocabulary check passes.
- [ ] 4.3 Run `openspec validate custom-policy-definitions --strict`, `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier coverage` and `tests/packaging/smoke_test.sh`; measure the custom-policy example compile time before/after and record it in the ADR (expected: unchanged, same content compiled as a named source).

## Workflow follow-up

- Archive the change after review (`openspec archive custom-policy-definitions`); archiving syncs the modified `app/compile-surface` requirement.
- Decide the policy-erased facade question with the next round of measurements.
