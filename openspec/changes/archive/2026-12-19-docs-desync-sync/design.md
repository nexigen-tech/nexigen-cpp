# Design

## Context

See `proposal.md`. The 2026-12 documentation changes series (`archive/
2026-12-17-quality-docs-governance` and the narrative updates around it) fixed
the facts blocks and several active articles, but left a large residue of old
names and paths from earlier refactors: the `runner` module became `exec`
(ADR 0046 and the `nexigen-exec`/`nexigen-em` split), the `Infrastructure`
facade became `Application` over `TelemetryCore` (ADR 0018/0047), PascalCase
type names replaced snake_case ones, several headers were promoted out of
`detail/`, coverage moved to `quality/ratchet.tsv` with the `com-viewers` scope
(ADR 0057), and the JSON parser programme closed at 7.9 % / 16 carriers
(ADR 0053).

All facts are derived from the tree at `8fb1c17`. This change is documentation
only; it must not move any C++ source, public header, CMake target, gate
threshold, test identifier or normative OpenSpec requirement.

## Goals / Non-Goals

**Goals:**

- Add an active-documentation allowlist and the current names/paths so a reader
  of `README.md`, `docs/*.md` and `docs/agents/*.md` sees the tree as it is.
- Keep the rename `docs/runner-suite.md` → `docs/exec-suite.md` and all inbound
  links consistent; keep canonical manifest keys (`runner_control_thread`,
  `runner_logger_thread`, legacy `runner_control_cpus`/`runner_logger_cpus`)
  untouched.
- Refresh `TODO.md` §JSON, `docs/project-brief.md` §2/§5/§7,
  `docs/project-overview-rus.md` §6/§7/§9, `docs/project-overview.md` and
  `docs/architecture.md` §11 from current evidence, not from memory.
- Remove the duplicated `CHANGELOG.md` heading and record this change.
- Keep `check_architecture_docs.py`, `scripts/run-quality-gates.sh` and
  `openspec validate --strict` green with the facts unchanged until archive
  (`archived_changes` is the only increment).

**Non-Goals:**

- No runtime, C++ API, CMake, test, coverage-floor, exclusion or OpenSpec
  requirement change; no spec delta (`skip_specs: true`).
- No new ADR: no gate, threshold, policy or architecture rule is changed.
- No `.doc` binary regeneration (no generator exists in the repository; tracked
  for a follow-up) and no editing of generated untracked `html/`.
- No updates to historical snapshots/audits/archives except where an archived
  path is merely being corrected in a live reference.
- No new drift gate in this change; the design of the follow-up is recorded in
  §Follow-ups so the allowlist defined here can be encoded there directly.

## Decisions

### D1. Rename `docs/runner-suite.md` to `docs/exec-suite.md`

The article describes the suite/instance CLI of the `exec` module. Keeping the
old file name would leave `runner` in every link and in every reference to the
retired module name. Rename with `git mv`
and update the title, intro, commands, log paths and section headings; update
the inbound links in `README.md`, `docs/thread-management.md` (including the
anchor `#execution-manager-thread-affinity`) and `docs/project-brief.md`.

Canonical schema names are **not** renamed: `runner_control_thread`,
`runner_logger_thread`, `runner_control_cpus` and `runner_logger_cpus` are the
manifest keys parsed by `include/nexigen/exec/suite/detail/suite_json.hpp` and
emitted in `suite.json`. The JSON example values such as `"name":
"runner-logger"` may stay (arbitrary example thread names) or follow the
`exec` wording; either way the keys stay verbatim. The article's field table
and runtime artifact layout must be checked against
`include/nexigen/exec/suite/{suite_manifest.hpp,suite_paths.hpp,suite_status.hpp}`
and `docs/exec-manifest.md`.

### D2. Source of truth for every README section

README sections are rewritten against the actual headers and the maintained
articles, not by blind token replacement:

