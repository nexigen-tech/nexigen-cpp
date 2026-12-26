# Design

## Context

See `proposal.md` — Why. Baseline on clean `HEAD 26be255b` (after
`logging-config-encapsulation`): 19 modules, 630 headers (577 public + 53
detail), 274 `src/` `.cpp`, 23 CLI tools, 230 capabilities, 1 843
requirements, 5 562 scenarios, 111 ADRs, 403 archived changes; scenario map
2 724 / 5 562 = 48.98 % (70 ratchet gates + 230 risk floors); 13 platform
contracts; 15 JSON schemas at `schemas_version 1` (11 config + 4 outbound;
`migration_candidates=0`); field coverage 964 paths / 1 834 rows / 37 probes;
logging config API registry v1: 6 types / 30 members / 6 headers.

Current logging config code:

- `FileLoggerConfig` (`file_logger.hpp`, 7 members: identity/path,
  `LoggerPolicyConfig policy`, `ThrottleConfig throttle`, `FileLogPolicy
  file`, `worker_thread`), `ConsoleLoggerConfig` (2), `Iceoryx2LoggerConfig`
  (7), `LogDaemonConfig` (7) are mutable public structs.
- Invariants currently live in:
  - `FileLogger::config_error(const FileLoggerConfig&)` (`file_logger.hpp`):
    app/base/file length/NUL/separator checks, throttle enabled/quota/window,
    custom rotation `custom_ns > 0`, `worker_thread.validate()`, field order;
  - `ConsoleLogger::config_error`: `worker_thread.validate()`;
  - `Iceoryx2LoggerConfig::validate()` (`iceoryx2_logger_config.cpp`):
    service name bounds/run-scope, app id/capacity constants,
    `worker_thread.validate()`, plus `Iceoryx2Logger::config_error` throttle;
  - `LogDaemonConfig` parser `parse_log_daemon_config` /
    `effective_main_thread_spec` checks (`log_daemon_config.cpp`), daemon
    main-thread apply in `tools/nexigen-logd/main.cpp`;
  - `from_json`/`apply_to` in `src/logging/*_config.cpp` and
    `FileLogger/ConsoleLogger/Iceoryx2Logger::initialize(const Settings&)`
    plus capacity checks in `detail::map_settings`/`check_capacity`;
  - `quality/json-schemas.tsv` currently excludes logger-config JSON dialects;
    `quality/logging-config-api.tsv` v1 registers 30 raw members across 6
    types/6 headers via `cmake/check_logging_config_api.py`.
- Existing JSON dialects (`logging/config-json`): `FileLoggerConfig` keys
  `app_name`, `base_dir`, `file_name`, `initial_level`, `throttle`,
  `spam_protection`, `rotation`, `background_cpus` (legacy read),
  `worker_thread`, `max_file_size_bytes`, `max_files`, `max_total_bytes`,
  `worker_poll_interval_us`; `ConsoleLoggerConfig` keys `initial_level`,
  `background_cpus` (legacy), `worker_thread`, `worker_poll_interval_us`,
  `spam_protection`; `Iceoryx2LoggerConfig` keys `service_name`, `app_id`,
  `max_subscribers`, `history_size`, `initial_level`, `throttle`,
  `spam_protection`, `background_cpus` (legacy), `worker_thread`,
  `worker_poll_interval_us`; `LogDaemonConfig` keys `service_name`,
  `log_directory`, `max_file_size_mb`, `max_archive_files`,
  `min_log_level_storage`, `bg_cpu_affinity` (legacy), `batch_flush_interval_ms`,
  `main_thread`.
- JSON schema tooling (ADR 0109-0111): `quality/json-schemas.tsv` (15 rows),
  `quality/json-schema-profiles.tsv` (13 profiles for 11 config schemas),
  `quality/json-schema-field-coverage.tsv` (1 834 rows/37 probes),
  `generate_json_schema_contracts.py` emits test descriptors + private owner
  validators into `src/logging/generated/json_schema_validation.hpp` for
  `logging-config`, and gates enforce freshness, profiles, coverage and
  consumed parser validation.

## Goals / Non-Goals

