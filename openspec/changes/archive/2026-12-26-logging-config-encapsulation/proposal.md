# Proposal

## Why

The `logging` module's public construction-config API has grown incrementally and
leaked implementation plumbing:

- `FileLoggerConfig` (13 flat public fields), `ConsoleLoggerConfig` (5),
  `Iceoryx2LoggerConfig` (10) and `LogDaemonConfig` (8) duplicate common
  policies and expose every knob as a flat mutable field; the
  `logging-file-retention-placement` change added `max_files`,
  `max_total_bytes` and `worker_thread` directly onto existing public structs
  and created a second placement path (`background_cpus` + `worker_thread`
  fallback via `detail::effective_worker_thread`);
- `FileLoggerConfig` mixes identity/path, policy, rotation, size and retention
  fields; the same policy fields (`initial_level`, `worker_poll_interval_us`,
  `spam_protection`) are repeated across three config structs and
  `LoggerOptions`;
- separate public config headers (`file_logger_config.hpp`,
  `console_logger_config.hpp`, `iceoryx2_logger_config.hpp`) exist only for
  their owning logger types, and inline `to_string`/`apply_to` bodies plus
  `logger_cold_path.hpp` detail helpers pull `settings.hpp`/spam/throttle/
  runtime headers into every consumer's include closure;
- JSON/diagnostic plumbing and legacy placement fields blur the boundary
  between public construction config and internal logger mechanics.

This change encapsulates the logger construction configuration: compose shared
nested policy values (`LoggerPolicyConfig`, `FileLogPolicy`) in existing
public headers, make `runtime::ThreadSpec worker_thread` / `main_thread` the
single placement field, merge the three logger-config headers into their
owning logger headers (public headers 580 -> **577**, total 633 -> **630**),
move cold-path bodies out-of-line, keep external JSON keys read-compatible
with legacy placement keys accepted, and add a strict field-surface registry
+ gate so the public config API cannot silently widen again.

**BREAKING (source API and include paths):** the three separate config headers
and their flat members (`initial_level`, `worker_poll_interval_us`,
`spam_protection`, `rotation`, `max_file_size_bytes`, `max_files`,
`max_total_bytes`, `background_cpus`; `LogDaemonConfig::bg_cpu_affinity` and
`effective_main_thread_spec`) are replaced by nested policies and canonical
placement specs with no compatibility shim, following the project's
public-surface wave policy (ADR 0098). In-repo callers/tests are migrated;
legacy logger-config JSON placement keys remain accepted; the change records
the migration in ADR 0112 and CHANGELOG. No logger runtime behavior, defaults,
diagnostics, external `logging.json` schema or stored format changes.

Baseline on clean `HEAD db13337c` (after `json-schema-enforcement`): 19
modules, 633 headers (580 public + 53 detail), 274 `src/` `.cpp`, 23 CLI
tools, 229 capabilities, 1 838 requirements, 5 540 scenarios, 110 ADRs, 402
archived changes; scenario map 2 702 / 5 540 = 48.77 % (70 ratchet gates + 229
risk floors); 13 platform contracts; build-budget `public_headers` 580,
`header_ratio` 1.1417 (580/508), `header_closure_over_50` 2; logging public
headers 37; public-surface list 6.

## What Changes

- **Compose shared logger policy values in existing public headers.**
  - Add `LoggerPolicyConfig` in `include/nexigen/logging/logger_options.hpp`
    grouping `initial_level`, `worker_poll_interval_us` and
    `spam_protection` (defaults/diagnostics unchanged); add
    `FileLogPolicy` in `include/nexigen/logging/rotation_config.hpp` grouping
    `RotationConfig rotation`, `max_file_size_bytes`, `max_files` and
    `max_total_bytes`.
  - Refactor `FileLoggerConfig`, `ConsoleLoggerConfig` and
    `Iceoryx2LoggerConfig` to carry `LoggerPolicyConfig policy` and (file
    only) `FileLogPolicy file` instead of duplicated flat fields; no new
    public headers.
