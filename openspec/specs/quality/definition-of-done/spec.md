# quality/definition-of-done Specification

## Purpose
Defines the quality bar a nexigen release must clear: twelve named gates, the rule
that no gate is lowered without an ADR, and the verification depth, traceability,
build-budget and supply-chain checks that make the bar enforceable rather than
aspirational.

## Requirements

### Requirement: The release bar is twelve named gates

A release SHALL claim the quality bar only when all twelve gates are green on `HEAD`: coverage, measurement, flake, static-depth, fuzzing, mutation, latency, traceability, safety, maintainability, header-cost, and supply-chain. The gates SHALL be runnable as one command and each SHALL name its owner.

#### Scenario: All gates green

- **WHEN** every gate exits zero on `HEAD`
- **THEN** the release may claim the bar and the gate report lists twelve green gates

#### Scenario: One gate red

- **WHEN** any gate exits non-zero
- **THEN** the bar is not met and the failing gate is named in the report

### Requirement: Gates are not lowered without a decision record

Every gate threshold SHALL be declared in one machine-readable place. Lowering a
threshold SHALL require an accepted ADR; a lower value without one SHALL fail the
gate.

#### Scenario: Silent lowering is rejected

- **WHEN** a threshold is reduced without a matching ADR
- **THEN** the ratchet check exits non-zero and names the threshold and both values

#### Scenario: Recorded decision is accepted

- **WHEN** an accepted ADR records the new threshold and its rationale
- **THEN** the ratchet check accepts the value

### Requirement: Local and CI verdicts agree

Every gate SHALL use the single machine-readable ratchet/configuration source so local and CI verdicts agree. No threshold SHALL be duplicated in local build files and CI; a parity/duplicate guard SHALL fail naming the gate and value when drift is introduced.

#### Scenario: Parity holds

- **WHEN** the shared runner is executed on a clean tree
- **THEN** it reaches the same verdict as CI for every gate through the shared configuration and runner wiring

#### Scenario: Drift is rejected

- **WHEN** a threshold in local configuration differs from or duplicates the CI configuration
- **THEN** the parity guard exits non-zero and names the gate and value

### Requirement: Flaky tests are quarantined, not retried

No gate SHALL retry a failing test to obtain a pass. A test observed failing intermittently SHALL be listed in a quarantine file with an owner and a deadline, and the measured flake rate SHALL stay at or below the `flake.rate` ceiling recorded in the quality ratchet.

#### Scenario: Retry masking is rejected

- **WHEN** a gate command contains a repeat-until-pass retry
- **THEN** the gate check exits non-zero

#### Scenario: Expired quarantine is rejected

- **WHEN** a quarantined test is past its deadline
- **THEN** the gate exits non-zero and names the test and its owner

#### Scenario: Flake-rate ceiling

- **WHEN** the measured flake rate exceeds the `flake.rate` ceiling
- **THEN** the gate exits non-zero; a rate equal to the ceiling passes

### Requirement: Static analysis covers the maintained tree

clang-tidy SHALL analyze `include/`, `src/`, `tests/` and `tools/`, and UBSan and
GCC `-fanalyzer` SHALL run in a nightly job. Any finding SHALL fail the gate.

#### Scenario: A finding fails the gate

- **WHEN** a file in any maintained directory violates a configured check
- **THEN** the gate exits non-zero and names the file, line and check

#### Scenario: Nightly sanitizer finding fails

- **WHEN** a nightly UBSan or `-fanalyzer` run reports a finding
- **THEN** the gate exits non-zero and names the translation unit

#### Scenario: Clean tree passes

- **WHEN** every configured check reports no finding
- **THEN** the gate exits zero

### Requirement: Fuzzing covers parser and wire-format surfaces

Five fuzz targets SHALL exist: CANopen SDO/EDS, the nxrec/nxvid reader, MCAP
chunk decoding, settings JSON and schema descriptors. Each SHALL ship a
committed corpus and SHALL remain crash-free for 30 days.

#### Scenario: Every target runs

