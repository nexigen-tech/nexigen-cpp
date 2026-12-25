# Tasks

Shared read-only host-facts layer, canonical registry/gate, adapter conversion,
tests, docs and generated artifacts only: no metric/name/unit/label/catalog
version change, no HostSnapshot/HTTP/UI schema change, no public header/target/
CLI/module change, no threshold/floor lowering. Heavy builds/tests/coverage/
matrix must run sequentially with `-j 64`; never run heavy jobs concurrently
(AGENTS.md). Do not touch unrelated dirty `docs/platform-ideas` files.

## 0. Baseline and inventory

- [x] 0.1 Confirm clean baseline at `HEAD 7329b8bc` (after `nexigen-observe`):
  19 modules, 633 headers (580 public + 53 detail), 273 `src/` `.cpp`, 23 CLI
  tools, 224 capabilities, 1 813 requirements, 5 422 scenarios, 104 ADRs, 396
  archived changes; scenario map 2 584 / 5 422 = 47.66 % (70 gates + 224 risk
  floors); `quality/platform-contracts.tsv` 11 rows; `quality/host-metrics.tsv`
  87 metrics at `catalog_version 1`. Confirm `--show-facts` matches
  `expected-facts.tsv` `before` and `--check-change-facts
  openspec/changes/host-facts-layer` passes.
- [x] 0.2 Inventory canonical host facts and source descriptors for ADR 0106:
  map all 37 `l1` metrics in `quality/host-metrics.tsv` one-to-one to bridge
  facts; enumerate observe-only facts for every existing `HostSnapshot`
  section/source and every `kHostSources` procfs/sysfs path; record exact row
  counts. Confirm existing bridge L1 metrics/labels/masks and observe
  `HostSnapshot` golden outputs are captured by tests before extraction.

## 1. Shared layer `tools/host-facts/`

- [x] 1.1 Create `tools/host-facts/` with tool-local headers under
  `include/nexigen/tools/host/` (types, `kHostSources` source registry,
  `HostFactsOptions`/`HostFactsCollector`, warning thresholds/evaluator) and
  sources under `src/`; namespace `nexigen::tools::host`; bounded fixed parsing,
  read-only `O_RDONLY | O_CLOEXEC` opens only, injectable proc/sys roots, slow
  source caching, per-source `none|missing|permission|malformed|transient`
  status and warning kinds matching current observe behavior.
- [x] 1.2 Add `tools/host-facts/CMakeLists.txt` defining STATIC
  `nexigen_host_facts` (alias `nexigen::tools::host`) linking only
  `nexigen_core` and `nexigen_runtime`, build-tree-only include dir, no install
  rules; add `tools/host-facts` from top-level `CMakeLists.txt` before
  `tools`/`tests` when `NEXIGEN_BUILD_TOOLS` is enabled with bridge, observe or
  tests (`NEXIGEN_BUILD_TESTS` keeps COM-free CTest exposure); ensure
  tools-off configurations omit the target.
- [x] 1.3 Move shared fixture corpus to `tools/host-facts/tests/fixtures/`
  covering full, missing, permission, malformed and recovery proc/sys trees;
  add `tools/host-facts/tests/host_facts_test.cpp` (`nexigen_host_facts_tests`)
  covering parsing, degradation/isolation, read-only, warning thresholds/kinds,
  caching and recovery.
- [x] 1.4 Convert `tools/nexigen-metrics-bridge/src/l1_collector.cpp` to an
  adapter over `nexigen_host_facts`: preserve `L1Collector` public API/header,
  all 37 metric names/kinds/units/labels, detail caps/ordering/`kMaxSamples`
  and availability/missing/malformed masks/errors; link `nexigen_host_facts` in
  `tools/nexigen-metrics-bridge/CMakeLists.txt`; remove direct proc/sys opens
  and parsers from the adapter. Update `nexigen_metrics_bridge_l1_tests` to
  consume the shared fixture corpus with unchanged golden expectations.
- [x] 1.5 Convert `tools/nexigen-observe/src/host/host_collector.cpp` to an
  adapter over `nexigen_host_facts`: preserve `HostCollectorOptions`,
  `HostCollector` public API, `HostSnapshot` sections/fields, source statuses
  and warning kinds/JSON/HTTP/UI/offline output; link `nexigen_host_facts` in
  `tools/nexigen-observe/CMakeLists.txt`; remove direct proc/sys opens and
  parsers from the adapter. Update `nexigen_observe_host_tests` to consume the
  shared fixture corpus with unchanged golden expectations.

