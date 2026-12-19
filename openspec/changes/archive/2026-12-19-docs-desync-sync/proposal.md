# Proposal

## Why

The generated fact blocks are machine-checked and current (`modules 19`,
`headers_total 620`, `headers_public 567`, `source_cpp 249`, `capabilities 196`,
`requirements 1511`, `scenarios 4307`, `adrs 56`, `archived_changes 324`), but the
hand-written documentation around them has drifted from the tree. The drift is
not cosmetic: the README, the overviews and several articles describe APIs, file
paths, types, CLI binaries and quality gates that no longer exist, so a reader who
trusts the docs sees a different project than the one the gates compile.

Measured drift found on `8fb1c17`:

- **README.md is the worst offender.**
  - The `nexigen::runner` API section still documents `include/nexigen/runner/*.hpp`,
    `nexigen_runner`, `Runner::start/start_suite` and the `nexigen-run` CLI
    (the module is `exec`, the binary is `nexigen-exec`, the headers live under
    `include/nexigen/exec/`). The hub and examples repeat `nexigen-run` and
    `runner.jsonl` 12 times.
  - The `nexigen::app` API section documents the removed `Infrastructure` API
    (`make_infrastructure`, `App_settings`, `App_settings_paths`,
    `Infrastructure_stop_reason`, `initialize(options, loaded)`), while the code
    has `Application<Policy>` over `TelemetryCore<Policy>`, `app::Settings`,
    `AppSettingsPaths` and `CommandLineOptions` with `-s/--settings`, `-lgl`,
    `-an`, `-ai`, `-h`.
  - Type names from the old snake_case vocabulary remain across the logging,
    metrics and tracing sections (`Stamp_source`, `Civil_time`, `Dropped_stats`,
    `Rotation_schedule`, `FileLogger_config`, `ConsoleLogger_config`,
    `MetricProvider_config`, `TracerProvider_config`, `Logging_settings`,
    `Settings_paths`, `Run_identity`, `Telemetry_paths`, `Run_root`,
    `Stream_limits`, `Stream_manager`) together with stale header paths
    (`chrono/time_format.hpp`, `logging/log_level.hpp`,
    `logging/logging_settings.hpp`, `app/infrastructure.hpp`, `runner/*.hpp`).
  - The Coverage section states 95.3 %, "eleven binaries", user-supplied
    `-DNEXIGEN_COVERAGE_FAIL_UNDER=95` and a per-module table whose values are
    from November; the current contract is `quality/ratchet.tsv` floors with the
    two canonical tiers (`coverage` 96.4 % non-COM, `coverage-com` 94.7 %
    `com-viewers`) and the fast headless `viewers` tier.
  - The `ex_app_lifecycle`/`ex_app_cli_settings`/`ex_suite_app` descriptions
    still describe `Infrastructure`, `make_infrastructure`, `App_settings` and
    `nexigen-run`/`runner.jsonl`.
- **`docs/runner-suite.md` is named and written for the old `nexigen-run`/
  `runner.jsonl` world** (13 `nexigen-run`, 3 `runner.jsonl`, 1 `.nexigen-run`).
  Inbound links point to it from README, `docs/thread-management.md` and
  `docs/project-brief.md`.
- **`docs/thread-management.md`** still has `nexigen::runner::
  describe_thread_apply_report`, a `runner` integration row, `runner` prose and
  old config names (`MetricProvider_config`, `TracerProvider_config`,
  `ChronoProvider_config`).
- **`docs/nexigen-hub.md`** says the streams are produced by `nexigen-run`, lists
  `<artifacts>/<suite_id>/runner.jsonl` (hub code reads
  `execution_manager.jsonl`) and says "use `nexigen-run` for start/stop/status".
- **Exec article paths are stale:** `src/exec/execution_manager.cpp` (16
  occurrences across `exec*.md` and `execution-manager*.md`),
  `src/exec/suite_supervisor.cpp` (2), `src/exec/suite_manifest.cpp` (2); the
  files live under `src/exec/control/`, `src/exec/suite/`.
