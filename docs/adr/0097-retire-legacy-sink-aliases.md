# ADR 0097: Retire legacy sink aliases — single nested settings schema and rejection diagnostics

- **Status:** Accepted
- **Date:** 2026-12-23
- **Change:** `retire-legacy-sink-aliases`
- **Decision:** Retire the legacy JSON sink aliases that
  `suite-platform-orchestration` kept beside the canonical nested `sinks`
  schema in the logging, metrics and tracing settings loaders. Top-level
  `log_root_directory` and `max_file_size_bytes`, the legacy metrics/tracing
  top-level `sink` object (`sink.path`, `sink.append`, `sink.rotation`,
  `sink.max_spans_per_window`, `sink.window_ns`) and logging's legacy `sink`
  object are treated as retired known fields: each produces an actionable
  `core::SettingsDiagnostic` naming the retired field and its `sinks.file.*`
  replacement (or `sinks.file` for `sink`), its value is ignored, and loading
  returns failure while applying remaining valid fields best-effort. Nested
  `sinks.file` wins when both are present. Narrow `NEXIGEN_*` environment
  overrides, canonical `sinks` parsing and serialization, hot paths, headers,
  API/ABI, targets, thresholds and all ratchet floors stay unchanged.
- **Gates:** `openspec validate retire-legacy-sink-aliases --strict`,
  `openspec validate --specs --strict` (198/0),
  `openspec validate --archived --strict`,
  `python3 cmake/check_ratchet.py --root .` and `--self-test`,
  `python3 cmake/gen_scenario_map.py --root . --check` and `--self-test`,
  `python3 cmake/check_traceability.py --root .` and `--self-test`,
  `python3 cmake/check_test_size.py --root .`,
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_complexity.py --threshold 15`,
  `python3 cmake/report_test_cycle.py --self-test`,
  `scripts/run-quality-gates.sh`, targeted logging/metrics/tracing settings
  tests, both coverage tiers with `-j 64`, and the canonical sequential
  eight-cell `scripts/run-test-matrix.sh -j 64`.

## Context

Baseline on clean `HEAD 60c5da84` (after `split-test-suites-wave2`, ADR 0096):
19 modules, 608 headers (553 public + 55 detail), 253 `src/` `.cpp`, 20 CLI
tools, 198 capabilities, 1 566 requirements, 4 513 scenarios, 95 ADRs,
380 archived changes; `quality/scenario-map.tsv` 1 632 / 4 513 = 36.16 %
(global floor 36.16, residual 2 881), 70 ratchet gates and 198 risk floors;
`cmake/test-size-budget.tsv` 9 rows / `# ceiling 9`.

`suite-platform-orchestration` moved logging, metrics and tracing settings to
the nested `sinks.iceoryx2` / `sinks.file` schema but kept the old schema as
deprecated aliases:

- `src/logging/settings.cpp::merge_legacy_flat_file_fields` accepted top-level
  `log_root_directory` and `max_file_size_bytes` as aliases to `sinks.file.*`
  (while top-level `sink` was ignored by the unknown-field policy);
- `src/metrics/metrics_settings.cpp::read_legacy_sink` applied top-level
  `sink.path` / `sink.append` to `sinks.file`;
- `src/tracing/tracing_settings.cpp::read_legacy_sink` and
  `merge_legacy_sink_*` applied top-level `sink.path`, `sink.rotation`,
  `sink.max_spans_per_window` and `sink.window_ns` to `sinks.file`.

Keeping two input schemas means every future sink/settings field needs legacy
handling, tests must cover both shapes, and users can silently retain an
ambiguous configuration. The repository is pre-release and the nested schema is
already the single serialization output and the suite profile.

## Decision

### Loader rejection behavior

- **Logging:** top-level `log_root_directory` produces a diagnostic with field
  `log_root_directory` naming `sinks.file.log_root_directory`; top-level
  `max_file_size_bytes` produces field `max_file_size_bytes` naming
  `sinks.file.max_file_size_bytes` and leaves `max_file_size_set` false; a
  top-level `sink` produces field `sink` naming `sinks.file` (non-object `sink`
  includes `expected a JSON object`). None of the values is applied; a nested
  `sinks.file.*` value still wins and loads normally, with the diagnostic still
  recorded for the retired field. Diagnostics return `InvalidArgument` while
  remaining valid fields load best-effort.