- **Single canonical placement field; remove dual legacy fields.**
  - Remove `background_cpus` from the three async logger configs; placement is
    `runtime::ThreadSpec worker_thread` only (CPU-only spec expresses a
    background pool). Remove `LogDaemonConfig::bg_cpu_affinity` and
    `effective_main_thread_spec`; `main_thread` is canonical.
  - Simplify/remove `detail::effective_worker_thread` and
    `detail::background_thread_spec` fallback logic; migrate all in-repo
    callers (`include/nexigen/app`, `include/nexigen/exec`,
    `src/exec/control/execution_manager_logging.cpp`,
    `tools/nexigen-*`, `examples/`, tests) to set
    `worker_thread`/`main_thread` with CPU-only specs.
  - Keep logger-config JSON read-compatible: legacy `background_cpus` /
    `bg_cpu_affinity` keys map into the canonical placement spec when no
    explicit thread spec requests CPUs; canonical `to_json` emits
    `worker_thread`/`main_thread` only. Existing `initial_level`,
    `worker_poll_interval_us`, `spam_protection`, `rotation`,
    `max_file_size_bytes`, `max_files`, `max_total_bytes` JSON keys keep
    their meaning through the nested C++ policies.
- **Merge config headers into owning logger headers and slim plumbing.**
  - Move `FileLoggerConfig`/`ConsoleLoggerConfig`/`Iceoryx2LoggerConfig`
    declarations into `file_logger.hpp`/`console_logger.hpp`/
    `iceoryx2_logger.hpp`; delete `file_logger_config.hpp`,
    `console_logger_config.hpp`, `iceoryx2_logger_config.hpp` without aliases
    and update all includes/install lists.
  - Move inline `to_string`/`apply_to`/validation helpers out-of-line into
    existing `src/logging/*_config.cpp` / `logger_options.cpp` / `rotation.cpp`
    (no new `source_cpp`), forward-declare `Settings` where only references
    remain, and slim `logger_cold_path.hpp` to helpers required by public
    logger templates (remove `apply_common_settings`,
    `effective_worker_thread`, `background_thread_spec` from its public
    body). Update `execution_manager_logging.hpp` and other reference-only
    consumers to forward declarations or owning logger headers as
    appropriate.
  - Lower `quality/build-budget.tsv` ceilings by measurement: `public_headers`
    580 -> **577**, `header_ratio` measured (expected ~1.136 for 577/508),
    update public-surface spec/ADR and packaging smoke/install expectations;
    re-measure header closure/size budgets.
- **Add a strict public config API registry and gate.**
  - Create `quality/logging-config-api.tsv` (`# logging_config_api 1`, header
    `# header<TAB>type<TAB>member<TAB>role<TAB>adr`) covering
    `FileLoggerConfig`, `ConsoleLoggerConfig`, `Iceoryx2LoggerConfig`,
    `LogDaemonConfig`, `LoggerPolicyConfig` and `FileLogPolicy` (plus existing
    `RotationConfig` if referenced) with header, public member name, role and
    accepted ADR (`0112-logging-config-api.md`).
  - Add `cmake/check_logging_config_api.py`: strict registry validation
    (existing header/type/member, unique rows, role/ADR shape), C++ public
    data-member extraction/comparison for registered types (reject extra/
    missing/duplicate members), nested policy composition/flat-duplicate
    checks, removed config-header rejection, deterministic `--root`/
    `--registry`/`--report`; exit 0/1/2.
  - Add fixture test `tests/quality/logging_config_api_gate_test.py`
    (temp fixture trees, no repo mutation), register
    `nexigen_logging_config_api_gate` and `..._gate_selftest` in both Python
    branches of `tests/CMakeLists.txt`, add `check_logging_config_api` to
    `cmake/quality_gate_runner.py`.
- **Tests and API contract coverage.** Add/update tests pinning nested policy
  defaults, JSON key mapping/roundtrip, legacy placement-key acceptance,
  malformed atomic rejection, `apply_to`/settings behavior, placement
  affinity equivalence and config API registry/gate failure modes; update
  existing logging/app/exec/tools/tests examples to the new member paths.
  Update affected capability specs (`logging/file-logger`,
  `logging/console-logger`, `logging/iceoryx2-logger`, `logging/log-daemon`,
  `logging/config-json`, `logging/logging-settings`, `logging/logger-options`)
  and docs.