**Goals:**

- Make invalid logger configurations unrepresentable at logger boundaries:
  immutable `Validated*Config` values constructed only by factories from one
  private invariant unit, accepted directly by logger/daemon initializers.
- Keep existing raw DTOs/overloads as compatibility construction inputs that
  delegate through the factories with identical diagnostics/behavior.
- Register the four logger-config JSON dialects in the schema catalog with
  schema files, examples, profiles, generated validators, coverage and
  conformance/parity tests; structural JSON validation stays separate from
  semantic invariants.
- Update the config API guardrail to v2 and lock validated types/immutability
  and factory declarations.
- Preserve public header counts (577/630), `source_cpp` 274, CLI 23 and all
  runtime behavior/defaults/error tokens/hot paths.

**Non-Goals:**

- No removal of raw config structs or legacy `initialize(const Config&)`
  overloads in this change (compatibility wrappers retained; future
  deprecation/removal would need its own ADR under rule 8.4).
- No new public header/module/rank/target/CLI; no changes to `LoggerOptions`,
  `Settings`, `logging.json` schema, platform contracts or stored formats.
- No new JSON schema keywords/versions or platform contract row; schemas stay
  `schemas_version 1` with additive schema rows; generated validators remain
  private owner headers.
- No change to allowed config ranges/defaults/ordering, JSON acceptance except
  formalizing existing behavior in schemas, or hot-path validation/allocation.

## Decisions

### D1. Validated config types and factories

Declared in existing owning headers (no new public header):

```cpp
// file_logger.hpp
class ValidatedFileLoggerConfig {
public:
    [[nodiscard]] std::string_view app_name() const noexcept;
    [[nodiscard]] std::string_view base_dir() const noexcept;
    [[nodiscard]] std::string_view file_name() const noexcept;
    [[nodiscard]] const LoggerPolicyConfig& policy() const noexcept;
    [[nodiscard]] const ThrottleConfig& throttle() const noexcept;
    [[nodiscard]] const FileLogPolicy& file() const noexcept;
    [[nodiscard]] const runtime::ThreadSpec& worker_thread() const noexcept;
    [[nodiscard]] std::string to_string() const;
private:
    std::string app_name_, base_dir_, file_name_;
    LoggerPolicyConfig policy_;
    ThrottleConfig throttle_;
    FileLogPolicy file_;
    runtime::ThreadSpec worker_thread_;
    friend core::Result<ValidatedFileLoggerConfig>
    make_validated_file_logger_config(const FileLoggerConfig&, std::string_view*) noexcept;
};

[[nodiscard]] core::Result<ValidatedFileLoggerConfig>
make_validated_file_logger_config(const FileLoggerConfig& cfg,
                                  std::string_view* failure_field = nullptr) noexcept;
```

- Analogous `ValidatedConsoleLoggerConfig{policy(), worker_thread()}`,
  `ValidatedIceoryx2LoggerConfig{service_name(), app_id(), max_subscribers(),
  history_size(), policy(), throttle(), worker_thread()}`, and
  `ValidatedLogDaemonConfig{service_name(), log_directory(),
  max_file_size_mb(), max_archive_files(), min_log_level_storage(),
  batch_flush_interval_ms(), main_thread()}`. Each stores private owning
  values (strings as `std::string`), exposes only const accessors/`to_string`,
  no public data members or setters, and is movable/copyable (read-only value).
  Private constructor/friend factory; default construction unavailable.
- Factories return `core::Result<Validated...>` (`ErrorCode::InvalidArgument`
  on failure; optional `std::string_view* failure_field` receives the exact
  existing token such as `"base_dir"`, `"worker_thread"`, `"throttle"`,
  `"service_name"`, `"main_thread"`). Failure leaves no partially validated
  value; outputs only assigned on complete success.
- Accessor values/ordering preserve existing `to_string()` diagnostics and
  defaults for valid configs; no JSON serialization added for validated types
  (JSON remains on raw DTOs/parsers).

### D2. One private invariant unit and logger integration

