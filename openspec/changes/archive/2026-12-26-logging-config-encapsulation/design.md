# Design

## Context

See `proposal.md` — Why. Baseline on clean `HEAD db13337c` (after
`json-schema-enforcement`): 19 modules, 633 headers (580 public + 53 detail),
274 `src/` `.cpp`, 23 CLI tools, 229 capabilities, 1 838 requirements, 5 540
scenarios, 110 ADRs, 402 archived changes; scenario map 2 702 / 5 540 =
48.77 % (70 ratchet gates + 229 risk floors); 13 platform contracts; 15 JSON
schemas; build-budget `public_headers` 580, `header_ratio` 1.1417 (580/508),
`header_closure_over_50` 2, `json_reach_share` 1.7; public-surface list 6;
logging module has 37 public headers.

Existing logging construction configs:

- `include/nexigen/logging/file_logger_config.hpp` (145 lines): flat
  `FileLoggerConfig{app_name, base_dir, file_name, initial_level, throttle,
  spam_protection, rotation, background_cpus, worker_thread,
  max_file_size_bytes, max_files, max_total_bytes, worker_poll_interval_us}`
  plus inline `to_string`, `to_json`/`from_json`, `apply_to(const Settings&,
  FileLoggerConfig&)`; includes `settings.hpp` and `rotation_config.hpp` etc.
- `include/nexigen/logging/console_logger_config.hpp` (113 lines):
  `ConsoleLoggerConfig{initial_level, background_cpus, worker_thread,
  worker_poll_interval_us, spam_protection}` with inline `to_string`,
  `apply_to` (uses `detail::apply_common_settings`), JSON declarations.
- `include/nexigen/logging/iceoryx2_logger_config.hpp` (167 lines):
  `Iceoryx2LoggerConfig{service_name, app_id, max_subscribers, history_size,
  initial_level, throttle, spam_protection, background_cpus, worker_thread,
  worker_poll_interval_us}` with inline validate/to_string/apply_to.
- `include/nexigen/logging/log_daemon_config.hpp` (140 lines):
  `LogDaemonConfig{service_name, log_directory, max_file_size_mb,
  max_archive_files, min_log_level_storage, bg_cpu_affinity,
  batch_flush_interval_ms, main_thread}` + inline `effective_main_thread_spec`.
- `include/nexigen/logging/logger_cold_path.hpp` (131 lines): public header in
  `logging::detail` with `apply_common_settings`, `background_thread_spec`,
  `effective_worker_thread`, `throttle_error`, `map_settings`; included by
  three logger headers and config headers.
- `include/nexigen/logging/logger_options.hpp`: public `LoggerOptions`
  (level, capacities, poll, spam) already exists; configs duplicate its
  level/poll/spam fields.
- JSON dialect (`logging/config-json`) keys: `initial_level`,
  `worker_poll_interval_us`, `spam_protection`, `throttle`, `rotation`
  (`{kind, custom_ns}`), `background_cpus`, `worker_thread`,
  `max_file_size_bytes`, `max_files`, `max_total_bytes`; daemon keys include
  `bg_cpu_affinity`, `main_thread`.
- Callers to migrate: `include/nexigen/app/detail/{policies_impl,
  iceoryx2_policy_impl}.hpp`, `include/nexigen/exec/control/
  execution_manager_logging.hpp`, `src/exec/control/execution_manager_logging.cpp`,
  `tools/nexigen-observe/src/log/observe_log.cpp`,
  `tools/nexigen-phmd/main.cpp`, `tools/nexigen-chronod/chronod_telemetry.hpp`,
  `tools/nexigen-sm/sm_telemetry.hpp`,
  `tools/nexigen-metrics-bridge/src/bridge_runtime.cpp`,
  `tools/nexigen-logd/main.cpp`, examples and tests.

## Goals / Non-Goals

**Goals:**

- Compose cohesive nested policy value types in existing public headers
  (`LoggerPolicyConfig`, `FileLogPolicy`) and remove duplicated flat config
  fields.
- Collapse dual placement APIs into canonical `worker_thread`/`main_thread`
  `runtime::ThreadSpec` fields; remove fallback helpers.
- Merge three logger-config headers into owning logger headers (580 -> 577
  public, 633 -> 630 total) and move cold-path bodies out-of-line to slim
  public closures.