- **WHEN** the fuzz matrix executes
- **THEN** all five targets build and replay their committed corpora

#### Scenario: A crash fails the gate

- **WHEN** a target crashes or reports a sanitizer error
- **THEN** the gate exits non-zero and names the target

#### Scenario: Thirty days clean satisfies the bar

- **WHEN** a target has recorded no crash for 30 days
- **THEN** that target satisfies its part of the bar

### Requirement: Mutation score is measured on the critical modules

Mutation testing SHALL run on `core`, `chrono` and `com`, and each module SHALL
meet its `mutation.score` floor in the quality ratchet. A lower score SHALL fail
the gate.

#### Scenario: Low score is rejected

- **WHEN** a module scores below its `mutation.score` floor
- **THEN** the gate exits non-zero and names the module and its score

#### Scenario: All modules meet the floor

- **WHEN** all three modules meet their `mutation.score` floors
- **THEN** the gate exits zero

### Requirement: Capabilities are bound to tests and scenario binding ratchets

Generated matrix SHALL map every capability to an existing test and fail on unmapped or dangling tests. Each capability SHALL carry one risk tier and shrink-only floor in `quality/traceability-risk.tsv`. Binding SHALL be reported globally, per module and per tier. Critical targets 100 %; incomplete standard and low reject 100 %, while a fully bound closed standard tier may record it (ADR 0146). Duplicate Scenario headings SHALL fail.

#### Scenario: Unmapped capability fails

- **WHEN** a maintained capability has no test identifier
- **THEN** the gate exits non-zero and names the capability

#### Scenario: Dangling test identifier fails

- **WHEN** a binding names a test that is absent from the registered test list
- **THEN** the gate exits non-zero and names the capability and the test

#### Scenario: Scenario share falls

- **WHEN** the bound share of scenarios is lower than the recorded floor
- **THEN** the gate exits non-zero and reports both values

#### Scenario: Declared target is reached

- **WHEN** every scenario carries a binding
- **THEN** the gate exits zero and every capability records its full bound share in the scenario map

#### Scenario: Critical capability misses a scenario

- **WHEN** a critical capability has an unbound scenario at or after its target date
- **THEN** the scenario-map gate exits non-zero naming the capability, bound share and unbound count

#### Scenario: Per-module staged floor falls

- **WHEN** a module's bound scenario share falls below its traceability.scenario row
- **THEN** the gate exits non-zero naming the module, measured share and floor

#### Scenario: Duplicate scenario heading fails

- **WHEN** a capability spec contains two `Scenario:` headings with the same title
- **THEN** the scenario-map gate exits non-zero naming the capability, heading and occurrence count

#### Scenario: Missing risk tier fails

- **WHEN** a capability spec has no row in `quality/traceability-risk.tsv`
- **THEN** the scenario-map gate exits non-zero naming the capability

#### Scenario: Unknown risk tier fails

- **WHEN** a risk row names a tier outside `critical`, `standard` or `low`
- **THEN** the scenario-map gate exits non-zero naming the capability and tier

#### Scenario: Stale risk row fails

- **WHEN** a risk row names a capability absent from the capability specs
- **THEN** the scenario-map gate exits non-zero naming the capability

#### Scenario: Per-capability floor falls

- **WHEN** a capability's bound scenario share falls below its registered floor
- **THEN** the scenario-map gate exits non-zero naming the capability, measured share and floor

#### Scenario: Dated target is missed

- **WHEN** a tier target with a target date has passed while the measured share is below the target
- **THEN** the scenario-map gate exits non-zero naming the scope, measured share, target and date

#### Scenario: Standard or low tier cannot target 100%

- **WHEN** an incomplete `tier:standard` or any `tier:low` ratchet row carries a 100 % target
- **THEN** the scenario-map gate exits non-zero naming the tier and target, while a genuinely closed `tier:standard` with every capability fully bound at floor 100.0 may record target 100 % and pass

### Requirement: Safety positions are honest and dated

