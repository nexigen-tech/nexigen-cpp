# Tasks

Unified config API registry/gate migration and documentation/traceability only:
no runtime code, public headers, `source_cpp`, CLI, JSON schema or platform
contract changes; no weakening of existing logging checks; no threshold/floor
lowering. Heavy builds/tests/coverage run sequentially with `-j 64`; the full
eight-cell matrix is intentionally run once in the final
`app-settings-validation` wave. Do not touch unrelated dirty files. This
change is the foundation for
`metrics-config-validation`, `tracing-config-validation`,
`chrono-config-validation`, `com-spool-config-validation` and
`app-settings-validation`.

## 0. Baseline

- [ ] 0.1 Confirm clean baseline at `HEAD 57dc2372` (after
  `validated-logger-config`): 19 modules, 630 headers (577 public + 53
  detail), 274 `source_cpp`, 23 CLI tools, 231 capabilities, 1 848
  requirements, 5 584 scenarios, 112 ADRs, 404 archived changes; scenario map
  2 746 / 5 584 = 49.18 %; logging registry v2 6 types / 30 raw members / 4
  validated types; 13 platform contracts; 19 JSON schemas. Confirm facts match
  `expected-facts.tsv` `before`.
- [ ] 0.2 Inventory all references to `logging-config-api`,
  `check_logging_config_api`, `nexigen_logging_config_api_gate` and old
  registry/test paths (`AGENTS.md`, rule 7.9, docs, quality-gates, traceability,
  CMake, runner) for migration.

## 1. Unified registry and gate

- [ ] 1.1 Create `quality/config-api.tsv` (`# config_api 1`, header
  `module header type member role adr`); migrate all 34 logging rows
  (30 raw members + 4 validated types) with module `logging`, unchanged
  header/type/member/role/ADR values (0112/0113).
- [ ] 1.2 Implement `cmake/check_config_api.py` from the logging gate with
  shared parser/member extractor and data-driven `MODULE_RULES` table: module/
  header validation, raw member comparison, `member=-` validated-config
  zero-public-field/private/factory checks, required nested members, forbidden
  flat fields, removed headers, ADR naming, report counts; exit 0/1/2. Preserve
  every logging rule and error behavior; support a second module fixture rule
  set without code forks.
- [ ] 1.3 Replace fixture test with `tests/quality/config_api_gate_test.py`
  covering logging migration, second module rules, extra/missing/renamed
  members, flattened duplicates, removed header, bad ADR/module/header, validated
  type public field/missing factory; update `tests/CMakeLists.txt` both Python
  branches to `nexigen_config_api_gate`/`nexigen_config_api_gate_selftest`
  (skip-return-77), update `cmake/quality_gate_runner.py` to
  `check_config_api`, delete old gate/test/registry with no wrappers. Verify
  `check_config_api.py --root . --report` reports logging types/members/
  validated counts.

## 2. Capability, traceability, ADR and docs

- [ ] 2.1 Add `quality/config-api` capability rows to `quality/traceability.tsv`
  (new gate/selftest and existing logging test ids) and
  `quality/traceability-risk.tsv` (`standard`, floor `100.0`, 16/16 bound);
  update `logging/config-api` traceability row test ids to new CTest names.
  Annotate tests with `@scenario quality/config-api#<heading>` for all 16
  scenarios. Verify `openspec validate config-api-guardrail --strict` and
  `openspec validate --specs --strict` (231/0 before archive).
- [ ] 2.2 Update rule 7.9 and AGENTS pointer to the unified
  `quality/config-api.tsv`/`check_config_api.py` workflow (module rule table,
  validated-type rows, log rows migrated); add `docs/agents/config-api.md`
  (registry schema, module rule table extension, validated-type checks, ADR
  naming, review checklist); update `docs/agents/logging-config-api.md`,
  `validated-logger-config.md`, `quality-gates.md`, `architecture.md`,
  CHANGELOG, glossaries where needed. Add
  `docs/adr/0114-config-api-guardrail.md` (Accepted, 2026-12-26) recording
  migration/rules/extension workflow, rejected alternatives (per-module copied
  gates/registries, keeping logging names with aliases, generic gate without
  module rules) and verification; add `docs/adr/README.md` row. If added before
  archive rebase `expected-facts.tsv` `before` `adrs` 112 -> 113.

## 3. Archive closeout and verification

- [ ] 3.1 Archive closeout: `graphify update .`; archive change (ADDED
  `quality/config-api` capability 4 req/16 scenarios); regenerate scenario map
  and `gen_scenario_map.py --update-floors` per ADR 0099; verify 5 600 scenarios,
  16 new bound, 70 gates and floors for all 232 capabilities; refresh facts with
  `check_architecture_docs.py --root . --write` twice; verify 19 modules, 630
  headers (577+53), 274 `source_cpp`, 23 CLI, capabilities 231->232,
  requirements 1 848->1 852, scenarios 5 584->5 600, ADRs 112->113, archived
  404->405; `openspec list` shows no active change from this work.
- [ ] 3.2 Check `--check-change-facts` on new archive and predecessors; append
  same-commit `amendment.md` entries for changed facts (capabilities 232,
  requirements 1852, scenarios 5600, adrs 113, archived_changes 405) with exact
  references; leave repository clean.
- [ ] 3.3 Verify sequentially: `openspec validate config-api-guardrail
  --strict`; `openspec validate --specs --strict` (232/0 after archive);
  `openspec validate --archived --strict`;
  `python3 cmake/check_config_api.py --root . --report`;
  `python3 tests/quality/config_api_gate_test.py`;
  `python3 cmake/check_ratchet.py --root .` and `--self-test`;
  `python3 cmake/gen_scenario_map.py --root . --check` and `--self-test`;
  `python3 cmake/check_traceability.py --root .` and `--self-test`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `python3 cmake/check_docs_links.py --root .`;
  `scripts/run-quality-gates.sh`. In temporary copy verify failure modes
  (duplicate row, bad module/header, validated public field/missing factory,
  flattened duplicate, removed header, malformed ADR, stale row) fail closed.
- [ ] 3.4 Because tests/CMake change run `scripts/validate.sh --tier ci --j 64`,
  targeted CTests `nexigen_config_api_gate`,
  `nexigen_config_api_gate_selftest`, `nexigen_logging_config_api_gate` absence
  check, and both coverage tiers with `-j 64`; all PASS with zero failures and
  only existing named skips; no generated logs committed. The full eight-cell
  test matrix is deferred to the final `app-settings-validation` wave and
  runs once on the accumulated tree.
- [ ] 3.5 After archive re-run `check_config_api.py --root . --report`,
  `check_ratchet.py`, `gen_scenario_map.py --check`,
  `scripts/run-quality-gates.sh`, final `openspec validate --specs --strict`
  and `--archived --strict`; clean `git status`.
