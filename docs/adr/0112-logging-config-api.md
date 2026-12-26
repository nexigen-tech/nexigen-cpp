# ADR 0112: Logging config API — nested policies, canonical placement and field registry

- **Status:** Accepted
- **Date:** 2026-12-26
- **Change:** `logging-config-encapsulation`
- **Specs:** `logging/config-api`, `quality/public-surface`
- **Decision:** Encapsulate the `logging` module's public construction-config
  API in existing public headers: compose `LoggerPolicyConfig` (in
  `logger_options.hpp`) and `FileLogPolicy` (in `rotation_config.hpp`) inside
  `FileLoggerConfig`, `ConsoleLoggerConfig` and `Iceoryx2LoggerConfig`, make
  `runtime::ThreadSpec worker_thread` / `main_thread` the single canonical
  placement field (removing `background_cpus`, `bg_cpu_affinity`,
  `effective_worker_thread` and `effective_main_thread_spec`), merge the three
  config headers into their owning logger headers without aliases, move
  cold-path bodies out of line, lower `quality/build-budget.tsv`
  `public_headers` 580 → **577** and `header_ratio` 1.141732283464567 →
  **1.1358267716535433** (measured 577/508 = 1.136), and pin the public field
  surface with `quality/logging-config-api.tsv`,
  `cmake/check_logging_config_api.py` and its fixture suite. Existing
  `logging.json` schema (`logging-config`, 15 JSON schemas), platform
  contracts (13), logger runtime behavior, defaults, diagnostics and stored
  format are unchanged; legacy logger-config JSON placement keys remain read
  compatible. This record names `logging-config-api`, `logging/config-api`,
  `public_headers`, `header_ratio`, `public-surface`, `logging/file-logger`,
  `logging/console-logger`, `logging/iceoryx2-logger`, `logging/log-daemon`,
  `logging/config-json`, `logging/logging-settings` and
  `logging/logger-options`.
- **Gates:** `openspec validate logging-config-encapsulation --strict`,
  `openspec validate --specs --strict`,
  `openspec validate --archived --strict`,
  `python3 cmake/check_logging_config_api.py --root . --report`,
  `python3 tests/quality/logging_config_api_gate_test.py`,
  `python3 cmake/check_public_surface.py --root .`,
  `python3 cmake/check_build_budget.py --root .`,
  `python3 cmake/check_header_size.py --root .`,
  `python3 cmake/check_header_closure.py --root .`,
  `scripts/run-quality-gates.sh`, sequential `scripts/validate.sh --tier ci
  --j 64`, both coverage tiers and the eight-cell test matrix.
- **Follows:** ADR 0048, ADR 0059, ADR 0077, ADR 0086, ADR 0098, ADR 0103,
  ADR 0104, ADR 0111

## Context

Logger construction configuration grew incrementally into four flat public
structs: `FileLoggerConfig` (13 fields), `ConsoleLoggerConfig` (5),
`Iceoryx2LoggerConfig` (10) and `LogDaemonConfig` (8). Common policies
(`initial_level`, `worker_poll_interval_us`, `spam_protection`) were repeated
in three configs and `LoggerOptions`; rotation/size/retention fields lived
beside identity and path fields; placement was duplicated through
`background_cpus`/`bg_cpu_affinity` plus `worker_thread`/`main_thread` with
runtime fallback helpers (`detail::effective_worker_thread`,
`effective_main_thread_spec`). Three separate config headers existed only for
their owning logger types, and inline `to_string`/JSON/`apply_to` bodies pulled
settings and plumbing headers into every consumer's include closure. Nothing
mechanically prevented the public field surface from widening again.

Baseline on clean `HEAD db13337c` (after `json-schema-enforcement`): 19
modules, 633 headers (580 public + 53 detail), 274 `source_cpp`, 23 CLI
tools, 229 capabilities, 1 838 requirements, 5 540 scenarios, 110 ADRs, 402
archived changes; `quality/build-budget.tsv` `public_headers` 580,
`header_ratio` 1.141732283464567 (580/508), `header_closure_over_50` 2;
logging public headers 37; public-surface list 6.

## Decision

### D1. Nested policy value types in existing public headers

`LoggerPolicyConfig` in `include/nexigen/logging/logger_options.hpp` groups
`initial_level` (`LogLevel::Info`), `worker_poll_interval_us`
(`WorkerTuning::default_poll_interval_us`) and `spam_protection`. `FileLogPolicy`
in `include/nexigen/logging/rotation_config.hpp` groups `rotation`,
`max_file_size_bytes` (104857600), `max_files` (0) and `max_total_bytes` (0).
Both expose out-of-line `to_string()` plus inline free `to_string`; no new
public header is created. `FileLoggerConfig` carries seven members
(`app_name`, `base_dir`, `file_name`, `policy`, `throttle`, `file`,
`worker_thread`); `ConsoleLoggerConfig` carries `policy` and `worker_thread`;
`Iceoryx2LoggerConfig` carries `service_name`, `app_id`, `max_subscribers`,
`history_size`, `policy`, `throttle`, `worker_thread`; `LogDaemonConfig`
carries `service_name`, `log_directory`, `max_file_size_mb`,
`max_archive_files`, `min_log_level_storage`, `batch_flush_interval_ms`,
`main_thread`. Defaults, validation precedence and diagnostic field names stay
unchanged through the nested members.

### D2. Canonical placement and legacy JSON read compatibility