The safety-traceability gate SHALL be green, and every `partial` row SHALL carry
an owner and a target date or an accepted deviation, as defined by
`quality/safety-traceability`.

#### Scenario: Safety gate red

- **WHEN** the safety-traceability gate exits non-zero
- **THEN** the release bar is not met

#### Scenario: Safety gate green

- **WHEN** the safety-traceability gate exits zero
- **THEN** this gate is satisfied

### Requirement: Maintainability and vocabulary budgets are enforced

The fan-in of every public header outside the declared foundational set SHALL stay at or below 150, the header-to-`.cpp` ratio SHALL stay within the recorded shrink-only ceiling in `quality/build-budget.tsv` with no dated target, cyclomatic complexity SHALL stay at or below 15, and no term SHALL carry more than one meaning across modules without a glossary entry that disambiguates it.

#### Scenario: Fan-in ceiling

- **WHEN** a public header outside the foundational set is included by more than 150 maintained files
- **THEN** the budget gate exits non-zero and names the header

#### Scenario: Foundational set is capped

- **WHEN** the foundational header list grows beyond eight entries or an entry loses its reason
- **THEN** the budget gate exits non-zero

#### Scenario: Header-ratio ceiling

- **WHEN** the header-to-`.cpp` ratio exceeds the recorded `header_ratio` ceiling
- **THEN** the budget gate exits non-zero and reports both counts and the ceiling

#### Scenario: Overloaded term without a glossary entry

- **WHEN** a maintained symbol reuses a contested term the glossary marks as avoided
- **THEN** the vocabulary gate exits non-zero and names the symbol and the glossary entry

### Requirement: Supply chain artifacts are gated

The release pipeline SHALL produce a CycloneDX SBOM, scan dependencies with OSV
and compare exported symbols across releases. A high-severity vulnerability or an
ABI break SHALL fail the gate.

#### Scenario: SBOM is produced

- **WHEN** a release artifact is built
- **THEN** a CycloneDX SBOM is emitted alongside it

#### Scenario: High-severity finding fails

- **WHEN** the OSV scan reports a high-severity vulnerability
- **THEN** the gate exits non-zero and names the component

#### Scenario: ABI break fails

- **WHEN** the symbol comparison reports a removed or changed exported symbol
- **THEN** the gate exits non-zero and names the symbol

### Requirement: Quarantine re-admission requires a clean 1,000-run loop

A quarantined test SHALL be removed from `cmake/quarantine.tsv` only after its root cause is
fixed and it has completed 1,000 consecutive clean runs on a quiet host, recorded in that
change; the row SHALL be removed in the same change. A quarantine file with only its header
(zero rows) SHALL be valid and SHALL cause no tests to be ignored.

#### Scenario: Re-admission requires a fixed test and clean loop

- **WHEN** a quarantined test is removed from `cmake/quarantine.tsv`
- **THEN** its cause is fixed, 1,000 consecutive clean runs are recorded in the change, and
  the normal test run no longer ignores it

#### Scenario: An empty quarantine table is valid

- **WHEN** `cmake/quarantine.tsv` contains only its header and no test rows
- **THEN** `cmake/check_flake_policy.py` passes and CMake generates an empty ignore list
  without ignoring any test

### Requirement: Full test matrix runs sequentially and records complete results

The verification matrix SHALL cover eight cells: Debug, Release (native architecture and LTO with strict latency gates), TSan and ASan/UBSan, each with COM on and off. Each cell SHALL configure its declared flags, build and run 100% of registered tests with `-j 64`, one cell at a time, and record its test totals and verdict; any failed build, failed test, zero-test run or missing cell SHALL fail the matrix.

#### Scenario: All eight cells run one at a time

- **WHEN** the full matrix runner executes
- **THEN** it configures, builds and tests all eight cells in manifest order with `-j 64`, and no two cells overlap

#### Scenario: Release uses production flags and latency gates

- **WHEN** the Release cells are configured
- **THEN** they use Release with native architecture, LTO and strict latency tests enabled

#### Scenario: Sanitizer cells use their CI settings

