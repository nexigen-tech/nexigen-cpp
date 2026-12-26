# Tasks

Immutable validated logger config types/factories, centralized invariant
validation, validated logger/daemon initializers, four registered
logger-config JSON schemas with generated validators/profiles/coverage/
conformance, guardrail registry v2, tests/docs/traceability and generated
artifacts only: no public header count growth (577/630), no new module/rank/
target/CLI, no `source_cpp` growth, no logger runtime/output/default/error
token/hot-path change, no `logging.json` schema/platform-contract change, no
threshold/floor lowering. Heavy builds/tests/coverage/matrix must run
sequentially with `-j 64`; never run heavy jobs concurrently (AGENTS.md). Do
not touch unrelated dirty files.

## 0. Baseline and inventory

- [x] 0.1 Confirm clean baseline at `HEAD 26be255b` (after
  `logging-config-encapsulation`): 19 modules, 630 headers (577 public + 53
  detail), 274 `source_cpp`, 23 CLI tools, 230 capabilities, 1 843
  requirements, 5 562 scenarios, 111 ADRs, 403 archived changes; scenario map
  2 724 / 5 562 = 48.98 % (70 gates + 230 risk floors); 13 platform
  contracts; 15 JSON schemas at `schemas_version 1` (11 config + 4 output,
  `migration_candidates=0`); field coverage 964 paths / 1 834 rows / 37
  probes; logging config API registry v1 6 types / 30 members / 6 headers.
  Confirm `--show-facts` matches `expected-facts.tsv` `before` and
  `--check-change-facts openspec/changes/validated-logger-config` passes.
- [x] 0.2 Inventory existing invariants and JSON dialects for ADR 0113:
  extract exact checks/order/tokens from `FileLogger::config_error`,
  `ConsoleLogger::config_error`, `Iceoryx2LoggerConfig::validate`,
  `LogDaemonConfig` parser/daemon checks, `from_json`/`apply_to`/settings
  mapping; capture current valid/invalid config corpus and logger/daemon
  behavior; list exact JSON keys/legacy placement keys and schema bounds for
  four schemas; identify all callers/tests to update.

## 1. Validated types, factories and centralized invariants

- [x] 1.1 Add private immutable `ValidatedFileLoggerConfig`,
  `ValidatedConsoleLoggerConfig`, `ValidatedIceoryx2LoggerConfig` and
  `ValidatedLogDaemonConfig` types in existing `file_logger.hpp`,
  `console_logger.hpp`, `iceoryx2_logger.hpp`, `log_daemon_config.hpp` with
  read-only accessors/`to_string`, private members, no public data fields/
  setters, friend factories `make_validated_*_config(const RawConfig&,
  std::string_view* failure_field = nullptr) -> core::Result<Validated...>`;
  no new public header.
- [x] 1.2 Create private `src/logging/logger_config_validation.hpp` with the
  single rule table/helpers for all four config invariants (strings/paths/
  NUL/bounds, throttle, rotation, retention/poll, worker/main ThreadSpec,
  service-name/run-scope, Iceoryx2 capacity constants) preserving exact field
  tokens and failure precedence; include only from existing logging `.cpp`
  TUs (no new `source_cpp`).
- [x] 1.3 Implement the four factories in existing
  `src/logging/{file_logger_config,console_logger_config,
  iceoryx2_logger_config,log_daemon_config}.cpp` using the shared validation
  unit; success returns validated value, failure returns `InvalidArgument` and
  optional field token with no partial mutation. Add factory equivalence tests
  against old `config_error`/`validate`/parser corpus (valid/invalid/field
  order/atomicity).

## 2. Logger/daemon integration and compatibility

- [x] 2.1 Add `initialize(const Validated*Config&, M* meter = nullptr) noexcept`
  overloads to `FileLogger`, `ConsoleLogger` and `Iceoryx2Logger` using
  read-only accessors directly without re-running config invariants; preserve
  worker/rotation/retention/placement/output behavior and compile-time
  capacity checks. Keep raw `initialize(const RawConfig&, M*)` and
  `config_error`/`validate()` compatibility methods delegating through the
  shared factory/unit with identical diagnostics.
- [x] 2.2 Wire settings mapping: `initialize(const Settings&)`/apply_to flow
  produces raw DTO, validates through factory, delegates validated initialize;
  preserve `logging.json` defaults/redaction/capacity diagnostics. Update
  internal callers (app policies, execution_manager, observe, tools, examples,
  tests) to validated path where natural while raw overload tests stay green.