The three async logger configs expose only `runtime::ThreadSpec worker_thread`
and `LogDaemonConfig` only `main_thread`. A CPU-only `ThreadSpec` expresses
the former background pool; callers across `app`, `exec`, tools, examples and
tests set `worker_thread`/`main_thread` directly. `detail::effective_worker_thread`,
`detail::background_thread_spec` and `effective_main_thread_spec` are removed;
loggers pass the canonical spec to the worker start path. Existing logger JSON
keys remain compatible: `to_json` emits canonical `worker_thread`/`main_thread`
and policy/file fields under their historical keys; `from_json`/the strict
daemon parser accept legacy `background_cpus`/`bg_cpu_affinity` into the
canonical spec only when the canonical spec has no CPU request, explicit
canonical CPUs win, and a malformed legacy value still rejects the whole
document atomically.

### D3. Merged headers, out-of-line plumbing and measured ceiling lowering

`FileLoggerConfig`, `ConsoleLoggerConfig` and `Iceoryx2LoggerConfig` are
declared in `file_logger.hpp`, `console_logger.hpp` and `iceoryx2_logger.hpp`;
`file_logger_config.hpp`, `console_logger_config.hpp` and
`iceoryx2_logger_config.hpp` are deleted without shims or aliases and removed
from CMake/install file sets. Cold-path bodies (`to_string`, `validate`,
`apply_to`, JSON pairs) live in the existing `src/logging/*_config.cpp`,
`logger_options.cpp` and `rotation.cpp` units (no new `source_cpp`).
`logger_cold_path.hpp` keeps only `throttle_error` and `map_settings`.
Measured public headers fell 580 → **577** (total 633 → 630), so
`quality/build-budget.tsv` lowers `public_headers` to **577** and
`header_ratio` to **1.1358267716535433** (577/508, reported 1.136), with the
`public-surface` spec wording lowered accordingly. Header size, closure (2 over
50), layering, detail-privacy and install-surface gates stay green.

### D4. Strict logging config API registry and gate

`quality/logging-config-api.tsv` (`# logging_config_api 1`, header
`# header<TAB>type<TAB>member<TAB>role<TAB>adr`) registers one row per public
data member of `FileLoggerConfig`, `ConsoleLoggerConfig`,
`Iceoryx2LoggerConfig`, `LogDaemonConfig`, `LoggerPolicyConfig` and
`FileLogPolicy` (30 rows, 6 types, 6 headers) with roles and accepted ADR
`0112-logging-config-api.md`. `cmake/check_logging_config_api.py` (`--root`,
`--registry`, `--report`; exit 0/1/2) validates the strict TSV/version/role/ADR
shape, comment/string-safe brace scanning for each struct definition, exact
member-set comparison (rejecting extra, missing, duplicate, renamed or stale
members), nested policy composition (required `policy`/`file` and forbidden
flattened duplicates/placement fields), and absence of the three removed
config headers. `tests/quality/logging_config_api_gate_test.py` exercises
valid, extra/missing/renamed, flattened, removed-header, malformed/stale ADR,
unknown type/header and integration fixtures; both gate CTests are registered
in both Python branches of `tests/CMakeLists.txt` and the gate joins
`cmake/quality_gate_runner.py`.

### D5. Tests, traceability, documentation and facts

Existing logging/app/exec/tools/bridge/observe tests migrate to nested members
and canonical specs; new assertions cover nested policy defaults/diagnostics,
JSON key compatibility, legacy placement-key acceptance and canonical output,
malformed atomic rejection, `apply_to` mapping and CPU-only placement. The new
capability `logging/config-api` has 5 requirements and 22 scenarios bound in
`quality/traceability.tsv` and `quality/traceability-risk.tsv` (`standard`,
floor `100.0`, 22/22), with regenerated scenario map/floors, ADR 0112 and
`docs/agents/logging-config-api.md`, rule updates, glossary/changelog/overview
refreshes and Russian documentation. Expected final facts: 19 modules, 630
headers (577 public + 53 detail), 274 `source_cpp`, 23 CLI tools, 230
capabilities, 1 843 requirements, 5 562 scenarios, 111 ADRs, 403 archived
changes; 13 platform contracts and 15 JSON schemas unchanged.

## Rejected alternatives

- Keeping the flat config fields and adding alias members or compatibility
  shims would widen the surface and preserve the duplication; the project's
  public-surface wave policy (ADR 0098) requires a source-breaking
  consolidation with in-repo migration and backward-compatible JSON input
  instead.
- Moving configs to PIMPL or new public policy headers would add heap
  indirection, a new installed header or target, and public header growth.
- Changing the `logging.json` settings schema or migrating stored formats
  would break external configuration contracts for no runtime benefit.
- Leaving the logging config surface unregistered would allow future silent
  widening; the strict registry and gate make additions a reviewed change.

## Verification

- `check_logging_config_api.py --root . --report` reports 6 types, 30 rows
  and 6 headers; fixture test covers all failure modes with temporary trees.
- `check_public_surface.py --root .` reports 577 public headers; the 6-row
  exception list is unchanged. `check_build_budget.py --root .` accepts the
  lowered `public_headers` 577 and `header_ratio` 1.1358267716535433
  ceilings; `check_header_closure.py` stays at 2 over 50 and size/install
  gates pass.
- Logger/app/exec/tools/bridge/observe suites pass in COM-free and COM builds,
  including JSON round-trip/legacy placement/atomic rejection and placement
  equivalence cases; no runtime, output, rotation, retention or scheduling
  behavior changed.
