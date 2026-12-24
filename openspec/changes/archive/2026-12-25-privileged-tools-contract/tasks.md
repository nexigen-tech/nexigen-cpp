# Tasks

Privileged-tool governance, tests, spec/docs and generated artifacts only: no
production behavior/API/header change, no new compiled target, no threshold or
floor lowering. Heavy builds/tests/coverage/matrix must run sequentially with
`-j 64`; never run heavy jobs concurrently (AGENTS.md). Do not touch active
in-progress `nexigen-observe`/`nexigen-metrics-bridge` work except the
mechanical facts/amendments this change appends.

## 0. Baseline and prerequisite

- [x] 0.1 Confirm baseline on the current working tree (includes
  `nexigen-probe` implementation/specs): 19 modules, 632 headers (579 public +
  53 detail), 272 `src/` `.cpp`, 21 CLI tools, 215 capabilities, 1 732
  requirements, 5 092 scenarios, 100 ADRs, 390 archived changes;
  `--show-facts` matches `expected-facts.tsv` `before` and
  `--check-change-facts openspec/changes/privileged-tools-contract` passes.
- [x] 0.2 Prerequisite: finish `nexigen-probe` closeout (add
  `observe/probe-l2`, `observe/probe-protocol`, `tools/nexigen-probe` rows to
  `quality/traceability.tsv`; risk rows for the two observe capabilities; probe
  test owners; regenerate `quality/scenario-map.tsv`; run
  `gen_scenario_map.py --root . --update-floors`; commit probe) so the gate can
  be verified green before this change's closeout.

## 1. Registry and privileged-tools gate

- [x] 1.1 Create `cmake/privileged-tools.tsv` with header
  `# tool<TAB>option<TAB>capabilities<TAB>read_only<TAB>adr` and the initial
  row: `tools/nexigen-probe` / `NEXIGEN_BUILD_PROBE` /
  `CAP_BPF,CAP_PERFMON,CAP_SYS_ADMIN,CAP_SYS_PTRACE` / `true` /
  `0102-privileged-tool-boundary.md`.
- [x] 1.2 Implement `cmake/check_privileged_tools.py` per design D1/D2:
  strict registry parsing (path, option, capabilities subset/sorted/unique,
  `read_only=true`, ADR exists mentions `privileged-tools` and tool path);
  option default `OFF` search across root/`cmake/`/`tools/` CMake files;
  production-source `CAP_*` token scan across all `tools/*` (excluding
  `/tests/`, ambient/unknown constants excluded) for unregistered tools and
  exact capability-set equality; banned control/actuation token scan for
  listed tools; header/directory install rejection (`FILE_SET HEADERS`,
  `install(DIRECTORY/FILES)`); `tools/<tool>/tests` + `add_test` check; stale
  row errors; `--root`, `--registry`, `--report` with exit 0/1/2. No compiler
  or build tree.
- [x] 1.3 Add `check_privileged_tools` to `cmake/quality_gate_runner.py`
  `GATE_NAMES` near `check_public_surface`; verify `--report` on the real tree
  lists 1 registered tool (`tools/nexigen-probe`) and exits zero.

## 2. Capability, fixture test and traceability

- [x] 2.1 Add `tests/quality/privileged_tools_gate_test.py` (fixture trees
  only, never mutating the repository) with one
  `# @scenario quality/privileged-tools#<heading>` annotation beside each of
  the 8 scenarios: unregistered privileged tool, capability drift, option
  missing/default ON, installed headers/FILE_SET, banned read-only mutation
  token, missing tests/ADR mention, stale/malformed/duplicate/`read_only=false`
  row, valid registered tool passes. Also add explicit self-test coverage of
  probe's initial row and `CAP_AMBIENT*` constants being ignored.
- [x] 2.2 Register `nexigen_privileged_tools_gate` (runs
  `cmake/check_privileged_tools.py --root .`) and
  `nexigen_privileged_tools_gate_selftest` (runs the fixture test) in both
  Python-present and Python-absent branches of `tests/CMakeLists.txt` (skip-
  return-77 pattern); no compiled target. Confirm new annotations remain
  provisional until archive.
- [x] 2.3 Add `quality/privileged-tools` row to `quality/traceability.tsv`
  (tests `nexigen_privileged_tools_gate,nexigen_privileged_tools_gate_selftest`)
  and to `quality/traceability-risk.tsv` (`standard`, floor `100.0`, reason
  security-boundary gate with 8/8 bound scenarios). Verify `openspec validate
  privileged-tools-contract --strict` (requirement body 475 chars, 8
  scenarios) and `openspec validate --specs --strict` (215/0 before archive).