| README area | Authoritative sources |
|---|---|
| Core components (`app`, `exec`) | `include/nexigen/app/{application,telemetry_core}.hpp`, `include/nexigen/exec/**`, `docs/application.md`, `docs/exec.md` |
| Coverage section | `scripts/validate.sh` header, `cmake/Coverage.cmake`, `quality/ratchet.tsv`, `docs/agents/quality-gates.md` §Coverage |
| `nexigen::chrono` API | `include/nexigen/chrono/**`, `docs/time-base.md` |
| `nexigen::logging` API | `include/nexigen/logging/**`, `examples/logging/ex_logging_settings*.cpp`, `examples/app/ex_app_cli_settings.cpp` |
| `nexigen::metrics` API | `include/nexigen/metrics/**`, `docs/metrics.md`, `docs/metrics-guide.md` |
| `nexigen::tracing` API | `include/nexigen/tracing/**`, `docs/tracing-guide.md` |
| `nexigen::app` API | `include/nexigen/app/{application,telemetry_core,app_settings,app_settings_paths,command_line,command_line_options,run_identity,telemetry_paths,telemetry_layout,stop_reason}.hpp`, `include/nexigen/app/policies/*.hpp`, `docs/application.md`, `docs/telemetry-core.md` |
| `nexigen::exec` API | `include/nexigen/exec/**`, `tools/nexigen-exec/main.cpp`, `docs/exec.md`, `docs/exec-suite.md` |
| `nexigen::hub` API | `include/nexigen/hub/**`, `src/hub/CMakeLists.txt`, `docs/nexigen-hub.md` |
| Examples / CLI | `examples/app/*.cpp`, `examples/suite/*.cpp`, `examples/integration/*` |

The README is a living user guide: snippets must use the real signatures
(`Application<Policy>::create(argc, argv, app_name, mode)`,
`MetricProvider(config, sink)`, `TracerProvider(config, sink)`,
`load_logging_settings(core::SettingsPath, logging::Settings&)`, etc.), not
just renamed identifiers. Do not introduce mutable per-module numeric tables
in README when `quality/ratchet.tsv`/`quality-gates.md` is the canonical table;
if a current measurement is quoted, date it and name the producing command.

### D3. Name mapping (`legacy` → `current`)

Use this table for active docs; historical files stay as they are (§D5).

| Legacy token | Current token |
|---|---|
| `nexigen-run` (binary) | `nexigen-exec` |
| `nexigen::runner`, `nexigen_runner`, `include/nexigen/runner/...` | `nexigen::exec`, `nexigen_exec`, `include/nexigen/exec/...` |
| `runner.jsonl` | `execution_manager.jsonl` |
| `.nexigen-run/` | `.nexigen-exec/` |
| `docs/runner-suite.md` | `docs/exec-suite.md` |
| `apply_runner_thread_spec` | `apply_execution_manager_thread_spec` |
| `nexigen::runner::describe_thread_apply_report` | `nexigen::exec::describe_thread_apply_report` |
| `apply_runner_thread_spec` / `describe_thread_apply_report` helper surface | `include/nexigen/exec/control/execution_manager_logging.hpp` |
| `Infrastructure<Policy>`, `make_infrastructure`, `Infrastructure::initialize`, `Infrastructure_stop_reason` | `Application<Policy>`/`TelemetryCore<Policy>`, `Application::create`, `StopReason` |
| `App_settings`, `App_settings_paths` (`AppSettings`) | `nexigen::app::Settings`, `nexigen::app::AppSettingsPaths` |
| `Logging_settings` | `nexigen::logging::Settings` |
| `Settings_paths` (logging) | `core::SettingsPath` (single explicit file + env; app-level pairs are `AppSettingsPaths`) |
| `Settings_diagnostic` | `core::SettingsDiagnostic` |
| `Run_identity` | `RunIdentity` |
| `Telemetry_paths` | `TelemetryPaths` |
| `Stamp_source` | `StampSource` |
| `Civil_time` | `CivilTime` |
| `FileLogger_config`, `ConsoleLogger_config` | `FileLoggerConfig`, `ConsoleLoggerConfig` |
| `Dropped_stats` | `DroppedStats` |
| `Rotation_schedule` | `RotationSchedule` |
| `MetricProvider_config` | `MetricProviderConfig` |
| `TracerProvider_config` | `TracerProviderConfig` |
| `ChronoProvider_config` | `chrono::ProviderConfig` |
| `Counter_storage`, `Gauge_storage` | `detail::CounterStorage`, `detail::GaugeStorage` |
| `Run_root`, `Stream_manager`, `Stream_limits` | `RunRoot`, `StreamManager`, `StreamLimits` |
| `Shard_capacity`, `Message_capacity`, `Max_threads` (template params) | `ShardCapacity`, `MessageCapacity`, `MaxThreads` |
| `<nexigen/chrono/time_format.hpp>` | `<nexigen/chrono/civil_time.hpp>` |
| `<nexigen/logging/log_level.hpp>` | `<nexigen/core/log_level.hpp>` |
| `<nexigen/logging/logging_settings.hpp>` | `<nexigen/logging/settings.hpp>` |
| `<nexigen/app/infrastructure.hpp>` | `<nexigen/app/application.hpp>` (or `telemetry_core.hpp` for the kernel) |
| `include/nexigen/metrics/detail/{thread_slot,sharded_scalar,welford}.hpp` | `include/nexigen/metrics/{thread_slot,sharded_scalar,welford}.hpp` |
| `include/nexigen/chrono/detail/{domain_map,time_base_seqlock}.hpp` | `include/nexigen/chrono/{domain_map,time_base_seqlock}.hpp` |
| `include/nexigen/phm/recovery_action.hpp` | `include/nexigen/contracts/recovery_action.hpp` |
| `include/nexigen/app/detail/{bootstrap_diagnostics,diagnostic_forwarder}.hpp`, `include/nexigen/app/app.hpp` | `include/nexigen/app/{bootstrap_diagnostics,diagnostic_forwarder}.hpp` |
| `detail/trace_context.hpp` | `include/nexigen/tracing/trace_context.hpp` (`trace_context.hpp` in fragments) |
| `src/exec/execution_manager.cpp` | `src/exec/control/execution_manager.cpp` |
| `src/exec/suite_supervisor.cpp` | `src/exec/suite/suite_supervisor.cpp` |
| `src/exec/suite_manifest.cpp` | `src/exec/suite/suite_manifest.cpp` |
| `openspec/changes/add-canopen-observability/...` | `openspec/changes/archive/2026-11-28-add-canopen-observability/...` |
| `examples/tracing/...` link in `docs/*.md` | `../examples/tracing/...` |

