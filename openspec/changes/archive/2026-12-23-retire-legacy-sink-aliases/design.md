# Design

## Context

See `proposal.md` — Why. Baseline on clean `HEAD 60c5da84` (after
`split-test-suites-wave2`, ADR 0096): 19 modules, 608 headers (553 public + 55
detail), 253 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 566
requirements, 4 513 scenarios, 95 ADRs, 380 archived changes;
`quality/scenario-map.tsv` 1 632 / 4 513 = 36.16 % (floor 36.16, residual
2 881), 70 ratchet gates + 198 risk floors.

Current legacy input aliases to retire:

- logging `src/logging/settings.cpp::merge_legacy_flat_file_fields`:
  top-level `log_root_directory` and `max_file_size_bytes` map to
  `sinks.file.*`; top-level `sink` is currently ignored by unknown-field
  policy;
- metrics `src/metrics/metrics_settings.cpp::read_legacy_sink`: top-level
  `sink` object (`sink.path`, `sink.append`) maps to `sinks.file.*`;
- tracing `src/tracing/tracing_settings.cpp::read_legacy_sink` +
  `merge_legacy_sink_*`: top-level `sink` object (`sink.path`, `sink.rotation`,
  `sink.max_spans_per_window`, `sink.window_ns`) maps to `sinks.file.*`.

Canonical nested `sinks.iceoryx2` / `sinks.file` parsing, serialization and
env overrides are already in place and stay unchanged.

## Goals / Non-Goals

**Goals:**

- Retire legacy JSON sink aliases in logging, metrics and tracing loaders,
  emitting actionable diagnostics that name the canonical `sinks.file.*`
  replacement and returning failure status without applying the retired value.
- Keep canonical nested `sinks` behavior, serialization and narrow
  environment overrides unchanged.
- Keep requirement/scenario/bound counts and all ratchet floors unchanged;
  update specs, tests, annotations and docs to the single schema.

**Non-Goals:**

- No canonical key rename (no `sinks.jsonl` / `sinks.iceoryx2` change), no
  schema version field, no new environment variable; no production hot-path,
  header/API, target, threshold or floor change; no new test file or CTest; no
  removal of `LoggerOptions` JSON handling of unrelated unknown keys.

## Decisions

### D1. Rejection behavior and diagnostics

All three loaders treat legacy top-level keys as retired known fields:

- **Logging:**
  - `log_root_directory` -> diagnostic field `log_root_directory` naming
    `sinks.file.log_root_directory` as replacement; value ignored;
  - `max_file_size_bytes` -> diagnostic field `max_file_size_bytes` naming
    `sinks.file.max_file_size_bytes`; value ignored and `max_file_size_set`
    stays false unless a canonical source/env path sets it;
  - top-level `sink` object -> diagnostic field `sink` naming `sinks.file` as
    retired; value ignored;
  - if a retired field and its `sinks.file.*` equivalent are both present, the
    nested value applies and the diagnostic names the retired field;
  - diagnostics produce failure `core::Status` (existing `InvalidArgument`
    behavior when diagnostics exist) while remaining valid fields load
    best-effort.
- **Metrics:** top-level `sink` object is retired; each present known field
  (`path`, `append`) produces a diagnostic naming `sinks.file.path` /
  `sinks.file.append`; non-object `sink` produces a `sink` diagnostic; values
  are ignored; nested `sinks.file` wins; loading returns failure when
  diagnostics exist.
- **Tracing:** same for `sink.path`, `sink.rotation`,
  `sink.max_spans_per_window`, `sink.window_ns` -> `sinks.file.*`; unknown
  fields under `sink` are ignored per unknown-field policy; nested
  `sinks.file` wins; loading returns failure with diagnostics.
- Keep diagnostic source (file/environment) and `SettingsDiagnostic` JSON
  shape unchanged. Environment overrides (`NEXIGEN_LOG_*`,
  `NEXIGEN_METRICS_*`, `NEXIGEN_TRACING_*`) are not touched and are tested
  unchanged.
- Remove the legacy branch helpers (`merge_legacy_flat_file_fields`,
  `read_legacy_sink`, `merge_legacy_sink_*`) and replace them with the
  rejection helper(s) so the loaders contain one input schema only. Update
  header comments in `include/nexigen/{logging,metrics,tracing}/*settings.hpp`
  that currently mention deprecated aliases.

### D2. Spec deltas (counts unchanged)

- `logging/logging-settings`:
  - MODIFY `File-size explicit presence is tracked` (body names canonical
    `sinks.file.max_file_size_bytes`/env; legacy scenario now expects
    diagnostic + `max_file_size_set` false);
  - REMOVE `Legacy flat file fields alias to the file sink` (reason/migration);
  - ADD `Retired legacy flat file fields are rejected` with 3 scenarios.
- `metrics/metrics-settings`: REMOVE `Legacy sink object aliases to the file
  sink`; ADD `Retired legacy sink object is rejected` with 2 scenarios.
- `tracing/tracing-settings`: REMOVE `Legacy sink object aliases to the file
  sink`; ADD `Retired legacy sink object is rejected` with 2 scenarios.
- Net: removed scenarios 7, added scenarios 7, one requirement body changed
  in place -> requirements stay **1 566**, scenarios stay **4 513**, bound
  count stays **1 632 / 4 513 = 36.16 %** (only source line numbers shift).
  No ratchet floor changes (`tier:low` stays 17.18; global 36.16; critical
  51.50; standard 29.99; 198 risk floors).

### D3. Tests, annotations and docs

Update existing tests (no new test file/target):
- `tests/logging/settings_test.cpp`: replace legacy-success assertions with
  rejection diagnostics/status/`max_file_size_set` checks; update `@scenario`
  annotations to the new headings (`Retired flat fields are rejected`, etc.);
  keep canonical nested/env coverage.
- `tests/metrics/metric_provider_test.cpp`: legacy `sink` cases assert
  failure diagnostics naming `sinks.file.*`, ignored values, and nested win
  over retired; update annotations.
- `tests/tracing/tracing_settings_test.cpp`: same for path/rotation/limits
  and non-object `sink`; update annotations.
- Regenerate `quality/scenario-map.tsv` in write mode for shifted line numbers;
  verify bound/scenario counts 1 632 / 4 513 = 36.16 % unchanged.
- Replace legacy snippets in active docs (`docs/metrics.md`,
  `docs/metrics-rus.md`, `docs/tracing-guide.md`,
  `docs/tracing-guide-rus.md`, and any other active doc with a top-level
  `"sink"` example) with the nested `sinks` shape and a retirement note;
  update `CHANGELOG.md`.

### D4. ADR and archive closeout

Add `docs/adr/0097-retire-legacy-sink-aliases.md` (Accepted, 2026-12-23)
recording the retired aliases, diagnostic/precedence contract, affected
loaders/tests/docs, rejected alternatives (keep aliases indefinitely, silent
ignore, global strict rejection of unknown fields, rename canonical keys in
the same change) and verification. Update `docs/adr/README.md`,
`docs/agents/architecture-rules.md` refinement log (settings contract
simplification), `docs/agents/quality-gates.md` if it states legacy alias
behavior, `CHANGELOG.md`, generated facts (`check_architecture_docs.py --root
. --write` twice), `docs/project-overview-rus.doc`, and append-only
`amendment.md` entries (`adrs: 96`, `archived_changes: 381`; no requirement or
scenario delta). While active, `expected-facts.tsv` `before` must equal
computed facts; if ADR 0097 is added before archive, rebase `before` `adrs`
95 -> 96 (after stays 96).