- [x] 2.3 Update `nexigen-logd` to obtain `ValidatedLogDaemonConfig` via
  factory before applying `main_thread`; keep `parse_log_daemon_config`/CLI
  errors and behavior unchanged. Add tests that invalid configs cannot reach
  logger/daemon initialization through validated types and raw overloads
  behave identically.

## 3. Logger-config JSON schemas, generated validation and coverage

- [x] 3.1 Add four catalog rows to `quality/json-schemas.tsv` (15 -> 19,
  config 11 -> 15, owner `logging`, kind `config`, version 1, status
  `stable`, ADR 0113): `file-logger-config`, `console-logger-config`,
  `iceoryx2-logger-config`, `log-daemon-config`; create draft 2020-12 schema
  files `schemas/config/*.schema.json` matching current keys/types/bounds,
  `additionalProperties: true`, canonical placement keys and legacy
  `background_cpus`/`bg_cpu_affinity` read fields; add valid/invalid golden
  examples under `schemas/examples/<schema>/`.
- [x] 3.2 Add `partial` profiles for four config schemas to
  `quality/json-schema-profiles.tsv` (13 -> 17 profiles); extend
  `cmake/generate_json_schema_contracts.py` output/regeneration so
  `src/logging/generated/json_schema_validation.hpp` and production manifest
  v2 include validators/profile functions for four new schemas (fresh,
  deterministic; drift gate green). Integrate generated structural validation
  in logger-config `from_json`/daemon parser before projection/factory
  (consumed results, no behavior change; enforcement gate green).
- [x] 3.3 Extend `quality/json-schema-field-coverage.tsv`, probe registry and
  field-coverage fixtures/partial probes for every property path of four new
  config schemas (`emitter`, `parser`, `parser-partial`); extend conformance/
  parity tests with valid/invalid/legacy/partial logger-config fixtures;
  verify `check_json_schema_compatibility.py --report` (19 schemas, config 15,
  `migration_candidates=0`), `check_json_contract_generated.py --report`,
  `check_json_schema_field_coverage.py --report`,
  `check_json_schema_enforcement.py --report`.

## 4. Guardrail registry v2, capability, traceability and docs

- [x] 4.1 Bump `quality/logging-config-api.tsv` to `# logging_config_api 2`;
  add validated type rows (`member=-`, role `validated-config`, ADR 0113) for
  `ValidatedFileLoggerConfig`, `ValidatedConsoleLoggerConfig`,
  `ValidatedIceoryx2LoggerConfig`, `ValidatedLogDaemonConfig`; extend
  `cmake/check_logging_config_api.py`/fixture test to validate zero public data
  members, private storage/accessors and matching
  `make_validated_*_config` declaration for validated types; keep raw member
  comparison/composition checks; verify report shows 10 types, 30 raw members,
  4 validated types, 6 headers.
- [x] 4.2 Add traceability/risk rows for `logging/validated-config`
  (`standard`, floor `100.0`, 22/22 bound) naming existing/new test ids;
  annotate tests with `@scenario logging/validated-config#<heading>` for all 22
  scenarios; verify `openspec validate validated-logger-config --strict` and
  `openspec validate --specs --strict` (230/0 before archive).
- [x] 4.3 Extend rule 7.9/8.7 in `docs/agents/architecture-rules.md`
  (parse-don't-validate factory -> immutable validated config before
  logger/daemon use, raw DTOs input-only, centralized invariants, registered
  logger-config JSON schemas) + AGENTS pointer; add
  `docs/agents/validated-logger-config.md`; update
  `docs/agents/logging-config-api.md`, logging specs (`file-logger`,
  `console-logger`, `iceoryx2-logger`, `log-daemon`, `config-json`,
  `logging-settings`, `logger-options`), quality-gates, architecture, observe,
  exec-manifest, thread-management, glossaries. Add
  `docs/adr/0113-validated-logger-config.md` (Accepted, 2026-12-26) recording
  validated types/factories, centralized invariants, validated initializers,
  four JSON schemas, registry v2, rejected alternatives and verification; add
  its row to `docs/adr/README.md`. If added before archive, rebase
  `expected-facts.tsv` `before` `adrs` 111 -> 112 (after stays 112).
  Update CHANGELOG, generated facts/overviews, Russian `.doc` and append-only
  amendments.

## 5. Archive closeout and verification