`Infrastructure` vs `Application` vs `TelemetryCore` is chosen by ownership, not
by global substitute:

- **`TelemetryCore`** owns time-base attachment, the logger, the metric provider,
  the tracer provider and the signal watcher. Metric lifetime/sealing/worker
  text ("after `TelemetryCore::shutdown()` the provider is sealed",
  "`TelemetryCore` refuses to start") refers to the kernel.
- **`Application`** is the facade with CLI, settings, `com::Node`, instruments,
  event channels, supervision and the run loop. Startup/flow prose ("a real
  application built on `Application`") and `Application::run` use the facade.
- **generic "application"** needs no type name at all.

Where a type is namespace-qualified, qualify it consistently (`core::LogLevel`
instead of bare `LogLevel` after `using namespace nexigen::logging`, unless the
snippet also adds `using nexigen::core::LogLevel;`).

### D4. Keep historical records frozen

Do not edit:

- `docs/adr/**`, `openspec/changes/archive/**`, `openspec/changes/docs-desync-sync`
  itself (obviously), `docs/project-analysis.md`,
  `docs/code-analysis-2026-11-03.md`, `docs/header-compilation-audit.md`;
- `docs/project-overview.md` §6 "Историческое состояние" and
  `docs/project-overview-rus.md` §5 "Исторический снимок" (they are explicitly
  dated snapshots and the facts block above them is live);
- closed `[x]` entries in `TODO.md` and pre-existing `CHANGELOG.md` entries;
  resolved `.scratch` issues;
- `tools/*` manifests of synchro (`SyncRunner`/`sync_runner_impl.hpp` — "runner"
  is the correct term there), and `runner_control_thread`/`runner_logger_thread`
  manifest keys everywhere.

The forbid-scan allowlist is therefore: the historical paths above plus
explicit context exceptions for synchro runner prose and the canonical manifest
keys. Everything else is checked.

### D5. Backlog and quality prose derive from commands, not memory

- `TODO.md` §JSON: use `python3 cmake/audit_json_carriers.py --root .` output
  (`baseline: direct=16 share=7.9% (45/567)`; list the actual remaining direct
  carriers) and ADR 0035/0053 references. Keep the "Optional" framing: the
  parser programme is not active work. Do not reorder or close other TODO
  items.
- `docs/project-brief.md`: §2 app row from `cmake/definitions-support.tsv`
  (12 rows: `3 both`, `9 com_only`); §3 viewer options from
  `tools/CMakeLists.txt`; §5 coverage contract from `quality/ratchet.tsv` and
  `docs/agents/quality-gates.md`; CI job list from `.github/workflows/ci.yml`;
  §7 open `.scratch` statuses from each issue's `Status:` line (open:
  `viewer-observability`, `canview-heatmap`; `canopen-observability` is
  `resolved`) and `TODO.md` open items (dashboard; P3-38(b) is a deferred
  separate change, not P3-30 — P3-30 closed by ADR 0052).
