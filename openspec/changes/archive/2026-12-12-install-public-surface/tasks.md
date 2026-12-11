# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "All trees" means
`build-verify` (Debug), `build-release-com`, `build-asan-com`, `build-tsan-com`,
`build-verify-clang`, and one `NEXIGEN_ENABLE_COM=OFF` tree. The packaging smoke test and
the C++ suites are the behavior oracle.

## 1. Gate and baseline

- [x] 1.1 Implement `cmake/check_detail_privacy.py` (public header under `nexigen/<module>/` may not include `nexigen/<module>/detail/`; reuse the include scanner and date logic of `check_layering.py`; `--report` mode lists the pairs) with a self-test for the four scenarios of `quality/detail-privacy`; verify the self-test passes.
- [x] 1.2 Generate `cmake/detail-api-baseline.tsv` from the current tree (expected 118 include pairs across 54 public headers, split `com` 15, `metrics` 9, `logging` 8, `tracing` 8, `chrono` 4, `hw` 3, `synchro` 3, `app` 2, `core` 1, `exec` 1), deadline 2027-03-31, one reason per row; verify the gate passes and fails when a row is deleted or a new include is added.
- [x] 1.3 Wire the gate into `scripts/run-quality-gates.sh`, CI, and CTest (`nexigen_detail_privacy_gate`, `..._selftest`); verify the runner prints the gate line and the test reports skipped without Python.
- [x] 1.4 Document the gate in `docs/agents/quality-gates.md` and add the rule to `docs/agents/architecture-rules.md` (`detail/` is private to the module and to the package); verify both pages name the script and the baseline.

## 2. Migration, module by module

- [x] 2.1 Pilot `metrics` (9 headers): apply the `design.md` D2 rule per case (`metrics/meter.hpp` layout member: opaque or promote), delete the rows and verify the metrics suite, the closure budget and all trees are green.
- [x] 2.2 `com` (15 headers): migrate with the same rules, delete the rows; verify the COM trees, the CAN end-to-end tests and the contracts golden test pass.
- [x] 2.3 `logging` and `tracing` (8 headers each): migrate, delete the rows; verify the producer allocation-trap, latency and tracing suites pass unchanged.
- [x] 2.4 `chrono` (4 headers), `hw` and `synchro` (3 each), `app` (2), `core` and `exec` (1 each): migrate, delete the rows; verify all trees and the full `ctest` are green.
- [x] 2.5 Verify `cmake/detail-api-baseline.tsv` contains only its comment header (column header and `# ceiling`) and that adding any row back fails the check.

## 3. Public surface and install

- [x] 3.1 Switched to the public file sets where `module-surface` has landed, or `install(DIRECTORY ... PATTERN "detail" EXCLUDE)` as the interim rule; exclude a module's `detail/` only after its rows are gone; verify the installed tree contains no `detail/` path and its header count equals the non-detail header count in the source tree.
- [x] 3.2 Add the self-containment check to `tests/packaging/public_headers`: generate one translation unit per installed public header from the install manifest, compile each against the installed prefix in `smoke_test.sh`, and verify all compile; verify the test fails when one installed header is removed from the install set or loses an include.
- [x] 3.3 Update the packaging spec delta's scenarios as tests (`detail` absent, count equality, per-header compile) and verify they run in `smoke_test.sh` for both a COM and a non-COM build.

## 4. Record and close

- [x] 4.1 Write the ADR (next free number; 0020 unless earlier changes shift) covering: installed public set as the contract, `detail/` privacy in the package, the rule per migration case, the informational deprecation and the release-note requirement; verify the ADR names the gate so the traceability check accepts it.
- [x] 4.2 Add the release-note entry listing the removed `detail/` paths and the promoted headers; verify it matches the migration diff.
- [x] 4.3 Update `GLOSSARY.md` / `GLOSSARY_RUS.md` (public header, detail header, package surface) and run `cmake/check_vocabulary.py`; verify it passes.
- [x] 4.4 Run `openspec validate install-public-surface --strict`, `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier coverage` and `tests/packaging/smoke_test.sh`; verify all green, the coverage floors hold and the closure budget did not grow.

## Workflow follow-up

- Archive the change after review (`openspec archive install-public-surface`). The delta specs are already synced into `openspec/specs/`; archiving re-runs the sync idempotently.
- Announce the installed-surface change in the release notes one release before the headers actually disappear if the exclusion is deferred across releases.