- Preserve logger behavior/defaults/diagnostics/settings mapping and external
  JSON keys (legacy placement keys accepted).
- Pin the public logging config field surface with a strict registry + gate
  so the API cannot silently widen again.

**Non-Goals:**

- No change to logger output formats, rotation/retention semantics, worker
  scheduling/affinity behavior, allocation/latency, `logging.json` schema
  (`logging-config`), platform contracts, JSON schema catalog, CLI tools,
  modules or `source_cpp`.
- No new public header or compatibility alias header; no new module/rank.
- No runtime/JSON dependency added to public headers; no changes to
  `LoggerOptions`/`Settings` JSON shapes.
- No lowering of coverage/traceability/flake floors; public ceilings are
  lowered only by measured demotion.

## Decisions

### D1. Nested policy value types in existing public headers

- `LoggerPolicyConfig` in `include/nexigen/logging/logger_options.hpp`:

  ```cpp
  struct LoggerPolicyConfig {
      core::LogLevel initial_level{core::LogLevel::Info};
      std::uint32_t worker_poll_interval_us{
          nexigen::runtime::WorkerTuning::default_poll_interval_us};
      SpamProtectionConfig spam_protection{};
      [[nodiscard]] std::string to_string() const; // out-of-line in logger_options.cpp
  };
  [[nodiscard]] inline std::string to_string(const LoggerPolicyConfig&);
  ```

- `FileLogPolicy` in `include/nexigen/logging/rotation_config.hpp`:

  ```cpp
  struct FileLogPolicy {
      RotationConfig rotation{};
      std::uint64_t max_file_size_bytes{104857600ULL};
      std::uint32_t max_files{0U};
      std::uint64_t max_total_bytes{0ULL};
      [[nodiscard]] std::string to_string() const; // out-of-line in rotation.cpp
  };
  [[nodiscard]] inline std::string to_string(const FileLogPolicy&);
  ```

- Refactored config members:
  - `FileLoggerConfig`: `app_name`, `base_dir`, `file_name`,
    `LoggerPolicyConfig policy`, `ThrottleConfig throttle`,
    `FileLogPolicy file`, `runtime::ThreadSpec worker_thread` (7 members).
  - `ConsoleLoggerConfig`: `LoggerPolicyConfig policy`,
    `runtime::ThreadSpec worker_thread` (2 members).
  - `Iceoryx2LoggerConfig`: `service_name`, `app_id`, `max_subscribers`,
    `history_size`, `LoggerPolicyConfig policy`, `ThrottleConfig throttle`,
    `runtime::ThreadSpec worker_thread` (7 members).
  - `LogDaemonConfig`: existing destination/rotation-level/buffer fields plus
    canonical `runtime::ThreadSpec main_thread` (7 members); remove
    `bg_cpu_affinity` and `effective_main_thread_spec`; callers use
    `main_thread` directly.
- Field defaults, ordering in diagnostics/JSON, config_error precedence and
  validation checks stay semantically identical; access paths update
  (`cfg.initial_level` -> `cfg.policy.initial_level`, (`cfg.max_files`,
  `cfg.max_file_size_bytes`, `cfg.max_total_bytes`, `cfg.rotation.*`) ->
  `cfg.file.*`, etc.).
- JSON mapping in config `.cpp` files keeps external keys unchanged for
  policy/file fields (`initial_level`, `worker_poll_interval_us`,
  `spam_protection`, `rotation`, `max_file_size_bytes`, `max_files`,
  `max_total_bytes`, `throttle`) and maps placement per D2.

### D2. Canonical placement and legacy JSON migration

- Remove `background_cpus` from `FileLoggerConfig`, `ConsoleLoggerConfig`,
  `Iceoryx2LoggerConfig`; only `runtime::ThreadSpec worker_thread` remains.
  A CPU-only `ThreadSpec` (set CPUs via `runtime::ThreadSpec::set_cpus`)
  expresses the old background pool; explicit spec fields keep precedence.
- Remove `LogDaemonConfig::bg_cpu_affinity` and
  `effective_main_thread_spec`; `main_thread` is used directly.
- Remove `detail::effective_worker_thread` and
  `detail::background_thread_spec` from `logger_cold_path.hpp`; loggers pass
  `cfg.worker_thread` directly to their worker start path (`validate()`
  already rejects invalid specs; empty spec keeps inherited placement).
