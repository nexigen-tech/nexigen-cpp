# Design

## Context

See `proposal.md` - Why for motivation. What matters for the approach:

- **Numbers live in three places and drift.** Coverage floors are duplicated in
  `CMakeLists.txt` (`NEXIGEN_COVERAGE_MODULE_GATES`), in CI
  (`.github/workflows/ci.yml`, `-DNEXIGEN_COVERAGE_FAIL_UNDER=92/91`) and in spec
  prose. On 2026-11-15 commit `1d13ad6` lowered `exec=90` to `exec=82` and raised
  `hub=90` to `hub=95` while `quality/coverage` kept claiming 90 % for both. The
  spec has contradicted the build for three weeks and nothing noticed.
- **The coverage denominator is the gcov output, not the built source set.**
  `cmake/coverage_report.py` aggregates `*.gcda`; a source file that no test ever
  executes produces no report and is therefore *absent*, not *zero*. `tools=85`
  is measured over the fraction of `tools/` that some test happened to touch.
- **The viewers are complete but invisible.** `tools/nexigen-{can,log,video}view`
  each already define headless test executables (`*_tests`,
  `*_transport_tests`, `--help`/`--version`/CLI-contract tests) that need no
  OpenGL, but every viewer sits behind `NEXIGEN_BUILD_*VIEW=OFF` and no CI job,
  hook or `validate.sh` tier turns it on.
- **Retries are the current flake policy.** `--repeat until-pass:2` appears in
  the coverage target and in the COM CI job; the known state-client flake is
  named in `1d13ad6`'s message but has no owner and no deadline.
- **Heavy verification tooling is absent from the machine**: `mull-runner`,
  `include-what-you-use`, `cyclonedx`, `osv-scanner` and `abidiff` are not
  installed, so depth gates must be CI/nightly jobs with a documented local
  fallback, not pre-commit hooks.
- **Dependencies are `FetchContent` pins** (`nlohmann_json`, `iceoryx2`, ImGui,
  GLFW, ImPlot) plus system packages; there is no vcpkg/Conan lock file, so the
  SBOM has to be generated from the CMake dependency graph.
- **The safety matrix has six fixed columns** (`ID`, `Summary`, `Status`,
  `Capability`, `Evidence`, `Note`) checked by
  `cmake/check_safety_traceability.py`, which ships self-tests for its own rules.
- **Specs are large**: 171 capabilities, 3 843 scenarios. A per-scenario
  hand-maintained test mapping is a multi-month artifact, not a task.

## Goals / Non-Goals

**Goals**

- One machine-readable place for every threshold, read by both CMake and Python.
- Every gate able to fail: no silent denominator, no retry masking, no
  unenforced spec prose.
- Identical verdict locally and in CI for the gates that can run locally.
- Each phase leaves `HEAD` green, so the work can land incrementally.

**Non-Goals**

- Functional safety certification. Positions become honest and dated; nothing
  is implemented to close a `partial` row (proposal: "A. Honest positions").
- Product behaviour changes. The only API change is the `exec` capacity rename.
- OpenGL rendering coverage. The GUI layers stay out of the coverage
  denominator and are exercised by the opt-in Xvfb smoke tests only.

## Decisions

The three decisions that relax a threshold or split a promise were put to the
project owner before implementation and accepted on 2026-12-07: D2's one
sanctioned floor decrease when the denominator becomes honest, D8's two-tier
traceability (capability gate, scenario ratchet), and D10's cap of eight
foundational headers exempt from the fan-in ceiling. Each names its own
alternative and why it was rejected.

### D1. One ratchet file owns every threshold

`quality/ratchet.tsv` is the single source of truth:

```
# gate            scope              floor   target  target_date   adr
coverage.total    -                  92.0    95.0    2027-03-31    -
coverage.module   exec               82.0    88.0    2027-03-31    -
coverage.module   core               96.0    96.0    -             -
coverage.branch   com                0.0     85.0    2027-03-31    -
flake.rate        -                  0.5     0.5     -             -
mutation.score    chrono             0.0     65.0    2027-03-31    -
```

Rules enforced by `cmake/check_ratchet.py`:

- `floor` may only increase. A decrease requires `adr` naming an ADR file that
  exists in `docs/adr/` and mentions the gate.
- `target` must be `>= floor` and may decrease only under the same ADR rule.
- An `adr` value pointing at a missing file fails.
- The file is strict TSV: no inline comments, no trailing spaces, so CMake can
  parse it with `file(STRINGS)` + `string(REPLACE ";" ...)` and Python with
  `csv`. The format gate runs before anything reads it.

`CMakeLists.txt` builds `NEXIGEN_COVERAGE_MODULE_GATES` from this file, and
`ci.yml` passes only `-DNEXIGEN_COVERAGE_RATCHET=<path>`. Neither repeats a
number. Prose in specs references the gate id, never the value.

*Alternatives rejected:* keeping numbers in CMake and letting the spec link to
the source file (the link rots exactly like the prose did); a JSON file (CMake
cannot read JSON without a script at configure time); duplicating numbers with a
"parity check" (two sources plus a checker is the problem, not the fix).

### D2. The coverage denominator is the built source set

`coverage_report.py` joins gcov counts against the union of sources in
`compile_commands.json` under `include/`, `src/` and `tools/`. Every built file
that produced no executed line scores **0 %** instead of disappearing. A file
that is not in `compile_commands.json` is not in the denominator, which is
correct: it is not part of this configuration.

`cmake/coverage-exclusions.tsv` declares exclusions with a mandatory reason:

```
# path-glob                     reason
tools/*/ui/**                   requires an OpenGL window; covered only by the opt-in gui smoke tests
tools/nexigen-*/assets/**       data, not code
```

Every run prints `excluded: N files, M lines (x % of the built source set)` so
the exclusion is visible in the log and in the CI summary, never implicit.

*Consequence to plan for:* the honest exec number is lower than 82 %, because
today's 82 % is computed over executed files only. The first release of the new
denominator therefore lowers the `exec` floor **with an ADR** that records the
measured value and the 88 target date. That is the ratchet working as designed,
and it is the one sanctioned decrease in the whole plan.

*Alternatives rejected:* scanning the tree for every `*.cpp` (counts sources
that this configuration never builds, so a viewer excluded from the build would
quietly score 0 and move the aggregate); keeping the gcda join and adding
"missing file" warnings (warnings do not fail builds).

### D3. Viewer tooling is measured, GUI layers are excluded by declaration

`module_of` in `coverage_report.py` gains explicit buckets for the three viewers
(`canview`, `logview`, `videoview`) covering `model/`, `backend/`, `canopen/`,
`cli.cpp` and `ui/pane_spec.cpp`. Each bucket gets its own floor in the ratchet
file, initialised to the measured baseline and targeted at 88 %.

`ui/` (≈6 400 lines across the three viewers) is excluded through D2's
exclusion table with the window reason. The exclusion is declared, printed and
attributable, which is the difference between this and today's invisible
denominator.

### D4. Flakes are quarantined, never retried

- `--repeat until-pass:2` is removed from the coverage target and the COM job;
  `check_ratchet.py` (or the flake gate) greps `CMakeLists.txt` and
  `.github/workflows/*.yml` for `until-pass` and fails.
- `cmake/quarantine.tsv` lists `test, owner, deadline, reason`. CMake reads it
  into `CTEST_CUSTOM_TESTS_IGNORE`; a nightly job runs exactly the quarantined
  tests and *reports* rather than blocks.
- A deadline in the past fails the gate: the test must be fixed or re-admitted
  with a new date.
- Flake rate: the nightly job runs the quarantined set and a fixed sample of the
  full suite 20× and writes `quality/flake-report.tsv` (runs, failures). The
  gate fails above the `flake.rate` floor from D1.

Initial entry: the state-client test named in `1d13ad6`, so the retry removal
does not start from a red tree.

### D5. Static depth runs in CI, not in the commit hook

- `clang-tidy` with the existing `.clang-tidy` over `include/`, `src/`,
  `tests/`, `tools/`, `--warnings-as-errors`, in a CI job that uses the
  configured build (needs compilation database).