- **WHEN** the TSan and ASan/UBSan cells run
- **THEN** TSan uses RelWithDebInfo with `NEXIGEN_ENABLE_TSAN=ON`, ASan/UBSan uses Debug with `NEXIGEN_ENABLE_ASAN=ON` and abort/halt sanitizer options, and enabling both is rejected

#### Scenario: Failures and incomplete matrix are red

- **WHEN** any cell fails configure, build or test, reports zero tests, or the manifest omits a required cell
- **THEN** the runner exits non-zero and names the cell, and an absent build tree is never reported as a pass

#### Scenario: Evidence covers every cell

- **WHEN** the matrix passes for a change
- **THEN** the change records the commit, commands and per-cell passed/failed/skipped totals with wall time, and no cell is omitted or presented as passed when skipped

### Requirement: Local heavy validation runs sequentially and fails on missing trees

Local heavy validation SHALL run one configuration at a time: no script or documented local command SHALL launch Release, TSan, ASan, coverage or matrix configurations as background or concurrent jobs. `scripts/validate.sh` SHALL pass its configured job count (default 64) to every build and test command and SHALL fail instead of skipping a configured tree that is missing.

#### Scenario: CI tier is sequential

- **WHEN** `scripts/validate.sh --tier ci` runs its Release, ASan and TSan trees
- **THEN** each tree builds and tests before the next starts and no background job is launched

#### Scenario: Missing configured tree fails

- **WHEN** a tree expected by `scripts/validate.sh` does not exist
- **THEN** the tier exits non-zero and names the missing tree instead of reporting green

#### Scenario: Default parallelism is 64

- **WHEN** a local build or test runs without an explicit jobs override
- **THEN** `-j 64` is passed to `cmake --build` and `ctest`

### Requirement: COM builds use one documented RTTI mode and production code stays RTTI-free

RTTI SHALL follow the build mode: COM-free uses `-fno-exceptions -fno-rtti`; COM-enabled uses `-fno-exceptions -frtti` for every project TU via shared options, with no divergent override. Production sources in `include/`, `src/`, `tools/`, `examples/` and `benchmarks/` SHALL not use `dynamic_cast`, `typeid`, `<typeinfo>` or `std::type_info`; the gate names violations; tests opt in only for ABI pins.

#### Scenario: COM-free build enforces no RTTI

- **WHEN** a COM-free tree (`NEXIGEN_ENABLE_COM=OFF`) is configured
- **THEN** every project compile command carries `-fno-rtti` and none carries `-frtti`

#### Scenario: COM build uses one RTTI mode

- **WHEN** a COM-enabled tree (`NEXIGEN_ENABLE_COM=ON`) is configured
- **THEN** every project compile command carries `-frtti` and none carries `-fno-rtti`, while `-fno-exceptions` remains applied in both modes; the exception-enabled MCAP adapter mirrors the build mode

#### Scenario: Production code cannot use RTTI constructs

- **WHEN** a production source under `include/`, `src/`, `tools/`, `examples/` or `benchmarks/` contains `typeid`, `dynamic_cast`, `<typeinfo>` or `std::type_info` without an explicit opt-out
- **THEN** the RTTI policy gate exits non-zero and names the path and line

#### Scenario: Tests may opt in only for ABI pins

- **WHEN** a test source requires `typeid` for an iceoryx2 ABI pin or negative compile probe
- **THEN** the production-source gate does not scan tests and the test inherits the build-mode flag without a local target/source RTTI override

#### Scenario: Documentation and OpenSpec agree with the build

- **WHEN** `docs/architecture.md`, `docs/project-brief.md`, `docs/project-overview*.md`, `docs/agents/architecture-rules.md`, `README.md`, `docs/agents/quality-gates.md`, ADR 0048 and `openspec/config.yaml` are inspected
- **THEN** they consistently state COM-free `-fno-rtti`, COM-enabled `-frtti` for every TU with the iceoryx2/ABI reason, and the production-code prohibition

### Requirement: Build-budget ceilings are shrink-only against the committed baseline

