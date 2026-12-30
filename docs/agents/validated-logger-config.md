# Validated logger config

Logger construction applies parse-don't-validate: immutable validated values
are created through nested `Builder`s, validated JSON/settings factories and
one private invariant unit, then consumed by loggers and the daemon. The former
raw logger config DTOs and compatibility overloads were retired by **ADR 0120**
(see **ADR 0113** for the validated-config wave); the public surface registry
is the module `logging` rows of `quality/config-api.tsv` (`# config_api 3`) and
the gate is `cmake/check_config_api.py` (ADR 0114/0121).

## Public types and factories

Validated configs are declared in the existing owning headers (no new public
header, public header count stays 480/534; the former raw DTO names are
historical and absent as public types):

| Validated type | Construction entry points | Owning header |
|---|---|---|
| `ValidatedFileLoggerConfig` | nested `Builder`, static `from_json`/`to_json`, `make_validated_file_logger_config(const Settings&, ...)` | `logging/file_logger.hpp` |
| `ValidatedConsoleLoggerConfig` | nested `Builder`, static `from_json`/`to_json`, `make_validated_console_logger_config(const Settings&, ...)` | `logging/console_logger.hpp` |
| `ValidatedComLoggerConfig` | nested `Builder`, static `from_json`/`to_json`, `make_validated_com_logger_config(const Settings&, ...)` | `logging/com_logger.hpp` |
| `ValidatedLogDaemonConfig` | nested `Builder`, static `from_json`/`parse_log_daemon_config` | `logging/log_daemon_config.hpp` |

Each validated type has private immutable storage, a private default
constructor, copy/move value semantics, read-only accessors (`app_name()`,
`base_dir()`, `policy()`, `file()`, `throttle()`, `worker_thread()`,
`service_name()`, `app_id()`, `max_subscribers()`, `history_size()`,
`log_directory()`, `max_file_size_mb()`, `max_archive_files()`,
`min_log_level_storage()`, `batch_flush_interval_ms()`, `main_thread()`), no
public data members, no setters and `to_string()` plus free `to_string()`
preserving the historical diagnostic spelling.

`Builder::build(...)`, static `from_json(...)` and the settings factories return
`core::Result<Validated*Config>` and accept an optional
`std::string_view* failure_field` sink. On success every field value and nested
policy is preserved; on failure `ErrorCode::InvalidArgument` is returned, the
canonical existing field token (for example `base_dir`, `throttle`, `rotation`,
`worker_thread`, `service_name`, `max_subscribers`, `log_directory`,
`main_thread`) is written when the sink is supplied, and no partially validated
value is produced.

## Single invariant unit

`src/logging/logger_config_validation.hpp` is private to `src/logging/*.cpp`
(not installed, never included by a public header; its generated validator
pair is compiled in the owner generated unit) and is the single definition of
logger config invariants:

- required/optional string bounds and NUL rejection;
- throttle enabled/quota/window coherence;
- custom rotation nonzero period;
- worker/main `runtime::ThreadSpec` validation;
- COM service-name/run-scope check and `max_subscribers` /
  `history_size` shared capacity constants;
- daemon service name, absolute log directory and storage level bounds.

Field order and failure precedence match the pre-change validation sites.
Logger templates no longer duplicate config checks; raw compatibility wrappers
and raw `validate()`/`config_error` helpers are absent (ADR 0120).

## Logger and daemon integration

`FileLogger`, `ConsoleLogger` and `ComLogger` expose
`initialize(const Validated*Config&, M* meter = nullptr)` (COM logger also keeps
the optional spool parameter) that consume accessors directly without
re-running config invariants and preserve startup order, diagnostics, worker
placement, rotation, retention and output behavior. The retained best-effort
`initialize(const Settings&, ...)` convenience overloads run the explicit
capacity check, validate through `make_validated_*_config(settings, &reason)`
and delegate to the validated initializer; they are documented loader-to-
validated conveniences and never construct from an unchecked raw config DTO.
`nexigen-logd` parses JSON into `ValidatedLogDaemonConfig` through
`ValidatedLogDaemonConfig::from_json`/`parse_log_daemon_config` or builds via its
nested `Builder` before applying `main_thread`, and keeps its CLI/error text.
The legacy `logging.json` defaults, capacity diagnostics and redaction stay
unchanged.

## Registry rows and gate

