# logging/config-api Specification

## Purpose

Pins the public logger construction-configuration API: nested policy composition in owning logger headers, canonical `ThreadSpec` placement with legacy JSON read compatibility, and a strict field-surface registry and gate so the surface cannot silently widen.

## Requirements

### Requirement: Shared policy value types replace flat logger config fields

Logger construction configurations SHALL be immutable validated values with cohesive nested policies in existing headers: `LoggerPolicyConfig` (level, poll ceiling, spam) in `logger_options.hpp` and `FileLogPolicy` (rotation, size, retention) in `rotation_config.hpp`; `ValidatedFileLoggerConfig`, `ValidatedConsoleLoggerConfig` and `ValidatedComLoggerConfig` SHALL expose these through accessors and `Builder` setters without flat duplicates or new headers.

#### Scenario: LoggerPolicyConfig is shared across logger configs

- **WHEN** `ValidatedFileLoggerConfig`, `ValidatedConsoleLoggerConfig` and `ValidatedComLoggerConfig` are inspected
- **THEN** each exposes one `LoggerPolicyConfig policy()` accessor (set through its builder) and has no flat `initial_level`, `worker_poll_interval_us` or `spam_protection` public fields

#### Scenario: FileLogPolicy groups rotation and retention

- **WHEN** `ValidatedFileLoggerConfig` is inspected
- **THEN** it exposes one `FileLogPolicy file()` accessor grouping rotation schedule, `max_file_size_bytes`, `max_files` and `max_total_bytes`, with no duplicate top-level public fields

#### Scenario: Policy types live in existing public headers

- **WHEN** public headers are counted and listed
- **THEN** `LoggerPolicyConfig` is declared in `logger_options.hpp`, `FileLogPolicy` in `rotation_config.hpp`, no new public policy header exists and the config headers count does not grow

#### Scenario: Defaults and validation behavior are preserved

- **WHEN** default construction, invalid throttle/rotation/worker/retention checks and `to_string()` diagnostics run
- **THEN** defaults, error field names and diagnostic values match pre-change behavior through the nested policies

#### Scenario: Config field surface is registered

- **WHEN** the logging config API registry is checked
- **THEN** all validated config, immutable policy and immutable loader result types and their nested builder methods have unique rows naming header, type, member and role

### Requirement: Logger placement uses one canonical ThreadSpec field

The three async logger validated configs SHALL expose only `runtime::ThreadSpec worker_thread` for placement and `ValidatedLogDaemonConfig` SHALL use `main_thread` as canonical placement; legacy duplicate `background_cpus`/`bg_cpu_affinity` public data members and the `detail::effective_worker_thread` dual fallback SHALL remain removed, with in-repo callers using CPU-only ThreadSpec values through builders/validated JSON.

#### Scenario: Duplicate placement fields are removed

- **WHEN** `ValidatedFileLoggerConfig`, `ValidatedConsoleLoggerConfig`, `ValidatedComLoggerConfig` and `ValidatedLogDaemonConfig` are inspected
- **THEN** their builders/accessors expose no `background_cpus` or `bg_cpu_affinity` fields, and placement is expressed only through `worker_thread` or `main_thread`

#### Scenario: In-repo callers migrate to worker_thread

- **WHEN** app policies, execution_manager, observe, chronod/phmd/sm/bridge tools, examples and tests configure logger placement
- **THEN** they set CPU-only `worker_thread`/`main_thread` specs via shared runtime helpers and preserve existing effective affinity behavior

#### Scenario: Legacy JSON placement keys are accepted

- **WHEN** logger config JSON carries legacy `background_cpus` or `bg_cpu_affinity`
- **THEN** `from_json` maps it into the canonical placement field when no explicit thread spec requests CPUs, and canonical `to_json` emits the canonical placement key

#### Scenario: JSON roundtrip and validation stay stable

- **WHEN** logger config JSON roundtrip, malformed worker spec and malformed retention tests run
- **THEN** valid documents roundtrip through canonical keys, invalid documents remain atomic, and no duplicate placement semantics remain

### Requirement: Logger config headers and cold-path plumbing are consolidated

The separate `file_logger_config.hpp`, `console_logger_config.hpp` and `iceoryx2_logger_config.hpp` headers SHALL be merged into their owning logger headers and removed without aliases; builder/validated JSON/settings factory and diagnostic definitions SHALL live out-of-line as needed, and public header ceilings, ratio and packaging install lists SHALL be lowered to the measured surface.

#### Scenario: Config headers merge into owning logger headers

- **WHEN** includes and installed headers are inspected
- **THEN** `ValidatedFileLoggerConfig`, `ValidatedConsoleLoggerConfig` and `ValidatedComLoggerConfig` (and their nested builders) are declared in `file_logger.hpp`, `console_logger.hpp` and `com_logger.hpp`, and the three old config headers are absent from source and install

