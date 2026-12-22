# Proposal

## Why

Application settings currently reach a suite child through several overlapping
channels: six JSON files under an optional `--settings` directory, narrow
`NEXIGEN_*` environment overrides, CLI flags, and manifest fields
(`settings_path`, `log_level`, `background_cpu_affinity`). The seams have drifted:

- the execution manager writes only four of the six settings files and silently
  drops `chrono.json` and `supervision.json`, although the application loader
  expects six;
- the child must repeat `--settings <instance_dir>/settings` in every
  `startup_configs[].args`, because the execution manager does not pass the
  generated settings directory itself;
- the settings writer runs the application loader inside the execution manager,
  so environment variables inherited by the EM supervisor can leak into every
  child snapshot;
- `log_level` is delivered twice (`logging.json` and `NEXIGEN_LOG_LEVEL`), and
  the no-`--settings` application path does not apply the documented
  environment overrides;
- the suite manifest's `function_group` never reaches `supervision.json` or
  `NEXIGEN_FUNCTION_GROUP`, so standard suite applications stay unsupervised
  unless their manifest repeats the wiring by hand.

Unify on a single canonical artifact: a complete per-instance settings snapshot
prepared by the execution manager. Environment variables remain a small,
documented override layer; CLI flags remain identity and operator overrides.

## What Changes

- **Execution manager builds a complete settings snapshot.** For every launch
  attempt the EM resolves defaults, the selected deployment settings directory
  (`app.settings_path` replaces suite `settings_path`), effective `log_level`,
  resolved `background_cpus`, and per-attempt sink paths into
  `<run_dir>/<app>/<instance>/settings/` containing all six files:
  `logging.json`, `metrics.json`, `tracing.json`, `chrono.json`,
  `supervision.json`, and `application.json`. Snapshot creation MUST NOT apply
  environment variables from the EM process itself.
- **EM always delivers the snapshot path via argv.** `ExecutionManager` appends
  `--settings <instance_dir>/settings` after manifest arguments, alongside the
  existing `--app-name`/`--app-id`; manifests no longer need to duplicate the
  generated path in `args`.
- **Single `log_level` delivery.** The effective suite/application level is
  written into the snapshot `logging.json`; the EM stops exporting the
  duplicate `NEXIGEN_LOG_LEVEL`. An explicitly supplied narrow environment
  override remains an intentional higher-priority override.
- **`chrono.json` and `supervision.json` are part of the snapshot.**
  `chrono.json` carries the resolved time-base attachment settings instead of
  being loaded and discarded; when the suite binds `time_base.segment`, the EM
  writes that segment name as `segment_name` while preserving per-application
  `required_domains`/`stale_after_ns`/`holdover_ns`. `supervision.json` carries
  the resolved `function_group` from `AppSpec` plus any source channel
  overrides; supervision is enabled by a non-empty snapshot `function_group` or
  by the legacy `NEXIGEN_FUNCTION_GROUP` environment variable.
- **Application resolution order is explicit and uniform:**
  `defaults -> snapshot files -> narrow environment overrides -> CLI`.
  The standalone no-`--settings` path still loads defaults and applies the
  same narrow environment overrides instead of skipping the subsystem loaders.
- **Docs, examples, and specs align**: examples stop repeating `--settings` in
  manifest arguments, active docs describe the snapshot contract and narrow
  environment allowlist, and the affected capability specs are updated.

Non-breaking for existing manifests: a repeated `--settings` keeps the last
value, so an older manifest whose `args` still name the instance settings
directory receives the same path from the EM.

## Capabilities

### New Capabilities

_None._

### Modified Capabilities

- `exec/app-suite`: suite settings snapshot content and merge semantics,
  EM-supplied `--settings` argv contract, single `log_level` delivery,
  `chrono.json`/`supervision.json` generation and EM-environment isolation.
- `app/settings`: runtime settings resolution order, snapshot loading, narrow
  environment override layer, and no-settings loader behavior.
- `app/supervision`: supervision enablement from snapshot `function_group`
  (with legacy environment fallback) and function-group resolution.
- `app/command-line`: six fixed snapshot file names and the documented
  no-directory defaults-plus-environment contract.

## Impact

- **Execution manager (`src/exec`):** settings snapshot writer and its loader
  seam, launch-plan/argv assembly, `ChildProcess`/`ExecutionManager::start`
  options, manifest examples; cold-path only, no hot-path allocation or latency
  change.
- **Application (`src/app`):** settings bootstrap no-directory path,
  supervision channel resolution, CLI/settings path mapping; cold-path only.
- **Specs/docs/examples:** `openspec/specs/{exec/app-suite,app/settings,
  app/supervision,app/command-line}`, `docs/exec-suite.md`,
  `docs/application-rus.md`, `docs/exec-manifest-rus.md`, suite example
  manifests/scripts.
- **Tests:** execution-manager snapshot/argv tests, settings precedence and
  no-settings environment tests, supervision gating tests, COM and COM-free
  configurations; no new public type, CMake target, or hot-path change.
