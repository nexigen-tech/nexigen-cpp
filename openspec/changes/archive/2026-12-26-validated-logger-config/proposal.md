# Proposal

## Why

`logging-config-encapsulation` (ADR 0112) grouped logger config members into
nested policies, canonicalized placement and added a field registry, but the
configuration model is still **mutable aggregate plus deferred validation**:

- `FileLoggerConfig`, `ConsoleLoggerConfig`, `Iceoryx2LoggerConfig` and
  `LogDaemonConfig` expose mutable public fields; callers can construct or
  mutate incoherent values (empty/overlong paths, invalid throttle/rotation,
  invalid `ThreadSpec`, mismatched capacities) and only discover the error at
  `Logger::initialize` or daemon startup;
- invariants are split across `FileLogger::config_error`,
  `ConsoleLogger::config_error`, `Iceoryx2LoggerConfig::validate`,
  `LogDaemonConfig` JSON parser, `apply_to`, and `from_json` checks, so the
  same rule can drift between validation sites and JSON/logger behavior;
- logger-config JSON dialects (`FileLoggerConfig`, `ConsoleLoggerConfig`,
  `Iceoryx2LoggerConfig`, `LogDaemonConfig`) are external contracts but are
  not registered in `quality/json-schemas.tsv` (only the suite `logging.json`
  `logging-config` schema is), so their JSON keys/legacy placement keys lack
  schema-level compatibility and field coverage;
- the public config API still accepts invalid states because validated field
  values live only transiently in factory functions or logger `initialize`.

This change applies **parse-don't-validate** to logger construction:
`Validated{File,Console,Iceoryx2,LogDaemon}Config` immutable values created by
factories from a single private invariant unit, logger `initialize` overloads
accepting only validated configs, centralized structural JSON validation via
registered JSON schemas, and updated config API guardrail/registry + ADR 0113.
Existing runtime output, retention/rotation, placement behavior, defaults,
diagnostics and compatibility raw overloads are preserved.

Baseline on clean `HEAD 26be255b` (after `logging-config-encapsulation`): 19
modules, 630 headers (577 public + 53 detail), 274 `src/` `.cpp`, 23 CLI
tools, 230 capabilities, 1 843 requirements, 5 562 scenarios, 111 ADRs, 403
archived changes; scenario map 2 724 / 5 562 = 48.98 % (70 ratchet gates + 230
risk floors); 13 platform contracts; 15 JSON schemas at `schemas_version 1`
(11 config + 4 output kinds; `migration_candidates=0`); JSON field coverage
964 paths / 1 834 rows / 37 probes; logging config API registry v1: 6
types / 30 members / 6 headers.

## What Changes

- **Add immutable validated config types in existing public headers.**
  - `ValidatedFileLoggerConfig` in `file_logger.hpp`,
    `ValidatedConsoleLoggerConfig` in `console_logger.hpp`,
    `ValidatedIceoryx2LoggerConfig` in `iceoryx2_logger.hpp`,
    `ValidatedLogDaemonConfig` in `log_daemon_config.hpp`: private data
    members, read-only accessors (`app_name()`, `base_dir()`, `policy()`,
    `file()`, `throttle()`, `worker_thread()`/`main_thread()`, etc.), no
    public fields/setters, `to_string()` diagnostics; no new public headers
    (public headers stay 577 / 630 total).
  - Factories `make_validated_file_logger_config(const FileLoggerConfig&,
    std::string_view* failure_field = nullptr) -> core::Result<ValidatedFileLoggerConfig>`
    (and console/iceoryx2/daemon equivalents) return the immutable value on
    success and `InvalidArgument` plus the existing canonical field token on
    failure. Raw config structs remain untrusted construction DTOs.