## 2. Canonical registry, gate and platform contract

- [x] 2.1 Create `quality/host-facts.tsv` with `# facts_version 1`, header
  `# fact<TAB>kind<TAB>unit<TAB>source<TAB>bridge_metric<TAB>observe_path<TAB>status<TAB>owner`,
  and the measured initial facts: all 37 bridge `l1` mappings one-to-one plus
  observe-only facts for every host snapshot section/source; owners
  `tools/host-facts`; statuses `stable`.
- [x] 2.2 Implement `cmake/check_host_facts.py` per design D2:
  strict registry/schema/version parser, `host-facts` platform-contract sync,
  one-to-one `l1` metric coverage and kind check against
  `quality/host-metrics.tsv`, `kHostSources` extraction/validation,
  observe-path contract validation, adapter include/link/no-direct-open checks,
  shared-source read-only check, baseline `facts_version` bump check for
  removed/changed rows, `--root`, `--registry`, `--baseline`, `--git-ref`,
  `--report`; exit 0/1/2. No compiler/build tree.
- [x] 2.3 Add `host-facts` row to `quality/platform-contracts.tsv`
  (`host-facts\ttools/host-facts\thost-fact-model\t1\tquality/host-facts.tsv\tfacts_version 1\t0106-host-facts-layer.md`);
  extend `cmake/check_contract_compatibility.py` `ALLOWED_KINDS` with
  `host-fact-model`; update `docs/agents/platform-contracts.md` kind list.
  Verify `check_contract_compatibility.py --root . --report` reports 12
  contracts after ADR 0106 exists.
- [x] 2.4 Add `check_host_facts` to `cmake/quality_gate_runner.py` near
  `check_host_metrics_catalog`; verify `check_host_facts.py --root . --report`
  reports fact/mapping/source counts and exits zero.

## 3. Capability, fixture tests and traceability

- [x] 3.1 Add `tests/quality/host_facts_gate_test.py` (fixture trees only,
  never mutating repository) with `# @scenario tools/host-facts#<heading>`
  annotations covering all 24 scenarios: shared target/layout checks, adapter
  direct-parser rejection, registry schema/uniqueness, bridge one-to-one
  mapping, breaking version bump, platform contract sync, orphan/unregistered
  mapping failure, read-only shared-source check, observe-path validation and
  valid baseline passes. Add matching `@scenario` annotations in
  `nexigen_host_facts_tests`, bridge L1 and observe host tests.
- [x] 3.2 Register `nexigen_host_facts_gate` (real root) and
  `nexigen_host_facts_gate_selftest` (fixture test) in both Python branches of
  `tests/CMakeLists.txt` (skip-return-77 pattern); register
  `nexigen_host_facts_tests` from `tools/host-facts/CMakeLists.txt` when tests
  are enabled; confirm CTest exposure in COM and COM-free configurations.
- [x] 3.3 Add `tools/host-facts` rows to `quality/traceability.tsv` (existing
  test ids: shared, bridge L1, observe host, gate/selftest) and
  `quality/traceability-risk.tsv` (`critical`, floor `100.0`, reason shared
  read-only host-fact layer and contract; measured 24/24 bound). Verify
  `openspec validate host-facts-layer --strict` and
  `openspec validate --specs --strict` (224/0 before archive).

## 4. Rule, ADR and documentation

- [x] 4.1 Extend rule 3.7 in `docs/agents/architecture-rules.md` to name
  `tools/host-facts/` as the single read-only procfs/sysfs owner for
  host/hardware tools (build-tree-only, no installed headers/rank, links only
  downward modules) and add AGENTS pointer; add `docs/agents/host-facts.md`
  (source registry, fact registry schema, adapter mapping rules, version/ADR
  procedure, review checklist).
- [x] 4.2 Add `docs/adr/0106-host-facts-layer.md` (Accepted, 2026-12-26)
  recording baseline inventory/counts, shared model/adapter mapping, contract
  row, rejected alternatives and verification; add its row to
  `docs/adr/README.md`. If added before archive, rebase
  `expected-facts.tsv` `before` `adrs` 104 -> 105 (after stays 105).
