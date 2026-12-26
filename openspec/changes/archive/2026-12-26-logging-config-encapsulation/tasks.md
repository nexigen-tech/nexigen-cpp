# Tasks

Public logging config API refactor, header consolidation, guardrail
registry/gate, tests, specs/docs/traceability and generated artifacts only:
no logger runtime/output/rotation/worker behavior change, no `logging.json`
schema/platform-contract/JSON-schema catalog change, no new public header/
target/CLI/module, no `source_cpp` addition, no threshold/floor lowering
(except measured public-surface ceiling decrease). Heavy builds/tests/
coverage/matrix must run sequentially with `-j 64`; never run heavy jobs
concurrently (AGENTS.md). Do not touch unrelated dirty files.

## 0. Baseline and migration inventory

- [x] 0.1 Confirm clean baseline at `HEAD db13337c` (after
  `json-schema-enforcement`): 19 modules, 633 headers (580 public + 53
  detail), 274 `src/` `.cpp`, 23 CLI tools, 229 capabilities, 1 838
  requirements, 5 540 scenarios, 110 ADRs, 402 archived changes; scenario map
  2 702 / 5 540 = 48.77 % (70 gates + 229 risk floors); 13 platform
  contracts; 15 JSON schemas; `build-budget.tsv` public_headers 580,
  header_ratio 1.1417 (580/508), closure_over_50 2; logging 37 public
  headers; public-surface list 6. Confirm `--show-facts` matches
  `expected-facts.tsv` `before` and `--check-change-facts
  openspec/changes/logging-config-encapsulation` passes.
- [x] 0.2 Inventory every member/include/caller to migrate: flat config
  fields and JSON key mappings in `file_logger_config.cpp`,
  `console_logger_config.cpp`, `iceoryx2_logger_config.cpp`,
  `log_daemon_config.cpp`; `apply_to`/`to_string`/`validate` inline bodies;
  `logger_cold_path.hpp` helpers; all references to removed headers and
  `background_cpus`/`bg_cpu_affinity`/`max_*`/`rotation`/`initial_level`/
  `worker_poll_interval_us`/`spam_protection` in app/exec/tools/examples/tests;
  config-json/diagnostic expectations; install/packaging lists. Record exact
  registry member inventory and ADR 0112 plan.

## 1. Nested policy types and canonical placement

- [x] 1.1 Add `LoggerPolicyConfig` in
  `include/nexigen/logging/logger_options.hpp` and `FileLogPolicy` in
  `include/nexigen/logging/rotation_config.hpp` (defaults/to_string/ADL helper;
  no new public header); refactor `FileLoggerConfig`,
  `ConsoleLoggerConfig`, `Iceoryx2LoggerConfig` to embed `policy`/`file` and
  remove flat duplicates; remove `LogDaemonConfig::bg_cpu_affinity` and
  `effective_main_thread_spec`.
- [x] 1.2 Remove `background_cpus` from the three async logger configs and
  make `worker_thread`/`main_thread` canonical `runtime::ThreadSpec`; remove
  `detail::effective_worker_thread`/`background_thread_spec` fallback; update
  logger initialization (`file_logger.hpp`, `console_logger.hpp`,
  `iceoryx2_logger.hpp`, daemon) to use canonical specs directly with same
  validation/defaults.
- [x] 1.3 Migrate all in-repo callers to nested members and CPU-only specs:
  app policies (`include/nexigen/app/detail/...`),
  `include/nexigen/exec/control/execution_manager_logging.hpp`,
  `src/exec/control/execution_manager_logging.cpp`,
  `tools/nexigen-observe/src/log/observe_log.cpp`,
  `tools/nexigen-phmd/main.cpp`, `tools/nexigen-chronod/chronod_telemetry.hpp`,
  `tools/nexigen-sm/sm_telemetry.hpp`,
  `tools/nexigen-metrics-bridge/src/bridge_runtime.cpp`,
  `tools/nexigen-logd/main.cpp`, examples and tests. Preserve effective
  affinity behavior (explicit spec CPUs > pool; observe empty placement).

## 2. Header merge, plumbing extraction and surface lowering

- [x] 2.1 Move `FileLoggerConfig` into `file_logger.hpp`,
  `ConsoleLoggerConfig` into `console_logger.hpp`, and
  `Iceoryx2LoggerConfig` into `iceoryx2_logger.hpp`; delete
  `file_logger_config.hpp`, `console_logger_config.hpp`,
  `iceoryx2_logger_config.hpp` without aliases; update all includes,
  CMake/install lists, packaging smoke expectations and forward-declaration
  needs (`execution_manager_logging.hpp` etc.). Keep declarations accessible
  through owning logger headers.