`quality/build-budget.tsv` SHALL carry a per-row `adr` column and SHALL be compared with the committed baseline (`HEAD`, or an explicit `--baseline`/`--git-ref`). Raising a ceiling or target, or removing or extending a target date, SHALL fail unless the row names an existing `docs/adr/` record that mentions the metric; lowering ceilings and stale-ceiling checks SHALL remain enforced.

#### Scenario: Silent relaxation is rejected

- **WHEN** a build-budget ceiling or target is raised, or a target date is removed or moved later, relative to the baseline without the row naming an ADR
- **THEN** `cmake/check_build_budget.py` exits non-zero and names the metric and both values

#### Scenario: Recorded decision permits relaxation

- **WHEN** a build-budget row names an existing `docs/adr/` file that mentions the metric and that row relaxes a ceiling, target or target date
- **THEN** `cmake/check_build_budget.py` accepts the row

#### Scenario: Shrink-only and stale ceilings remain enforced

- **WHEN** a measured value exceeds the recorded ceiling or falls below that ceiling by more than its tolerance
- **THEN** `cmake/check_build_budget.py` exits non-zero and requires the ceiling to be lowered in the same change

### Requirement: Definitions-support headers are declared in one registry

`cmake/definitions-support.tsv` SHALL be the single declaration of installed `detail/` exceptions and allowed cross-module `detail/` includes. Rows SHALL name header, `both`/`com_only` COM mode, owner, ADR and reason; CMake install, layering gate, install-surface test and packaging smoke SHALL consume the registry instead of hardcoded lists. Invalid or missing rows SHALL fail, and installed detail files SHALL equal the allowed rows for the COM mode.

#### Scenario: One registry drives all consumers

- **WHEN** the install rules, layering gate, install-surface test and packaging smoke check definitions support
- **THEN** they all read `cmake/definitions-support.tsv` and no active tool keeps a second hardcoded support-header list

#### Scenario: Invalid registry fails fast

- **WHEN** the manifest is missing, malformed, has a duplicate row, an unknown `com_mode`, a missing header file, an owner mismatch or a missing ADR reference
- **THEN** the definitions-support gate and/or CMake configure/package checks fail and name the offending row or field

#### Scenario: Installed set follows the COM mode

- **WHEN** the package is installed COM-free or with COM enabled
- **THEN** exactly the `both` rows are installed in COM-free and all `both` plus `com_only` rows in COM, and any extra, missing or disallowed detail file fails the install checks

### Requirement: Test-cycle wall-time budgets are documented and report-only

The repository SHALL record report-only wall-time budgets for each canonical
matrix cell and each canonical coverage tier in `quality/test-cycle-budget.tsv`,
and a report-only check SHALL compare measured wall times against those budgets.
A budget overrun SHALL be reported with scope, measured seconds and budget, and
SHALL NOT fail a cell, tier, gate or release bar or be used as a timing
assertion.

#### Scenario: Budget overrun is reported without failing

- **WHEN** a passing matrix cell or coverage tier exceeds its documented wall-time budget
- **THEN** the report names the scope, measured seconds and budget, and the exit status remains green

#### Scenario: Budget report self-test validates the contract without a build

- **WHEN** the report-only check runs in self-test mode without a build tree
- **THEN** it validates the strict budget grammar, known scopes, positive budgets, missing-observation handling and non-failing overrun reporting

### Requirement: Test scheduling reserves exclusive execution for timing-sensitive tests

CTest `RUN_SERIAL TRUE` SHALL be assigned only through a reviewed helper and `quality/run-serial-allowlist.tsv` entry for tests requiring exclusive machine access (wall-clock, latency, affinity or timing isolation); other tests SHALL use `RESOURCE_LOCK` only. A compiler-free check SHALL reject raw `RUN_SERIAL` outside the helper, unlisted or stale exclusive tests and rows without a reason. Test names, counts, assertions, skips and timeouts SHALL stay unchanged.

#### Scenario: Exclusive scheduling is allowlisted

