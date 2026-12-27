# Config API guardrail

Public construction-configuration types across modules are pinned by one
strict registry, `quality/config-api.tsv` (`# config_api 1`), and one
deterministic gate, `cmake/check_config_api.py`. Rule 7.9 in
`docs/agents/architecture-rules.md` and **ADR 0114** record the policy; the
migrated logging policy is described in `docs/agents/logging-config-api.md`.

## Registry schema

`quality/config-api.tsv` is a strict six-column TSV:

```tsv
# config_api 1
# module	header	type	member	role	adr
logging	logging/file_logger.hpp	FileLoggerConfig	app_name	identity	0112-logging-config-api.md
logging	logging/file_logger.hpp	ValidatedFileLoggerConfig	-	validated-config	0113-validated-logger-config.md
```

- `module` matches `^[a-z][a-z0-9_]*$` and names an existing directory under
  `include/nexigen/<module>/`.
- `header` is relative to `include/nexigen/`, exists, and is owned by the
  declared module (`<module>/<relative>.hpp`).
- `type` is a type identifier declared in that header; `member` is a public
  data-member identifier or `-` only with role `validated-config`. `(module,
  type, member)` is unique and a type maps to one owning module/header.
- `role` matches `^[a-z][a-z0-9_-]*$` (`validated-config` for immutable
  validated types). `adr` is a file name under `docs/adr/` whose Accepted
  record mentions `config-api` (including the migrated
  `logging-config-api`/`logging/config-api` records); new rows point at the
  ADR that introduced or changed the type.
- Row cells have no surrounding whitespace; malformed shape, absent
  headers/types/members, extra or stale members and duplicate rows fail naming
  the row and problem.

The migrated logging rows live under module `logging`: 6 config types, 30 raw
members, 4 validated types and 6 headers, with the original ADR 0112/0113
references preserved.

## Module rule table

`cmake/check_config_api.py` shares one parser, comment/string-safe member
extractor, validated-type guardrail and report across modules. Module-specific
policy lives in the data table `MODULE_RULES` keyed by module:

- `required_nested`: `type -> required member names` (for example
  `FileLoggerConfig: (policy, file)`, `ConsoleLoggerConfig: (policy,)` and the
  nested `LoggerPolicyConfig`/`FileLogPolicy` fields).
- `forbidden_flat`: `type -> forbidden member names` (for example flattened
  policy/retention fields and `background_cpus`/`bg_cpu_affinity`).
- `removed_headers`: headers relative to `include/nexigen/` that must not
  reappear (logging's `file_logger_config.hpp`, `console_logger_config.hpp`
  and `iceoryx2_logger_config.hpp`).
- `factories`: optional explicit `ValidatedType -> factory-name` overrides;
  otherwise the gate expects `make_<snake(type)>` (for example
  `ValidatedFileLoggerConfig -> make_validated_file_logger_config`).

To add a module (metrics, tracing, chrono, COM spool, app settings), add its
rows to `quality/config-api.tsv` and, only if it has module-specific policy,
add one `MODULE_RULES[<module>]` entry. Do not copy the gate or create a
parallel registry.

## Validated-type checks

A row with `member = -` and role `validated-config` requires its recorded type
to have zero public data members, private storage, no `mutable` storage and no
public `set_*` setter, plus a matching
`core::Result<Validated*Config> make_validated_*` factory declaration in the
owning header. A validated role with a real member, or `-` with any other
role, fails closed. New validated config work should also consult
`docs/agents/validated-logger-config.md`.

## Workflow and review checklist

Run before changing any public construction-config type:

```sh
python3 cmake/check_config_api.py --root . --report
python3 tests/quality/config_api_gate_test.py
scripts/run-quality-gates.sh
```

The gate runs as `check_config_api` in `cmake/quality_gate_runner.py` and as
`nexigen_config_api_gate`/`nexigen_config_api_gate_selftest` in both Python
branches of `tests/CMakeLists.txt` (skip-return-77 when Python is absent).
The fixture suite covers valid logging migration, a second module rule table,
extra/missing/renamed/duplicate/stale rows, flattened duplicates, removed
headers, module/header ownership, malformed ADRs and validated-type
violations.

- [ ] Every new/changed public construction-config member has one unique row
      in `quality/config-api.tsv` with module, owning header, type, role and
      Accepted ADR mentioning `config-api`.