- [x] 2.2 Move cold-path bodies out-of-line into existing TUs (no new
  `source_cpp`): config `to_string`/`validate`/`apply_to` bodies into
  `src/logging/{file,console,iceoryx2}_logger_config.cpp`,
  `log_daemon_config.cpp`; policy `to_string` into `logger_options.cpp`/
  `rotation.cpp`; move `apply_common_settings` into implementation helpers;
  slim `logger_cold_path.hpp` to template-required helpers
  (`throttle_error`, `map_settings`) removing removed helpers/includes.
- [x] 2.3 Implement JSON compatibility in config `.cpp` files: existing keys
  map to nested policy/file members; legacy `background_cpus` /
  `bg_cpu_affinity` accepted into canonical placement when explicit spec CPUs
  are absent; canonical `to_json` emits `worker_thread`/`main_thread` only;
  malformed docs remain atomic; unknown keys/non-objects ignored; preserve
  diagnostics/`to_string` field values.
- [x] 2.4 Lower `quality/build-budget.tsv` `public_headers` 580 -> 577 and
  measured `header_ratio` with ADR 0112 (value-named); update
  `openspec/specs/quality/public-surface/spec.md` ceiling wording/consistency
  checks and install/packaging/smoke tests; re-measure header-closure/size
  budgets and adjust includes if needed (keep closure_over_50 <= 2; raising
  requires ADR naming value). Verify `check_public_surface`,
  `check_build_budget`, `check_header_size`, `check_header_closure`,
  `check_layering`, `check_detail_privacy`, packaging smoke.

## 3. Guardrail registry, gate and tests

- [x] 3.1 Create `quality/logging-config-api.tsv` (`# logging_config_api 1`,
  header `# header<TAB>type<TAB>member<TAB>role<TAB>adr`) with exact member
  rows for `FileLoggerConfig`, `ConsoleLoggerConfig`,
  `Iceoryx2LoggerConfig`, `LogDaemonConfig`, `LoggerPolicyConfig`,
  `FileLogPolicy` (plus `RotationConfig` if scanned) and ADR
  `0112-logging-config-api.md`.
- [x] 3.2 Implement `cmake/check_logging_config_api.py` (`--root`, `--registry`,
  `--report`; exit 0/1/2): strict TSV/version/role/ADR validation,
  comment/string-safe public data-member extraction and exact comparison per
  type, nested-policy/flat-duplicate checks, removed-config-header rejection,
  report counts. Add fixture test
  `tests/quality/logging_config_api_gate_test.py` (temp fixture trees) with
  `@scenario` annotations; register `nexigen_logging_config_api_gate` and
  `nexigen_logging_config_api_gate_selftest` in both Python branches of
  `tests/CMakeLists.txt`; add `check_logging_config_api` to
  `cmake/quality_gate_runner.py`.
- [x] 3.3 Add/extend tests: nested policy defaults/diagnostics; config JSON
  compatibility/roundtrip, legacy placement-key acceptance and atomic
  rejection; `apply_to`/settings mapping; file/console/iceoryx2/daemon
  placement/rotation/retention/worker tests; app/exec/tools caller tests;
  install/public-surface expectations. Add traceability row for
  `logging/config-api` with existing/new test ids and risk row (`standard`,
  floor `100.0`, 22/22 bound). Verify
  `openspec validate logging-config-encapsulation --strict` and
  `openspec validate --specs --strict` (229/0 before archive).

## 4. Rule, ADR, specs and documentation

- [x] 4.1 Extend rule 7.8/architecture rules (or adjacent) requiring logger
  config policies in owning logger headers, nested policy composition,
  canonical ThreadSpec placement, registry row per public config member and
  gate run; add AGENTS pointer; add `docs/agents/logging-config-api.md`
  (config composition, canonical placement, legacy JSON migration, registry/
  gate workflow, breaking-change policy, review checklist).
- [x] 4.2 Add `docs/adr/0112-logging-config-api.md` (Accepted, 2026-12-26)
  recording BREAKING header/member consolidation, nested policies, canonical
  placement, legacy JSON acceptance, guardrail, rejected alternatives and
  verification; add its row to `docs/adr/README.md`. If added before archive,
  rebase `expected-facts.tsv` `before` `adrs` 110 -> 111 (after stays 111).
