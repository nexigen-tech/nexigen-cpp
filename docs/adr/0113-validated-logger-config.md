# ADR 0113: Validated logger config — parse-don't-validate construction and registered config schemas

- **Status:** Accepted
- **Date:** 2026-12-26
- **Change:** `validated-logger-config`
- **Specs:** `logging/validated-config`, `logging/file-logger`,
  `logging/console-logger`, `logging/iceoryx2-logger`, `logging/log-daemon`,
  `logging/config-json`, `logging/logging-settings`, `logging/logger-options`,
  `quality/public-surface`
- **Decision:** Apply parse-don't-validate to logger construction: immutable
  `ValidatedFileLoggerConfig`, `ValidatedConsoleLoggerConfig`,
  `ValidatedIceoryx2LoggerConfig` and `ValidatedLogDaemonConfig` values in the
  existing owning logger headers are constructible only through
  `make_validated_*_config` factories backed by one private validation unit
  (`src/logging/logger_config_validation.hpp`); loggers and `nexigen-logd`
  consume validated accessors through `initialize(const Validated*Config&)`
  overloads while raw DTOs and compatibility overloads delegate through the
  factories. Register the four logger-config JSON dialects as
  `file-logger-config`, `console-logger-config`,
  `iceoryx2-logger-config` and `log-daemon-config` in
  `quality/json-schemas.tsv` under `json-schema-contracts` with golden
  examples, partial profiles, generated production validators and field
  coverage; bump `quality/logging-config-api.tsv` to
  `# logging_config_api 2` with validated-type rows and extended gate/tests.
  Runtime behavior, output, rotation/retention, placement, defaults, error
  tokens, `logging.json` schema, platform contracts, public header counts
  (577/630), `source_cpp` (274) and CLI tools (23) stay unchanged. This record
  names `logging/validated-config`, `logging/config-api`,
  `logging-config-api`, `logging-config-api.tsv`, `logging/file-logger`,
  `logging/console-logger`, `logging/iceoryx2-logger`, `logging/log-daemon`,
  `logging/config-json`, `logging/logging-settings`, `logging/logger-options`,
  `file-logger-config`, `console-logger-config`, `iceoryx2-logger-config`,
  `log-daemon-config`, `json-schema-contracts`, `public_headers` and
  `header_ratio`.