- **Metric article paths and types are stale:** `include/nexigen/metrics/detail/
  {thread_slot,sharded_scalar,welford}.hpp` (promoted out of `detail/`),
  `Counter_storage`/`Gauge_storage` (`detail::CounterStorage`/`detail::
  GaugeStorage`), `MetricProvider_config` (`MetricProviderConfig`), and
  `Infrastructure` (6+6+3+1+1 occurrences across `metrics*.md`). Two fragment
  files even contain a "contradictions found in existing docs" note that
  documents this drift instead of the docs being fixed.
- **Other missing/old paths and links:** `chrono/detail/{domain_map,
  time_base_seqlock}.hpp`, `phm/recovery_action.hpp` (now
  `contracts/recovery_action.hpp`), `app/detail/{bootstrap_diagnostics,
  diagnostic_forwarder}.hpp`, `app/app.hpp` in `observability-embedding.md`,
  `openspec/changes/add-canopen-observability/...` (archived on 2026-11-28),
  `detail/trace_context.hpp` (now `trace_context.hpp`), and broken relative
  `examples/tracing/...` links in `docs/tracing-span-propagation*.md`.
- **Backlog and status prose is stale:**
  - `TODO.md` JSON section still states `json_reach_share` 10.4 % and 17 direct
    carriers; the current measurement (ADR 0053) is 7.9 % (45 / 567) and 16.
  - `docs/project-brief.md` documents `Infrastructure<Policy>` and "девять
    всего" definitions-support headers (12 rows: 3 both, 9 COM-only), 92 %/91 %
    coverage or old per-module floors, omits `NEXIGEN_BUILD_VIDEOVIEW`, and its
    §7 backlog still lists the closed P3-30 and resolved `.scratch` issues as
    open (`canopen-observability` is resolved; only `viewer-observability` and
    `canview-heatmap` are open).
  - `docs/project-overview-rus.md` §6/§7/§9 describe the 10-gate release bar
    (current: 12 gates including `latency` and `header-cost`), 89.4 % coverage,
    481 tidy findings, 6 scenarios and a "next goal" list whose items are either
    delivered or superseded (tidy baseline, latency budget, P3-40).
  - `docs/project-overview.md` module row and startup flow still say
    `Infrastructure`.
  - `docs/architecture.md` §11 lists ten release-bar gates and omits `latency`
    and `header-cost`.
  - `CHANGELOG.md` has a duplicated `# Changelog` heading.

The fixes are purely editorial: no runtime behavior, public header, target, link
edge, gate threshold, exclusion or spec requirement changes. Doing them in one
change makes the active documentation consistent in one step; an enforcement
gate and the normative spec naming cleanup are separate follow-ups.

## What Changes

- **README.md sync (facts block untouched).**
  - Fix the `app`/`runner` bullets in "Core Components" (`Application`/
    `TelemetryCore`; `exec`/`nexigen-exec`).
  - Rewrite the Coverage section for the ratchet-driven contract: floors come
    from `quality/ratchet.tsv`, canonical tiers `scripts/validate.sh --tier
    coverage` / `--tier coverage-com` (all three headless viewers, `com-viewers`
    scope) and the fast `viewers` tier; drop the stale 95.3 %/"eleven
    binaries"/`-DNEXIGEN_COVERAGE_FAIL_UNDER`/old per-module table and point to
    `docs/agents/quality-gates.md` and `quality/ratchet.tsv`.
  - Bring the logging, metrics and tracing API sections to the current type
    names, header paths and snippets (`logging/settings.hpp`,
    `core/log_level.hpp`, `chrono/civil_time.hpp`, `FileLoggerConfig`,
    `ConsoleLoggerConfig`, `MetricProviderConfig`, `TracerProviderConfig`,
    `StampSource`, `DroppedStats`, `RotationSchedule`, `CivilTime`, ...).
  - Rewrite the `nexigen::app` API section for `Application<Policy>` +
    `TelemetryCore<Policy>`, the built-in policies, policy hooks, the current
    command-line options (`-s/--settings`, `-lgl/--log-level`,
    `-an/--app-name`, `-ai/--app-id`, `-h/--help`), settings pipeline
    (`AppSettingsPaths`, `app::Settings`, `make_app_settings_paths`,
    `load_app_settings`, `apply_to`) and run-identity contract (`RunIdentity`,
    `TelemetryPaths`, `NEXIGEN_RUN_ID`/`NEXIGEN_EXEC_DIR`/`NEXIGEN_INSTANCE_ID`/
    `NEXIGEN_INSTANCE_DIR`, `resolve_telemetry_paths`).
  - Replace the `nexigen::runner` API section with `nexigen::exec`
    (`nexigen_exec` umbrella over manifest/state-control/supervision, headers
    under `include/nexigen/exec/`, `ExecutionManager`, suite supervisor,
    `execution_manager_logging.hpp`, `nexigen-exec` CLI).
  - Update hub/install/examples references (`nexigen-exec`,
    `execution_manager.jsonl`, `nexigen_exec`, current example descriptions).