- **WHEN** the compiler-free scheduling policy check inspects the CMake test declarations and `quality/run-serial-allowlist.tsv`
- **THEN** every test assigned exclusive execution through the scheduling helper appears in the allowlist with a non-empty reason, every allowlist row names an existing registered test, and raw `RUN_SERIAL` assignments outside `cmake/TestScheduling.cmake` fail naming the offending file and test

#### Scenario: Mutual exclusion does not block unrelated tests

- **WHEN** a heavy e2e, smoke, CLI or example test only needs serialization against its heavy peers
- **THEN** it carries `RESOURCE_LOCK` without `RUN_SERIAL`, and CTest can run it concurrently with unrelated tests; per-test example working directories remain isolated and no test loses its resource lock before repeated parallel runs prove it safe

#### Scenario: Parallel suite preserves tests and timing contracts

- **WHEN** the full registered suite runs with `-j 64` in Debug, Release, TSan and ASan with COM on and off
- **THEN** test names, counts, assertions and existing named skips are unchanged, tests that assert timing, latency or affinity isolation retain exclusive execution, and every cell passes with no new flakes, retries or quarantine rows

### Requirement: Static quality gates run with bounded parallelism and deterministic fail-fast output

The shared static gate runner SHALL execute the same independent gates with the same commands and thresholds using bounded process-level parallelism (default at most four workers, overridable by an explicit jobs setting). Output SHALL follow deterministic manifest order; the first failing gate in manifest order SHALL determine the non-zero exit and print its diagnostics. The runner SHALL remain compiler-free and preserve `SKIP_QUALITY_GATES=1` and `--format-staged` behaviour.

#### Scenario: Every gate runs and a failure sets the verdict

- **WHEN** the shared runner executes a fixture whose gates mix passes and a controlled failure
- **THEN** every configured gate executes exactly once, the failing gate's diagnostics are reported and the runner exits non-zero, while an all-pass fixture exits zero

#### Scenario: Deterministic output and first failure order

- **WHEN** the shared runner executes the same fixture repeatedly with gates completing out of order
- **THEN** stdout and stderr are emitted in the fixed manifest order, and when multiple gates fail the first failing gate in manifest order is the one named by the failure verdict

#### Scenario: Skip and staged-format modes remain compatible

- **WHEN** the runner is invoked with `SKIP_QUALITY_GATES=1` or `--format-staged`
- **THEN** the skip path reports that gates were skipped and exits zero, the staged-format path formats/rejects staged C++ files as before, and neither path requires a compiler or build tree

### Requirement: CI validation tier excludes analyzer passes incompatible with its build tree

`scripts/validate.sh --tier ci` SHALL NOT invoke `clang-tidy` against the GCC build tree, its compilation database or precompiled headers. Static analysis SHALL remain available through the dedicated `--tier tidy` tier using `cmake/check_tidy.py`, `build-tidy`, the pinned analyzer and `NEXIGEN_CLANG_TIDY` forwarding. The ci tier SHALL retain sequential Debug/Release/ASan/TSan build-and-test order, default `-j 64` and missing-tree failure.

#### Scenario: CI tier omits incompatible analyzer pass

- **WHEN** `scripts/validate.sh --tier ci` runs with changed tracked `src/*.cpp` files and a failing/recording stub `clang-tidy` on `PATH`
- **THEN** the ci tier does not invoke clang-tidy, completes its sequential build and test steps with the configured jobs, and reports that clang-tidy analysis belongs to `--tier tidy`

#### Scenario: Tidy tier remains pinned analyzer entrypoint

- **WHEN** `scripts/validate.sh --tier tidy` runs with `NEXIGEN_CLANG_TIDY` set and stub configure/build tools
- **THEN** it invokes `cmake/check_tidy.py` self-test and analysis against `build-tidy` with the pinned analyzer forwarded, preserving the existing version and precompiled-header contract

### Requirement: Scenario annotations resolve to verified evidence