- **Centralize logger invariants in one private validation unit.** Add
  `src/logging/logger_config_validation.hpp` (private, included by existing
  config/logger `.cpp` TUs; no `source_cpp` change) containing the single
  rule tables/functions for string/path bounds, throttle, rotation/retention,
  poll interval, worker/main `ThreadSpec`, service-name/run-scope and
  Iceoryx2 capacity checks, preserving exact field tokens/precedence. Use it
  from every factory, JSON/config loaders and compatibility wrappers; do not
  duplicate checks in logger templates.
- **Logger and daemon accept validated configs.** Add
  `initialize(const Validated*Config&, M* meter = nullptr) noexcept`
  overloads to `FileLogger`, `ConsoleLogger`, `Iceoryx2Logger` that use
  read-only accessors directly (no revalidation of config invariants; keep
  compile-time capacity/parameter checks where template-specific). Existing
  raw-config overloads and `config_error`/`validate()` compatibility methods
  delegate through the factory (preserving current `InvalidArgument`/field
  diagnostics), and `initialize(const Settings&)` maps settings → DTO →
  factory → validated initialize. `nexigen-logd` loads/creates
  `ValidatedLogDaemonConfig` before applying `main_thread`.
- **Register four logger-config JSON schemas.** Add `file-logger-config`,
  `console-logger-config`, `iceoryx2-logger-config` and `log-daemon-config`
  (owner `logging`, kind `config`, version 1, `schemas/config/*.schema.json`,
  ADR 0113) to `quality/json-schemas.tsv` (15 -> 19 schemas; config 11 -> 15),
  with golden valid/invalid examples matching current JSON dialects,
  canonical `worker_thread`/`main_thread` keys and legacy
  `background_cpus`/`bg_cpu_affinity` acceptance, plus generated production
  validators/descriptors (`src/logging/generated/`), `partial` profiles in
  `quality/json-schema-profiles.tsv`, `emitter`/`parser`/`parser-partial`
  field-coverage rows/probes/fixtures and conformance/parity coverage.
  Structural JSON validation runs through generated validators; factory then
  applies semantic invariants and returns `Validated*Config`. `logging.json`
  (`logging-config`) schema and platform contracts stay unchanged (13
  contracts; `json-schema-catalog` v1; `migration_candidates=0`; catalog
  `schemas_version 1`).
- **Update the public config API guardrail.** Bump
  `quality/logging-config-api.tsv` to `# logging_config_api 2`: keep the 30
  raw policy/config member rows and add row(s) for each `Validated*Config`
  type (`member = -`, role `validated-config`, ADR 0113); extend
  `cmake/check_logging_config_api.py` to validate member=`-` only for
  validated types, verify each such type has zero public data members, private
  storage and read-only accessors, and declares its `make_validated_*_config`
  factory in the owning header. Update fixture tests for the v2 registry.
- **Preserve behavior and compatibility.** Existing logger output formats,
  rotation/retention, worker/main affinity/scheduling, defaults, error codes,
  diagnostics, `logging.json` settings mapping and hot paths stay unchanged;
  all old raw-config call sites keep compiling and behave identically through
  the delegating overloads. Migrate key internal callers (app policies,
  execution_manager, observe, tools, examples, tests) to validated types where
  natural; no forced breaking removal of raw configs in this change.
- **Capability, traceability, ADR and docs.** Add capability
  `logging/validated-config` with 5 requirements and 22 scenarios; add
  `quality/traceability.tsv`/risk row (`standard`, floor `100.0`, 22/22
  bound); regenerate scenario map/floors; add ADR **0113**
  (`0113-validated-logger-config.md`, Accepted, 2026-12-26), new
  `docs/agents/validated-logger-config.md`, updates to
  `docs/agents/logging-config-api.md`, `architecture-rules.md`, AGENTS,
  `quality-gates.md`, `architecture.md`, `observe.md`, `exec-manifest.md`,
  `thread-management.md`, logging docs/specs (`file-logger`,
  `console-logger`, `iceoryx2-logger`, `log-daemon`, `config-json`,
  `logging-settings`, `logger-options`), `GLOSSARY.md`/`GLOSSARY_RUS.md`,
  `CHANGELOG.md`, generated facts/overview, Russian `.doc` and append-only
  amendments.

