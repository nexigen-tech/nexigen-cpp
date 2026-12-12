# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "All trees" means
`build-verify` (Debug), `build-release-com`, `build-asan-com`, `build-tsan-com`,
`build-verify-clang`, and one `NEXIGEN_ENABLE_COM=OFF` tree. The packaging smoke test and the
application examples are the acceptance tests.

## 1. The definitions header

- [x] 1.1 Move the member definitions from `src/app/application.cpp` into `include/nexigen/app/detail/application_impl_definitions.hpp` and make `application.cpp` include that header; verify the four built-in units build and a program using a custom policy that includes the header compiles and links.
- [x] 1.2 Move `include/nexigen/app/application_impl.hpp` back to `include/nexigen/app/detail/application_impl.hpp` and point the definitions header at the detail path; verify the full suite builds.
- [x] 1.3 List both headers as internal sources of `nexigen_app` (not in the public `FILE_SET HEADERS`) and install them explicitly under the include directory; verify `cmake --install` places both, no `.cpp` remains under `<prefix>/include/`, and the installed public header count drops (two headers leave the public set, two enter definitions support).

## 2. Consumers switch to the definitions header

- [x] 2.1 Switch `examples/app/ex_app_quickstart.cpp` and `examples/app/ex_app_phm_heartbeat.cpp` from the wrapper to `nexigen/app/detail/application_impl_definitions.hpp`; verify both build and produce identical output, and that neither includes a `.cpp`.
- [x] 2.2 Switch `tests/packaging/consumer/custom_policy.cpp` to the definitions header; verify `tests/packaging/smoke_test.sh` builds and runs the custom-policy consumer against the installed prefix.

## 3. Delete the wrapper, retire the public implementation header, gate the rule

- [x] 3.1 Delete `include/nexigen/app/application_impl_definitions.hpp`; verify a repository-wide search for `application_impl_definitions` finds only the changelog and the ADR (and the new definitions header name), and the full suite still builds.
- [x] 3.2 Extend `cmake/check_header_prints.py` to fail when a header under `include/` includes a `.cpp`, `.cc` or `.c` file; verify it fails on a fixture (self-test) and passes on the tree.
- [x] 3.3 Update `tests/packaging/smoke_test.sh` and `tests/packaging/public_headers` for the definitions-support exception (the two `app/detail/` headers are installed and excluded from the public glob/count; no other `detail/` path and no `.cpp` under `include/`); update the `tests/app/compile_surface` negative probe wording to the header rule and verify its CTest inversion still passes.

## 4. Record and close

- [x] 4.1 Write the ADR (next free number after `0021-shim-retirement.md`) covering: why `INTERFACE` sources cannot deliver template definitions, the definitions-support header and its internal-source/install treatment, the wrapper deletion while unreleased, the packaging exception, and the header-includes-source rule; verify the ADR names the gate so the traceability check accepts it.
- [x] 4.2 Update `CHANGELOG.md` (replacement for the wrapper, the definitions header, the removed `.cpp` install, the definitions-support install exception) and `docs/agents/architecture-rules.md` (never include a source from a header; deliver template definitions as a definitions-support header); verify the vocabulary check passes.
- [x] 4.3 Run `openspec validate custom-policy-definitions --strict`, `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier coverage` and `tests/packaging/smoke_test.sh`; measure the custom-policy example compile time before/after and record it in the ADR (expected: unchanged, same content included from a header).

## Workflow follow-up

- Archive the change after review (`openspec archive custom-policy-definitions`); archiving syncs the modified `app/compile-surface` and `packaging` requirements.
- Decide the policy-erased facade question with the next round of measurements.