- [x] 5.1 Archive closeout: run `graphify update .`; archive the change (ADDED
  `logging/validated-config` capability with 5 requirements / 22 scenarios);
  regenerate `quality/scenario-map.tsv` in write mode; run
  `python3 cmake/gen_scenario_map.py --root . --update-floors` per ADR 0099 and
  verify 5 584 scenarios, 22 new scenarios bound, 70 gates and risk floors
  equal to all 231 capabilities; floors equal truncated measured shares.
  Refresh generated facts with
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean); verify facts: 19 modules, 630 headers (577 public + 53 detail), 274
  `source_cpp`, 23 CLI tools, capabilities 230 -> 231, requirements 1 843 ->
  1 848, scenarios 5 562 -> 5 584, ADRs 111 -> 112, archived changes 403 ->
  404; verify `docs/adr/README.md` lists all 112 ADRs and `openspec list` has
  no active change from this work.
- [x] 5.2 Run `--check-change-facts` on the new archive and every predecessor
  archive carrying `expected-facts.tsv`; append same-commit `amendment.md`
  entries for changed actual facts (`capabilities: 231`,
  `requirements: 1848`, `scenarios: 5584`, `adrs: 112`,
  `archived_changes: 404`, plus earlier corrections if required) with exact
  `amendment.md` references where missing; re-verify.
- [x] 5.3 Run verification sequentially:
  `openspec validate validated-logger-config --strict`;
  `openspec validate --specs --strict` (231/0 after archive);
  `openspec validate --archived --strict`;
  `python3 cmake/check_logging_config_api.py --root . --report`;
  `python3 tests/quality/logging_config_api_gate_test.py`;
  `python3 cmake/check_json_schema_compatibility.py --root . --report` (19
  schemas, config=15, `migration_candidates=0`);
  `python3 cmake/check_json_contract_generated.py --root . --report`;
  `python3 cmake/check_json_schema_field_coverage.py --root . --report`;
  `python3 cmake/check_json_schema_enforcement.py --root . --report`;
  `python3 tests/quality/json_contract_generated_gate_test.py`;
  `python3 tests/quality/json_schema_field_coverage_gate_test.py`;
  `python3 tests/quality/json_schema_enforcement_gate_test.py`;
  `python3 tests/quality/json_schema_engine_test.py`;
  `python3 cmake/check_contract_compatibility.py --root . --report` (13
  contracts); `python3 cmake/check_ratchet.py --root .` and `--self-test`;
  `python3 cmake/gen_scenario_map.py --root . --check` and `--self-test`;
  `python3 cmake/check_traceability.py --root .` and `--self-test`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `python3 cmake/check_layering.py`; `check_public_surface`,
  `check_build_budget`, `check_header_size`, `check_header_closure`,
  `check_json_free`, `check_docs_links`; `scripts/run-quality-gates.sh`. In a
  temporary copy verify failure modes (invalid config accepted by factory,
  raw overload diverges from factory token, validated type gets public field/
  setter or missing factory, JSON schema drift/legacy placement rejected,
  uncovered schema property, generated validator ignored in parser, registry
  v2 malformed row) fail closed; leave repository clean of scratch files.
- [x] 5.4 Because public headers/templates/logging parsers/tests change, run
  `scripts/validate.sh --tier ci --j 64`, targeted CTests including logging
  file/console/iceoryx2/daemon/config-json/settings/retention/rotation/worker
  tests, app/exec/observe/bridge/logd tests, schema
  compatibility/generated/field-coverage/enforcement gates,
  `nexigen_json_schema_conformance_tests`,
  `nexigen_observe_json_schema_conformance_tests`,
  `nexigen_logging_config_api_gate`/selftest, both coverage tiers with
  `-j 64`, and canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; all cells PASS with zero failures and
  only existing named skips; do not commit generated logs.
- [x] 5.5 After archive re-run `check_logging_config_api.py --report`,
  `check_json_schema_compatibility.py --report`,
  `check_json_contract_generated.py --report`,
  `check_json_schema_field_coverage.py --report`,
  `check_json_schema_enforcement.py --report`,
  `check_contract_compatibility.py --report`,
  `check_public_surface.py`, `check_build_budget.py`,
  `check_ratchet.py --root .`, `gen_scenario_map.py --root . --check`,
  `scripts/run-quality-gates.sh`, final `openspec validate --specs --strict`
  and `openspec validate --archived --strict`; confirm clean `git status` for
  this change's files.