## Capabilities

### New Capabilities

- `logging/validated-config`: immutable `Validated*Config` values and
  factories, centralized invariant validation, validated logger/daemon
  initializers with delegating legacy overloads, four registered
  logger-config JSON schemas/validators/coverage, guardrail registry v2,
  behavior compatibility, traceability and docs (5 requirements, 22
  scenarios).

### Modified Capabilities

_None in the new-capability delta; affected existing logging specs are
updated in place for validated construction/JSON schema registration as
recorded in ADR 0113._

## Impact

- **Performance, latency, memory:** cold config construction/parsing only;
  validated objects own the same strings/nested values (no new allocation on
  hot paths), loggers read const accessors at initialization; zero runtime
  behavior/format/affinity change and 0 hot-path overhead.
- **Code/build:** existing `include/nexigen/logging/{file_logger,console_logger,
  iceoryx2_logger,logger_options,rotation_config,log_daemon_config,
  logger_cold_path}.hpp` extended with validated types/factories/overloads;
  existing `src/logging/{file_logger_config,console_logger_config,
  iceoryx2_logger_config,log_daemon_config,settings,logger_options,
  rotation}.cpp`, `src/logging/logger_config_validation.hpp` private; callers
  in app/exec/observe/tools/examples/tests updated; no new public header,
  module, target, CLI or `source_cpp`; public headers stay 577 (total 630).
- **JSON schemas/gates:** `quality/json-schemas.tsv` (15 -> 19; config 11 ->
  15), four `schemas/config/*.schema.json`, examples, `quality/json-schema-
  profiles.tsv` (+4 `partial` rows), `quality/json-schema-field-coverage.tsv`
  (+ paths/rows/probes for four logger configs), generated
  `src/logging/generated/json_schema_validation.hpp` / production manifest,
  conformance/equality/coverage tests; `quality/logging-config-api.tsv` v2 and
  updated `check_logging_config_api.py`/fixture test; traceability/risk rows,
  regenerated scenario map/floors.
- **Specs/docs/records:** new `logging/validated-config` spec; ADR 0113 +
  `docs/adr/README.md`; `docs/agents/validated-logger-config.md`; updates to
  logging-config-api doc, rule 7.9/8.7 + AGENTS, platform/quality-gates/
  architecture/observe/exec-manifest/thread docs, logging specs, glossaries,
  CHANGELOG, generated facts/overviews, Russian `.doc` and amendments.
- **Gates:** `openspec validate validated-logger-config --strict`;
  `openspec validate --specs --strict` (231/0 after archive);
  `openspec validate --archived --strict`;
  `python3 cmake/check_json_schema_compatibility.py --root . --report` (19
  schemas, config=15, `migration_candidates=0`);
  `python3 cmake/check_json_contract_generated.py --root . --report`;
  `python3 cmake/check_json_schema_field_coverage.py --root . --report`;
  `python3 cmake/check_json_schema_enforcement.py --root . --report`;
  `python3 cmake/check_logging_config_api.py --root . --report` (10 types / 30
  raw members + 4 validated types); `check_public_surface`, `check_build_budget`;
  existing logging/app/exec/tools tests; `scripts/run-quality-gates.sh`;
  sequential `scripts/validate.sh --tier ci --j 64`, both coverage tiers and
  canonical eight-cell `scripts/run-test-matrix.sh -j 64`.
- **Expected facts after archive:** modules 19; headers 630 (577 public + 53
  detail) unchanged; `source_cpp` 274 unchanged; CLI 23 unchanged;
  capabilities **230 -> 231**; requirements **1 843 -> 1 848**; scenarios
  **5 562 -> 5 584**; ADRs **111 -> 112**; archived changes **403 -> 404**;
  JSON schemas 15 -> **19** (not in facts); platform contracts 13.

See amendment.md for the archived fact refresh.