- `docs/project-overview-rus.md` §6/§7/§9 and `docs/architecture.md` §11:
  release-bar rows from `cmake/release_bar.py::gates()` (12 gates: coverage,
  measurement, flake, static-depth, fuzzing, mutation, latency, traceability,
  safety, maintainability, header-cost, supply-chain), static-depth from
  `scripts/run-quality-gates.sh` (the `check_*.py` gates plus
  `json_free_cycles`, `scenario_map`, `check_json_field_vocabulary`). For §7,
  either refresh every row from an actual run (`quality/ratchet.tsv`,
  `quality/mutation.tsv`, `cmake/tidy-baseline.tsv`, `quality/release-bar.tsv`,
  `quality/build-budget.tsv`, `quality/traceability.tsv`, complexity gate) or
  replace volatile numbers with the command that produces them; do not keep
  numbers that are demonstrably false (89.4 %, 481 tidy, 6 scenarios, 10 gates,
  1.490 header ratio, missing `fuzz-status.tsv`/`--strict` as "missing" — the
  `--strict` mode exists and fuzz-status is a nightly artifact) .
- §9 goal list must match the current evidence and open backlog: coverage
  wave 2 (`tools-hw` 38.6 %, `hw` 80.4 % non-COM / 84.4 % COM, `com` module
  94.9 % vs target 97.0 %, `com` branch 81.2 % vs target 85.0 %, `com-viewers`
  94.7 % vs target 95.0 %, `tools` targets met at 94.0 floor), scenario
  traceability (9 / 4307 = 0.21 % with `@scenario` at capability-level 196/196),
  compile-surface wave 3 (the expensive headers recorded in ADR 0053 and
  `docs/agents/quality-gates.md`), product backlog
  (hub dashboard, `viewer-observability`, `canview-heatmap`). Remove the
  delivered items (tidy baseline ADR 0041, latency budget ADR 0039, old floors).
- `CHANGELOG.md`: keep exactly one `# Changelog` heading; prepend a new
  `## Unreleased — docs-desync-sync` section near the top (above
  `coverage-viewer-tiers`). The entry names the renamed article, the corrected
  doc classes, the verification commands, and the fact delta
  (`archived_changes 324 → 325`; all other facts unchanged).

### D6. Verification is automated where the gate already exists

No C++ build is needed for a Markdown-only diff, and no coverage floor can
move. The verification set is:

1. `openspec validate docs-desync-sync --strict`.
2. `python3 cmake/check_architecture_docs.py --root .` before archive (all
   facts unchanged) and after archive + `--write` (`archived_changes 324 → 325`).
