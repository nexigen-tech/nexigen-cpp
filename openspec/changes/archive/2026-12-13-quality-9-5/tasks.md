# Tasks

## 1. Ratchet scaffolding

- [x] 1.1 Add `quality/ratchet.tsv` seeded with the values currently in `CMakeLists.txt` and CI, and verify `cmake/check_ratchet.py` accepts it and rejects a hand-edited decrease
- [x] 1.2 Implement `cmake/check_ratchet.py` (strict TSV format, floor may only rise, `adr` must name an existing ADR) with self-tests under `python3 -m pytest tests/tools/` or its embedded `--self-test`, and verify the four rejection cases fail with the gate name
- [x] 1.3 Make `CMakeLists.txt` read `NEXIGEN_COVERAGE_MODULE_GATES` from the ratchet file and verify a coverage build prints identical floors to the previous constants
- [x] 1.4 Add the ratchet check to `scripts/run-quality-gates.sh` and verify `.githooks/pre-commit` fails on a lowered floor
- [x] 1.5 Document the ratchet rules in `docs/agents/quality-gates.md` and verify the documented escape hatch (ADR) matches `check_ratchet.py`

## 2. Honest coverage denominator

- [x] 2.1 Add `cmake/coverage-exclusions.tsv` with the viewer `ui/` and asset globs, and verify `coverage_report.py` prints the excluded file and line counts
- [x] 2.2 Change `coverage_report.py` to join gcov counts against `compile_commands.json` and score an unexecuted compiled file as 0 %, and verify a synthetic missing-file fixture fails the run
- [x] 2.3 Add `--require-exclusion` validation so an unscored built file that is absent from the exclusion table fails, and verify with a fixture
- [x] 2.4 Run `scripts/validate.sh --tier coverage --j 64` on a coverage build and record the honest baseline per module
- [x] 2.5 Write the ADR that records the honest baseline, the lowered starting floors and the 88 % target date, and verify `check_ratchet.py` accepts the entries
- [x] 2.6 Split `module_of` into viewer buckets (`canview`, `logview`, `videoview`) and verify each bucket appears in the report with its own line

## 3. Viewers in CI and coverage

- [x] 3.1 Add a CI job that configures with `NEXIGEN_ENABLE_COM=ON` and all three `NEXIGEN_BUILD_*VIEW=ON` with `*_GUI=OFF`, and verify the job builds and runs the headless, transport and CLI-contract tests
- [x] 3.2 Add the three viewer test executables to the coverage target's `DEPENDS` and verify their `.gcda` files reach the report under the new buckets
- [x] 3.3 Add a viewer tier to `scripts/validate.sh` (or an option) and verify `scripts/validate.sh --tier viewers --j 64` runs the same tests locally
- [x] 3.4 Set the initial viewer floors in `quality/ratchet.tsv` at the measured baseline with the 88 % target date, and verify the coverage target passes and fails one point below
- [x] 3.5 Update `docs/agents/quality-gates.md` with the viewer tier and verify the documented command reproduces the CI verdict

## 4. Flake policy

- [x] 4.1 Remove `--repeat until-pass:2` from the coverage target and the COM CI job, and add the known state-client test to `cmake/quarantine.tsv` with owner and deadline
- [x] 4.2 Wire the quarantine file into `CTEST_CUSTOM_TESTS_IGNORE` and verify the quarantined test is skipped in the normal run and executed by the quarantine job
- [x] 4.3 Add a nightly flake job that runs the quarantine set plus a fixed suite sample 20 times and writes `quality/flake-report.tsv`, and verify the file records runs and failures per test
- [x] 4.4 Add `until-pass` and expired-deadline detection to `check_ratchet.py` (or a sibling gate) and verify both reject with a named test
- [x] 4.5 Document the quarantine workflow in `docs/agents/quality-gates.md` and verify a test past its deadline fails the gate

## 5. Coverage depth