Every `@scenario` annotation SHALL resolve statically to exactly one registered CTest owner or validated `ci:` evidence, and every map binding SHALL appear in the capability traceability row; unresolved, ambiguous, duplicate or unlisted bindings SHALL fail the scenario-map gate. A `ci:` identifier SHALL resolve through `quality/ci-evidence.tsv` to a workflow job step running the annotated source. `--check` SHALL fail on drift from `quality/scenario-map.tsv` without rewriting it.

#### Scenario: Unresolvable annotation source fails

- **WHEN** an `@scenario` annotation source cannot be resolved to a registered CTest or validated `ci:` evidence
- **THEN** the scenario-map gate exits non-zero naming the source and line

#### Scenario: Ambiguous annotation owner fails

- **WHEN** an annotation source resolves to more than one registered CTest or validated `ci:` evidence owner
- **THEN** the scenario-map gate exits non-zero naming the source and candidate owners

#### Scenario: Duplicate scenario annotation fails

- **WHEN** two annotations name the same `capability#scenario`
- **THEN** the scenario-map gate exits non-zero naming the capability, scenario and both sources

#### Scenario: Stale scenario map fails

- **WHEN** the committed `quality/scenario-map.tsv` differs from the regenerated rows
- **THEN** `--check` exits non-zero naming the changed row count and does not rewrite the file

#### Scenario: Capability map omits scenario owner

- **WHEN** the resolved owner of a bound scenario is absent from that capability's `quality/traceability.tsv` row
- **THEN** the scenario-map gate exits non-zero naming the capability and owner

#### Scenario: CI evidence resolves to a workflow job step

- **WHEN** an annotation owner is `ci:<id>` and `quality/ci-evidence.tsv` maps it to a workflow job whose step runs the annotated source
- **THEN** the scenario-map gate accepts the binding and the traceability gate accepts the `ci:<id>` identifier

#### Scenario: Unvalidated CI evidence fails

- **WHEN** a `ci:<id>` identifier is absent from `quality/ci-evidence.tsv` or no matching workflow job step runs the annotated source
- **THEN** the scenario-map gate exits non-zero naming the identifier, workflow and job

### Requirement: Scenario-binding floors are mechanically ratcheted

Scenario-binding floors SHALL be mechanically ratcheted. The scenario-map gate SHALL fail when an existing global, module, tier or capability floor is below the truncated measured share; floors SHALL equal it, with critical's 100 % target dated `2027-12-31`. `--update-floors` SHALL raise floors to those shares without lowering or writing on errors. Risk floors SHALL be compared with `HEAD`; lowered floors or removed rows fail unless an ADR names `traceability.risk` and the capability.

#### Scenario: Measured growth raises the floor

- **WHEN** a global, module, tier or capability floor is below the truncated measured bound share
- **THEN** `--check` exits non-zero naming the scope or capability, recorded floor and truncated measured share until `--update-floors` raises it; after the raise a later drop below it fails

#### Scenario: Per-capability floor decrease is rejected

- **WHEN** a `quality/traceability-risk.tsv` floor is lower than the baseline at `HEAD` without an ADR override
- **THEN** the ratchet gate exits non-zero naming the capability, baseline floor and new floor

#### Scenario: ADR-backed floor decrease is accepted

- **WHEN** a lowered capability floor carries a fifth-column ADR naming `traceability.risk` and the capability
- **THEN** the ratchet gate accepts the decrease

#### Scenario: Removed risk row is rejected

- **WHEN** a capability that still exists in the specs loses its row in `quality/traceability-risk.tsv`
- **THEN** the ratchet gate exits non-zero naming the capability

### Requirement: Critical scenario binding is complete and permanent

Once critical scenario traceability is complete, every `critical` capability
SHALL keep floor `100.0` and bind every scenario; `quality/traceability-risk.tsv`
and `cmake/gen_scenario_map.py` SHALL reject a critical floor below `100.0` or
an unbound critical scenario immediately, before the `2027-12-31` date, and a
new `critical` capability SHALL bind all its scenarios at introduction.

#### Scenario: Critical floor below 100 is rejected immediately