- **New capability, traceability, ADR and docs.** Add capability
  `logging/config-api` with 5 requirements and 22 scenarios;
  `quality/traceability.tsv` row and `quality/traceability-risk.tsv` row
  (`standard`, floor `100.0`, 22/22 bound); regenerate scenario map/floors;
  add ADR **0112** (`0112-logging-config-api.md`, Accepted, 2026-12-26),
  `docs/agents/logging-config-api.md`, updates to
  `docs/agents/architecture-rules.md` (logger config policy/field registry
  rule), AGENTS, `docs/agents/quality-gates.md`, `docs/architecture.md`,
  `docs/observe.md`, `docs/exec-manifest.md`, logging/thread docs,
  `GLOSSARY.md`/`GLOSSARY_RUS.md`, `CHANGELOG.md`, generated facts/overviews,
  Russian `.doc` and append-only amendments.
- **No runtime or external schema change:** logger output, rotation/retention,
  worker affinity/scheduling, settings `logging.json` schema
  (`logging-config`), platform contracts (13), JSON schemas (15), CLI tools
  (23), modules (19), detail headers (53) and `source_cpp` (274) stay
  unchanged.

## Capabilities

### New Capabilities

- `logging/config-api`: nested logger policy value types, canonical placement
  spec, merged config headers and slimmed cold-path plumbing, public config
  API registry/gate, behavior/JSON compatibility and docs (5 requirements, 22
  scenarios).

### Modified Capabilities

_None in the new-capability delta; affected existing logging specs are
updated in place for renamed members/headers and legacy-key migration as
recorded in ADR 0112._

## Impact

- **Performance, latency, memory:** zero runtime/hot-path change; refactor is
  cold construction/diagnostics and public-header/include organization only.
  No logger behavior, allocation or latency change.
- **Public API (BREAKING, source-level):** three config headers removed and
  config members grouped/renamed (`policy`, `file`, canonical
  `worker_thread`/`main_thread`); legacy JSON placement keys accepted;
  no compatibility shim. `public_headers` 580 -> **577**, total headers 633 ->
  **630**; public-surface ceilings/ratio lowered by measurement.
- **Code/build:** `include/nexigen/logging/{logger_options,rotation_config,
  file_logger,console_logger,iceoryx2_logger,log_daemon_config,
  logger_cold_path}.hpp`, deleted three config headers,
  `src/logging/{file_logger_config,console_logger_config,
  iceoryx2_logger_config,log_daemon_config,settings,logger_options,rotation}.cpp`,
  callers across app/exec/tools/examples/tests; no new `source_cpp`, target,
  public header or module.
- **Governance/tooling:** `quality/logging-config-api.tsv`,
  `cmake/check_logging_config_api.py`, `tests/quality/
  logging_config_api_gate_test.py`, two Python CTests,
  `cmake/quality_gate_runner.py`, `quality/build-budget.tsv` lower ceilings,
  packaging/install expectation updates, `quality/traceability.tsv`,
  `quality/traceability-risk.tsv`, regenerated scenario map/floors.
- **Specs/docs/records:** new `logging/config-api` spec (5 requirements, 22
  scenarios) + updated logging specs; ADR 0112 + `docs/adr/README.md`;
  `docs/agents/logging-config-api.md`; rule + AGENTS; architecture/observe/
  exec-manifest/thread/glossary/CHANGELOG/overview/Russian `.doc`/amendments.
- **Gates:** `openspec validate logging-config-encapsulation --strict`;
  `openspec validate --specs --strict` (230/0 after archive);
  `openspec validate --archived --strict`;
  `python3 cmake/check_logging_config_api.py --root . --report`;
  `python3 tests/quality/logging_config_api_gate_test.py`;
  `python3 cmake/check_public_surface.py --root .`;
  `python3 cmake/check_build_budget.py --root .`;
  `python3 cmake/check_header_size.py --root .`;
  `python3 cmake/check_header_closure.py --root .`;
  `python3 cmake/check_docs_links.py --root .`; existing logging/app/exec/tool
  tests; `scripts/run-quality-gates.sh`; sequential `scripts/validate.sh
  --tier ci --j 64`, both coverage tiers and canonical eight-cell
  `scripts/run-test-matrix.sh -j 64`.
- **Expected facts after archive:** modules 19; headers **630 (577 public + 53
  detail)**; `source_cpp` 274; CLI tools 23; capabilities **229 -> 230**;
  requirements **1 838 -> 1 843**; scenarios **5 540 -> 5 562**; ADRs
  **110 -> 111**; archived changes **402 -> 403**; contracts 13; schemas 15.