- Migrate all in-repo callers:
  - app policies (`FilePolicy`/`Iceoryx2Policy::emplace_logger`) build
    `config.worker_thread` with the app background CPU set;
  - execution_manager logging sets `config.worker_thread` from the suite
    background pool in `make_execution_manager_logger_config`;
  - tools (observe, phmd, chronod, sm, metrics bridge) and examples/tests
    migrate to `worker_thread`/`main_thread` CPU-only specs;
    observe explicitly clears `worker_thread` (empty spec) where it previously
    cleared `background_cpus`.
- JSON compatibility:
  - `from_json` for each config keeps accepting legacy `background_cpus` (and
    `bg_cpu_affinity` for daemon) into the canonical placement spec when the
    canonical key is absent or has no CPU requests; explicit canonical CPU
    requests win; malformed legacy value still rejects atomically.
  - `to_json` emits canonical `worker_thread`/`main_thread` only (legacy
    placement key not emitted); other keys unchanged. Update `logging/config-json`
    spec/tests and document legacy-read migration in ADR 0112/CHANGELOG.
  - `apply_to` and `from_json` preserve all defaults, atomic rejection and
    unknown-key/non-object ignore behavior.

### D3. Header merge, plumbing extraction and surface lowering

- Merge declarations:
  - `FileLoggerConfig` (and its free `to_string`/`to_json`/`from_json`/
    `apply_to` declarations) into `include/nexigen/logging/file_logger.hpp`.
  - `ConsoleLoggerConfig` into `include/nexigen/logging/console_logger.hpp`.
  - `Iceoryx2LoggerConfig` into
    `include/nexigen/logging/iceoryx2_logger_config.hpp` -> `iceoryx2_logger.hpp`.
  Delete the three config headers and update all includes (app/exec/tools/
  examples/tests) and install lists/messages; no compatibility shim headers.
  Where a header only uses `FileLoggerConfig&` in declarations
  (`execution_manager_logging.hpp`), include owning logger header or forward
  declare as compile needs dictate; avoid introducing a new public header.
- Move out-of-line into existing TUs (no new `source_cpp`):
  - `FileLoggerConfig::to_string`/`apply_to` -> `src/logging/file_logger_config.cpp`;
    `to_json`/`from_json` stay there.
  - `ConsoleLoggerConfig::to_string`/`apply_to` -> `src/logging/console_logger_config.cpp`.
  - `Iceoryx2LoggerConfig::to_string`/`validate`/`apply_to` ->
    `src/logging/iceoryx2_logger_config.cpp` (validation can stay inline if
    required by hot template, but body small; prefer out-of-line).
  - `LogDaemonConfig` remains in `log_daemon_config.hpp`; remove inline
    `effective_main_thread_spec`; `to_string` out-of-line in
    `src/logging/log_daemon_config.cpp`.
  - `LoggerPolicyConfig::to_string` -> `src/logging/logger_options.cpp`;
    `FileLogPolicy::to_string` -> `src/logging/rotation.cpp`.
  - Move `apply_common_settings` to an implementation helper in existing
    `src/logging/` TU(s) included by config/settings `.cpp`, not public
    headers.
- `include/nexigen/logging/logger_cold_path.hpp` keeps only helpers needed by
  public logger template bodies (`throttle_error`, `map_settings`); remove
  `apply_common_settings`, `effective_worker_thread`, `background_thread_spec`
  and their includes (`settings.hpp`/spam) as far as template needs allow;
  avoid public headers including own `detail/`.
- `quality/build-budget.tsv`: lower `public_headers` 580 -> **577** and
  measured `header_ratio` (577 / measured cpp count; update value-named ADR
  0112), update `openspec/specs/quality/public-surface/spec.md` ceiling text
  and public-surface/install tests/packaging smoke expectations; re-measure
  header closure/size budgets and keep `header_closure_over_50` <= 2 (if any
  merged header crosses closure budgets, adjust includes; raising the
  closure-over-50 ceiling requires an ADR naming value).

### D4. Public logging config API registry and gate