- UBSan: a `Debug + -fsanitize=undefined,address` build that runs the full suite;
  nightly plus on PRs that touch `src/`.
- `-fanalyzer` nightly on `src/` only (it is the slowest and noisiest), with a
  baseline file listing accepted findings and their expiry, so enabling it does
  not require a 400-finding refactor on day one.
- Local equivalents: `scripts/validate.sh --tier sanitize` and
  `--tier tidy`, both documented as optional-heavy in
  `docs/agents/quality-gates.md`. The commit hook keeps only the cheap python
  gates.

### D6. Six fuzz targets with a recorded clean window

`tests/fuzz/` gains targets for CANopen SDO/EDS, nxrec/nxvid reader, MCAP chunk
decoding, settings JSON and schema descriptors, joining the existing HTTP parser.
Each ships a committed corpus directory and runs in a nightly matrix with
`-fsanitize=fuzzer,address`. CI writes `quality/fuzz-status.tsv`
(`target, last_crash_date, corpus_size`); the gate requires the newest crash to
be at least 30 days old *and* the target to have run in the last 48 hours.

### D7. Mutation testing is scoped to three modules

Mull runs nightly on the `core`, `chrono` and `com` test binaries only, writing
`quality/mutation.tsv`. Scope is the module's own `src/*.cpp`, not headers, so
runtime stays bounded. Score floor comes from D1 (`mutation.score`), target
65 %.

### D8. Traceability is two-tier: capability binding gates, scenario binding ratchets

3 843 scenarios cannot be hand-bound to tests in this plan without becoming the
whole plan. Splitting the promise:

- **Gate (hard):** `quality/traceability.tsv` maps every maintained capability
  to at least one test identifier. Generated as a draft from the existing
  capability → evidence paths in `docs/safety/traceability.md` and the spec
  files, then reviewed once. Fails on: an unmapped capability, a mapping to a
  test that does not exist in `ctest -N`, or a capability absent from the specs.
- **Ratchet (soft, dated):** `cmake/gen_scenario_map.py` emits
  `quality/scenario-map.tsv` from test annotations
  (`// @scenario <capability>#<scenario>`) and reports the bound share. The floor
  is the measured percentage and may only rise; the target is 100 % by the P1
  date. Annotations are added incrementally, module by module, so progress is
  visible instead of deferred.

*Why not gate on 100 % of scenarios now:* it would block every other gate behind
a 3 843-line annotation effort, and a hand-maintained 3 843-row table rots
faster than it is filled. The ratchet keeps the promise auditable without
pretending it is done.

*Alternatives rejected:* name-similarity matching of scenarios to test names
(unreliable, and a false "mapped" is worse than an honest "unmapped"); deriving
scenario ids from spec text at runtime (specs have no stable scenario ids).

### D9. Vocabulary gate, with an explicit allowlist

`cmake/check_vocabulary.py` reads `GLOSSARY.md`: every `_Avoid_:` alias becomes a
forbidden identifier, every `_Contested_` term must have at most one definition
site per module. Fails on a new alias in `include/`/`src/` identifiers.

`cmake/vocabulary-allowlist.tsv` (`term, scope, deadline, reason`) keeps the
gate green while P3-38 is in flight: `machine_manifest` is allowlisted until the
separate `rename-machine-manifest` change lands, and the deadline makes the
exception expire on its own.

P3-38a (`machine_capacity` → `host_capacity`, factory `host()` → `query()`) lands
in this change as the first real user of the gate, as a delta against the
archived `exec/admission-control` and `exec/machine-manifest` specs, not a
rewrite of the archive.

### D10. Build budget is measured on public headers

- `-ftime-trace` over a fixed translation-unit sample; incremental p95 recorded
  in `quality/build-budget.tsv`, compared against the declared budget.
- Fan-in is measured on **public** headers (`include/nexigen/**`) only.
  `quality/foundational-headers.txt` exempts at most eight headers (today
  `core/result.hpp` at 250 includers is the outlier), each with a reason;
  every other public header must stay at or below 150 includers.
- Header-to-`.cpp` ratio ≤1.4 (today 1.559 and falling for three measurements).

