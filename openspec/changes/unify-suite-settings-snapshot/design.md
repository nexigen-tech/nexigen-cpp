# Design

## Context

See `proposal.md` — Why. Current settings flow crosses four modules:

- `exec::SuiteManifest` selects `settings_path` (app replaces suite),
  effective `log_level`, `background_cpu_affinity`, and active
  `StateDependentStartupConfig` args/env.
- `exec::detail::resolve_suite_launch` builds `StartOptions` and the command;
  `write_suite_settings` loads source files through `app::load_app_settings`
  (which applies the EM process environment), overwrites sink paths, and writes
  only `logging.json`, `metrics.json`, `tracing.json`, and `application.json`.
- `ExecutionManager::build_argv` appends only `--app-name`/`--app-id`;
  `apply_child_environment` exports `NEXIGEN_LOG_LEVEL` when the effective level
  is known.
- `app::load_or_default_settings` maps `--settings` to six files via
  `AppSettingsPaths`, but its no-directory branch builds defaults without
  invoking the subsystem loaders, so the documented environment overrides do
  not apply. `app::ApplicationSupervision::initialize` gates supervision on
  `NEXIGEN_FUNCTION_GROUP` only.

All affected code is cold path (suite supervisor / application bootstrap) and
already uses `std::string`/`nlohmann::json` there. No tick, producer, snapshot,
or sink path is touched.

## Goals / Non-Goals

**Goals:**

- Make `<instance_dir>/settings/` a complete, self-contained snapshot written
  by the EM for every attempt, unaffected by the EM process environment.
- Deliver the snapshot path deterministically through argv (`--settings`) and
  keep one explicit resolution order in the application.
- Make `chrono.json` and `supervision.json` first-class snapshot members and
  wire `AppSpec::function_group` into supervision.
- Keep the narrow environment override layer intact and make the no-settings
  standalone path honour it.
- Minimal API delta: no new public header/type, no manifest schema change.

**Non-Goals:**

- No single-envelope `settings.json` rewrite; the six per-subsystem files stay.
- No merging of suite and application `settings_path` directories: application
  `settings_path` still replaces the suite directory.
- No environment-only configuration transport; env stays a narrow allowlist.
- No change to hot paths, thread placement, atomics, sharding, CMake targets,
  public-surface budgets, or test thresholds.

## Decisions

### D1. Snapshot is the existing six-file directory

`<run_dir>/<app>/<instance>/settings/` remains the canonical per-instance
artifact containing `logging.json`, `metrics.json`, `tracing.json`,
`chrono.json`, `supervision.json`, and `application.json`. This preserves module
ownership of each loader and `AppSettingsPaths` without rewriting five settings
modules. A single combined `settings.json` was rejected as a larger parser and
spec refactor with no runtime benefit yet.

### D2. File-only loader mode for snapshot construction

Add a default-true `apply_environment` flag to the shared file-loading seam:
`core::settings_io::load_settings_document` and the public file loaders that
apply overlays (`logging::load_logging_settings`,
`metrics::load_metrics_settings`, `tracing::load_tracing_settings`,
`chrono::load_chrono_settings`), plus the `app::load_app_settings(paths, out,
apply_environment = true)` overload. `write_suite_settings` calls
`app::load_app_settings(paths, settings, false)` so the EM process environment
cannot leak into child settings.

Alternatives rejected: temporarily unsetting `NEXIGEN_*` variables in the EM
process (global state, unsafe around other code); parsing source JSON inside
`exec` (duplicates module validation); a new standalone loader header or type
(public-surface/churn cost). Default arguments keep all existing callers and
tests unchanged; Doxygen comments on touched headers must document the mode.

### D3. Snapshot builder contract

In `write_suite_settings`:

1. Build `AppSettingsPaths` from `options.settings_dir` for
   `logging.json`, `metrics.json`, `tracing.json`, `chrono.json`, and
   `supervision.json`; load with `apply_environment = false` (error status
   fails the launch as today). `application.json` remains generated from the
   manifest-resolved `background_cpus`, not from a source file.
2. Apply EM-owned overrides: `log_root_directory = stream_root`,
   effective `options.log_level` into `logging.json`, logging sink
   `<attempt>/app.jsonl`, metrics sink `<attempt>/metrics.jsonl`, tracing sink
   `<attempt>/traces.jsonl`; when `options.time_base_segment` is non-empty,
   overwrite `settings.chrono.segment_name` with the resolved suite
   `time_base.segment` while keeping per-application `required_domains`,
   `stale_after_ns`, and `holdover_ns` from the settings source/defaults.
3. Write all six files atomically: the existing logging/metrics/tracing
   serializers, `to_json(settings.chrono)` for `chrono.json` (with the suite
   `segment_name` override from step 2 when bound),
   `to_json(settings.supervision)` with `function_group` set to
   `options.function_group` when non-empty (otherwise the loaded source value;
   source channel overrides preserved; `loaded`/diagnostics fields are ignored
   by the loader), and `application.json` with resolved
   `background_cpus`.