- Create private `src/logging/logger_config_validation.hpp` (not installed,
  not in public headers) containing inline helpers and exact rule tables for:
  - `FileLoggerConfig`: app_name ≤63 no NUL; base_dir 1..511 no NUL; file_name
    1..63 no NUL; `LoggerPolicyConfig` defaults/poll bounds; throttle enabled
    requires nonzero quota/window; `FileLogPolicy` custom rotation requires
    `custom_ns > 0`; `worker_thread.validate()`;
  - `ConsoleLoggerConfig`: `worker_thread.validate()` (and poll bounds);
  - `Iceoryx2LoggerConfig`: service name 1..511 no NUL + run-scope check,
    app_id non-empty, `max_subscribers == kLogServiceMaxSubscribers`,
    `history_size == kLogServiceHistoryDepth`, throttle rule,
    `worker_thread.validate()`;
  - `LogDaemonConfig`: service/log directory bounds/run-scope checks,
    storage level bounds, `main_thread.validate()` (matching current parser /
    daemon checks, including legacy JSON mapping done before validation).
  Field order and failure tokens match current `config_error`/`validate`/
  parser checks (verified by equivalence corpus); helpers are included by
  existing `.cpp` TUs only (no new `.cpp`; `source_cpp` stays 274).
- Logger integration:
  - Add validated overloads `initialize(const ValidatedFileLoggerConfig&, M*)`,
    `initialize(const ValidatedConsoleLoggerConfig&, M*)`,
    `initialize(const ValidatedIceoryx2LoggerConfig&, M*)`; implementations
    copy accessor strings into fixed buffers/derive settings and call existing
    worker/retention paths with no config-invariant revalidation; preserve
    existing order (not-running/bind-meter/clock/thread failures; capacity
    parameter checks remain where they are).
  - Keep existing raw overloads and `config_error` compatibility methods:
    raw `initialize(cfg)` validates via factory (or `config_error` uses the
    shared unit) and reports the same `InvalidArgument`/reason; on success
    delegates to validated overload. No behavior change for callers.
  - `initialize(const Settings&)` maps settings through `apply_to` (which
    stays raw DTO) and `detail::map_settings` capacity check, then factory/
    validated initialize; settings mapping/default/redaction behavior
    unchanged.
  - `nexigen-logd` uses `make_validated_log_daemon_config` before applying
    `main_thread`; `parse_log_daemon_config` compatibility parser returns raw
    DTO with identical diagnostics, then validated factory; existing daemon
    CLI/error behavior unchanged.
  - No logger template reimplements invariant checks inline; `config_error`
    wrappers delegate to the central unit.

### D3. Logger-config JSON schema registration and coverage

- Add four schema rows to `quality/json-schemas.tsv` (additive under
  `schemas_version 1`; owner `logging`, kind `config`, version 1,
  consumers `logging,clients`, status `stable`, ADR
  `0113-validated-logger-config.md`):
  - `file-logger-config` -> `schemas/config/file-logger-config.schema.json`
  - `console-logger-config` -> `schemas/config/console-logger-config.schema.json`
  - `iceoryx2-logger-config` -> `schemas/config/iceoryx2-logger-config.schema.json`
  - `log-daemon-config` -> `schemas/config/log-daemon-config.schema.json`
  Catalog 15 -> 19, config 11 -> 15; `json-schema-catalog` platform contract
  row stays unchanged (`schemas_version 1`, 13 contracts).
- Schema files: draft 2020-12, exact existing JSON keys/types/enums/bounds,
  `additionalProperties: true` matching current unknown-key-ignore parsers;
  `worker_thread`/`main_thread` canonical keys; legacy `background_cpus`/
  `bg_cpu_affinity` declared optional legacy-read fields (same legacy types
  as prior acceptance); no new accepted payload fields. Add valid/invalid
  golden examples under `schemas/examples/<schema>/`.
