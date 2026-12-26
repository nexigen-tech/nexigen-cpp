# Design

## Context

See `proposal.md` — Why. Current state on `HEAD 57dc2372` (after
`validated-logger-config`):

- `quality/logging-config-api.tsv` (`# logging_config_api 2`) has 34 rows:
  30 raw members across `FileLoggerConfig` (7), `ConsoleLoggerConfig` (2),
  `Iceoryx2LoggerConfig` (7), `LogDaemonConfig` (7), `LoggerPolicyConfig` (3),
  `FileLogPolicy` (4) plus 4 `member=-`/role `validated-config` rows for the
  validated logger configs;
- `cmake/check_logging_config_api.py` (680+ lines) parses the strict TSV,
  extracts public data members from `struct`/`class` bodies via comment/
  string-safe brace scan, verifies validated types have no public data
  members/private storage/factory declaration, checks logging-specific nested
  policy composition/flattened duplicates/removed config headers, and validates
  ADR mentions of `logging-config-api`/`logging/config-api`;
- `tests/quality/logging_config_api_gate_test.py` (486+ lines) covers those
  rules; `tests/CMakeLists.txt` registers `nexigen_logging_config_api_gate`
  and `_selftest` in both Python branches; `quality_gate_runner.py` has
  `check_logging_config_api`; traceability row `logging/config-api` lists the
  old CTest ids; AGENTS/rule 7.9/docs reference the logging names;
- metrics/tracing/chrono waves need the same guardrail with additional rows and
  module-specific nested/flat/removed-header rules.

## Goals / Non-Goals

**Goals:**

- One generalized registry and gate for all modules' public construction-config
  field surfaces, with data-driven per-module rules and validated-type/factory
  checks.
- Lossless migration of logging rows and names in one change; no duplicate
  parallel gate/registry.
- Keep logging checks and existing behavior identical; prepare extension point
  for metrics/tracing/chrono waves.

**Non-Goals:**

- No new module config types/rows yet (metrics/tracing/chrono add their own rows
  in their changes); no changes to logging/public APIs, headers, `source_cpp`,
  CLI, JSON schemas or platform contracts.
- No new runtime/tooling behavior beyond registry/gate rename/generalization;
  no weakening of current checks or ADR policy.

## Decisions

### D1. Unified registry `quality/config-api.tsv`

```tsv
# config_api 1
# module	header	type	member	role	adr
logging	logging/file_logger.hpp	FileLoggerConfig	app_name	identity	0112-logging-config-api.md
...
logging	logging/file_logger.hpp	ValidatedFileLoggerConfig	-	validated-config	0113-validated-logger-config.md
```

Rules: first non-empty line `# config_api 1`, exact header; `module` matches
`^[a-z][a-z0-9_]*$` and existing `include/nexigen/<module>`; `header` is
`<module>/<relative>.hpp` existing under `include/nexigen/`; `(module, type,
member)` unique; `type` in header; `member` identifier or `-` only for
`validated-config`; role token `^[a-z][a-z0-9_-]*$`; ADR accepted under
`docs/adr/` mentioning the change/capability (`config-api`/`quality/config-api`
or legacy `logging-config-api` for unchanged migrated rows). Header/type/
member uniqueness across modules enforced. Raw member rows compare exact public
data member set per type; validated rows require zero public data members,
private storage, no public setters, and matching `make_validated_*_config`
declaration in the owning header.

### D2. Generic gate with per-module rule tables

`cmake/check_config_api.py --root DIR [--registry PATH] [--report]`:
- shared strict parser/member extractor (existing comment/string-safe logic);
- `MODULE_RULES` data table keyed by module:
  * `required_nested`: type -> required members and expected nested policy types
    (migrated logging rules: FileLoggerConfig `policy`/`file`, Console/ Iceoryx
    `policy`, LoggerPolicyConfig fields, FileLogPolicy fields);
  * `forbidden_flat`: type -> forbidden members (logging flat duplicates/
    placement retained);
  * `removed_headers`: list of removed config headers per module (logging's
    three headers retained);
  * `validated_factory_prefix`/naming: `make_validated_<snake(type)>` or
    explicit factory expected per validated type (default naming rule supports
    logging `ValidatedFileLoggerConfig -> make_validated_file_logger_config`,
    verify); allow optional explicit `factories` map for exceptions;
- generic checks independent of module; report prints modules, types, raw
  members, validated types, headers and per-module counts; exit 0/1/2.
- New modules add a table entry plus rows, no copied gate code.

### D3. Migration and references

- Delete `quality/logging-config-api.tsv`, `cmake/check_logging_config_api.py`,
  `tests/quality/logging_config_api_gate_test.py`; add
  `quality/config-api.tsv`, `cmake/check_config_api.py`,
  `tests/quality/config_api_gate_test.py`; no compatibility wrappers.
- Update `tests/CMakeLists.txt` (both Python branches: register
  `nexigen_config_api_gate`/`_selftest` with skip-return-77; remove old ids),
  `cmake/quality_gate_runner.py` entry `check_config_api`,
  `quality/traceability.tsv` `logging/config-api` test ids,
  `quality/traceability-risk.tsv` reason if needed, AGENTS/rule 7.9,
  `docs/agents/quality-gates.md`, `logging-config-api.md`,
  `validated-logger-config.md`, quality-gates/architecture docs; README/overview/
  CHANGELOG/facts/amendments.
- Fixture tests cover: valid logging migrated tree, second module with its own
  rules, extra/missing/renamed member, flattened duplicate, removed header,
  malformed/stale ADR, validated type with public field/missing factory,
  duplicate module/type/member row, bad module/header prefix.

### D4. Capability, ADR, docs and closeout

Add `quality/config-api` capability (4 requirements, 16 scenarios),
traceability/risk rows (`standard`, floor `100.0`), scenario map/floors, ADR
**0114** (`0114-config-api-guardrail.md`) recording migration/rules, docs
`docs/agents/config-api.md`, updates, and closeout/amendment process. Expected
facts: capabilities 231 -> 232, requirements 1 848 -> 1 852, scenarios 5 584
-> 5 600, ADRs 112 -> 113, archived 404 -> 405; headers/`source_cpp`/CLI
unchanged.
