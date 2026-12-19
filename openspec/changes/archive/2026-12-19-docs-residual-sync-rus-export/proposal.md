# Proposal

## Why

The documentation-sync series closed the main drift, but the drift gate
(`cmake/check_docs_links.py`) deliberately audited only `README.md`, `TODO.md`,
`GLOSSARY*.md`, top-level `docs/*.md` and `docs/agents/*.md`. Two scopes stayed
outside it and still carry pre-sync vocabulary, and the Russian Word export
helper is not yet part of the quality test set even though a manual release
step is its only refresh path.

Measured residual drift on `f7b5250`:

- **`docs/articles/*.md` (16 files).** The gate excluded the whole directory,
  and 5 articles still describe the removed facade and old file names:
  - `docs/articles/app.md`: `Infrastructure`, `make_infrastructure`,
    `InfrastructureStopReason`, `App<Policy>`, `app::App<Policy>` and the
    `#include <nexigen/app/infrastructure.hpp>` flow (12+ occurrences).
  - `docs/articles/chrono.md`: `app::Infrastructure` in the intro and the
    time-base diagram.
  - `docs/articles/logging.md`: `Infrastructure`/`make_infrastructure`/
    `InfrastructureStopReason`, `#include <nexigen/app/infrastructure.hpp>`
    and an example built on the removed factory.
  - `docs/articles/metrics.md`: provider lifetime attributed to
    `Infrastructure` instead of `TelemetryCore`.
  - `docs/articles/platform.md`: `app::Infrastructure::run/shutdown` and the
    `app` module role row.
- **Active non-article docs.** `docs/metrics.md` and `docs/metrics-rus.md` still
  call the facade `App` instead of `Application`.
- **Normative specs (`openspec/specs/**/*.md`).** Running the gate's forbidden
  token set over the specs finds legacy names in 14 specs:
  - `App_settings` (`app/settings` scenario title), `Logging_settings`
    (`logging/logging-settings`), `Run_identity`/`Telemetry_paths`
    (`app/telemetry-layout`, `exec/instance-lifecycle`),
    `Stamp_source` (`chrono/stamp-source`, `diagnostics/examples`,
    `diagnostics/scoped-stopwatch`, `diagnostics/stopwatch`),
    `Civil_time` (`chrono/time-format`), `Rotation_schedule`/
    `FileLogger_config`/`Dropped_stats` (`logging/file-logger`),
    `MetricProvider_config` (`metrics/metric-provider`), `Max_threads`
    (`tracing/tracer-provider`), and stale `src/exec/...` paths
    (`exec/process-supervision`, `quality/target-ownership`).
  - The old facade name `App<Policy>`/`App` survives in `app/runtime`,
    `examples/app-quickstart` (purpose + requirement) and `hw/can/client`
    (3 requirements).
  - The gate itself would flag its own `quality/docs-drift` example sentence
    (`Infrastructure`/`nexigen-run`) if specs were in scope, so that reviewed
    illustrative line needs a narrow allowlist entry.
- **Russian Word export hardening.**
  - `scripts/regenerate-rus-docs.py` already has `--self-test` (rendering,
    pair discovery, command construction and OLE2 validation without
    LibreOffice; `self-test passed`), but it is not registered in CTest and
    therefore never runs in the quality test set or CI.
  - No documentation states that the 15 tracked `docs/*-rus.doc` binaries are
    refreshed manually as a release-checklist step; `.opencode/skills/
    component-docs/SKILL.md` only explains how to run the helper. As long as
    the drift gate excludes `.doc` binaries (it is stdlib-only and does not
    invoke LibreOffice), silent Word-export staleness remains possible unless
    the manual release policy is explicit.

## What Changes

- **Migrate the active articles and residual prose.**
  - Rewrite the five stale `docs/articles/*.md` files against the current API
    (`Application<Policy>` over `TelemetryCore<Policy>`, policies, settings,
    command line, identity and `StopReason`) using `docs/application.md`,
    `docs/telemetry-core.md`, `include/nexigen/app/**` and the current
    examples; preserve article structure and cross-links.
  - Replace the legacy `App` facade wording with `Application` in
    `docs/metrics.md` and `docs/metrics-rus.md`.
- **Clean the residual normative spec vocabulary.**
  - Add capability delta specs for 14 capability edits (see `design.md` D3):
    update requirement and scenario text in place, replacing legacy names and
    stale paths with current `RunIdentity`, `TelemetryPaths`, `StampSource`,
    `CivilTime`, `RotationSchedule`, `FileLoggerConfig`, `DroppedStats`,
    `MetricProviderConfig`, `MaxThreads`, `Application` and the current
    `src/exec/{control,suite}/...` paths.
  - Make direct main-spec edits for the cases OpenSpec delta validation cannot
    apply: `app/settings` scenario title (`App_settings`→`Settings`),
    `diagnostics/stopwatch` Purpose + affected requirement/scenario title
    (`Stamp_source`→`StampSource`), and the `App<Policy>`→
    `Application<Policy>` Purpose lines in `app/runtime` and
    `examples/app-quickstart`.