- Generated/coverage integration:
  - `quality/json-schema-profiles.tsv`: add `partial` (`required=relaxed`)
    rows for the four config schemas (total profiles 13 -> 17; config
    profiles cover all 15 config schemas).
  - Generator emit production validators for the four schemas into existing
    `src/logging/generated/json_schema_validation.hpp` (alongside
    `logging-config`); production manifest v2 rows update (`validators` 11 ->
    15, profiles 13 -> 17, owners remain 8; ordering/counts measured in ADR
    0113). Structural `from_json` in `src/logging/*_config.cpp` and daemon
    config parser call generated validators before projection/semantic
    factory, satisfying enforcement gate with no ignored results.
  - `quality/json-schema-field-coverage.tsv` + probe registry/fixtures:
    add every property path of the four schemas with `emitter`, `parser` and
    `parser-partial` coverage; extend conformance/parity tests with valid,
    invalid and partial logger-config JSON fixtures (including legacy
    placement keys). Exact path/row/probe counts measured in ADR 0113.
  - Keep `check_json_schema_compatibility` at 19 schemas/config 15,
    `migration_candidates=0`; `check_json_contract_generated`,
    `check_json_schema_field_coverage`, `check_json_schema_enforcement` green.

### D4. Guardrail registry v2 and compatibility tests

- `quality/logging-config-api.tsv` bump to `# logging_config_api 2`:
  existing 30 raw members stay (ADR 0112 or updated 0113 as required by
  gate; keep valid accepted ADR), add rows for `ValidatedFileLoggerConfig`,
  `ValidatedConsoleLoggerConfig`, `ValidatedIceoryx2LoggerConfig`,
  `ValidatedLogDaemonConfig` with `member = -`, role `validated-config`, ADR
  `0113-validated-logger-config.md`.
- Extend `cmake/check_logging_config_api.py` (and fixture test) for v2:
  - allow `member = -` only with role `validated-config`;
  - verify such type is a `class`/`struct` with zero public data members and
    private storage/read-only accessors, and that its owning header declares
    the matching `make_validated_<type>_config` factory;
  - reject public data members/setters or unregistered types; raw member
    comparison/composition rules stay; report types=10, raw members=30,
    validated types=4, headers=6 (or 6+? validated types share headers; total
    distinct headers remain 6).
- Tests:
  - factory equivalence tests compare `make_validated_*_config` success/
    failure+reason against pre-change `config_error`/`validate`/parser for a
    shared valid/invalid corpus, including field precedence and atomicity;
  - `static_assert`/runtime checks for immutable validated types (no public
    data fields via gate; value is copyable/movable; source DTO mutation after
    validation does not change validated value);
  - validated initialize tests verify output/retention/rotation/worker
    placement identical to raw overload; legacy raw overload and `config_error`
    remain green;
  - JSON schema examples/conformance/parity/coverage tests for four new
    schemas, legacy keys accepted, malformed rejected atomically; settings/
    logging.json contract unchanged.
- Rule/ADR/docs: extend `docs/agents/architecture-rules.md` rule 7.9 (or
  adjacent) and AGENTS: logger construction configs must be validated via
  factories to immutable `Validated*Config` before logger/daemon use, raw DTOs
  remain input-only, invariants centralized, loggers accept validated types,
  logger-config JSON schemas registered; add
  `docs/agents/validated-logger-config.md`; update
  `docs/agents/logging-config-api.md`, quality-gates, architecture, observe,
  exec-manifest, thread-management, logging specs/docs, glossaries,
  CHANGELOG, generated facts/overviews, Russian `.doc` and amendments; add
  ADR **0113** (`0113-validated-logger-config.md`, Accepted, 2026-12-26)
  recording immutable validated types/factories, centralized invariants,
  validated initializer overloads, four JSON schema registrations, registry
  v2, rejected alternatives (keep mutable structs/deferred validation, new
  config classes in new headers, replacing raw DTOs/builders immediately,
  runtime schema loading, duplicate logger-specific validators) and
  verification.
- Expected facts after archive: 19 modules, 630 headers (577 public + 53
  detail), 274 `source_cpp`, 23 CLI tools, capabilities 230 -> **231**,
  requirements 1 843 -> **1 848**, scenarios 5 562 -> **5 584**, ADRs 111 ->
  **112**, archived changes 403 -> **404**; contracts 13; schemas 19;
  `source_cpp`/public headers/CLI unchanged.
