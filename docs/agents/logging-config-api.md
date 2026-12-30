# Logging config API

Public logger construction configurations are immutable validated values in
their owning logger headers; the former raw top-level config DTOs and
compatibility overloads were retired by **ADR 0120**. The authoritative
registry is the module `logging` rows of the unified `quality/config-api.tsv`;
the deterministic gate is `cmake/check_config_api.py`; rule 7.9 in
`docs/agents/architecture-rules.md`, **ADR 0112**, **ADR 0114**,
**ADR 0120** and **ADR 0121** record the policy, the migration from the
former logging-named registry/gate and the immutable policy/loader
encapsulation. See `docs/agents/config-api.md` for the
cross-module schema and `MODULE_RULES` extension workflow.

## Composition

The shared nested policy values live in existing public headers (no new public
header) as immutable classes with private storage, read-only accessors, nested
`Builder`s, static `from_json`/`to_json` and `with_*` update helpers (ADR 0121):

- `LoggerPolicyConfig` in `include/nexigen/logging/logger_options.hpp`:
  `initial_level()` (`LogLevel::Info`), `worker_poll_interval_us()`
  (`WorkerTuning::default_poll_interval_us`) and `spam_protection()`.
- `FileLogPolicy` in `include/nexigen/logging/rotation_config.hpp`:
  `rotation()`, `max_file_size_bytes()` (`104857600`), `max_files()` (`0`) and
  `max_total_bytes()` (`0`).

Logger builders embed those validated policy values and expose no flattened
duplicate fields:

| Validated type | Owning header | Builder setters cover |
|---|---|---|
| `ValidatedFileLoggerConfig` | `logging/file_logger.hpp` | `app_name`, `base_dir`, `file_name`, `policy`, `throttle`, `file`, `worker_thread` |
| `ValidatedConsoleLoggerConfig` | `logging/console_logger.hpp` | `policy`, `worker_thread` |
| `ValidatedComLoggerConfig` | `logging/com_logger.hpp` | `service_name`, `app_id`, `max_subscribers`, `history_size`, `policy`, `throttle`, `worker_thread` |
| `ValidatedLogDaemonConfig` | `logging/log_daemon_config.hpp` | `service_name`, `log_directory`, `max_file_size_mb`, `max_archive_files`, `min_log_level_storage`, `batch_flush_interval_ms`, `main_thread` |
| `LoggerPolicyConfig` (validated-policy) | `logging/logger_options.hpp` | `initial_level`, `worker_poll_interval_us`, `spam_protection` |
| `FileLogPolicy` (validated-policy) | `logging/rotation_config.hpp` | `rotation`, `max_file_size_bytes`, `max_files`, `max_total_bytes` |

The former raw `FileLoggerConfig`, `ConsoleLoggerConfig`,
`ComLoggerConfig` and `LogDaemonConfig` DTOs and their compatibility
overloads are retired without aliases (ADR 0120). The three separate config
headers (`file_logger_config.hpp`, `console_logger_config.hpp`,
`iceoryx2_logger_config.hpp`) remain deleted. Cold-path bodies (`to_string`,
builder build, validated JSON/settings factories) live in existing
`src/logging/*_config.cpp`, `logger_options.cpp` and `rotation.cpp` units;
`logger_cold_path.hpp` keeps template mapping helpers, while logger config
invariants are centralized in the private
`src/logging/logger_config_validation.hpp` unit (ADR 0113/0120).

Each immutable validated type exposes a nested `Builder`, static validated
`from_json`/`to_json` and (for file/console/COM loggers)
`make_validated_*_config(const Settings&, ...) -> core::Result<Validated*Config>`
settings factories with an optional canonical failure-field sink. Loggers and
`nexigen-logd` accept validated values only; the retained
`initialize(const Settings&)` logger convenience overloads validate through
the settings factories before delegating and are documented best-effort
conveniences rather than raw construction APIs. See
`docs/agents/validated-logger-config.md` and ADR 0120.

## Spool tap configuration

Logger spool taps borrow a `com::TelemetrySpool`; callers open it from the
separate validated spool config (`ValidatedTelemetrySpoolConfig` builder or
validated JSON, registered `telemetry-spool-config` schema), documented in
`docs/agents/com-spool-config-api.md` (ADR 0118). Logger config ownership stays
unchanged.

## Canonical placement

The three asynchronous logger configs expose only
`runtime::ThreadSpec worker_thread`; `ValidatedLogDaemonConfig` exposes only
`runtime::ThreadSpec main_thread`. A CPU-only `ThreadSpec` (`set_cpus(...)` with
no name/scheduler fields) expresses the former background CPU pool. Empty specs
inherit the creator's placement. Legacy duplicate members (`background_cpus`,
`bg_cpu_affinity`) and runtime fallback helpers (`effective_worker_thread`,
`background_thread_spec`, `effective_main_thread_spec`) do not exist; in-repo
callers set the canonical spec directly.

## JSON compatibility

`to_json` emits canonical `worker_thread`/`main_thread` and the historical
policy/file keys (`initial_level`, `worker_poll_interval_us`,
`spam_protection`, `rotation`, `max_file_size_bytes`, `max_files`,
`max_total_bytes`, `throttle`). `from_json` and the strict daemon parser still
read legacy `background_cpus`/`bg_cpu_affinity` into the canonical spec when the
canonical key is absent or requests no CPUs; explicit canonical CPUs win, and a
malformed legacy value rejects the whole document atomically. Unknown keys and
non-object documents remain ignored. `logging.json` (`logging-config`) is schema
version 2 (ADR 0139): `sinks.com` carries `service_name`/`throttle`, retired
`sinks.iceoryx2` is rejected with a diagnostic naming `sinks.com` (values
ignored, failure returned while valid siblings still apply, and `sinks.com`
wins when both keys are present), and serializers emit only `sinks.com`.

