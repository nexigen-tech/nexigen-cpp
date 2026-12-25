# Tasks

Host-metric catalog contract, governance tests, spec/docs and generated
artifacts only: no metric rename/kind/unit/label change, no production runtime
behavior/header/API change, no new compiled target or threshold/floor
lowering. Heavy builds/tests/coverage/matrix must run sequentially with
`-j 64`; never run heavy jobs concurrently (AGENTS.md). Do not touch active
`nexigen-observe` artifacts or unrelated dirty files.

## 0. Baseline and inventory

- [x] 0.1 Confirm clean baseline at `HEAD b48d19ab` (after
  `logging-file-retention-placement`): 19 modules, 633 headers (580 public + 53
  detail), 273 `src/` `.cpp`, 22 CLI tools, 218 capabilities, 1 758
  requirements, 5 189 scenarios, 103 ADRs, 394 archived changes; scenario map
  2 351 / 5 189 = 45.31 % (70 gates + 218 risk floors); platform contracts 10
  rows. Confirm `--show-facts` matches `expected-facts.tsv` `before` and
  `--check-change-facts openspec/changes/host-metric-catalog-contract` passes.
- [x] 0.2 Inventory emitted metrics for ADR 0105: 37 `kL1Catalog` descriptors
  (name/unit/kind), 19 `kSelfNames`, 2 probe state metrics, 29 probe L2 names
  (`pmu`/`resctrl`/`ebpf`/`nvme`/`gpu`); record actual label schemas per row
  from bridge/probe emission paths. Verify exact source patterns used by the
  gate against current files before freezing parser expectations.

## 1. Catalog registry and gate

- [x] 1.1 Create `quality/host-metrics.tsv` with `# catalog_version 1`, header
  `# metric<TAB>kind<TAB>unit<TAB>source<TAB>labels<TAB>status<TAB>owner`, and
  the 87 initial rows (L1/self/probe-state owned by
  `tools/nexigen-metrics-bridge`; L2 owned by `tools/nexigen-probe`; kinds
  mapped per `BridgeMetricKind`; labels subset of `source,entity,cgroup,device`
  including `source,entity`; status `stable`).
- [x] 1.2 Implement `cmake/check_host_metrics_catalog.py` per design D1/D2:
  strict catalog parser (version comment/header, metric regex/unique,
  kind/unit/source/labels/status/owner validation), platform-contract row sync
  check, source extraction (bridge `kL1Catalog` name/unit/kind, `kSelfNames`,
  probe-state names, probe L2 literal names), exact two-way match and
  kind/unit comparison, baseline `catalog_version` bump check for
  removed/changed rows, malformed/stale errors, `--root`, `--registry`,
  `--baseline`, `--git-ref`, `--report`; exit 0/1/2. No compiler/build tree.
- [x] 1.3 Update `quality/platform-contracts.tsv` with row
  `host-metric-catalog	tools/nexigen-metrics-bridge	metric-catalog	1	quality/host-metrics.tsv	catalog_version 1	0105-host-metric-catalog.md`;
  extend `cmake/check_contract_compatibility.py` `ALLOWED_KINDS` with
  `metric-catalog` and update `docs/agents/platform-contracts.md` kind list.
  Verify `python3 cmake/check_contract_compatibility.py --root . --report`
  reports 11 contracts (ADR 0105 created in task 3.2 before final run).
- [x] 1.4 Add `check_host_metrics_catalog` to
  `cmake/quality_gate_runner.py` `GATE_NAMES` near
  `check_contract_compatibility`; verify `--report` on real tree reports 87
  metrics and exits zero.

## 2. Capability, fixture test and traceability

- [x] 2.1 Add `tests/quality/host_metric_catalog_gate_test.py` (fixture trees
  only, never mutating repository) with one `# @scenario
  observe/host-metric-catalog#<heading>` beside each of 7 scenarios:
  unregistered emitted metric, stale registered metric, kind/unit mismatch,
  invalid label schema, breaking change without catalog_version bump, platform
  contract version/source mismatch, valid catalog passes. Use fixture bridges/
  probe sources, `--baseline` files and platform-contract fixture rows.
- [x] 2.2 Register `nexigen_host_metric_catalog_gate` (real root) and
  `nexigen_host_metric_catalog_gate_selftest` (fixture test) in both
  Python-present and Python-absent branches of `tests/CMakeLists.txt`
  (skip-return-77 pattern); no compiled target. Confirm new annotations remain
  provisional before archive.
- [x] 2.3 Add `observe/host-metric-catalog` row to `quality/traceability.tsv`
  (both test ids) and `quality/traceability-risk.tsv` (`standard`, floor
  `100.0`, reason host metric catalog contract, 7/7 bound). Verify
  `openspec validate host-metric-catalog-contract --strict` (requirement body
  <=500 chars, 7 scenarios) and `openspec validate --specs --strict`
  (218/0 before archive).