- **WHEN** a `critical` risk row records a floor below `100.0` or a critical capability has an unbound scenario
- **THEN** the scenario-map gate exits non-zero naming the capability, floor/share and unbound count without waiting for a target date

#### Scenario: New critical capability must bind all scenarios

- **WHEN** a new capability is classified `critical` in `quality/traceability-risk.tsv`
- **THEN** it is accepted only when every scenario in its spec has a valid `@scenario` test binding and its floor is `100.0`; otherwise the gate fails closed before merge

### Requirement: Standard zero-bound scenario binding is complete

Once the 39 baseline standard zero-floor capabilities bind all 658 scenarios,
each SHALL keep floor `100.0`; `quality/scenario-map.tsv`,
`quality/traceability-risk.tsv` and `quality/ratchet.tsv` SHALL record the
closure at the truncated measured standard and global shares, and a regression
or unbound scenario in any of those capabilities SHALL fail the scenario-map
or floor gates.

#### Scenario: Standard zero-bound closure remains bound

- **WHEN** the risk registry, scenario map and ratchet rows are inspected after closure
- **THEN** all 39 baseline standard zero-floor capabilities have floor `100.0` with every one of their 658 scenarios bound, and the `tier:standard` and global floors equal their truncated measured shares

#### Scenario: Standard zero-bound regression fails closed

- **WHEN** any of the 39 capabilities loses a bound annotation or gains an unbound scenario
- **THEN** the scenario-map or floor gate exits non-zero naming the capability and affected scope, and no silent floor lowering is accepted

### Requirement: Standard residual binding and closed-tier target are complete

Once the 14 baseline residual standard capabilities bind all 250 scenarios,
each SHALL keep floor `100.0` and `tier:standard` SHALL record floor and target
`100.0` only while the tier is closed. An incomplete standard tier or
`tier:low` SHALL still reject target `100.0`, and any residual regression SHALL
fail the scenario-map or ratchet gates without lowering a floor.

#### Scenario: Residual standard closure remains bound and records closed target

- **WHEN** the risk registry, scenario map and ratchet rows are inspected after closure
- **THEN** all 14 baseline residual standard capabilities have floor `100.0` with every one of their 250 scenarios bound, `tier:standard` records floor/target `100.0` only in the closed state, the global floor equals its truncated measured share, and critical remains floor/target `100.0` dated `2027-12-31`

#### Scenario: Residual or closed-target regression fails closed

- **WHEN** any of the 14 capabilities loses a bound annotation/floor or `target 100.0` is applied to an incomplete standard tier or `tier:low`
- **THEN** the scenario-map or ratchet gate exits non-zero naming the capability and affected scope, and no silent floor lowering is accepted

### Requirement: Low-tier quality residual binding is complete

After the quality low-tier closure, all 20 quality capabilities carrying residual scenarios at baseline SHALL remain fully bound at floor `100.0`, with current risk reasons naming ADR 0147 and `tier:low` below 100 % target in this wave. The 22 new guardrail scenarios SHALL be bound, global and `tier:low` floors SHALL equal truncated measured shares, and residual regression SHALL fail closed without lowering floors.

#### Scenario: Quality low-tier closure remains bound and records floors

- **WHEN** the risk registry, scenario map and ratchet rows are inspected after archive
- **THEN** all 20 baseline quality low-tier capabilities have floor `100.0` with all 371 baseline residual scenarios bound and quality low-tier at 436/436 = 100.00 %, the 22 guardrail scenarios are bound, global floor is 91.51 and low floor/target is 53.99/53.99 below 100 %, and critical remains `100.0/100.0/2027-12-31`

#### Scenario: Quality low-tier regression fails closed without lowering floors

- **WHEN** any of the 20 quality capabilities loses a bound annotation or floor, a guardrail scenario becomes unbound, or `tier:low` declares target `100.0`
- **THEN** the scenario-map, risk or ratchet gate exits non-zero naming the capability and affected scope, and no silent floor lowering or low-target exception is accepted