## Registry and gate workflow

`quality/config-api.tsv` (`# config_api 3`) is a strict six-column TSV; the
logging rows are validated/builder/immutable-policy/immutable-loader rows under
module `logging` (24 types, 79 rows, 0 raw rows, 4 validated configs,
5 policy types, 3 loader type records, 12 builders, 9 headers), for example:

```tsv
# config_api 3
# module	header	type	member	role	adr
logging	logging/file_logger.hpp	ValidatedFileLoggerConfig	-	validated-config	0120-retire-raw-config-api.md
logging	logging/file_logger.hpp	ValidatedFileLoggerConfig::Builder	set_app_name	builder-setter	0120-retire-raw-config-api.md
logging	logging/logger_options.hpp	LoggerPolicyConfig	-	validated-policy	0121-encapsulate-loader-policy-configs.md
logging	logging/logger_options.hpp	LoggerPolicyConfig::Builder	set_initial_level	builder-setter	0121-encapsulate-loader-policy-configs.md
logging	logging/settings.hpp	Settings	-	validated-loader	0121-encapsulate-loader-policy-configs.md
```

- `module` is `logging` for these rows; `header` is relative to
  `include/nexigen/` and owned by that module; `(module, type, member)` is
  unique and declared in that header; `role` matches `^[a-z][a-z0-9_-]*$`;
  `adr` is an Accepted record under `docs/adr/` mentioning `config-api`
  (including the legacy `logging-config-api`/`logging/config-api` records).
- Immutable types use `member = -` with roles `validated-config`,
  `validated-policy` or `validated-loader`; their nested builders are
  registered with `builder-setter`/`builder-build` rows. The gate requires zero
  public data members, private immutable storage, no mutable field or public
  `set_*` setter, a nested `Builder`, static `from_json`/`to_json` for
  validated configs/policies and exact registered builder methods.
- `LoggerOptions`, logging `Settings` and `Sinks` are immutable loader
  snapshots populated by the loader through module-private
  `src/logging/settings_staging.hpp` staging/friend helpers; merges preserve
  partial values, diagnostics and loaded/flags exactly and are updated by
  callers through builders or `with_*` helpers. Old raw member rows and
  reintroduced public fields/setters fail closed.
- The `logging` entry in `MODULE_RULES` also requires the five immutable
  policy types and three loader snapshots to stay registered with their
  roles.
- The `logging` entry in the gate's data-driven `MODULE_RULES` table requires
  the validated logger types/builders and rejects flattened duplicate
  policy/retention/placement fields, removed raw config types/overloads, shims
  and the three removed config headers.

The four logger-config JSON dialects are registered in
`quality/json-schemas.tsv` (`file-logger-config`, `console-logger-config`,
`iceoryx2-logger-config`, `log-daemon-config`) with partial profiles, generated
validators and field coverage (ADR 0113).

Before changing a logger config, add or update the matching registry row and
ADR, then run:

```sh
python3 cmake/check_config_api.py --root . --report
python3 tests/quality/config_api_gate_test.py
python3 cmake/check_public_surface.py --root .
python3 cmake/check_build_budget.py --root .
python3 cmake/check_header_size.py --root . && python3 cmake/check_header_closure.py --root .
scripts/run-quality-gates.sh
```

The gate is wired into `cmake/quality_gate_runner.py` as `check_config_api`
and into both Python branches of `tests/CMakeLists.txt` as
`nexigen_config_api_gate` and `nexigen_config_api_gate_selftest`
(skip-return-77 when Python is absent). The fixture suite covers valid
registries, extra/missing/renamed members, flattened duplicates, removed
headers, malformed/stale ADRs, unknown types/headers, module/header ownership
and a second module rule table.

## Breaking-change policy

Public config headers/members follow the project's source-breaking
public-surface wave policy (ADR 0098): in-repo callers, examples, tools and
tests are migrated in the same change, legacy JSON placement keys remain
read-compatible, and no alias/shim header is added. Ceiling decreases are
recorded in `quality/build-budget.tsv` with a value-named ADR; public headers
and `header_ratio` are shrink-only. Runtime behavior, defaults, diagnostics,
rotation/retention and worker scheduling semantics must not change.

## Review checklist

- [ ] Validated logger types expose nested builders, static validated
      `from_json`/`to_json` and settings factories in existing owning headers;
      no raw config DTO, overload, shim or flat duplicate/alias header remains.
- [ ] Placement uses canonical `worker_thread`/`main_thread`; CPU-only specs
      express background pools and callers use validated construction.
- [ ] JSON keys remain compatible; legacy placement keys map atomically and
      canonical `to_json` emits canonical keys only.
- [ ] Every validated type, builder method, retained policy member and loader
      DTO member has a unique registry row and accepted ADR.
- [ ] `check_config_api.py --root . --report` and its fixture test pass;
      removed config headers are absent from source and CMake install lists.
- [ ] Public header/ratio/closure/size and install-surface gates pass; facts,
      traceability/scenario map, docs and changelog are updated.

## Related records

- `docs/adr/0120-retire-raw-config-api.md`
- `docs/adr/0112-logging-config-api.md`
- `docs/adr/0113-validated-logger-config.md`
- `docs/agents/validated-logger-config.md`
- `docs/agents/architecture-rules.md` rules 7.9 and 8.7
- `docs/agents/quality-gates.md`
- `openspec/specs/logging/config-api/spec.md`
- `quality/config-api.tsv` (module `logging` rows)
- `docs/agents/config-api.md`
- `docs/adr/0114-config-api-guardrail.md`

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