- [x] 4.3 Update existing logging specs (`file-logger`, `console-logger`,
  `iceoryx2-logger`, `log-daemon`, `config-json`, `logging-settings`,
  `logger-options`) for renamed members/headers/legacy placement mapping; add
  new `logging/config-api` capability spec (5 requirements, 22 scenarios).
  Update `docs/agents/quality-gates.md`, `docs/architecture.md`,
  `docs/observe.md`, `docs/exec-manifest.md`, `docs/thread-management.md`,
  logging/logger docs, `GLOSSARY.md`/`GLOSSARY_RUS.md`, `CHANGELOG.md`,
  sync overview counts and regenerate `docs/project-overview-rus.doc`.

## 5. Archive closeout and verification

- [x] 5.1 Archive closeout: run `graphify update .`; archive the change (ADDED
  `logging/config-api` capability with 5 requirements / 22 scenarios); regenerate
  `quality/scenario-map.tsv` in write mode; run
  `python3 cmake/gen_scenario_map.py --root . --update-floors` per ADR 0099 and
  verify 5 562 scenarios, 22 new scenarios bound, 70 gates and risk floors
  equal to all 230 capabilities; floors equal truncated measured shares.
  Refresh generated facts with
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean); verify facts: 19 modules, 630 headers (577 public + 53 detail), 274
  `source_cpp`, 23 CLI tools, capabilities 229 -> 230, requirements 1 838 ->
  1 843, scenarios 5 540 -> 5 562, ADRs 110 -> 111, archived changes 402 ->
  403; verify `docs/adr/README.md` lists all 111 ADRs and `openspec list` has
  no active change from this work.
- [x] 5.2 Run `--check-change-facts` on the new archive and every predecessor
  archive carrying `expected-facts.tsv`; append same-commit `amendment.md`
  entries for changed actual facts (`headers_total: 630`,
  `headers_public: 577`, `capabilities: 230`, `requirements: 1843`,
  `scenarios: 5562`, `adrs: 111`, `archived_changes: 403`, plus earlier
  corrections if required) with exact `amendment.md` references where missing;
  re-verify.
- [x] 5.3 Run verification sequentially:
  `openspec validate logging-config-encapsulation --strict`;
  `openspec validate --specs --strict` (230/0 after archive);
  `openspec validate --archived --strict`;
  `python3 cmake/check_logging_config_api.py --root . --report`;
  `python3 tests/quality/logging_config_api_gate_test.py`;
  `python3 cmake/check_public_surface.py --root .`;
  `python3 cmake/check_build_budget.py --root .`;
  `python3 cmake/check_header_size.py --root .`;
  `python3 cmake/check_header_closure.py --root .`;
  `python3 cmake/check_layering.py`;
  `python3 cmake/check_detail_privacy.py`;
  `python3 cmake/check_json_schema_compatibility.py --root . --report` (15
  schemas unchanged); `python3 cmake/check_contract_compatibility.py --root .
  --report` (13 contracts); `python3 cmake/check_ratchet.py --root .` and
  `--self-test`; `python3 cmake/gen_scenario_map.py --root . --check` and
  `--self-test`; `python3 cmake/check_traceability.py --root .` and
  `--self-test`; `python3 cmake/check_architecture_docs.py --root .` and
  `--self-test`; `python3 cmake/check_docs_links.py --root .`;
  `scripts/run-quality-gates.sh`. In a temporary copy verify failure modes
  (extra/missing/renamed registry member, flattened duplicate policy/placement
  field, removed config header present, missing/malformed ADR, stale row,
  legacy JSON `background_cpus` malformed, wrong worker spec) fail closed;
  leave repository clean of scratch files.
- [x] 5.4 Because public headers and many tests/tools change, run
  `scripts/validate.sh --tier ci --j 64`, targeted CTests including logging
  file/console/iceoryx2/daemon/config JSON/settings/retention/worker tests,
  app/exec/observe/bridge/phmd/sm/chronod integration tests,
  `nexigen_logging_config_api_gate`, `nexigen_logging_config_api_gate_selftest`,
  `nexigen_install_surface_test`, packaging smoke, both coverage tiers with
  `-j 64`, and canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; all cells PASS with zero failures and
  only existing named skips; do not commit generated logs.
- [x] 5.5 After archive re-run `check_logging_config_api.py --report`,
  `check_public_surface.py`, `check_build_budget.py`,
  `check_contract_compatibility.py --report`,
  `check_json_schema_compatibility.py --report`,
  `check_ratchet.py --root .`, `gen_scenario_map.py --root . --check`,
  `scripts/run-quality-gates.sh`, final `openspec validate --specs --strict`
  and `openspec validate --archived --strict`; confirm clean `git status` for
  this change's files.