- **Rename and rewrite `docs/runner-suite.md` → `docs/exec-suite.md`.**
  - `nexigen-exec` commands, `<artifacts_path>/<suite_id>/execution_manager.jsonl`,
    `<cwd>/.nexigen-exec/execution_manager.jsonl`, app name `nexigen-exec`,
    logging/thread-affinity prose under the execution manager name, heading
    `## Execution manager thread affinity` (`#execution-manager-thread-affinity`).
  - Canonical manifest keys `runner_control_thread`/`runner_logger_thread` and
    legacy `runner_control_cpus`/`runner_logger_cpus` stay verbatim; they are
    on-disk schema, not prose.
  - Update inbound links in README, `docs/thread-management.md`,
    `docs/project-brief.md`.
- **Sync exec, hub and thread-management articles.**
  - `docs/thread-management.md`: `nexigen::exec::describe_thread_apply_report`,
    `exec` module row, execution-manager prose, `MetricProviderConfig`/
    `TracerProviderConfig`/`chrono::ProviderConfig`, `exec-suite.md` link and
    anchor.
  - `docs/nexigen-hub.md`: `nexigen-exec`, `execution_manager.jsonl`, suite/exec
    vocabulary.
  - `docs/exec*.md`, `docs/execution-manager*.md`: current `src/exec/...` paths.
- **Fix missing paths, names and links in articles.**
  - metrics (7 files): promoted `thread_slot`/`sharded_scalar`/`welford` paths,
    `TelemetryCore`/`Application`, `detail::CounterStorage`/`detail::GaugeStorage`,
    `MetricProviderConfig`; remove the stale "README/guide still say
    `MetricProvider_config`" notes from the two fragment files.
  - chrono/time-base (5 files): `TelemetryCore` time-base ownership and current
    header paths (`chrono/domain_map.hpp`, `chrono/time_base_seqlock.hpp`).
  - phm (2 files), observability/telemetry fragments (2 files), tracing docs (4
    files), `docs/low-latency-guide.md`: current paths, `BootstrapDiagnostics`/
    `TelemetryCore`, archived change paths, `trace_context.hpp`,
    `../examples/tracing/...` links, `Application::run`.
- **Refresh backlog and status prose from current evidence.**
  - `TODO.md`: JSON section numbers (`7.9 %`, `45 / 567`, `16` carriers) and
    carrier list regenerated from `audit_json_carriers.py`; no items added or
    closed.
  - `docs/project-brief.md`: app row (`Application`/`TelemetryCore`, 12
    definitions-support headers), viewer options, current coverage contract/job
    list, §7 backlog (`viewer-observability`, `canview-heatmap`, dashboard,
    `em-deferred`; P3-30 closed).
  - `docs/project-overview-rus.md`: §6 12-gate release bar, §7 current measured
    quality table/pointers, §9 current measurable goals (coverage wave 2,
    scenario traceability, compile-surface wave 3, product backlog); §5 dated
    snapshot untouched.
  - `docs/project-overview.md`: `Infrastructure` → `Application`/`TelemetryCore`
    in the module table and startup flow; §6 snapshot untouched.
  - `docs/architecture.md` §11: 12-gate release-bar table and current
    `static-depth` gate description.
  - `CHANGELOG.md`: remove duplicated heading; add the `docs-desync-sync` entry.