- **Metrics:** top-level `sink` is retired; each present known field (`path`,
  `append`) produces a diagnostic with field `sink.path` / `sink.append` naming
  `sinks.file.path` / `sinks.file.append`; a non-object `sink` produces field
  `sink` with `expected a JSON object` alongside the retired-alias wording.
  Values under `sink` are ignored, unknown `sink` fields stay ignored, nested
  `sinks.file` wins, and loading returns failure when diagnostics exist.
- **Tracing:** the same rule applies to `sink.path`, `sink.rotation`,
  `sink.max_spans_per_window` and `sink.window_ns` naming the matching
  `sinks.file.*` keys; non-object `sink` produces field `sink`; nested
  `sinks.file` wins; loading returns failure with diagnostics.
- Remove the legacy application helpers (`merge_legacy_flat_file_fields`,
  `read_legacy_sink`, `merge_legacy_sink_*`) and replace them with rejection
  helpers. Keep the diagnostic source (file/environment) and
  `SettingsDiagnostic` JSON shape unchanged. Environment overrides
  (`NEXIGEN_LOG_*`, `NEXIGEN_METRICS_*`, `NEXIGEN_TRACING_*`) and canonical
  `sinks` serialization stay unchanged. Header Doxygen notes describe nested
  `sinks` as the only input schema and the retirement diagnostics.

### Spec deltas and records

- `logging/logging-settings`: MODIFIED `File-size explicit presence is tracked`
  (legacy flat-file-size scenario expects rejection, diagnostic and
  `max_file_size_set` false); REMOVED `Legacy flat file fields alias to the
  file sink`; ADDED `Retired legacy flat file fields are rejected` (3
  scenarios).
- `metrics/metrics-settings`: REMOVED `Legacy sink object aliases to the file
  sink`; ADDED `Retired legacy sink object is rejected` (2 scenarios).
- `tracing/tracing-settings`: REMOVED `Legacy sink object aliases to the file
  sink`; ADDED `Retired legacy sink object is rejected` (2 scenarios).
- Net: removed scenarios 7, added scenarios 7, one requirement body and one
  scenario updated in place; requirements stay **1 566**, scenarios stay
  **4 513**, bound map stays **1 632 / 4 513 = 36.16 %** with source line shifts
  only and no floor changes.
- Tests/annotations updated in `tests/logging/settings_test.cpp`,
  `tests/metrics/metric_provider_test.cpp`,
  `tests/tracing/tracing_settings_test.cpp` and
  `tests/app/app_settings_test.cpp`; active metrics/tracing guide snippets
  moved to nested `sinks.file` with a retirement note; `CHANGELOG.md` and
  `docs/agents/architecture-rules.md` refinement log updated.

## Rejected Alternatives

- **Keep the aliases indefinitely.** The repository is pre-release; permanent
  compatibility branches in three loaders and duplicated schema tests would
  tax every future sink field for no deployed consumer.
- **Silently ignore the retired keys.** Silent ignore hides a configuration
  that looks active and keeps defaults, making migration failures invisible;
  the rejection diagnostic names the exact replacement instead.
- **Globally reject any unknown field.** Existing unknown-field policy remains
  intentional for provider and sink sections (identity/capacity keys,
  future extension fields); only the named retired aliases become diagnosed
  known fields.
- **Rename the canonical keys in the same change.** A big-bang rename would
  churn canonical serialization, suite profiles and docs without helping the
  retirement of old aliases; the nested schema is already canonical.

## Verification

- `openspec validate retire-legacy-sink-aliases --strict`,
  `openspec validate --specs --strict` (198/0) and
  `openspec validate --archived --strict` pass; after archive requirements
  stay 1 566, scenarios stay 4 513, ADRs are 96 and archived changes 381.
- `quality/scenario-map.tsv` regenerates to 1 632 / 4 513 = 36.16 % (line
  shifts only); `check_ratchet.py` accepts 70 gates and 198 risk floors with no
  floor changes; `check_traceability.py`, `check_test_size.py` (9 rows),
  architecture-docs/docs-links/vocabulary/complexity gates and
  `scripts/run-quality-gates.sh` pass.
- Targeted logging, metrics and tracing settings tests pass in Debug/Release
  and COM/COM-free where applicable; both coverage tiers and the canonical
  sequential eight-cell `scripts/run-test-matrix.sh -j 64` pass with zero
  failures and only existing named skips.
- Final facts after archive: 19 modules, 608 headers (553 public + 55 detail),
  253 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 566 requirements,
  4 513 scenarios, 96 ADRs and 381 archived changes.