- [x] 4.3 Update `docs/agents/host-metrics-catalog.md` (fact source of truth
  linkage), `docs/agents/quality-gates.md` (new gate/contract counts, current
  state), `docs/architecture.md`, `docs/observe.md`, `docs/metrics-bridge.md`,
  `GLOSSARY.md`/`GLOSSARY_RUS.md` (host facts / host-fact registry terms),
  `CHANGELOG.md` Unreleased entry, sync overview counts and regenerate
  `docs/project-overview-rus.doc`.

## 5. Archive closeout and verification

- [x] 5.1 Archive closeout: run `graphify update .`; archive the change (ADDED
  `tools/host-facts` capability with 5 requirements / 24 scenarios); regenerate
  `quality/scenario-map.tsv` in write mode; run
  `python3 cmake/gen_scenario_map.py --root . --update-floors` per ADR 0099 and
  verify 5 446 scenarios, 24 new scenarios bound, 70 gates and risk floors
  equal to all 225 capabilities; floors equal truncated measured shares.
  Refresh generated facts with
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean); verify facts: 19 modules, 633 headers (580 public + 53 detail), 273
  `source_cpp`, 23 CLI tools, capabilities 224 -> 225, requirements 1 813 ->
  1 818, scenarios 5 422 -> 5 446, ADRs 104 -> 105, archived changes 396 ->
  397; verify `docs/adr/README.md` lists all 105 ADRs and `openspec list` has
  no active change from this work.
- [x] 5.2 Run `--check-change-facts` on the new archive and every predecessor
  archive carrying `expected-facts.tsv`; append same-commit `amendment.md`
  entries for changed actual facts (`capabilities: 225`, `requirements: 1818`,
  `scenarios: 5446`, `adrs: 105`, `archived_changes: 397`, plus earlier
  corrections if required) with exact `amendment.md` references where missing;
  re-verify.
- [x] 5.3 Run verification sequentially:
  `openspec validate host-facts-layer --strict`;
  `openspec validate --specs --strict` (225/0 after archive);
  `openspec validate --archived --strict`;
  `python3 cmake/check_host_facts.py --root . --report`;
  `python3 tests/quality/host_facts_gate_test.py`;
  `python3 cmake/check_contract_compatibility.py --root . --report` (12
  contracts); `python3 cmake/check_host_metrics_catalog.py --root . --report`
  (87 metrics, v1); `python3 cmake/check_ratchet.py --root .` and `--self-test`;
  `python3 cmake/gen_scenario_map.py --root . --check` and `--self-test`;
  `python3 cmake/check_traceability.py --root .` and `--self-test`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `python3 cmake/check_layering.py`; `python3 cmake/check_public_surface.py
  --root .`; `python3 cmake/check_build_budget.py --root .`;
  `python3 cmake/check_docs_links.py --root .`;
  `scripts/run-quality-gates.sh`. In a temporary copy verify every failure mode
  (unknown source, duplicate/unknown bridge mapping, kind mismatch, observe path
  missing, adapter direct open, write primitive in shared layer, breaking fact
  change without version bump, platform contract version/marker mismatch) fails
  closed; leave repository clean of scratch files.
- [x] 5.4 Because CMake targets/tests change, run
  `scripts/validate.sh --tier ci --j 64`, targeted CTests including
  `nexigen_host_facts_tests`, `nexigen_host_facts_gate`,
  `nexigen_host_facts_gate_selftest`, `nexigen_metrics_bridge_l1_tests`,
  `nexigen_observe_host_tests`, both coverage tiers with `-j 64`, and canonical
  sequential eight-cell `scripts/run-test-matrix.sh -j 64`; all cells PASS with
  zero failures and only existing named skips; do not commit generated logs.
- [x] 5.5 After archive re-run `check_host_facts.py --root . --report`,
  `check_contract_compatibility.py --root . --report`,
  `check_host_metrics_catalog.py --root . --report`,
  `check_ratchet.py --root .`, `gen_scenario_map.py --root . --check`,
  `scripts/run-quality-gates.sh`, final `openspec validate --specs --strict`
  and `openspec validate --archived --strict`; confirm clean `git status` for
  this change's files.