- **Extend the docs drift gate.**
  - `cmake/check_docs_links.py` includes `docs/articles/*.md` in full checks
    (local links, backticked paths, forbidden tokens) and
    `openspec/specs/**/*.md` for local links and forbidden tokens; backticked
    path tokens are intentionally not resolved in normative specs because they
    legitimately quote retired/hypothetical paths and include-style header
    names.
  - Add legacy facade token patterns (`App<...`, `app::App`, backticked
    `` `App` ``, `App::`) to the forbidden-token set, add the narrow reviewed
    `term` allowlist entry for the `quality/docs-drift` spec example, and
    update `--self-test` plus `tests/quality/docs_drift_gate_test.py` with
    article/spec scope scenarios.
  - Update `docs/agents/quality-gates.md` Docs drift scope text and the
    `quality/docs-drift` spec delta.
- **Harden the Word export.**
  - Register `nexigen_regenerate_rus_docs_selftest` in `tests/CMakeLists.txt`
    (Python-present quality block and Python-absent skip fallback) running
    `scripts/regenerate-rus-docs.py --self-test` with label `quality`.
  - Add new capability `quality/docs-export` (2 requirements, 4 scenarios)
    recording the reproducible helper, the CTest self-test registration, and
    the policy that `.doc` binaries are manual release-checklist artifacts.
  - Add an explicit manual-release-step note to `docs/agents/quality-gates.md`
    and `.opencode/skills/component-docs/SKILL.md` (and the helper docstring):
    gates/CI never invoke LibreOffice or regenerate `.doc`; after changing
    `docs/*-rus.md`, run `python3 scripts/regenerate-rus-docs.py` as a release
    checklist step and commit the paired outputs.
  - Update `quality/traceability.tsv` for `quality/docs-export` and refresh its
    `quality/docs-drift` note.
- **Close out.** Refresh facts after archive, record the change in
  `CHANGELOG.md`, and re-run the static ladder.

## Capabilities

### New Capabilities

- `quality/docs-export`: reproducible Russian Word export helper, its
  CTest-registered `--self-test`, and the manual release-checklist policy for
  `docs/*-rus.doc` binaries.

### Modified Capabilities

- `quality/docs-drift`: articles and normative specs join the audited scope;
  normative specs are checked for links and legacy tokens, and path-token
  resolution applies only to prose docs/articles.
- `app/telemetry-layout`, `app/settings` (scenario title), `app/runtime`
  (purpose), `chrono/stamp-source`, `chrono/time-format`,
  `diagnostics/examples`, `diagnostics/scoped-stopwatch`,
  `diagnostics/stopwatch` (purpose/requirement/scenario title),
  `examples/app-quickstart`, `exec/instance-lifecycle`,
  `exec/process-supervision`, `hw/can/client`, `logging/file-logger`,
  `logging/logging-settings`, `metrics/metric-provider`,
  `quality/target-ownership`, `tracing/tracer-provider`: terminology and path
  sync only; requirements, scenarios, identifiers and behavior are preserved.

## Impact

- **Files:** `docs/articles/{app,chrono,logging,metrics,platform}.md`,
  `docs/metrics.md`, `docs/metrics-rus.md`,
  `cmake/check_docs_links.py`, `cmake/docs-drift-allowlist.txt`,
  `tests/quality/docs_drift_gate_test.py`, `tests/CMakeLists.txt`,
  `docs/agents/quality-gates.md`,
  `.opencode/skills/component-docs/SKILL.md`,
  `scripts/regenerate-rus-docs.py` (docstring/help only),
  `quality/traceability.tsv`, `CHANGELOG.md`, the direct-edit main specs
  (`openspec/specs/app/settings/spec.md`,
  `openspec/specs/diagnostics/stopwatch/spec.md`,
  `openspec/specs/app/runtime/spec.md`,
  `openspec/specs/examples/app-quickstart/spec.md`), the 16 delta specs under
  `openspec/changes/docs-residual-sync-rus-export/specs/`, and generated fact
  rows after archive.
- **Runtime / latency / memory:** none. No C++ source, public header, CMake
  library target, link edge, gate threshold, coverage floor or `.doc` binary is
  changed; the only CMake edit registers a Python self-test in the existing
  quality block.
- **Expected facts after archive:** capabilities `197 → 198`, requirements
  `1515 → 1517`, scenarios `4318 → 4325`, archived changes `328 → 329`;
  modules 19, headers 620 (567 public + 53 detail), `source_cpp` 249,
  `cli_tools` 20, ADRs 56 and build budgets stay unchanged.
  **Post-archive amendment:** expected requirements `1517` are superseded by
  actual final requirements `1519`; see [amendment.md](amendment.md).
- **Verification:** `openspec validate docs-residual-sync-rus-export --strict`,
  `scripts/run-quality-gates.sh` (including the expanded docs gate over 275
  active prose/spec documents after archive), `python3 cmake/check_docs_links.py
  --root . --self-test`, `python3 tests/quality/docs_drift_gate_test.py`,
  `python3 scripts/regenerate-rus-docs.py --self-test`, and CTest invocation of
  `nexigen_regenerate_rus_docs_selftest`. No C++ build/coverage rerun is
  required for a docs/gate/test-registration change.