- `quality/logging-config-api.tsv`:

  ```tsv
  # logging_config_api 1
  # header	type	member	role	adr
  logging/file_logger.hpp	FileLoggerConfig	app_name	identity	0112-logging-config-api.md
  ...
  ```

  Strict rows for `FileLoggerConfig`, `ConsoleLoggerConfig`,
  `Iceoryx2LoggerConfig`, `LogDaemonConfig`, `LoggerPolicyConfig`,
  `FileLogPolicy` (and `RotationConfig` if gate scans it), each member one
  row with header/type/member/role accepted ADR (`0112-logging-config-api.md`
  for new/changed rows); no duplicate `(type, member)`; role token
  `^[a-z][a-z0-9_-]*$` (identity/path/policy/placement/rotation/retention/
  level/destination/buffer/schedule/...).
- `cmake/check_logging_config_api.py --root [--registry PATH] [--report]`
  (exit 0/1/2): validates strict TSV/version/ADR accepted naming
  `logging-config-api`/`logging/config-api`; locates each type's struct
  definition in its header (comment/string-safe brace scan) and extracts
  public data members; exact set comparison against registry (extra, missing,
  duplicate or stale rows fail naming header/type/member); verifies nested
  policy composition (`FileLoggerConfig` has `file`/`policy`, console/iceoryx
  have `policy`, no flat duplicate `initial_level`/`worker_poll_interval_us`/
  `spam_protection`/`background_cpus`/`bg_cpu_affinity`/`rotation`/`max_*` at
  top level) and old config headers absent; report prints type/member counts.
- Fixture test `tests/quality/logging_config_api_gate_test.py` (temp trees)
  covers valid registry, extra/missing/renamed member, flattened duplicate,
  old header present, malformed/stale ADR, unknown type/header and valid
  pass; register `nexigen_logging_config_api_gate` and
  `nexigen_logging_config_api_gate_selftest` in both Python branches of
  `tests/CMakeLists.txt`; add `check_logging_config_api` to
  `cmake/quality_gate_runner.py`.

### D5. Compatibility tests, specs, ADR, docs and closeout

- Add/extend tests:
  - logging config/JSON tests: nested policy defaults, JSON key compatibility
    for all policy/file fields, legacy `background_cpus`/`bg_cpu_affinity`
    acceptance and canonical output, malformed atomic rejection,
    `to_string` diagnostics, `apply_to`/settings mapping, capacity checks;
  - logger tests: file/console/iceoryx2/daemon placement equivalence on
    CPU-only `worker_thread`/`main_thread`, retention/rotation equivalence,
    worker placement/rotation/retention suites recompiled against new fields;
  - app/exec/tools tests: policy placement mapping, execution_manager config,
    observe/chronod/phmd/sm/bridge/daemon callers;
  - packaging/public surface: install list excludes removed headers,
    `public_headers` 577/total 630, ratio/closure gates green.
- Update existing logging specs for renamed/removed members and headers
  (`logging/file-logger`, `logging/console-logger`, `logging/iceoryx2-logger`,
  `logging/log-daemon`, `logging/config-json`, `logging/logging-settings`,
  `logging/logger-options`) and add new capability `logging/config-api` with
  5 requirements, 22 scenarios; add traceability row (existing/new test ids)
  and risk row (`standard`, floor `100.0`, 22/22 bound); scenario map/floors
  update at closeout.
- Rule/ADR/docs: extend architecture rules (rule 7.8 or adjacent) to require
  logger config policies to live in owning logger headers, nested policy
  composition, canonical ThreadSpec placement, registry row for every public
  config member and gate run; AGENTS pointer; add
  `docs/agents/logging-config-api.md`; add ADR **0112**
  (`0112-logging-config-api.md`, Accepted, 2026-12-26) recording BREAKING
  header/member migration, nested policy design, legacy JSON compatibility,
  guardrail, rejected alternatives (keep flat fields/additive aliases, PIMPL
  configs, new public policy headers, migrating logging.json schema, keeping
  compatibility shims) and verification; update
  `docs/agents/quality-gates.md`, `docs/architecture.md`, `docs/observe.md`,
  `docs/exec-manifest.md`, `docs/thread-management.md`, logging/logger docs,
  `GLOSSARY.md`/`GLOSSARY_RUS.md`, `CHANGELOG.md`, generated facts/overviews,
  Russian `.doc` and append-only amendments.
- Expected facts after archive: 19 modules, **630 headers (577 public + 53
  detail)**, 274 `source_cpp`, 23 CLI tools, capabilities 229 -> **230**,
  requirements 1 838 -> **1 843**, scenarios 5 540 -> **5 562**, ADRs 110 ->
  **111**, archived changes 402 -> **403**; contracts 13; schemas 15.
