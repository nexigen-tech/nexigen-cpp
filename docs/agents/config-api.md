# Config API guardrail

Public construction-configuration types across modules are pinned by one
strict registry, `quality/config-api.tsv` (`# config_api 2`), and one
deterministic gate, `cmake/check_config_api.py`. Rule 7.9 in
`docs/agents/architecture-rules.md`, **ADR 0114** and **ADR 0120** record the
policy. The original validated-config waves (ADR 0112–0119) were the
deprecation window; ADR 0120 retires the raw construction API without shims.

## Construction API (retired raw path)

- **Validated values only:** every immutable `Validated*Config` /
  `Validated*Settings` exposes a nested `Builder` with private staged fields,
  fluent setters and `build(std::string_view* failure_field = nullptr) ->
  core::Result<Validated...>`.
- **Validated JSON:** `to_json` takes the validated value and each validated
  type provides a static `from_json(...) -> core::Result<Validated...>`
  preserving the registered dialect, legacy placement keys and atomic
  rejection.
- **Validated settings mapping:** `make_validated_*_config(const Settings&)`
  and validated loaders return validated values directly.
- **Loader-DTO exception:** `logging::Settings`, `metrics::Settings`,
  `tracing::Settings`, `chrono::Settings`, `app::Settings` and
  `SupervisionSettings` remain best-effort loader result aggregates with
  `loaded`/diagnostics/partial semantics and are explicitly excluded from the
  construction API. `suite_telemetry_profile` keeps its documented
  best-effort exception. The retained `initialize(const Settings&)`
  convenience overloads on file/console/iceoryx2 loggers and `TelemetryCore`
  (and the internal `ApplicationSupervision::initialize` detail overload taking
  `SupervisionSettings`) are documented best-effort conveniences: they
  map/validate internally through builders or settings factories (or preserve
  the documented degraded startup) before constructing and are not raw config
  construction APIs.
- **Removed raw API:** `FileLoggerConfig`, `ConsoleLoggerConfig`,
  `Iceoryx2LoggerConfig`, `LogDaemonConfig`, `MetricProviderConfig`,
  `MetricDaemonConfig`, `Iceoryx2MetricSinkConfig`, `TracerProviderConfig`,
  `TraceDaemonConfig`, `Iceoryx2TraceSinkConfig`, `ProviderConfig`,
  `TimeBaseDaemonConfig`, `TelemetrySpoolConfig`, raw overloads,
  `config_error`/raw `validate()` wrappers, `apply_to(Settings, Raw&)` and raw
  `resolve_supervision_channels(const SupervisionSettings&)` are absent from
  public headers with no aliases or shim headers.

## Registry schema

`quality/config-api.tsv` is a strict six-column TSV:

```tsv
# config_api 2
# module	header	type	member	role	adr
logging	logging/file_logger.hpp	ValidatedFileLoggerConfig	-	validated-config	0120-retire-raw-config-api.md
logging	logging/file_logger.hpp	ValidatedFileLoggerConfig::Builder	set_app_name	builder-setter	0120-retire-raw-config-api.md
logging	logging/file_logger.hpp	ValidatedFileLoggerConfig::Builder	build	builder-build	0120-retire-raw-config-api.md
logging	logging/logger_options.hpp	LoggerPolicyConfig	initial_level	policy-option	0120-retire-raw-config-api.md
logging	logging/settings.hpp	Settings	options	loader-dto	0120-retire-raw-config-api.md
```

- `module` matches `^[a-z][a-z0-9_]*$` and names an existing directory under
  `include/nexigen/<module>/`.
- `header` is relative to `include/nexigen/`, exists, and is owned by the
  declared module (`<module>/<relative>.hpp`).
- `role` is one of `validated-config`, `builder-setter`, `builder-build`,
  `policy-option` or `loader-dto`.
- Validated types use `member = -`; builder rows use
  `type = <ValidatedType>::Builder` with `builder-setter` setters and one
  `builder-build` row for `build`; retained policy option value types use
  `policy-option`; best-effort loader result DTOs use `loader-dto`.
- `adr` is an Accepted record under `docs/adr/` mentioning `config-api`
  (ADR 0120 for the retired surface, prior ADR 0113–0119 for unchanged
  retained types/rows).
- Row cells have no surrounding whitespace; malformed shape, wrong version,
  duplicate/stale/extra/missing rows fail naming module/header/type/member.

Current report: 51 types, 216 rows, 0 raw members, 15 validated types, 15
builders with 106 builder methods, 7 policy types, 6 loader types and 23
headers across `logging`, `metrics`, `tracing`, `chrono`, `com` and `app`.

## Gate checks

`cmake/check_config_api.py` parses comments/strings safely and checks:

- `quality/config-api.tsv` version/header/schema, ownership, uniqueness and
  ADR rules;
- validated types have zero public data members, private immutable storage,
  no public `set_*` setter, no `mutable`, a static `from_json` factory,
  `to_json`, a nested `Builder` and matching registry rows;
- qualified nested `Outer::Builder` definitions extract exactly their public
  builder methods; extra, missing, renamed or stale methods fail naming
  module/type/method, and `build()` must return
  `core::Result<Outer>`;
- `policy-option` and `loader-dto` public data members match the registry
  exactly;
- removed raw construction config tokens, `config_error` helpers,
  `resolve_supervision_channels(const SupervisionSettings&)` overloads,
  alias/shim declarations and removed config headers fail anywhere in the
  public include tree.

The `MODULE_RULES` table remains data-driven: each module lists removed
headers and required validated types. Add rows to `quality/config-api.tsv`
rather than forking the gate. The fixture suite is
`tests/quality/config_api_gate_test.py`.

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

- [ ] Every validated config has a nested `Builder`, static `from_json`,
      `to_json` and a `validated-config` row plus `builder-setter`/
      `builder-build` rows in `quality/config-api.tsv` with an Accepted ADR
      mentioning `config-api`.
- [ ] Retained policy-option fields and loader-DTO fields stay registered with
      `policy-option`/`loader-dto`; construction APIs accept only validated
      values, while documented best-effort `initialize(const Settings&)`
      convenience overloads validate internally through builders/settings
      factories before constructing.
- [ ] No removed raw config type/overload, `config_error`, raw supervision
      overload or shim header is reintroduced.
- [ ] Markdown/AI guidance for the affected module names the v2 builders and
      validated JSON/settings factories (`docs/agents/config-api.md` and the
      module-specific docs: `logging/settings.hpp`, `metrics/metrics_settings.hpp`,
      `tracing/tracing_settings.hpp`, `chrono/settings.hpp`,
      `app/app_settings.hpp`, `app/supervision_settings.hpp`).
- [ ] `check_config_api.py --root . --report`, fixture tests, quality gates,
      traceability/scenario map, docs, glossary and facts pass.

## Related records

- `docs/adr/0120-retire-raw-config-api.md`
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
- `openspec/specs/quality/config-api-retirement/spec.md`
