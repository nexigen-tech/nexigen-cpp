# Validated logger config

Logger construction applies parse-don't-validate: raw configuration structs
remain untrusted construction DTOs, while immutable validated values are
created only through factories from one private invariant unit and consumed by
loggers and the daemon. The decision record is **ADR 0113**; the public
surface registry is the module `logging` rows of `quality/config-api.tsv`
(`# config_api 1`) and the gate is `cmake/check_config_api.py` (ADR 0114).

## Public types and factories

Validated counterparts are declared in the existing owning headers (no new
public header, public header count stays 577/630):

| Raw DTO | Validated type | Factory | Owning header |
|---|---|---|---|
| `FileLoggerConfig` | `ValidatedFileLoggerConfig` | `make_validated_file_logger_config` | `logging/file_logger.hpp` |
| `ConsoleLoggerConfig` | `ValidatedConsoleLoggerConfig` | `make_validated_console_logger_config` | `logging/console_logger.hpp` |
| `Iceoryx2LoggerConfig` | `ValidatedIceoryx2LoggerConfig` | `make_validated_iceoryx2_logger_config` | `logging/iceoryx2_logger.hpp` |
| `LogDaemonConfig` | `ValidatedLogDaemonConfig` | `make_validated_log_daemon_config` | `logging/log_daemon_config.hpp` |

Each validated type has private immutable storage, a private default
constructor, copy/move value semantics, read-only accessors (`app_name()`,
`base_dir()`, `policy()`, `file()`, `throttle()`, `worker_thread()`,
`service_name()`, `app_id()`, `max_subscribers()`, `history_size()`,
`log_directory()`, `max_file_size_mb()`, `max_archive_files()`,
`min_log_level_storage()`, `batch_flush_interval_ms()`, `main_thread()`), no
public data members, no setters and `to_string()` plus free `to_string()`
preserving the raw config diagnostic spelling.

Factories return `core::Result<Validated*Config>` and accept an optional
`std::string_view* failure_field` sink. On success every field value and
nested policy is preserved; on failure `ErrorCode::InvalidArgument` is
returned, the canonical existing field token (for example `base_dir`,
`throttle`, `rotation`, `worker_thread`, `service_name`,
`max_subscribers`, `log_directory`, `main_thread`) is written when the sink
is supplied, and no partially validated value is produced.

## Single invariant unit

`src/logging/logger_config_validation.hpp` is private to `src/logging/*.cpp`
(not installed, never included by a public header, no new `source_cpp`) and
is the single definition of logger config invariants:

- required/optional string bounds and NUL rejection;
- throttle enabled/quota/window coherence;
- custom rotation nonzero period;
- worker/main `runtime::ThreadSpec` validation;
- iceoryx2 service-name/run-scope check and `max_subscribers` /
  `history_size` shared capacity constants;
- daemon service name, absolute log directory and storage level bounds.

Field order and failure precedence match the pre-change validation sites.
Logger templates no longer duplicate config checks; `config_error` and
`Iceoryx2LoggerConfig::validate()` compatibility methods delegate through the
shared unit/factory.

## Logger and daemon integration

`FileLogger`, `ConsoleLogger` and `Iceoryx2Logger` expose
`initialize(const Validated*Config&, M* meter = nullptr)` (iceoryx2 also
keeps the optional spool parameter) that consume accessors directly without
re-running config invariants and preserve startup order, diagnostics, worker
placement, rotation, retention and output behavior. The existing raw
`initialize(const RawConfig&, ...)` overloads validate through the factory
and delegate to the validated initializer, preserving compatibility.

Settings mapping (`apply_to(settings, config)` and `initialize(const
Settings&)`) still builds a raw DTO, validates it through the factory and
then initializes from the validated value; `logging.json` defaults, capacity
diagnostics and redaction stay unchanged. `nexigen-logd` loads/parses the raw
daemon DTO through the compatibility parser, obtains
`ValidatedLogDaemonConfig` through `make_validated_log_daemon_config()` before
applying `main_thread`, and keeps its CLI/error text.

## Registry rows and gate

The migrated logging rows in `quality/config-api.tsv` (`# config_api 1`)
keep the 30 raw member rows and register each validated type with
`member = -`, role `validated-config`, ADR
`0113-validated-logger-config.md`. `cmake/check_config_api.py`
accepts `member = -` only with role `validated-config`, verifies each
validated type is a `class`/`struct` with zero public data members, private
immutable storage, no mutable fields or public `set_*` setters and a matching
`core::Result<Validated*Config> make_validated_*` factory declaration in its
owning header, and rejects a validated role with a real member. Raw member
extraction, nested-policy composition, flattened-duplicate and
removed-header checks stay in force.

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
in the private `src/logging/generated/json_schema_validation.hpp` consumed by
the config `from_json`/daemon parser, and full `emitter`/`parser`/
`parser-partial` field coverage in `quality/json-schema-field-coverage.tsv`
with probes/fixtures in `tests/contracts/fixtures/`. `logging-config`
(`logging.json`) remains unchanged.

## Review checklist

- [ ] New/changed logger config fields go through a raw DTO and a
      `Validated*Config` factory; loggers consume validated accessors and
      invariant rules live only in `src/logging/logger_config_validation.hpp`.
- [ ] Validated types stay private-storage, public-data-free, setter-free and
      declare their factory in the owning header; registry row uses `member = -`.
- [ ] Raw compatibility overloads and diagnostics stay identical and settings
      mapping/JSON parsers preserve defaults, redaction and error tokens.
- [ ] JSON dialect changes update the catalog row, schema file, examples,
      partial profile, generated validator/coverage/probes and compatibility
      gates; `logging.json`/platform contracts stay untouched unless justified.
- [ ] Run `check_config_api.py --root . --report`,
      `tests/quality/config_api_gate_test.py`, the JSON schema gates
      and `scripts/run-quality-gates.sh`; heavy builds/tests remain sequential
      with `-j 64`.

## Related records

- `docs/adr/0113-validated-logger-config.md`
- `docs/agents/architecture-rules.md` rules 7.9 and 8.7
- `docs/agents/logging-config-api.md`
- `docs/agents/config-api.md`
- `docs/adr/0114-config-api-guardrail.md`
- `docs/agents/json-schemas.md`, `docs/agents/json-schema-production-validation.md`
- `openspec/specs/logging/validated-config/spec.md`