3. `scripts/run-quality-gates.sh` (static gates incl. docs parity).
4. Active-doc audit (one-off Python in tasks, not committed):
   - every backticked `.hpp`/`.cpp`/`.h`/`.sh`/`.py`/`.cmake`/`.md` path in
     active docs either exists or is in the runtime-generated allowlist
     (`*.json`, `*.jsonl`, `exit.json`, `suite.json`, `resource.json`,
     `suite-state.json`, `suite-exit.json`, `.nxtr`, `html/...`,
     `compile_commands.json`, generated packages, nightly artifacts);
   - every local Markdown link target exists (relative to the document's
     directory);
   - forbidden legacy tokens (`nexigen-run`, `nexigen::runner`,
     `nexigen_runner`, `include/nexigen/runner`, `runner.jsonl`,
     `.nexigen-run`, `Infrastructure`, `App_settings*`, `Logging_settings`,
     `Settings_paths`, `Run_identity`, `Telemetry_paths`,
     `make_infrastructure`, `MetricProvider_config`, `TracerProvider_config`,
     `Counter_storage`, `Gauge_storage`, `FileLogger_config`,
     `ConsoleLogger_config`, `Stamp_source`, `Civil_time`, `Dropped_stats`,
     `Rotation_schedule`, `logging_settings.hpp`, `logging/log_level.hpp`,
     `time_format.hpp`, `app/infrastructure.hpp`, `app/app.hpp`,
     `phm/recovery_action.hpp`, `metrics/detail/{welford,thread_slot,
     sharded_scalar}.hpp`, `chrono/detail/{domain_map,time_base_seqlock}.hpp`,
     `src/exec/{execution_manager,suite_supervisor,suite_manifest}.cpp`) have
     zero non-allowlisted occurrences in `README.md`, `TODO.md`,
     `GLOSSARY*.md`, `docs/*.md` (excluding historical files) and
     `docs/agents/*.md`.
5. `git diff --stat` confirms no files under `include/`, `src/`, `tools/`,
   `tests/`, `cmake/`, `scripts/`, `openspec/specs/`, `quality/` changed.

### D7. Follow-up contracts (separate changes)

- **`docs-drift-gate`** — add `cmake/check_docs_links.py` (Markdown local-link
  resolution, header/public-path existence, forbidden-token check with the §D4
  allowlist as data in `cmake/docs-drift-allowlist.txt` or equivalent), wire
  it into `scripts/run-quality-gates.sh` and a `tests/quality/` fixture test
  plus a CTest registration; it must exclude historical files and the
  canonical `runner_*` manifest keys. Do not implement it here; the allowlist
  and scan rules in D4/D6 are its starting spec.
- **`spec-naming-sync`** — remove the legacy `Infrastructure` label from the 8
  capability specs listed in `proposal.md` through capability delta specs
  (`app/policies` and `logging/composite-logger` have requirement text;
  `examples/suite-2-apps`, `examples/suite-demo`, `examples/simulation-suite`,
  `com/service-management` have scenario/requirement text; `app/runtime` and
  `app/settings` have purpose prose). This is a normative spec edit, not an
  editorial one, and is intentionally not folded into the docs-only change.
- **`.doc` binaries**: `docs/*-rus.doc` are binary Word copies of Markdown
  articles with no generator script in the repo; regenerate them from the
  Markdown with the team's tooling or stop tracking them in a separate change.

## Risks

- **Blind token replacement changes meaning.** Mitigation: D2/D3 require
  matching each section to its authoritative headers/examples; `Infrastructure`
  is resolved to `TelemetryCore` vs `Application` by ownership, and snippets
  are checked against real signatures.
- **The rename breaks links or anchors.** Mitigation: grep for
  `runner-suite` across the repo (active docs only; `html/` is untracked
  generated output), update README/thread-management/project-brief, and check
  the local-link audit; keep `thread-management`'s anchor in sync with the new
  heading.
- **Backlog prose becomes stale again.** Mitigation: §4 tasks derive numbers
  from commands/artifacts; the follow-up drift gate catches names/links, and
  architecture-facts already catches counts.
- **Scope creep into normative specs or gates.** Mitigation: `skip_specs: true`,
  no CMake/scripts edits, `git diff` check in task 5.5.
- **Accidentally changing a fact block.** Mitigation: `check_architecture_docs`
  before/after archive; only `--write` after archive may change the four fact
  blocks and README by exactly the `archived_changes` row.

## Verification

- `openspec validate docs-desync-sync --strict` — valid.
- `python3 cmake/check_architecture_docs.py --root .` before archive — ok
  (facts unchanged); after archive + `--write` — ok with
  `archived_changes 325` and every other fact unchanged.
- `scripts/run-quality-gates.sh` — green.
- Active-doc path/link/token audit from D6 — zero findings outside the allowlist.
- `git diff --stat` — only Markdown files, the `docs/runner-suite.md` →
  `docs/exec-suite.md` rename and `openspec/changes/docs-desync-sync/`; no C++
  or spec changes.