#### Scenario: Inline plumbing leaves public headers

- **WHEN** config headers and `logger_cold_path.hpp` are inspected
- **THEN** builder, validated JSON/settings factory and diagnostic bodies are out-of-line in `src/logging` as needed, config declarations avoid unnecessary settings/cold-path includes, and `logger_cold_path.hpp` keeps only helpers required by public templates

#### Scenario: Public surface ceilings are lowered

- **WHEN** `quality/build-budget.tsv`, `check_public_surface.py` and `check_build_budget.py` run
- **THEN** public headers drop 580 to 577, total headers drop 633 to 630, ceilings/ratio are lowered by measurement with ADR naming the values, and all public-surface/header gates pass

#### Scenario: Closure and install gates remain green

- **WHEN** header-size, header-closure, install-surface and packaging smoke tests run
- **THEN** merged logger headers stay within size/closure budgets, removed config headers are not installed, and no compatibility shim remains

### Requirement: Logger configs preserve behavior, JSON keys and settings mapping

Refactoring SHALL keep logger runtime behavior, defaults, capacity/validation diagnostics, settings mapping and validated logger-config JSON behavior unchanged; C++ member regrouping maps to the same logger-config JSON keys and legacy placement keys are read-compatible. The separate merged `logging-config` settings dialect moves to version 2 with `sinks.com` under `logging/logging-settings`.

#### Scenario: Logger-config JSON keys stay compatible

- **WHEN** `ValidatedFileLoggerConfig`, `ValidatedConsoleLoggerConfig`, `ValidatedComLoggerConfig` and `ValidatedLogDaemonConfig` serialize and parse through validated JSON
- **THEN** existing keys (`initial_level`, `worker_poll_interval_us`, `spam_protection`, `rotation`, `max_file_size_bytes`, `max_files`, `max_total_bytes`, `background_cpus`/`bg_cpu_affinity` legacy input) keep their semantics through the nested C++ policies

#### Scenario: Settings mapping behavior is unchanged

- **WHEN** `make_validated_*_config(settings)` and `load_logging_settings` tests run
- **THEN** mapped level, poll interval, spam policy, file size, base directory and console/COM fields match pre-change results and diagnostics

#### Scenario: Logger runtime and diagnostics are unchanged

- **WHEN** file/console/COM/daemon logger tests, rotation/retention/worker tests and allocation/latency checks run
- **THEN** output formats, worker placement, rotation/retention behavior and error codes match the pre-change contract

#### Scenario: Settings schema and public contracts stay unchanged

- **WHEN** logger-config and `logging-config` JSON schema, conformance tests and public-surface gates run
- **THEN** validated logger-config schemas and public contracts stay stable, the separate `logging-config` settings schema moves to version 2 with `sinks.com` and retired-key rejection, and no new public runtime or JSON dependency is introduced

### Requirement: Public logging config API guardrail, records and documentation

A strict registry (`quality/config-api.tsv` module `logging` rows) and deterministic gate (`cmake/check_config_api.py` with its `MODULE_RULES` entry) SHALL pin the public logger config surface, rejecting unregistered builder/policy/loader rows, stale rows, raw config types/overloads/shims, old headers or flat duplicates; traceability, ADR 0112/0114/0120, rules, docs, changelog and facts record the change.

#### Scenario: Registry and gate validate the config surface

- **WHEN** `cmake/check_config_api.py --root . --report` runs
- **THEN** it validates the unified `# config_api 3` registry with validated-config/validated-policy/validated-loader/builder rows, unique rows, existing headers/types/members, builder exactness and absence of removed raw types/overloads/old member rows/headers or duplicate flat placement/retention fields

#### Scenario: New public config field fails closed

- **WHEN** a fixture adds, renames or flattens a public field in a registered logger config type without registry/ADR change
- **THEN** the gate fixture test fails naming header, type and member

#### Scenario: Gate is integrated into runner and CTest

- **WHEN** the quality-gate runner and both Python branches of `tests/CMakeLists.txt` are inspected
- **THEN** `check_config_api` is registered and `nexigen_config_api_gate` plus `nexigen_config_api_gate_selftest` handle skip-return-77 behavior

#### Scenario: Traceability and scenario map bind the change

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run
- **THEN** `logging/config-api` is bound to existing/new tests with risk floor 100.0, all capabilities meet floors and scenario-map floors are updated

#### Scenario: ADR, rules and docs record the API consolidation

- **WHEN** ADR 0112, `docs/agents/logging-config-api.md`, architecture rules, AGENTS, logger/logging-settings/config-json/observe/exec-manifest docs and CHANGELOG are inspected
- **THEN** nested policy shape, canonical placement, BREAKING include/field migration, legacy JSON acceptance, guardrail workflow and review checklist are documented and linked