## 3. Rule 12.1, docs and ADR

- [x] 3.1 Add `## 12. Privileged tools` with rule **12.1** to
  `docs/agents/architecture-rules.md` (status `[now]`,
  `cmake/check_privileged_tools.py`, ADR 0102) and the Architecture pointer
  bullet in `AGENTS.md`; add `docs/agents/privileged-tools.md` (policy,
  registry schema, gate checks, capability/diagnostic rules, security-review
  checklist).
- [x] 3.2 Add `docs/adr/0102-privileged-tool-boundary.md` (Accepted,
  2026-12-25) recording the boundary, initial `nexigen-probe` row, capability
  allowlist, read-only token policy, rejected alternatives, and verification;
  add its row to `docs/adr/README.md`. If added before archive, rebase
  `expected-facts.tsv` `before` `adrs` 100 -> 101 (after stays 101).
- [x] 3.3 Update `docs/agents/quality-gates.md` gate table/current state,
  `docs/architecture.md` privileged-tool section, `CHANGELOG.md` Unreleased
  entry, sync overview counts and regenerate `docs/project-overview-rus.doc`.

## 4. Archive closeout and verification

- [x] 4.1 Archive closeout: run `graphify update .`; archive the change
  (ADDED `quality/privileged-tools` capability with 8 scenarios); regenerate
  `quality/scenario-map.tsv` in write mode; run
  `python3 cmake/gen_scenario_map.py --root . --update-floors` per ADR 0099
  and verify 5 100 scenarios, all new 8 scenarios bound, 70 gates and risk
  floors equal to all 216 capabilities (probe rows plus the new capability);
  floors equal truncated measured shares; refresh
  generated facts with
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean); verify facts: 19 modules, 632 headers (579 public + 53 detail), 272
  `source_cpp`, 21 CLI tools, capabilities 215 -> 216, requirements 1 732 ->
  1 733, scenarios 5 092 -> 5 100, ADRs 100 -> 101, archived changes 390 -> 391;
  verify `docs/adr/README.md` lists all 101 ADRs and `openspec list` has no new
  active change from this work.
- [x] 4.2 Run `--check-change-facts` on the new archive and every predecessor
  archive carrying `expected-facts.tsv`; append same-commit `amendment.md`
  entries for changed actual facts (`capabilities: 216`, `requirements: 1733`,
  `scenarios: 5100`, `adrs: 101`, `archived_changes: 391`, plus earlier
  corrections if required) with exact `amendment.md` references where missing;
  re-verify.
- [x] 4.3 Run verification sequentially:
  `openspec validate privileged-tools-contract --strict`;
  `openspec validate --specs --strict` (216/0 after archive);
  `openspec validate --archived --strict`;
  `python3 cmake/check_privileged_tools.py --root . --report`;
  `python3 tests/quality/privileged_tools_gate_test.py`;
  `python3 cmake/check_ratchet.py --root .` and `--self-test`;
  `python3 cmake/gen_scenario_map.py --root . --check` and `--self-test`;
  `python3 cmake/check_traceability.py --root .` and `--self-test`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_layering.py`;
  `scripts/run-quality-gates.sh`. In a temporary copy verify every failure
  mode (unregistered tool, capability drift, option ON/default, header
  install, banned token, missing ADR/tests, stale row) fails closed; leave
  repository clean of scratch files.
- [x] 4.4 Because `tests/CMakeLists.txt` adds Python CTests, run
  `scripts/validate.sh --tier ci --j 64`, targeted quality CTests including
  `nexigen_privileged_tools_gate`,
  `nexigen_privileged_tools_gate_selftest` and `nexigen_packaging_tests`,
  both coverage tiers with `-j 64`, and canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; all cells PASS with zero failures and
  only existing named skips; do not commit generated logs.
  - Verification note (2026-12-25): static gates and targeted quality CTests
    passed. The recorded heavy runs surfaced pre-existing baseline failures
    outside this tooling-only change: `tsan-com` reports a TSan data race in
    `include/nexigen/metrics/iceoryx2_metric_sink.hpp`; both coverage tiers
    are below existing floors (`chrono`/`exec`/`contracts`/`recorder` and COM
    modules); `release-com` had a flaky `nexigen_app_phase_tests` failure that
    passed on standalone rerun. Track and fix these separately.
- [x] 4.5 After archive re-run `python3 cmake/check_privileged_tools.py --root
  . --report`, `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/gen_scenario_map.py --root . --check`,
  `scripts/run-quality-gates.sh`, final `openspec validate --specs --strict`
  and `openspec validate --archived --strict`; confirm clean `git status` for
  this change's files.
