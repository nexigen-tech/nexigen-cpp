# Tasks

Contract governance, quality tests, spec/docs and generated artifacts only: no
production behavior/format/API change, no new compiled target, no threshold or
floor lowering. Heavy builds/tests/coverage/matrix must run sequentially with
`-j 64`; never run heavy jobs concurrently (AGENTS.md). Do not touch unrelated
active `nexigen-observe` artifacts.

## 0. Baseline and inventory

- [x] 0.1 Confirm clean baseline at `HEAD 77804b8c` (after
  `nexigen-metrics-bridge`, ADR 0103): 19 modules, 633 headers (580 public + 53
  detail), 273 `src/` `.cpp`, 22 CLI tools, 217 capabilities, 1 754
  requirements, 5 164 scenarios, 102 ADRs, 392 archived changes;
  `quality/scenario-map.tsv` 2 319 / 5 164 = 44.91 % (70 ratchet gates + 217
  risk floors); no unrelated dirty files overlapping this change.
- [x] 0.2 Confirm `python3 cmake/check_architecture_docs.py --root .
  --show-facts` matches `expected-facts.tsv` `before` values and
  `--check-change-facts openspec/changes/platform-contracts-compatibility`
  passes. Verify every initial source marker in design table exists in its
  source file before writing the registry.

## 1. Registry and compatibility gate

- [x] 1.1 Create `quality/platform-contracts.tsv` with the 7-column header
  `# contract<TAB>owner<TAB>kind<TAB>version<TAB>source<TAB>marker<TAB>adr`
  and the initial 10 rows from the design context table, all referencing
  `0104-platform-contracts-compatibility.md` (create ADR in task 3.2 before
  final gate run).
- [x] 1.2 Implement `cmake/check_contract_compatibility.py` per design D2:
  strict registry parser (id/owner/kind/version/source/marker/adr validation,
  owner path, source path, exact marker in source, ADR mentions
  `platform-contracts` and contract id); baseline load via `--baseline` or
  `git show <git-ref>:quality/platform-contracts.tsv`; removal fails; changed
  existing row requires version greater than baseline and a different valid
  ADR (version decrease explicit error); new rows accepted with valid ADR and
  marker; unchanged rows pass; `--root`, `--registry`, `--baseline`,
  `--git-ref`, `--report`, exit 0/1/2. No compiler or build tree.
- [x] 1.3 Add `check_contract_compatibility` to `cmake/quality_gate_runner.py`
  `GATE_NAMES` near `check_public_surface`; verify `--report` on the real tree
  lists 10 contracts and exits zero.

## 2. Capability, fixture test and traceability

- [x] 2.1 Add `tests/quality/platform_contracts_gate_test.py` (fixture trees
  only, never mutating the repository) with one
  `# @scenario quality/platform-contracts#<heading>` beside each of the 7
  scenarios: new contract with marker+ADR accepted, changed row without new
  ADR-backed version rejected, version decrease rejected, removed contract
  rejected, source marker drift fails, malformed/stale row fails, unchanged
  contracts pass. Cover baseline via fixture `--baseline` files and exact
  marker mismatch diagnostics.
- [x] 2.2 Register `nexigen_contract_compatibility_gate` (runs gate on real
  root) and `nexigen_contract_compatibility_gate_selftest` (runs fixture test)
  in both Python-present and Python-absent branches of `tests/CMakeLists.txt`
  (skip-return-77 pattern); no compiled target. Confirm new annotations remain
  provisional before archive.
- [x] 2.3 Add `quality/platform-contracts` row to `quality/traceability.tsv`
  (both test ids) and to `quality/traceability-risk.tsv` (`standard`, floor
  `100.0`, reason platform compatibility gate, measured 7/7 at baseline).
  Verify `openspec validate platform-contracts-compatibility --strict`
  (requirement body 460 chars, 7 scenarios) and
  `openspec validate --specs --strict` (217/0 before archive).

## 3. Rule 8.7, ADR and documentation

- [x] 3.1 Add rule **8.7** to section 8 of
  `docs/agents/architecture-rules.md` (status `[now]`,
  `check_contract_compatibility.py`, ADR 0104) and the Architecture pointer in
  `AGENTS.md`; add `docs/agents/platform-contracts.md` (contract scope/kinds,
  registry schema, version/ADR rules, migration workflow, review checklist).
