# Proposal

## Why

`suite-platform-orchestration` moved logging, metrics and tracing settings to
the nested `sinks.iceoryx2` / `sinks.file` schema but kept the old schema as
deprecated aliases. That compatibility layer is now permanent-looking
complexity in three loaders, tests and documentation:

- `logging::load_logging_settings` still accepts top-level
  `log_root_directory` / `max_file_size_bytes` and has a dedicated
  `merge_legacy_flat_file_fields` path with precedence diagnostics;
- `metrics::load_metrics_settings` still reads the legacy top-level `sink`
  object (`sink.path`/`sink.append`) alongside `sinks.file`;
- `tracing::load_tracing_settings` still reads the legacy top-level `sink`
  object (`sink.path`/`sink.rotation`/`sink.max_spans_per_window`/
  `sink.window_ns`) alongside `sinks.file`;
- `docs/metrics.md`, `docs/metrics-rus.md`, `docs/tracing-guide.md`,
  `docs/tracing-guide-rus.md` and tests still show or assert the old shape.

The repository is pre-release and the canonical nested shape is already the
single serialization output and the suite profile. Keeping two input schemas
means every future sink/settings field needs legacy handling, tests must cover
both shapes, and users can silently keep an ambiguous configuration. This
change retires the legacy input aliases and makes their use fail with an
actionable diagnostic naming the replacement.

This is a settings-contract simplification: no production hot-path change, no
header/API addition, no new target and no floor lowering.

Baseline on clean `HEAD 60c5da84` (after `split-test-suites-wave2`, ADR 0096):
19 modules, 608 headers (553 public + 55 detail), 253 `src/` `.cpp`, 20 CLI
tools, 198 capabilities, 1 566 requirements, 4 513 scenarios, 95 ADRs,
380 archived changes; `quality/scenario-map.tsv` 1 632 / 4 513 = 36.16 %
(floor 36.16, residual 2 881), 70 ratchet gates + 198 risk floors;
`cmake/test-size-budget.tsv` 9 rows / `# ceiling 9`.

## What Changes

- **Remove legacy JSON sink aliases from the three settings loaders.**
  - Logging: no longer accept top-level `log_root_directory` or
    `max_file_size_bytes`; record diagnostics naming
    `sinks.file.log_root_directory` / `sinks.file.max_file_size_bytes`, ignore
    the retired value, keep `max_file_size_set` false, and return the existing
    failure status when diagnostics exist.
  - Metrics: no longer accept the legacy top-level `sink` object; record
    diagnostics for `sink` / its fields naming the equivalent `sinks.file.*`
    keys, ignore the value, and return failure status while applying remaining
    valid fields best-effort.
  - Tracing: no longer accept the legacy top-level `sink` object; record
    diagnostics for `sink` / its fields naming `sinks.file.*`, ignore the
    value, and return failure status while applying remaining valid fields.
  - If both a retired alias and the canonical `sinks.file.*` value are
    present, the nested value applies and the diagnostic names the retired
    field. A top-level `sink` value that is not an object is diagnosed as a
    retired non-object alias (`expected a JSON object` migration diagnostic).
  - Narrow `NEXIGEN_*` environment overrides remain in place; only the JSON
    legacy input aliases are retired. Canonical `sinks` serialization and
    loaders remain unchanged.
- **Spec deltas (net count unchanged).**
  - `logging/logging-settings`: MODIFY `File-size explicit presence is tracked`
    (the legacy flat-file-size scenario becomes rejection, flag stays false);
    REMOVE `Legacy flat file fields alias to the file sink`; ADD `Retired
    legacy flat file fields are rejected` (3 scenarios).
  - `metrics/metrics-settings`: REMOVE `Legacy sink object aliases to the file
    sink`; ADD `Retired legacy sink object is rejected` (2 scenarios).
  - `tracing/tracing-settings`: REMOVE `Legacy sink object aliases to the file
    sink`; ADD `Retired legacy sink object is rejected` (2 scenarios).
  - Removed scenarios 7, added scenarios 7, one requirement body unchanged,
    one scenario updated in place: requirements stay **1 566**, scenarios
    stay **4 513**.