## 3. Rule, ADR and documentation

- [x] 3.1 Extend rule 8.7 in `docs/agents/architecture-rules.md` (or add an
  adjacent 8.8 sentence) to name host metric catalogs among registered platform
  contracts and the catalog version/source marker requirement; add AGENTS.md
  pointer; add `docs/agents/host-metrics-catalog.md` (catalog schema, source
  extraction, stable/experimental lifecycle, breaking change/version procedure,
  review checklist).
- [x] 3.2 Add `docs/adr/0105-host-metric-catalog.md` (Accepted, 2026-12-25)
  recording initial inventory/counts, label/status policy, gate/baseline
  behavior, platform contract row, rejected alternatives (duplicated literals,
  generator-only without gate, free-form names, auto-rename, catalog endpoint
  now) and verification; add its row to `docs/adr/README.md`. If added before
  archive, rebase `expected-facts.tsv` `before` `adrs` 103 -> 104 (after stays
  104).
- [x] 3.3 Update `docs/agents/quality-gates.md` gate table/current state,
  `docs/metrics-bridge.md` catalog link, `docs/architecture.md` observability
  contract note, `CHANGELOG.md` Unreleased entry, sync overview counts and
  regenerate `docs/project-overview-rus.doc`.

## 4. Archive closeout and verification

- [x] 4.1 Archive closeout: run `graphify update .`; archive the change (ADDED
  `observe/host-metric-catalog` capability with 7 scenarios); regenerate
  `quality/scenario-map.tsv` in write mode; run
  `python3 cmake/gen_scenario_map.py --root . --update-floors` per ADR 0099
  and verify 5 196 scenarios, 7 new scenarios bound, 70 gates and risk floors
  equal to all 219 capabilities; floors equal truncated measured shares.
  Refresh generated facts with
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean); verify facts: 19 modules, 633 headers (580 public + 53 detail), 273
  `source_cpp`, 22 CLI tools, capabilities 218 -> 219, requirements 1 758 ->
  1 759, scenarios 5 189 -> 5 196, ADRs 103 -> 104, archived changes 394 ->
  395; verify `docs/adr/README.md` lists all 104 ADRs and `openspec list` has
  no new active change from this work.
- [x] 4.2 Run `--check-change-facts` on the new archive and every predecessor
  archive carrying `expected-facts.tsv`; append same-commit `amendment.md`
  entries for changed actual facts (`capabilities: 219`, `requirements: 1759`,
  `scenarios: 5196`, `adrs: 104`, `archived_changes: 395`, plus earlier
  corrections if required) with exact `amendment.md` references where missing;
  re-verify.
- [x] 4.3 Run verification sequentially:
  `openspec validate host-metric-catalog-contract --strict`;
  `openspec validate --specs --strict` (219/0 after archive);
  `openspec validate --archived --strict`;
  `python3 cmake/check_host_metrics_catalog.py --root . --report`;
  `python3 tests/quality/host_metric_catalog_gate_test.py`;
  `python3 cmake/check_contract_compatibility.py --root . --report` (11
  contracts); `python3 cmake/check_ratchet.py --root .` and `--self-test`;
  `python3 cmake/gen_scenario_map.py --root . --check` and `--self-test`;
  `python3 cmake/check_traceability.py --root .` and `--self-test`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `python3 cmake/check_docs_links.py --root .`;
  `scripts/run-quality-gates.sh`. In a temporary copy verify every failure
  mode (unregistered metric, stale row, kind/unit mismatch, invalid labels,
  breaking change without version bump, platform contract version mismatch)
  fails closed; leave repository clean of scratch files.
- [x] 4.4 Because `tests/CMakeLists.txt` adds Python CTests, run
  `scripts/validate.sh --tier ci --j 64`, targeted quality CTests including
  `nexigen_host_metric_catalog_gate`,
  `nexigen_host_metric_catalog_gate_selftest` and
  `nexigen_contract_compatibility_gate`, both coverage tiers with `-j 64`,
  and canonical sequential eight-cell `scripts/run-test-matrix.sh -j 64`; all
  cells PASS with zero failures and only existing named skips; do not commit
  generated logs.
- [x] 4.5 After archive re-run
  `python3 cmake/check_host_metrics_catalog.py --root . --report`,
  `python3 cmake/check_contract_compatibility.py --root . --report`,
  `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/gen_scenario_map.py --root . --check`,
  `scripts/run-quality-gates.sh`, final `openspec validate --specs --strict`
  and `openspec validate --archived --strict`; confirm clean `git status` for
  this change's files.