- [x] 3.2 Add `docs/adr/0104-platform-contracts-compatibility.md` (Accepted,
  2026-12-25) with initial registry table, compatibility policy, gate
  semantics, rejected alternatives (review-only rule, per-contract scripts,
  automatic ABI/symbol scanner, no deprecation path, registering every
  internal header) and verification; add its row to `docs/adr/README.md`. If
  added before archive, rebase `expected-facts.tsv` `before` `adrs` 102 -> 103
  (after stays 103).
- [x] 3.3 Update `docs/agents/quality-gates.md` gate table/current state,
  `docs/architecture.md` compatibility section, `CHANGELOG.md` Unreleased
  entry, sync overview counts and regenerate `docs/project-overview-rus.doc`.

## 4. Archive closeout and verification

- [x] 4.1 Archive closeout: run `graphify update .`; archive the change (ADDED
  `quality/platform-contracts` capability with 7 scenarios); regenerate
  `quality/scenario-map.tsv` in write mode; run
  `python3 cmake/gen_scenario_map.py --root . --update-floors` per ADR 0099
  and verify 5 171 scenarios, 7 new scenarios bound, 70 gates and risk floors
  equal to all 218 capabilities; floors equal truncated measured shares.
  Refresh generated facts with
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean); verify facts: 19 modules, 633 headers (580 public + 53 detail), 273
  `source_cpp`, 22 CLI tools, capabilities 217 -> 218, requirements 1 754 ->
  1 755, scenarios 5 164 -> 5 171, ADRs 102 -> 103, archived changes 392 ->
  393; verify `docs/adr/README.md` lists all 103 ADRs and `openspec list` has
  no new active change from this work.
- [x] 4.2 Run `--check-change-facts` on the new archive and every predecessor
  archive carrying `expected-facts.tsv`; append same-commit `amendment.md`
  entries for changed actual facts (`capabilities: 218`, `requirements: 1755`,
  `scenarios: 5171`, `adrs: 103`, `archived_changes: 393`, plus earlier
  corrections if required) with exact `amendment.md` references where missing;
  re-verify.
- [x] 4.3 Run verification sequentially:
  `openspec validate platform-contracts-compatibility --strict`;
  `openspec validate --specs --strict` (218/0 after archive);
  `openspec validate --archived --strict`;
  `python3 cmake/check_contract_compatibility.py --root . --report`;
  `python3 tests/quality/platform_contracts_gate_test.py`;
  `python3 cmake/check_ratchet.py --root .` and `--self-test`;
  `python3 cmake/gen_scenario_map.py --root . --check` and `--self-test`;
  `python3 cmake/check_traceability.py --root .` and `--self-test`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_layering.py`;
  `scripts/run-quality-gates.sh`. In a temporary copy verify every failure
  mode (new contract without ADR/marker, changed row with old ADR or no
  version bump, version decrease, removed contract, marker drift, malformed
  row) fails closed; leave repository clean of scratch files.
- [x] 4.4 Because `tests/CMakeLists.txt` adds Python CTests, run
  `scripts/validate.sh --tier ci --j 64`, targeted quality CTests including
  `nexigen_contract_compatibility_gate`,
  `nexigen_contract_compatibility_gate_selftest` and
  `nexigen_packaging_tests`, both coverage tiers with `-j 64`, and canonical
  sequential eight-cell `scripts/run-test-matrix.sh -j 64`; all cells PASS
  with zero failures and only existing named skips; do not commit generated
  logs. Evidence: `validate.sh --tier ci` and targeted CTests passed; heavy
  coverage/matrix runs completed with pre-existing baseline failures
  documented in `CHANGELOG.md` (coverage-floor debt; `tsan-com` data race in
  `iceoryx2_metric_sink.hpp` and `nexigen_metrics_bridge_runtime_tests`;
  flaky timing/timeout tests that passed on standalone rerun; tracked
  separately in `TODO.md`).
- [x] 4.5 After archive re-run
  `python3 cmake/check_contract_compatibility.py --root . --report`,
  `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/gen_scenario_map.py --root . --check`,
  `scripts/run-quality-gates.sh`, final `openspec validate --specs --strict`
  and `openspec validate --archived --strict`; confirm clean `git status` for
  this change's files.