The logging rows in `quality/config-api.tsv` (`# config_api 3`) register four
validated configs and their nested builders (`member = -` for validated types,
builder rows), five immutable `validated-policy` types (`LoggerPolicyConfig`,
`FileLogPolicy`, `ThrottleConfig`, `RotationConfig`,
`SpamProtectionConfig`) and three immutable `validated-loader` snapshots
(`Settings`, `Sinks`, `LoggerOptions`), with **0 raw rows**. The module report
is 24 types, 79 rows, 4 validated configs, 5 policy types, 3 loader type
records, 12 builders and 9 headers. `Settings`/`Sinks`/`LoggerOptions` preserve
best-effort partial values and diagnostics through private
`src/logging/settings_staging.hpp`; `cmake/check_config_api.py` extracts
qualified nested builder methods exactly, verifies immutable validated
storage/factories, and rejects raw member rows, public fields/setters, raw
config types, raw compatibility helpers, raw supervision resolution,
alias/shim declarations and removed config headers.

## Registered logger-config JSON schemas

The four logger-config JSON dialects are registered in
`quality/json-schemas.tsv` under owner `logging`, version 1, kind `config`,
consumers `logging,clients`, ADR 0113:

- `file-logger-config` → `schemas/config/file-logger-config.schema.json`
- `console-logger-config` → `schemas/config/console-logger-config.schema.json`
- `iceoryx2-logger-config` → `schemas/config/iceoryx2-logger-config.schema.json`
- `log-daemon-config` → `schemas/config/log-daemon-config.schema.json`

Schemas match existing keys/types/enums/bounds with
`additionalProperties: true`, canonical `worker_thread`/`main_thread` keys
and legacy `background_cpus`/`bg_cpu_affinity` read fields. Golden examples
live under `schemas/examples/<schema>/{valid,invalid}/`. Each schema has a
`partial` profile in `quality/json-schema-profiles.tsv`, generated validators
in the paired private `src/logging/generated/json_schema_validation.{hpp,cpp}`
outputs consumed by the validated `from_json` factories and daemon parser, and
full
`emitter`/`parser`/`parser-partial` field coverage in
`quality/json-schema-field-coverage.tsv` with probes/fixtures in
`tests/contracts/fixtures/`. `logging-config` (`logging.json`) is at schema version 2 with `sinks.com`
(ADR 0139); the frozen `iceoryx2-logger-config` ID/file keeps its neutral
historical title/description while the retired `sinks.iceoryx2` key is rejected
with a diagnostic naming `sinks.com`.

## Review checklist

- [ ] New/changed logger config fields are added to the validated type's
      nested `Builder`, `from_json` and settings factory; invariants live only
      in `src/logging/logger_config_validation.hpp`.
- [ ] Validated types stay private-storage, public-data-free and setter-free;
      builder methods are registered and frozen after construction.
- [ ] JSON dialects preserve keys/defaults/diagnostics and legacy placement
      keys; no raw top-level config DTO, raw overload or shim header returns.
- [ ] The retained `initialize(const Settings&)` convenience overloads keep
      validating through the settings factory before delegating; loader DTOs
      remain best-effort results.
- [ ] Run `check_config_api.py --root . --report`,
      `tests/quality/config_api_gate_test.py`, the JSON schema gates
      and `scripts/run-quality-gates.sh`; heavy builds/tests remain sequential
      with `-j 64`.

## Related records

- `docs/adr/0120-retire-raw-config-api.md`
- `docs/adr/0113-validated-logger-config.md`
- `docs/adr/0114-config-api-guardrail.md`
- `docs/agents/architecture-rules.md` rules 7.9 and 8.7
- `docs/agents/logging-config-api.md`
- `docs/agents/config-api.md`
- `docs/agents/json-schemas.md`, `docs/agents/json-schema-production-validation.md`
- `openspec/specs/logging/validated-config/spec.md`

## Shared validation runtime (ADR 0123)

The generated validators/profile helpers mentioned above are thin tables,
aliases and wrappers over the single private runtime
`nexigen::core::json_schema` declared in existing
`include/nexigen/core/json_field.hpp` and compiled once in
`src/core/json_field.cpp`; generated owner headers are declaration-only and
paired with compiled `src/<owner>/generated/json_schema_validation.cpp` units
(`engine_copies=0`, 390 header lines ≤ 800 and 5 426 unit lines ≤ 8 000;
manifest `# production_descriptors 3`, ADR 0126).
`quality/json-schema-profiles.tsv` is the versioned `json-schema-profiles`
platform contract (14 contracts) with baseline-aware semantic enforcement in
`check_json_schema_enforcement.py`; public headers stay 480/534/54 and
`source_cpp` is 276.