4. `Effective log level applies to each application`: write the manifest level
   only into snapshot `logging.json`; remove the automatic
   `NEXIGEN_LOG_LEVEL` export from `apply_child_environment` (and the now-unused
   `SupervisorContext::log_level` plumbing). A level explicitly present in
   `startup_configs[].env` remains a child environment override and wins at
   application load time.

### D4. Snapshot path delivery

Add `std::string settings_snapshot_dir{}`,
`std::string function_group{}`, and `std::string time_base_segment{}` to
`exec::StartOptions` (empty means "do not append" / "use the source value" /
"do not override"). `resolve_suite_launch` sets `settings_snapshot_dir` to
`instance_dir + "/settings"`, `function_group` to `spec.function_group`, and
`time_base_segment` to `manifest.time_base_segment` when
`manifest.time_base_process` is non-empty (the manifest parser already defaults
that segment to `/nexigen-timebase-<suite_id>`). `ExecutionManager::build_argv`
appends `--settings <dir>` after manifest arguments and the existing
`--app-name` / `--app-id` flags when non-empty. Repeating `--settings` is already defined as
last-wins by the application parser, so old manifests that also pass
`--settings <instance_dir>/settings` work unchanged and a manifest path cannot
redirect the child away from the EM snapshot.

Alternatives rejected: implicit path derivation in the app from
`NEXIGEN_INSTANCE_DIR` (hidden contract, breaks non-Application children);
new `NEXIGEN_SETTINGS_DIR` environment variable (env should stay override-only,
and ADR 0004 already chose argv for the launch identity contract); changing
`ExecutionManager::start`'s base overload to always append (would alter
single-instance behavior).

### D5. Application resolution order and supervision gate

`load_or_default_settings` keeps the `--settings` branch and changes the
no-directory branch to call `app::load_app_settings(AppSettingsPaths{}, out,
true)` before applying the standalone metrics interval and identity-only CLI
parsing, so documented environment overrides apply uniformly. Resolution order
is `defaults -> snapshot files -> narrow env overrides -> CLI`; `apply_to`
remains the CLI layer.

`ApplicationSupervision::initialize` resolves the group from loaded
`settings.function_group` first, then `NEXIGEN_FUNCTION_GROUP`. Supervision is
enabled when either is non-empty; the derived `Nexigen/SM/State/<group>` and
related channels use the resolved group. This removes the broken
manifest-to-supervision link while preserving standalone/env behavior.

### D6. Cold-path and concurrency impact

No concurrent or atomic component is introduced, so there is no `alignas(64)`
layout, shard sizing, or `std::memory_order` choice. Snapshot construction
allocates strings/JSON only in the EM supervisor launch path; application
settings loading remains initialization-only. Steady-state tick/producer/sink
paths retain zero allocation and unchanged latency.

## Risks / Trade-offs

- **Inherited environment behavior change** — EM process env no longer affects
  child snapshots, and an explicit `NEXIGEN_LOG_LEVEL` in
  `startup_configs[].env` now overrides manifest `log_level`. Mitigation:
  document the precedence and add a snapshot-isolation test plus an
  env-overrides-snapshot test.
- **Supervision becomes enabled for suite applications** — previously silent
  apps may now open PHM/SM/EM handles and fail `create` if the transport
  cannot satisfy them. Mitigation: test enabled and disabled supervision gates
  in COM builds; keep env fallback for standalone.
- **Serialized snapshot carries diagnostic fields** — existing `to_json`
  serializers emit `loaded`/diagnostics; loaders ignore unknown fields.
  Mitigation: tests load generated `chrono.json` and `supervision.json` back
  through the application loaders and assert resolved values.
- **API signature additions** — default `bool` parameters touch public loader
  declarations. Mitigation: update Doxygen, run public-surface/compile-surface/
  build-budget checks and both COM and COM-free builds.
- **Repeated `--settings` ambiguity** — manifests with a different settings
  directory in `args` now get the EM snapshot instead. Mitigation: last-wins is
  existing parser behavior; document that reserved snapshot flags follow
  manifest arguments.

## Migration / Rollout

1. Land file-only loader flag and snapshot builder changes; existing manifests
   continue to work (same `--settings` path repeated or removed).
2. Remove manual `--settings` entries from example manifests/scripts and update
   `docs/exec-suite.md`, `docs/application-rus.md`,
   `docs/exec-manifest-rus.md` and affected specs.
3. Rollback is a revert of the EM/app changes and docs; no schema migration or
   on-disk artifact compatibility break is required — old snapshots load as
   before (missing `chrono.json`/`supervision.json` remain optional files).
