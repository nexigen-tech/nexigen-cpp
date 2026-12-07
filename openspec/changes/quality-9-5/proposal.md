# Proposal

## Why

The project's current quality verdict is 8.5/10. Complexity and structure are
already strong (2.88 average CCN, zero functions above 15, 171 specs), but the
systems that *measure* quality are narrower than the product they measure:

- three realtime viewers (25 740 code lines, 120 files, 22 test files) and the
  `tools/` layer never run in coverage, and the viewers are not built in CI at
  all;
- the local coverage floor defaults to `0` while CI enforces 92/91, so a local
  green run does not mean what CI means;
- `--repeat until-pass:2` hides flaky tests instead of quarantining them;
- one fuzzer covers only the HTTP parser; mutation testing, UBSan and a
  full-tree clang-tidy pass do not exist;
- safety traceability is honest about `supported` claims, but every `partial`
  row lacks a dated plan, so the gap has no owner and no deadline.

None of these gaps gets worse on its own, but none gets fixed on its own either:
without a ratchet the project returns to 8.5 after every release. This change
turns the 9.5 bar into an enforced contract rather than a one-time effort.

## What Changes

- **Release bar.** Define a ten-gate quality bar and enforce it locally and in
  CI. A release claims the bar only when all ten gates are green on `HEAD`;
  lowering any gate requires an ADR.
- **Coverage honesty.** The coverage run includes `tools/` and the three viewers
  (headless, no OpenGL window), counts uninstrumented sources as 0 % instead of
  dropping them from the denominator, and uses the same floor locally and in CI.
- **Coverage depth.** Total ≥95 %, no module below 88 % (`exec` rises 82 → 88),
  branch coverage ≥85 % for `core`/`chrono`/`com`.
- **Flake policy.** Remove `--repeat until-pass:2`; quarantine flaky tests with a
  14-day SLA and a flake-rate ceiling below 0.5 % per 1 000 runs.
- **Verification depth.** clang-tidy over `include/`, `src/`, `tests/` and
  `tools/`; UBSan and GCC `-fanalyzer` nightly; six fuzz targets (CANopen
  SDO/EDS, nxrec/nxvid reader, MCAP chunk, settings JSON, schema descriptor,
  HTTP parser); mutation score ≥65 % on `core`/`chrono`/`com`.
- **Traceability.** A generated `requirement → scenario → test ID` matrix whose
  gate fails on an orphan scenario, and a dated plan for every `partial`
  safety-traceability row.
- **Build budget.** A header fan-in ceiling (≤150), a header-to-`.cpp` ratio
  (≤1.4) and an incremental-build p95 budget measured with `-ftime-trace`.
- **Supply chain.** CycloneDX SBOM, OSV vulnerability scan and a libabigail ABI
  gate.
- **Vocabulary.** A gate that rejects a term overloaded across modules without a
  glossary entry; close the `machine` overload by renaming `machine_capacity` to
  `host_capacity` (**BREAKING** for the `exec` include tree) and recording the
  `machine_manifest` decision.

## Capabilities

### New Capabilities

- `quality/definition-of-done`: the aggregate ten-gate release bar, its ratchet
  (no gate lowered without an ADR), the flake policy, the verification-depth and
  supply-chain gates, the build budget and the vocabulary gate.

### Modified Capabilities

- `quality/coverage`: the denominator covers every registered test target
  (including `tools/` and the viewers), uninstrumented sources score as 0 %,
  the local floor equals the CI floor, and the module/branch floors become
  total ≥95 %, no module <88 %, `exec` ≥88 %, branch ≥85 % for
  `core`/`chrono`/`com`.
- `quality/safety-traceability`: a `partial` row additionally carries a dated
  plan (owner, target date) toward `supported`, or an accepted-deviation
  decision that replaces it.

## Impact

- **Build and CI**: `CMakeLists.txt` (coverage target, `DEPENDS`, module floors),
  `.github/workflows/ci.yml` (viewer job, UBSan/`-fanalyzer`, mutation, fuzz
  matrix), `cmake/*.py` (new ratchet, traceability, budget and vocabulary
  gates), `scripts/run-quality-gates.sh`, `scripts/validate.sh`.
- **Tooling**: `tools/nexigen-{canview,logview,videoview}` become part of the
  default CI build (headless model/CLI tests); their GUI targets stay opt-in.
- **Docs and process**: `docs/agents/quality-gates.md`, `docs/safety/traceability.md`,
  `GLOSSARY.md`/`GLOSSARY_RUS.md`, and `TODO.md` (`P3-38`).
- **API**: the `exec` capacity type is renamed `MachineCapacity` →
  `HostCapacity` (**BREAKING**); no runtime behaviour changes.
- **Performance, latency and allocation**: no change to any hot path. Every new
  gate runs at configure/build/CI time or at release time; coverage-only
  instrumentation stays confined to coverage builds; SBOM and ABI checks run on
  release artifacts, never in a runtime loop.
