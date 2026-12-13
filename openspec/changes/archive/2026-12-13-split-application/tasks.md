# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "All trees" means
`build-verify` (Debug), `build-release-com`, `build-asan-com`, `build-tsan-com`,
`build-verify-clang`, and one `NEXIGEN_ENABLE_COM=OFF` tree. The `app` suite, the
application examples and the packaging smoke test are the behavior oracle.

Proposed acceptance thresholds come from the measured prototype in `design.md`: facade
standalone ≤ 50 % of before, closure ≤ 50, `can_client.hpp` closure ≤ 80.

## 1. Baseline and prototype record

- [x] 1.1 Re-run the prototype method from `design.md` (copy `include/` to a scratch tree, replace `application.hpp` with a declaration-only facade, replay the same commands) and record in `docs/adr/0018-application-compile-surface.md`: facade standalone, `can_client.hpp` standalone, closure counts, two example TUs, one tool TU, `console_policy.hpp`; verify every row names compiler, flags and date, that the measured ratios are at least as good as the prototype's (or within ±10 % on the reference host), and that the closure counts match the gate.
- [x] 1.2 Commit the prototype as a fixture so the claim is reproducible: `tests/app/compile_surface/declaration_only.hpp` (the prototype header) plus a `CMake` `OBJECT` target that compiles one TU against it with the library flags; verify it builds and its dependency file lists ≤ 60 project headers.

## 2. Extraction without behavior change

- [x] 2.1 Move the current bodies and members verbatim into `include/nexigen/app/detail/application_impl.hpp` and make `application.hpp` include it (temporary umbrella); verify all trees build, `ctest -R "app|can"` passes and the examples produce identical output.
- [x] 2.2 Add the behavior guard (`tests/app/compile_surface/behaviour_guard_test.cpp`: supervision established before `run`, time-base mode selection, identity validation) and verify it passes on the extracted-but-not-yet-split header, so group 3 has an oracle.

## 3. Declaration surface and explicit instantiation

- [x] 3.1 Forward-declare the pointer-returned types (`metrics::Counter`, `Gauge`, `Histogram`, `com::Node`, `com::EventProducer<T>`), replace the members with `std::unique_ptr<detail::ApplicationImpl<Policy>>`, and declare every method; verify the declaration-only fixture compiles, the facade's closure is ≤ 50 and `can_client.hpp`'s is ≤ 80 (`cmake/check_header_closure.py --report`), and all trees build.
- [x] 3.2 Define the destructor and the non-template pieces in `src/app/application.cpp` and add `src/app/application_{console,file,iceoryx2,null}.cpp` with one explicit instantiation each; verify each built-in policy has exactly one instantiation, all trees link, and `nm` shows no facade definitions in a consumer object file.
- [x] 3.3 Add the `extern template` declarations to the public header and verify a program using `Application<ConsolePolicy>` links while its own object file has no facade member definitions.
- [x] 3.4 Include the definitions wrapper (`detail/application_impl_definitions.hpp`) in the examples with custom policies (`SimplePolicy`, `Iceoryx2Policy` tags), verify they build and run, and document the escape hatch in the header and the ADR.

## 4. No printing from library headers

- [x] 4.1 Replace the 17 `fprintf(stderr, ...)` sites with `ApplicationCreateError` text and `core::SettingsDiagnostic` entries; verify `include/nexigen/` has no `fprintf`/`printf`/`puts`/`std::cerr` match and that each tool still prints the same user-visible message.
- [x] 4.2 Add the failed-bootstrap test asserting the diagnostic carries the same text and that the library writes nothing to `stderr`; verify it fails if a `fprintf` is reintroduced.

## 5. Budget, re-measure and close

- [x] 5.1 Implement `cmake/check_header_closure.py` and `cmake/header-closure-budget.tsv` (rows `app/application.hpp` ≤ 50, `hw/can/com/can_client.hpp` ≤ 80), wire it into `scripts/run-quality-gates.sh`, CI and CTest with a self-test; verify it passes and fails when a listed header's closure grows by one.
- [x] 5.2 Re-run the group 1 measurements and record before/after in the ADR, including the honest measured range (standalone facade and adapter inclusion drop ~80 %, in-tree consumer TUs 0–18 % depending on policy); verify the ADR names the gate so the traceability check accepts it.
- [x] 5.3 Update `docs/agents/architecture-rules.md` (new rule: a public facade declares and does not define; rule 7.2 becomes mechanical for the budgeted headers) and `docs/agents/quality-gates.md` (new gate row); verify both pages name the script and the budget file.
- [x] 5.4 Run `openspec validate split-application --strict`, `scripts/run-quality-gates.sh` and `scripts/validate.sh --tier coverage`; verify all green, the coverage floors hold, and `tests/packaging/smoke_test.sh` passes for both a built-in-policy consumer and a custom-policy consumer.

## Workflow follow-up

- Archive the change after review (`openspec archive split-application`); archiving syncs `app/compile-surface` into `openspec/specs/`.
- Measure `TelemetryCore<Policy>` (closure 130) with the same prototype method and decide whether it follows this pattern.