- **Gates:** `openspec validate validated-logger-config --strict`,
  `openspec validate --specs --strict`, `openspec validate --archived
  --strict`, `python3 cmake/check_logging_config_api.py --root . --report`,
  `python3 tests/quality/logging_config_api_gate_test.py`,
  `python3 cmake/check_json_schema_compatibility.py --root . --report`,
  `python3 cmake/check_json_contract_generated.py --root . --report`,
  `python3 cmake/check_json_schema_field_coverage.py --root . --report`,
  `python3 cmake/check_json_schema_enforcement.py --root . --report`,
  `python3 cmake/check_contract_compatibility.py --root . --report`,
  `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/gen_scenario_map.py --root . --check`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_layering.py`, `check_public_surface`,
  `check_build_budget`, `check_header_size`, `check_header_closure`,
  `check_json_free`, `check_docs_links`, `scripts/run-quality-gates.sh`,
  sequential `scripts/validate.sh --tier ci --j 64`, both coverage tiers and
  the canonical eight-cell test matrix.
- **Follows:** ADR 0048, ADR 0059, ADR 0077, ADR 0086, ADR 0098, ADR 0103,
  ADR 0104, ADR 0109, ADR 0110, ADR 0111, ADR 0112

## Context

ADR 0112 grouped logger config fields into nested policies and canonical
`ThreadSpec` placement, but the model remained mutable aggregates with
deferred validation. `FileLoggerConfig`, `ConsoleLoggerConfig`,
`Iceoryx2LoggerConfig` and `LogDaemonConfig` could be constructed or mutated
incoherent, and invariants were spread across logger `config_error` helpers,
`Iceoryx2LoggerConfig::validate()`, the daemon JSON parser, `apply_to` and
`nexigen-logd`'s semantic check. The four logger-config JSON dialects were
external contracts but absent from `quality/json-schemas.tsv`, so their keys,
enums, bounds and legacy placement acceptance had no schema registration,
generated validators or field coverage.

Baseline on clean `HEAD 26be255b` (after `logging-config-encapsulation`): 19
modules, 630 headers (577 public + 53 detail), 274 `source_cpp`, 23 CLI tools,
230 capabilities, 1 843 requirements, 5 562 scenarios, 111 ADRs, 403 archived
changes; scenario map 2 724 / 5 562 = 48.98 % (70 gates + 230 risk floors);
13 platform contracts; 15 JSON schemas at `schemas_version 1` (11 config + 4
output, `migration_candidates=0`); field coverage 964 paths / 1 834 rows /
37 probes; logging config API registry v1: 6 types / 30 members / 6 headers.

## Decision

### D1. Immutable validated config types and factories

`ValidatedFileLoggerConfig` lives in `file_logger.hpp`,
`ValidatedConsoleLoggerConfig` in `console_logger.hpp`,
`ValidatedIceoryx2LoggerConfig` in `iceoryx2_logger.hpp` and
`ValidatedLogDaemonConfig` in `log_daemon_config.hpp`; no new public header
is created. Each is a non-aggregate class with private immutable storage
(`std::string` owning copies of validated text, nested policies and
`ThreadSpec` values), a private default constructor, copy/move value
semantics, read-only accessors (`app_name()`, `base_dir()`, `policy()`,
`worker_thread()`, `main_thread()`, etc.), no public data members, no setters
and `to_string()` plus free `to_string` preserving the raw config diagnostic
spelling. `make_validated_file_logger_config(const FileLoggerConfig&,
std::string_view* failure_field = nullptr)`,
`make_validated_console_logger_config`, `make_validated_iceoryx2_logger_config`
and `make_validated_log_daemon_config` return
`core::Result<Validated*Config>`: success copies every field value, failure
returns `ErrorCode::InvalidArgument`, assigns the existing canonical field
token to the optional sink and constructs no value.

### D2. One private invariant unit and validated initializers

`src/logging/logger_config_validation.hpp` is private to `src/logging/*.cpp`
(not installed, not included by any public header) and holds the single rule
tables/helpers for required/optional text bounds and NUL rejection, throttle
enabled/quota/window coherence, custom rotation nonzero period, poll/worker/
main `ThreadSpec` validation, iceoryx2 service-name/run-scope scope and
capacity constants, and daemon service/directory/storage-level checks with
their exact historical field tokens and precedence. Factories, config compatibility
helpers and legacy wrappers share it; logger templates no longer duplicate
checks.

`FileLogger`, `ConsoleLogger` and `Iceoryx2Logger` expose
`initialize(const Validated*Config&, M* meter = nullptr)` (iceoryx2 also
accepts the optional spool) overloads that consume read-only accessors
directly without revalidating config invariants, preserving initialization
order, worker/rotation/retention/placement behavior, output and
compile-time capacity checks. Existing `initialize(const RawConfig&, ...)`
overloads and `config_error`/`validate()` compatibility methods delegate
through the shared factory/unit with identical diagnostics. Settings mapping
still produces raw DTOs, then validates through the factory and delegates to
the validated initializer. `nexigen-logd` obtains
`ValidatedLogDaemonConfig` through the factory before applying `main_thread`;
its JSON parser compatibility path and CLI messages stay unchanged.

### D3. Registered logger-config JSON schemas, validators and field coverage

`quality/json-schemas.tsv` gains four config rows under owner `logging`,
version 1, `schemas/config/*.schema.json`, status `stable`, ADR
`0113-validated-logger-config.md`: `file-logger-config`,
`console-logger-config`, `iceoryx2-logger-config` and `log-daemon-config`
(15 -> 19 schemas, config 11 -> 15). The draft 2020-12 schemas describe the
existing JSON keys/types/enums/bounds, canonical `worker_thread`/`main_thread`
keys, legacy `background_cpus`/`bg_cpu_affinity` read fields and
`additionalProperties: true` matching unknown-key-ignore parsers; golden
valid/invalid examples live in `schemas/examples/<schema>/`.

`quality/json-schema-profiles.tsv` adds a `partial` (`required=relaxed`)
profile per new config schema (13 -> 17). `generate_json_schema_contracts.py`
emits validators for them into the existing private owner header
`src/logging/generated/json_schema_validation.hpp` (production validators
11 -> 15, profiles 13 -> 17, owners unchanged at 8); each config `from_json`
and the daemon parser consumes the generated partial validator before
projection and reports/rejects bounded structured `failure.path`/
`failure.keyword` results, keeping `check_json_schema_enforcement.py` green.
`quality/json-schema-field-coverage.tsv`, the probe registry and fixtures
cover every property path of the four schemas with `emitter`, `parser` and
`parser-partial` directions; conformance/parity tests cover valid, invalid,
legacy-placement and partial fixtures. `logging-config` (`logging.json`),
platform contracts (13) and `schemas_version 1` remain unchanged with
`migration_candidates=0`.

### D4. Guardrail registry v2 and compatibility tests

`quality/logging-config-api.tsv` bumps to `# logging_config_api 2`: the 30
raw config member rows stay and each `Validated*Config` gets a row with
`member = -`, role `validated-config`, ADR 0113. `cmake/check_logging_config_api.py`
accepts `member = -` only for validated types, verifies each validated type has
zero public data members, private immutable storage, no public setter and a
matching `make_validated_*_config` factory declaration in its owning header,
and retains all raw member comparison/composition checks and removed-header
rejections. Fixture tests cover v2 success and failure modes (public field,
setter, mutable storage, missing factory, malformed rows).

Factory equivalence tests compare success/failure and field precedence
against the old `config_error`/`validate`/parser behavior; validated
initializers are tested for output/retention/rotation/placement parity and raw
overloads stay green; callers migrate to validated types where natural
without forcing removal of raw overloads.

### D5. Rules, traceability, documentation and expected facts

Rule 7.9/8.7 in `docs/agents/architecture-rules.md`, `AGENTS.md`,
`docs/agents/logging-config-api.md` and the new
`docs/agents/validated-logger-config.md` require parse-don't-validate config
construction, centralized invariants, validated logger/daemon initializers,
registered logger-config schemas and the v2 guardrail. `logging/validated-config`
gets 5 requirements / 22 scenarios with a traceability row and risk row
(`standard`, floor `100.0`, 22/22 bound), scenario-map/floors, glossary,
logging specs/docs, CHANGELOG, generated facts/overviews and Russian `.doc`
amendments.

Expected final facts: 19 modules, 630 headers (577 public + 53 detail), 274
`source_cpp`, 23 CLI tools, capabilities 230 -> **231**, requirements 1 843 ->
**1 848**, scenarios 5 562 -> **5 584**, ADRs 111 -> **112**, archived changes
403 -> **404**; 13 platform contracts; 19 JSON schemas.

## Rejected alternatives

- Keeping mutable raw structs with deferred validation only would leave
  invalid states representable and let validation sites drift; parse-don't-
  validate factories make invalid configs unrepresentable at logger/daemon
  boundaries while keeping raw DTOs as input-only construction values.
- Placing validated types or factories in new public headers would grow the
  public header surface and require a ceiling raise; existing owning headers
  already expose the raw DTOs and hold the validated counterparts without
  changing header counts (577/630).
- Replacing raw configs and removing compatibility overloads immediately
  would be a breaking migration for callers/tests; delegating wrappers keep
  compilation and diagnostics identical while migration proceeds.
- Loading schemas at runtime or writing per-logger ad hoc JSON validators
  would duplicate the registered dialects and bypass the generated
  descriptor/profile/coverage gates; generated private owner validators from
  the catalog keep one vocabulary and deterministic drift checks.

## Verification

- `check_json_schema_compatibility.py --root . --report` accepts 19 schemas,
  config=15, `migration_candidates=0`; generated descriptors, production
  manifest/header drift, field coverage and enforcement gates pass.
- `check_logging_config_api.py --root . --report` reports 10 types, 30 raw
  members, 4 validated types and 6 headers; fixture tests cover v2 success and
  all failure modes.
- Logging file/console/iceoryx2/daemon/config JSON/settings/retention/rotation/
  worker tests, app/exec/observe/bridge/logd suites, conformance tests and
  the full sequential quality pipeline pass with zero runtime behavior drift,
  unchanged public header/`source_cpp`/CLI counts, 13 platform contracts and
  only existing named skips.