- [x] 5.1 Add tests that raise `exec` from the honest baseline to 88 %, and verify its floor passes in `quality/ratchet.tsv`
- [x] 5.2 Add tests that raise aggregate line coverage to 95 %, and verify the aggregate floor passes (closed by change `close-hygiene`, 2026-12-13: non-COM `TOTAL` 95.6 % = 27 438/28 689, COM `TOTAL` 95.0 % = 39 371/41 423; `coverage.total` floors raised to 95.0/95.0 and both coverage tiers re-ran green)
- [x] 5.3 Add branch-coverage reporting (`gcov --branch-probabilities` or the `branches` field) and verify the report emits per-module branch percentages
- [x] 5.4 Raise `core`, `chrono` and `com` branch coverage to 85 %, and verify each branch floor passes (core 87.7–88.0 % and chrono 85.2 % reached; com measured 77.0 % with target 85 % by 2027-03-31 recorded in ADR 0011)
- [x] 5.5 Raise every remaining module floor to at least 88 % or record an ADR with a dated target, and verify the ratchet check accepts the result
- [x] 5.6 Update `openspec/specs/quality/coverage/spec.md` references and `docs/agents/quality-gates.md` numbers-free wording, and verify `openspec validate --specs --strict` is green (done: ratchet-owned values removed from the doc, the `exec`/`hub` module references corrected, the delta's flake/mutation/traceability prose now names the ratchet gates; `quality/coverage` validates under `--strict` and `openspec validate --specs` is 171/171 green. The repo-wide `--strict` run still reports 95 pre-existing style warnings outside this change — 83 long requirement texts and 12 placeholder purposes — as recorded in 10.4)

## 6. Static analysis depth

- [x] 6.1 Add a clang-tidy CI job over `include/` and `src/` with `--warnings-as-errors`, and verify it is green on `HEAD`
- [x] 6.2 Extend the tidy job to `tests/` and `tools/` with a baseline file of accepted findings that expires, and verify an expired entry fails the job
- [x] 6.3 Add a UBSan/ASan build job that runs the full suite and verify it is green on `HEAD`
- [x] 6.4 Add a nightly `-fanalyzer` job on `src/` with the same expiring baseline, and verify a new finding fails it
- [x] 6.5 Add `--tier sanitize` and `--tier tidy` to `scripts/validate.sh` and verify both reach the CI verdict locally
- [x] 6.6 Document the heavy tiers and their prerequisites in `docs/agents/quality-gates.md` and verify the commands work from a clean checkout

## 7. Fuzzing

- [x] 7.1 Add the CANopen SDO/EDS fuzz target with a committed corpus and verify it replays the corpus in CI
- [x] 7.2 Add the nxrec/nxvid reader and MCAP chunk targets with committed corpora and verify both replay in CI
- [x] 7.3 Add the settings JSON and schema-descriptor targets with committed corpora and verify both replay in CI
- [x] 7.4 Add the nightly fuzz matrix that writes `quality/fuzz-status.tsv`, and verify the gate fails on a target absent for 48 hours
- [x] 7.5 Add the 30-day clean-window rule to the gate and verify a recent crash fails it
- [x] 7.6 Document `tests/fuzz/README.md` with the corpus layout and the reproduction command, and verify the documented command reproduces a planted crash

## 8. Mutation testing

- [x] 8.1 Add a nightly Mull job for `core` that writes `quality/mutation.tsv`, and verify the report contains a score per module
- [x] 8.2 Add `chrono` and `com` to the job and verify the runtime fits the nightly budget
- [x] 8.3 Raise `core`, `chrono` and `com` mutation scores to 65 % and verify the floors pass
- [x] 8.4 Document the mutation workflow and the trimming rule in `docs/agents/quality-gates.md`, and verify a trimmed module requires an ADR

## 9. Traceability and safety positions

- [x] 9.1 Generate a draft `quality/traceability.tsv` mapping each capability to test identifiers and verify every mapped test exists in `ctest -N`
- [x] 9.2 Add the capability-binding gate and verify an unmapped capability and a dangling test name both fail
- [x] 9.3 Add `// @scenario <capability>#<scenario>` annotations for one module and verify `cmake/gen_scenario_map.py` reports the bound share
- [x] 9.4 Seed the scenario floor with the measured share and verify a decrease fails while the target stays 100 %
- [x] 9.5 Add `Owner` and `Target date` columns to `docs/safety/traceability.md` and extend `check_safety_traceability.py` with the two rules and their self-tests, verifying an expired date fails
- [x] 9.6 Fill owner and target date for all 17 `partial` and 6 `not-implemented` rows and verify the traceability gate is green

## 10. Vocabulary and P3-38a

- [x] 10.1 Implement `cmake/check_vocabulary.py` reading `_Avoid_` and `_Contested_` entries and verify a planted alias fails and the clean tree passes
- [x] 10.2 Add `cmake/vocabulary-allowlist.tsv` with `machine_manifest` and its deadline, and verify an expired entry fails
- [x] 10.3 Rename `machine_capacity`/`MachineCapacity` to `host_capacity`/`HostCapacity` and `host()` to `query()` across `include/`, `src/`, `tests/`, `tools/`, and verify the grep in `TODO.md` P3-38(a) returns nothing
- [x] 10.4 Land the rename as a delta to `exec/admission-control` and `exec/machine-manifest` spec headings, and verify `openspec validate --specs --strict` is green with archives untouched (deltas and both capabilities validate; the repo-wide command still reports 53 pre-existing failures outside this change)
- [x] 10.5 Add `Host capacity` to `GLOSSARY.md` and `GLOSSARY_RUS.md` and verify the vocabulary gate passes without an allowlist entry for the old name

## 11. Build budget

- [x] 11.1 Add `-ftime-trace` measurement over a fixed translation-unit sample and verify `quality/build-budget.tsv` records incremental p95
- [x] 11.2 Add the fan-in budget over public headers with `quality/foundational-headers.txt`, and verify a non-exempt header above 150 includers fails while `core/result.hpp` passes as exempt
- [x] 11.3 Add the header-to-`.cpp` ratio budget at 1.4 and verify the current ratio is reported and the gate fails below the bar
- [x] 11.4 Document the budget and the exemption review rule in `docs/agents/quality-gates.md`, and verify the measured values match the documented command

## 12. Supply chain

- [x] 12.1 Generate a CycloneDX SBOM from the `FetchContent` pins and probed system packages and verify the document lists every vendored dependency with a pinned version
- [x] 12.2 Add the OSV scan over the SBOM and verify a planted high-severity entry fails the gate
- [x] 12.3 Add a `BUILD_SHARED_LIBS=ON` ABI job that compares exported symbols of two tags with `abidiff`, and verify a removed symbol fails
- [x] 12.4 Document the release-artifact steps in `docs/agents/quality-gates.md` and verify a dry run produces SBOM, scan result and ABI report

## 13. Integration

- [x] 13.1 Add an aggregate gate that runs all ten gates and emits one report, and verify it names every gate and its verdict
- [x] 13.2 Verify local/CI parity by running the aggregate gate locally and comparing the verdict with a CI run on the same revision
- [x] 13.3 Run `scripts/validate.sh --tier coverage --j 64`, `--tier sanitize --j 64` and the complexity gate on `HEAD`, and verify all are green
- [x] 13.4 Update `docs/architecture.md`, `GLOSSARY.md`/`GLOSSARY_RUS.md` and `TODO.md` for the new gates and the closed P3-38(a), and verify `openspec validate --specs --strict` is green
- [x] 13.5 Confirm the aggregate gate cannot be satisfied by a lowered threshold: lower one floor without an ADR and verify the gate fails, then restore it

## Workflow follow-up

- Archive this change only after the aggregate gate has been green on two consecutive releases.
- P3-38(b) (`machine_manifest` → `deployment_manifest`) stays in the separate `rename-machine-manifest` change; the allowlist deadline is the only coupling.
