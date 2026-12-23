# Tasks

Settings-contract simplification, tests, specs and records only: no
production hot-path change, no new header/API/target, no threshold/floor
lowering, no test removal and no coverage exclusion. Heavy builds/tests/
coverage/matrix must run sequentially with `-j 64`; never run heavy jobs
concurrently (AGENTS.md).

## 0. Baseline and inventory

- [x] 0.1 Confirm clean baseline at `HEAD 60c5da84` (after
  `split-test-suites-wave2`, ADR 0096): 19 modules, 608 headers (553 public +
  55 detail), 253 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 566
  requirements, 4 513 scenarios, 95 ADRs, 380 archived changes;
  `quality/scenario-map.tsv` 1 632 / 4 513 = 36.16 % (floor 36.16, residual
  2 881), 70 ratchet gates + 198 risk floors; no other active changes; report
  dirty/untracked files if they overlap and stop.
- [x] 0.2 Confirm `python3 cmake/check_architecture_docs.py --root .
  --show-facts` matches `expected-facts.tsv` `before` values and
  `--check-change-facts openspec/changes/retire-legacy-sink-aliases` passes.
  Record all legacy alias sites and their tests/docs for ADR 0097:
  `src/{logging/settings.cpp,metrics/metrics_settings.cpp,tracing/tracing_settings.cpp}`,
  `tests/{logging/settings_test.cpp,metrics/metric_provider_test.cpp,tracing/tracing_settings_test.cpp}`,
  active docs snippets with top-level `"sink"`.

## 1. Retire legacy aliases in settings loaders

- [x] 1.1 Logging (`src/logging/settings.cpp`): remove
  `merge_legacy_flat_file_fields`; treat top-level `log_root_directory`,
  `max_file_size_bytes` and legacy `sink` object as retired: record
  diagnostics naming `sinks.file.log_root_directory` /
  `sinks.file.max_file_size_bytes` / `sinks.file`, ignore their values, keep
  `max_file_size_set` false for a retired flat size, and let nested
  `sinks.file.*` win when both present. Return failure status when diagnostics
  exist while keeping remaining valid fields best-effort. Keep narrow env
  overrides unchanged.
- [x] 1.2 Metrics (`src/metrics/metrics_settings.cpp`): remove legacy `sink`
  alias application (`read_legacy_sink` helper path) and replace with retired
  rejection diagnostics naming `sinks.file.path` / `sinks.file.append` (and
  `sink` for non-object `sink`); ignore retired values, let `sinks.file` win,
  and return failure status while applying remaining valid fields. Keep env
  overrides and canonical serialization unchanged.
- [x] 1.3 Tracing (`src/tracing/tracing_settings.cpp`): remove
  `read_legacy_sink` + `merge_legacy_sink_*` alias application; diagnose
  retired `sink.path`, `sink.rotation`, `sink.max_spans_per_window`,
  `sink.window_ns` naming the `sinks.file.*` replacement (and `sink` for
  non-object `sink`), ignore retired values, let `sinks.file` win, and return
  failure status while applying remaining valid fields. Keep env overrides
  and canonical serialization unchanged.
- [x] 1.4 Update comments/Doxygen notes in touched headers
  `include/nexigen/{logging,metrics,tracing}/*settings.hpp` (and source
  headers) so they describe nested `sinks` as the only input schema, no
  deprecated aliases, and the retirement diagnostics. Run `clang-format -i` on
  changed C++ files.

## 2. Tests, annotations and docs

- [x] 2.1 Update `tests/logging/settings_test.cpp`: replace legacy-success
  assertions with rejection diagnostic/status/`max_file_size_set` checks,
  cover retired flat fields, nested-wins-with-diagnostic, retired `sink`
  object, and keep canonical nested/env tests. Update `@scenario` annotations
  to new headings (`Retired flat fields are rejected`, nested win, retired
  sink object, and updated `Legacy flat file size is flagged`). Update other
  logging tests if they assert retired acceptance.
- [x] 2.2 Update `tests/metrics/metric_provider_test.cpp` legacy `sink`
  sections to assert failure diagnostics naming `sinks.file.*`, ignored
  values, nested-win-over-retired, and non-object `sink`; update `@scenario`
  headings to `Retired sink object is rejected` / `Nested file sink wins while
  retired sink is rejected`.
- [x] 2.3 Update `tests/tracing/tracing_settings_test.cpp` legacy `sink`
  sections analogously for path/rotation/max_spans_per_window/window_ns and
  non-object `sink`; update `@scenario` headings to the two new tracing
  headings.