*Why the exemption:* a single ubiquitous result/error header is a language-level
idiom; forcing it under 150 would mean re-exporting it per module and would make
the ratio worse. The exemption is capped in count and reviewed, which keeps the
budget meaningful.

### D11. Supply chain is built from the CMake dependency graph

- SBOM: a CycloneDX document generated at release time from the `FetchContent`
  pins (name, version, URL, commit) plus the recorded system packages the build
  probes. Emitted as a release artifact.
- OSV: `osv-scanner` over the SBOM, failing on high severity.
- ABI: the ABI job builds the installed modules with `BUILD_SHARED_LIBS=ON` for
  both the release tag and the candidate, then `abidiff` compares exported
  symbols. Static archives are not a usable ABI surface, which is why the job
  builds shared.

### D12. Safety positions gain owner and deadline columns

`docs/safety/traceability.md` grows two columns (`Owner`, `Target date`).
`check_safety_traceability.py` requires both for `partial` and for
`not-implemented` rows, and fails when a target date has passed without the row
being reclassified. Its self-test matrix grows cases for both rules. The 17
`partial` rows are filled in P1 with team-level owners and dates; nothing is
implemented.

## Risks / Trade-offs

- [Honest denominator drops several floors at once] → It drops exactly once, and
  the ADR records the measured value and the 88 % target date. Every later floor
  change is upward-only.
- [Removing `until-pass` surfaces previously masked flakes] → The quarantine
  starts with the known state-client flake; any new flake gets an owner and 14
  days.
- [Full-tree clang-tidy on `tests/` produces a large finding backlog] → Land
  `include/` + `src/` first, then `tests/` + `tools/` with a baseline file whose
  entries expire.
- [`-fanalyzer` noise and runtime] → Nightly only, `src/` only, baseline with
  expiry.
- [Mutation testing runtime] → Three modules, `src/` only, nightly; if a run
  exceeds the job budget, the module list is trimmed with an ADR rather than
  silently skipped.
- [Ratchet TSV parsed by two languages] → Rigid format, a format gate, and no
  free-text columns except `adr`.
- [Fan-in exemption becomes a loophole] → Capped at eight entries and reviewed
  with each addition.
- [Viewer buckets need a baseline that does not exist yet] → P0 captures the
  baseline and writes floors equal to it; the 88 target is dated, not immediate.
- [P3-38a rename touches an archived change] → The archive is frozen; the rename
  lands as a delta to the main specs, and `openspec validate --specs --strict`
  is part of the gate set.

## Migration Plan

Each step leaves the tree green and can be reverted alone.

1. **Ratchet scaffolding.** Add `quality/ratchet.tsv` seeded with today's
   values, `check_ratchet.py`, and make `CMakeLists.txt` read the floors from it.
   No behaviour change: the parsed values equal the current constants.
2. **Honest denominator.** Join against `compile_commands.json`, add the
   exclusion table, capture the new baseline, and land the ADR that sets the
   measured floors. Expect the aggregate and `exec` to fall; the target dates
   restore them.
3. **Viewers in CI.** One job builds all three with `*_GUI=OFF`, runs their
   tests, and feeds them to coverage as separate buckets.
4. **Flake policy.** Remove `until-pass`, add the quarantine file and the
   nightly flake report.
5. **Depth.** Coverage raises, fuzzer matrix, mutation, tidy, UBSan,
   `-fanalyzer`, traceability tiers, safety dates.
6. **Evidence and ratchet closure.** Vocabulary gate + P3-38a, build budget,
   supply chain, and the aggregate gate that runs all ten and emits the release
   report.

Rollback: every gate reads its threshold from `ratchet.tsv`, so reverting a
phase means reverting its floor rows and its gate script. The `adr` column is
the only escape hatch and it always names a document.

## Open Questions

- Whether `-fanalyzer` fits the nightly budget on `src/` once measured; if not,
  it moves to a weekly job without changing any spec.
- Whether the ABI job compares only installed modules or every shared library;
  decided by measuring build time once the shared build exists.
- Whether `machine_manifest` (P3-38b) lands in this change or in
  `rename-machine-manifest`; the allowlist deadline is set either way, so the
  gate does not depend on the answer.