- **Update tests, annotations and docs.**
  - Replace legacy-success assertions in
    `tests/logging/settings_test.cpp`, `tests/metrics/metric_provider_test.cpp`
    and `tests/tracing/tracing_settings_test.cpp` with rejection/migration
    diagnostic tests; update their `@scenario` headings to the new headings so
    the bound set stays 1 632 / 4 513 = 36.16 %.
  - Update docs snippets (`docs/metrics.md`, `docs/metrics-rus.md`,
    `docs/tracing-guide.md`, `docs/tracing-guide-rus.md`, and any other active
    doc referencing the old `sink` object) to the nested schema and note the
    retirement; regenerate `quality/scenario-map.tsv` for shifted line numbers
    only.
- **Record and document.** Add ADR **0097** (Accepted, 2026-12-23) recording
  the retired aliases, diagnostic/precedence behavior, rejected alternatives
  (keep aliases indefinitely, silent ignore, global error on any unknown field,
  big-bang rename of canonical keys) and verification. Update
  `docs/agents/quality-gates.md` settings notes if needed,
  `docs/agents/architecture-rules.md` refinement log, `CHANGELOG.md`,
  generated facts and Russian overview `.doc`, and append-only
  `amendment.md` entries. No new compiled target; no floor changes.
- **No production hot path, API/header, target or threshold change:** no
  `include/` additions, no new CMake target, no test removal or floor
  lowering; canonical `sinks` behavior and serialization stay intact.

## Capabilities

### New Capabilities

_None._

### Modified Capabilities

- `logging/logging-settings`: MODIFIED `File-size explicit presence is
  tracked`; REMOVED `Legacy flat file fields alias to the file sink`; ADDED
  `Retired legacy flat file fields are rejected`.
- `metrics/metrics-settings`: REMOVED `Legacy sink object aliases to the file
  sink`; ADDED `Retired legacy sink object is rejected`.
- `tracing/tracing-settings`: REMOVED `Legacy sink object aliases to the file
  sink`; ADDED `Retired legacy sink object is rejected`.

## Impact

- **Performance, latency, memory:** cold-path settings parsing only; zero
  hot-path effect (0 ns, 0 bytes). Removing alias branches slightly reduces
  settings-loader code and test paths.
- **Settings/tests:** `src/logging/settings.cpp`,
  `src/metrics/metrics_settings.cpp`, `src/tracing/tracing_settings.cpp`;
  header comments in `include/nexigen/{logging,metrics,tracing}/*settings.hpp`;
  settings tests/annotations; docs snippets; regenerated scenario map (line
  shifts only, no floor changes).
- **Specs/docs/records:** 3 capability deltas; `docs/adr/0097-retire-legacy-sink-aliases.md`
  + `docs/adr/README.md`; `docs/agents/architecture-rules.md` refinement log;
  `docs/agents/quality-gates.md`; `CHANGELOG.md`; generated facts regions and
  Russian overview `.doc`; append-only `amendment.md` entries.
- **Gates:** `openspec validate retire-legacy-sink-aliases --strict`;
  `openspec validate --specs --strict` (198/0);
  `python3 cmake/check_ratchet.py --root .` (70 gates + 198 risk floors);
  `python3 cmake/gen_scenario_map.py --root . --check` and `--self-test`
  (1 632 / 4 513 = 36.16 %, 70 gates);
  `python3 cmake/check_traceability.py --root .` and `--self-test`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `python3 cmake/check_docs_links.py --root .`;
  `scripts/run-quality-gates.sh`; targeted logging/metrics/tracing settings
  tests; canonical sequential eight-cell `scripts/run-test-matrix.sh -j 64`
  and both coverage tiers with `-j 64`.
- **Expected facts after archive:** modules 19; headers 608 (553 public + 55
  detail); `source_cpp` 253; CLI tools 20; capabilities 198; requirements
  **1 566 (unchanged)**; scenarios **4 513 (unchanged)**; ADRs **95 -> 96**;
  archived changes **380 -> 381**.
