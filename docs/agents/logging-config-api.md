# Logging config API

Public logger construction configurations are cold-path value aggregates in
their owning logger headers. The authoritative registry is the module
`logging` rows of the unified `quality/config-api.tsv`; the deterministic gate
is `cmake/check_config_api.py`; rule 7.9 in
`docs/agents/architecture-rules.md`, **ADR 0112** and **ADR 0114** record the
policy and the migration from the former logging-named registry/gate. See
`docs/agents/config-api.md` for the cross-module schema and `MODULE_RULES`
extension workflow.

## Composition

The shared nested policy values live in existing public headers (no new public
header):

- `LoggerPolicyConfig` in `include/nexigen/logging/logger_options.hpp`:
  `initial_level` (`LogLevel::Info`), `worker_poll_interval_us`
  (`WorkerTuning::default_poll_interval_us`) and `spam_protection`.
- `FileLogPolicy` in `include/nexigen/logging/rotation_config.hpp`:
  `rotation`, `max_file_size_bytes` (`104857600`), `max_files` (`0`) and
  `max_total_bytes` (`0`).

Logger configurations embed those policies and declare no flattened duplicate
fields:

| Type | Owning header | Public data members |
|---|---|---|
| `FileLoggerConfig` | `logging/file_logger.hpp` | `app_name`, `base_dir`, `file_name`, `policy`, `throttle`, `file`, `worker_thread` |
| `ConsoleLoggerConfig` | `logging/console_logger.hpp` | `policy`, `worker_thread` |
| `Iceoryx2LoggerConfig` | `logging/iceoryx2_logger.hpp` | `service_name`, `app_id`, `max_subscribers`, `history_size`, `policy`, `throttle`, `worker_thread` |
| `LogDaemonConfig` | `logging/log_daemon_config.hpp` | `service_name`, `log_directory`, `max_file_size_mb`, `max_archive_files`, `min_log_level_storage`, `batch_flush_interval_ms`, `main_thread` |
| `LoggerPolicyConfig` | `logging/logger_options.hpp` | `initial_level`, `worker_poll_interval_us`, `spam_protection` |
| `FileLogPolicy` | `logging/rotation_config.hpp` | `rotation`, `max_file_size_bytes`, `max_files`, `max_total_bytes` |

The three separate config headers (`file_logger_config.hpp`,
`console_logger_config.hpp`, `iceoryx2_logger_config.hpp`) are deleted without
aliases. Cold-path bodies (`to_string`, `validate`, `apply_to`, JSON pairs) live
in existing `src/logging/*_config.cpp`, `logger_options.cpp` and `rotation.cpp`
units; `logger_cold_path.hpp` keeps the template helper `map_settings`, while
logger config invariants are centralized in the private
`src/logging/logger_config_validation.hpp` unit (ADR 0113).

The raw structs above remain untrusted construction DTOs. Each has an
immutable validated counterpart declared in the same owning header
(`ValidatedFileLoggerConfig` in `file_logger.hpp`,
`ValidatedConsoleLoggerConfig` in `console_logger.hpp`,
`ValidatedIceoryx2LoggerConfig` in `iceoryx2_logger.hpp`,
`ValidatedLogDaemonConfig` in `log_daemon_config.hpp`) with private storage,
read-only accessors and `to_string()`, constructible only through
`make_validated_*_config(...) -> core::Result<Validated*Config>` factories
with an optional canonical failure-field sink. Loggers and `nexigen-logd`
accept validated values directly and keep the raw overloads/parser as
compatibility wrappers delegating through the factories; see
`docs/agents/validated-logger-config.md`.

## Spool tap configuration

Logger spool taps borrow a `com::TelemetrySpool`; callers open it from the
separate validated spool config (`ValidatedTelemetrySpoolConfig` /
`make_validated_telemetry_spool_config`, registered `telemetry-spool-config`
schema), documented in `docs/agents/com-spool-config-api.md` (ADR 0118). Logger
config ownership stays unchanged.

## Canonical placement

The three asynchronous logger configs expose only
`runtime::ThreadSpec worker_thread`; `LogDaemonConfig` exposes only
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
non-object documents remain ignored. `logging.json` (`logging-config`) schema,
platform contracts and stored output formats are unchanged.

## Registry and gate workflow

`quality/config-api.tsv` (`# config_api 1`) is a strict six-column TSV; the
logging rows migrated unchanged under module `logging`:

```tsv
# config_api 1
# module	header	type	member	role	adr
logging	logging/file_logger.hpp	FileLoggerConfig	policy	policy	0112-logging-config-api.md
logging	logging/file_logger.hpp	ValidatedFileLoggerConfig	-	validated-config	0113-validated-logger-config.md
```

- `module` is `logging` for these rows; `header` is relative to
  `include/nexigen/` and owned by that module; `(module, type, member)` is
  unique and declared in that header; `role` matches `^[a-z][a-z0-9_-]*$`;
  `adr` is an Accepted record under `docs/adr/` mentioning `config-api`
  (including the legacy `logging-config-api`/`logging/config-api` records).
- `member = -` is allowed only with role `validated-config`, and a
  validated-config row must use `-`. For each validated type the gate requires
  zero public data members, private immutable storage, no mutable field or
  public `set_*` setter and a matching
  `core::Result<Validated*Config> make_validated_*` factory declaration in
  the owning header.
- Every row must match a public data member extracted from the type's `struct`
  definition using a comment/string-safe brace scan; extra, missing, renamed,
  duplicate or stale members fail naming header, type and member.
- The `logging` entry in the gate's data-driven `MODULE_RULES` table requires
  `FileLoggerConfig` `policy`/`file`, console/iceoryx2 `policy` and nested
  policy type members; flattened duplicate policy/retention/placement fields
  and the three removed config headers fail closed. Raw comparison reports 30
  raw members (types 10, validated_types 4, headers 6) under module `logging`.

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

- [ ] Config value types compose `LoggerPolicyConfig`/`FileLogPolicy` in existing
      owning headers; no new public header, flat duplicate or alias header.
- [ ] Placement uses canonical `worker_thread`/`main_thread`; CPU-only specs
      express background pools and callers are migrated.
- [ ] JSON keys remain compatible; legacy placement keys map atomically and
      canonical `to_json` emits canonical keys only.
- [ ] Every changed public member has a unique registry row and accepted ADR.
- [ ] `check_config_api.py --root . --report` and its fixture test pass;
      removed config headers are absent from source and CMake install lists.
- [ ] Public header/ratio/closure/size and install-surface gates pass; facts,
      traceability/scenario map, docs and changelog are updated.

## Related records

- `docs/adr/0112-logging-config-api.md`
- `docs/adr/0113-validated-logger-config.md`
- `docs/agents/validated-logger-config.md`
- `docs/agents/architecture-rules.md` rules 7.9 and 8.7
- `docs/agents/quality-gates.md`
- `openspec/specs/logging/config-api/spec.md`
- `quality/config-api.tsv` (module `logging` rows)
- `docs/agents/config-api.md`
- `docs/adr/0114-config-api-guardrail.md`