- [x] 2.4 Regenerate `quality/scenario-map.tsv` in write mode for shifted
  source line numbers only; verify counts stay 1 632 / 4 513 = 36.16 %,
  `capabilities_below_floor 0`, and no floor changes are needed. Update active
  docs snippets with legacy top-level `"sink"` (at least `docs/metrics.md`,
  `docs/metrics-rus.md`, `docs/tracing-guide.md`,
  `docs/tracing-guide-rus.md`, plus any other active doc found in 0.2) to the
  nested `sinks` schema and note the retirement. Update `CHANGELOG.md`
  Unreleased entry.

## 3. ADR, facts and archive closeout

- [x] 3.1 Add `docs/adr/0097-retire-legacy-sink-aliases.md` (Accepted,
  2026-12-23) recording retired aliases, exact diagnostic/precedence behavior,
  affected loaders/tests/docs, rejected alternatives (keep aliases
  indefinitely, silent ignore, global strict unknown-field rejection, rename
  canonical keys in same change) and verification. Add its row to
  `docs/adr/README.md` (area map + index). If added before archive, rebase
  `expected-facts.tsv` `before` `adrs` 95 -> 96 (after stays 96).
- [x] 3.2 Update `docs/adr/README.md`; update
  `docs/agents/architecture-rules.md` refinement log with the retirement
  entry; update `docs/agents/quality-gates.md` if any current text states
  legacy alias acceptance; sync active counts in `docs/architecture.md` if
  needed and `docs/project-brief.md` / overview docs, regenerate
  `docs/project-overview-rus.doc`, refresh generated facts with
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean).
- [x] 3.3 Verify spec delta counts:
  `openspec validate retire-legacy-sink-aliases --strict`;
  `openspec validate --specs --strict` (198/0); after archive verify
  requirements 1 566, scenarios 4 513, ADRs 95 -> 96, archived changes
  380 -> 381; headers 608 (553 public + 55 detail), `source_cpp` 253, CLI
  tools 20, capabilities 198, 19 modules unchanged.
- [x] 3.4 Archive closeout: run `graphify update .`; archive the change; keep
  `quality/scenario-map.tsv` at 1 632 rows / 4 513 scenarios = 36.16 % (line
  shifts only); keep all ratchet floors/70 gates/198 risk floors unchanged.
  Run `--check-change-facts` on the new archive and every predecessor archive
  carrying `expected-facts.tsv`; append same-commit `amendment.md` entries for
  changed actual facts (`adrs: 96`, `archived_changes: 381`, plus earlier
  corrections if required) with exact `amendment.md` references; verify
  `docs/adr/README.md` lists all 96 ADRs and `openspec list` is empty.

## 4. Verification and full matrix

- [x] 4.1 Run pre-archive static checks sequentially:
  `openspec validate retire-legacy-sink-aliases --strict`;
  `openspec validate --specs --strict` (198/0);
  `openspec validate --archived --strict`;
  `python3 cmake/check_ratchet.py --root .` and `--self-test` (70 gates + 198
  risk floors);
  `python3 cmake/gen_scenario_map.py --root . --check` and `--self-test`
  (1 632 / 4 513 = 36.16 %, read-only);
  `python3 cmake/check_traceability.py --root .` and `--self-test`;
  `python3 cmake/check_test_size.py --root .` (9 rows);
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `python3 cmake/report_test_cycle.py --self-test`;
  `scripts/run-quality-gates.sh`. In a temporary copy verify a file with
  retired keys returns failure with the expected diagnostics while nested
  fields still load.
- [x] 4.2 Because production `.cpp` loaders and tests change, run
  `scripts/validate.sh --tier ci --j 64`, targeted settings tests
  (`nexigen_logging_tests`/settings, `nexigen_metrics_tests` provider/metric
  tests, `nexigen_tracing_tests` tracing settings tests) in Debug/Release and
  COM/COM-free where applicable, both coverage tiers with `-j 64`, and
  canonical sequential eight-cell `scripts/run-test-matrix.sh -j 64`; all
  cells PASS with zero failures and only existing named skips; do not commit
  generated logs.
- [x] 4.3 After archive re-run `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/gen_scenario_map.py --root . --check`,
  `scripts/run-quality-gates.sh`, final `openspec validate --specs --strict`
  (198/0) and `openspec validate --archived --strict`; confirm clean
  `git status` after commit (or report uncommitted if no commit was requested).