- **Explicitly out of scope:**
  - Historical records: `docs/adr/**`, `openspec/changes/archive/**`,
    `docs/project-analysis.md`, `docs/code-analysis-2026-11-03.md`,
    `docs/project-overview.md` §6, `docs/header-compilation-audit.md`,
    `TODO.md` closed `[x]` entries, existing `CHANGELOG.md` entries, resolved
    `.scratch` issues, untracked generated `html/`.
  - Binary `docs/*-rus.doc` copies (no generator exists in the repository;
    follow-up).
  - Normative `openspec/specs` text that still uses the legacy `Infrastructure`
    label in 8 capability specs (follow-up `spec-naming-sync`; needs capability
    deltas).
  - The mechanical drift gate `cmake/check_docs_links.py` (follow-up
    `docs-drift-gate`).

## Capabilities

None. This change edits hand-written Markdown documentation only; no OpenSpec
requirement or scenario changes, so `.openspec.yaml` sets `skip_specs: true`.

## Impact

- **Files:** `README.md`, `TODO.md`, `CHANGELOG.md`, `docs/runner-suite.md` →
  `docs/exec-suite.md`, `docs/thread-management.md`, `docs/nexigen-hub.md`,
  `docs/exec.md`, `docs/exec-rus.md`, `docs/exec-manifest.md`,
  `docs/exec-manifest-rus.md`, `docs/exec-threads.md`,
  `docs/exec-threads-rus.md`, `docs/execution-manager.md`,
  `docs/execution-manager-rus.md`, `docs/metrics.md`, `docs/metrics-rus.md`,
  `docs/metrics-guide.md`, `docs/metrics-deep-dive.md`,
  `docs/metrics-deep-dive-rus.md`, `docs/metrics-implementation-fragments.md`,
  `docs/metrics-deep-dive-implementation-fragments.md`,
  `docs/chrono-in-apps.md`, `docs/chrono-in-apps-rus.md`,
  `docs/chrono-in-apps-implementation-fragments.md`,
  `docs/chrono-time-scales-implementation-fragments.md`,
  `docs/time-base.md`, `docs/time-base-rus.md`, `docs/phm.md`, `docs/phm-rus.md`,
  `docs/observability-embedding.md`,
  `docs/telemetry-core-implementation-fragments.md`,
  `docs/tracing-guide-implementation-fragments.md`,
  `docs/tracing-span-propagation-implementation-fragments.md`,
  `docs/tracing-span-propagation.md`, `docs/tracing-span-propagation-rus.md`,
  `docs/low-latency-guide.md`, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md`,
  `docs/architecture.md` (only §11 prose; facts block untouched).
- **Generated artifacts:** `docs/project-overview.md` and
  `docs/project-overview-rus.md` facts rows and the other fact blocks stay
  unchanged by hand; after archive `python3 cmake/check_architecture_docs.py
  --root . --write` updates only `archived_changes 324 → 325`.
- **Gates:** `scripts/run-quality-gates.sh` (including
  `check_architecture_docs.py`) and `openspec validate docs-desync-sync
  --strict`. No C++/CMake/test/tool source, public header, target, link edge,
  exclusion, ratchet row or coverage measurement changes; no build or coverage
  rerun is required for a Markdown-only diff.
- **Facts after archive:** modules 19, headers 620 (567 public + 53 detail),
  `source_cpp` 249, `cli_tools` 20, capabilities 196, requirements 1511,
  scenarios 4307, ADRs 56, archived changes 324 → 325.
- **Follow-ups:** `docs-drift-gate` (enforce link/header-path/stale-token
  checks in `run-quality-gates.sh` with a fixture test), `spec-naming-sync`
  (8 specs still using `Infrastructure`: `app/runtime`, `app/settings`,
  `app/policies`, `examples/suite-2-apps`, `examples/suite-demo`,
  `examples/simulation-suite`, `logging/composite-logger`,
  `com/service-management`), and regeneration/retirement of the `.doc` copies.