- [ ] Module-specific nested-policy, flattened-field, removed-header or factory
      rules are an entry in `MODULE_RULES`, not a forked gate.
- [ ] Validated types use `member = -`, role `validated-config`, private
      immutable storage, no public data/setters and a matching factory.
- [ ] Removed config headers stay absent from source and CMake install lists.
- [ ] `check_config_api.py --root . --report`, the fixture test and quality
      gates pass; traceability/scenario map, docs, glossary and facts are
      updated.

## Migration from logging names

`quality/logging-config-api.tsv`, `cmake/check_logging_config_api.py` and
`tests/quality/logging_config_api_gate_test.py` were replaced without
wrappers by `quality/config-api.tsv`, `cmake/check_config_api.py` and
`tests/quality/config_api_gate_test.py`; CTests are
`nexigen_config_api_gate`/`nexigen_config_api_gate_selftest` and the runner
entry is `check_config_api`. Historical records (ADR 0112, ADR 0113, archived
changes and changelog) keep the old names as history.

## Metrics module (ADR 0115)

Module `metrics` extends the same registry with `MetricProviderConfig` (4
members including grouped `MetricCapacityConfig capacity`, 8 capacity
members), `MetricDaemonConfig` (6 members) and `Iceoryx2MetricSinkConfig`
(3 members), plus validated types `ValidatedMetricProviderConfig`,
`ValidatedMetricDaemonConfig` and `ValidatedIceoryx2MetricSinkConfig`
(`member = -`, role `validated-config`). Its `MODULE_RULES` entry requires
the nested `capacity` policy, forbids the eight flattened `max_*` capacity
fields on `MetricProviderConfig`, and uses the shared validated factory checks.
`python3 cmake/check_config_api.py --root . --report` reports 35 types, 116 raw
members, 15 validated types and 17 headers across `logging`, `metrics`,
`tracing`, `chrono`, `com` and `app`. Module `tracing` (ADR 0116) registers
`TracerProviderConfig` (5 members), `TraceDaemonConfig` (12),
`Iceoryx2TraceSinkConfig` (3) and their three validated configs, with
`MODULE_RULES["tracing"]` forbidding flattened placement duplicate fields.
Module `chrono` (ADR 0117) registers `ProviderConfig` (3 members),
`TimeBaseDaemonConfig` (15), nested `HardwareDomainConfig` (6) and validated
`ValidatedProviderConfig`/`ValidatedTimeBaseDaemonConfig`, with
`MODULE_RULES["chrono"]` requiring nested `time_sync`/`domains` and forbidding
flattened placement duplicates (`core_mask`, `bg_cpu_affinity`,
`background_cpus`). Module `com` (ADR 0118) registers
`TelemetrySpoolConfig` (3 members) and `ValidatedTelemetrySpoolConfig`, with
`MODULE_RULES["com"]` naming `make_validated_telemetry_spool_config`. Module
`app` (ADR 0119) registers `Settings` (8 raw members), `SupervisionSettings`
(7), nested qualified `SupervisionSettings::Claim` (3) and validated
`ValidatedSupervisionSettings`/`ValidatedAppSettings`; `MODULE_RULES["app"]`
requires nested `claim`, forbids flattened claim fields and names the
validated factories, and `cmake/check_config_api.py` extracts qualified nested
type definitions (`Outer::Inner`) safely.

## Related records

- `docs/adr/0114-config-api-guardrail.md`
- `docs/adr/0112-logging-config-api.md`
- `docs/adr/0113-validated-logger-config.md`
- `docs/adr/0115-metrics-config-api.md`
- `docs/adr/0116-tracing-config-api.md`
- `docs/adr/0117-chrono-config-api.md`
- `docs/adr/0118-com-spool-config-api.md`
- `docs/adr/0119-app-settings-validation.md`
- `docs/agents/logging-config-api.md`
- `docs/agents/validated-logger-config.md`
- `docs/agents/metrics-config-api.md`
- `docs/agents/tracing-config-api.md`
- `docs/agents/chrono-config-api.md`
- `docs/agents/com-spool-config-api.md`
- `docs/agents/app-settings-validation.md`
- `docs/agents/architecture-rules.md` rule 7.9
- `docs/agents/quality-gates.md`
- `quality/config-api.tsv`
- `openspec/specs/quality/config-api/spec.md`
