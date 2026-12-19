# Design

## Context

See `proposal.md`. The preceding documentation changes (`docs-desync-sync`,
`docs-drift-gate`, `spec-naming-sync`, `docs-rus-doc-regeneration`) established
an active-doc gate and a reproducible Word helper, but two scopes stayed out of
the gate (`docs/articles/` and `openspec/specs/`) and the helper's self-test is
not registered with CTest. The change closes those gaps in one increment so a
reader sees one clean documentation contract and the Word export path has both
a test hook and an explicit manual release policy.

This change is documentation, gate, tests registration and generated-facts
only. It must not touch C++ sources, public headers, CMake targets (other than
registering the Python self-test), thresholds, coverage floors or `.doc`
binaries.

## Goals / Non-Goals

**Goals:**

- Rewrite stale `docs/articles/*.md` and residual `App` prose to current
  `Application<Policy>`/`TelemetryCore<Policy>` contracts.
- Remove all forbidden legacy identifiers and stale `src/exec/...` paths from
  `openspec/specs/**/*.md`; add the `App<...` facade legacy name to the gate so
  the cleanup cannot regress.
- Extend `cmake/check_docs_links.py` to `docs/articles/*.md` (links, paths,
  tokens) and `openspec/specs/**/*.md` (links + tokens, no path resolution),
  with self-test and fixture coverage.
- Register `scripts/regenerate-rus-docs.py --self-test` as CTest
  `nexigen_regenerate_rus_docs_selftest` in the `quality` set (with the usual
  Python-absent skip), add `quality/docs-export` spec/traceability, and state
  the manual release-checklist policy in the two documentation entry points.
- Keep facts consistent: the only count changes are the new `docs-export`
  capability and the added/modified scenarios/requirements listed below.

**Non-Goals:**

- Editing historical files (`docs/adr/**`, `openspec/changes/archive/**`,
  dated analysis files, existing `CHANGELOG.md` entries).
- Automated `.doc` regeneration or a LibreOffice-based gate; the self-test is
  offline and the binaries remain manual release-checklist outputs.
- Changing the helper's conversion algorithm or regenerating `.doc` binaries
  (no `docs/*-rus.md` source changes in this change).
- Adding path-token resolution for normative specs; specs legitimately mention
  removed or hypothetical paths and include-style header names.
- Changing any runtime behavior, public API, CMake target/link edge, threshold
  or floor; no ADR is needed.

## Decisions

### D1. Article migration

Five files need content updates; the other 11 articles are already clean.

| Article | Stale evidence | Target |
|---|---|---|
| `docs/articles/app.md` | `Infrastructure`, `make_infrastructure`, `App<Policy>`, `app::App<Policy>`, `InfrastructureStopReason`, `#include <nexigen/app/infrastructure.hpp>` | `Application<Policy>` facade over `TelemetryCore<Policy>`, built-in policies (`ConsolePolicy`/`FilePolicy`/`NullPolicy`/COM-gated `Iceoryx2Policy`), `Application::create/run/shutdown`, `StopReason`, `AppSettingsPaths`/`Settings`, current options and identity headers; align with `docs/application.md` and `docs/telemetry-core.md`. |
| `docs/articles/chrono.md` | `app::Infrastructure` intro and diagram | `Application`/`TelemetryCore` ownership of time-base attachment; keep `chrono` architecture/data unchanged. |
| `docs/articles/logging.md` | `Infrastructure` section, example, `#include <nexigen/app/infrastructure.hpp>`, `InfrastructureStopReason`, `App` shorthand | Rework affected sections/examples to `Application`/`TelemetryCore` and current `logging::Settings`/policy hooks; keep the rest of the 105 KiB article untouched. |
| `docs/articles/metrics.md` | provider lifetime attributed to `Infrastructure` | `TelemetryCore` (kernel owns provider/sinks/shutdown quiescence). |
| `docs/articles/platform.md` | `app::Infrastructure::run/shutdown`, `app` row | `Application`/`TelemetryCore` in the platform walkthrough and module map; keep Russian prose/structure. |

Also replace backticked `` `App` `` facade references in `docs/metrics.md` and
`docs/metrics-rus.md` with `Application`. Every replacement is checked against
the current headers and the maintained `docs/application.md` /
`docs/telemetry-core.md` — not by blind token substitution.

### D2. Direct main-spec edits vs capability deltas

OpenSpec delta validation cannot modify Purpose prose or rename an existing
scenario title. Mirror the `spec-naming-sync` precedent:

- **Capability deltas (16 files already written under this change):**
  - terminology/name and stale-path updates (14): `app/telemetry-layout`,
    `chrono/stamp-source`, `chrono/time-format`, `diagnostics/examples`,
    `diagnostics/scoped-stopwatch`, `examples/app-quickstart`,
    `exec/instance-lifecycle`, `exec/process-supervision`, `hw/can/client`,
    `logging/file-logger`, `logging/logging-settings`,
    `metrics/metric-provider`, `quality/target-ownership`,
    `tracing/tracer-provider`;
  - `quality/docs-drift` (scope/scenario updates) and new
    `quality/docs-export`.
- **Direct main-spec edits (4 files):**
  - `openspec/specs/app/settings/spec.md`: scenario title
    `Chrono settings render through App_settings` → `... through Settings`.
  - `openspec/specs/diagnostics/stopwatch/spec.md`: Purpose `Stamp_source` →
    `StampSource`; requirement `Sampled from the nexigen chrono clock domain`
    (`chrono::Stamp_source*` → `chrono::StampSource*`, scenario title
    `Explicit Stamp_source stamps ...` → `Explicit StampSource stamps ...`).
  - `openspec/specs/app/runtime/spec.md`: Purpose `App<Policy>` →
    `Application<Policy>`.
  - `openspec/specs/examples/app-quickstart/spec.md`: Purpose `App<Policy>` →
    `Application<Policy>` (the requirement line is in the delta).

The generated deltas copy complete requirement blocks and change only the
legacy terminology/path; scenario and requirement counts are preserved.
`logging/file-logger` also updates the same-line companion names
`Throttle_config`/`Rotation_config` to `ThrottleConfig`/`RotationConfig`;
`hw/can/client` keeps its requirement headings and replaces backticked
`` `App` `` with `Application` in the three affected requirement blocks.

### D3. Gate scope extension

`cmake/check_docs_links.py`:

- **Active prose docs** (existing list + `docs/articles/*.md`): full checks
  (local Markdown links, backticked paths, forbidden tokens).
- **Normative specs** (`openspec/specs/**/*.md`, including the two new
  `quality/...` specs after archive): local Markdown links and forbidden
  tokens only. Backticked path tokens are skipped for this scope and the module
  docstring/`quality/docs-drift` delta state why (retired/hypothetical paths
  and include-style names are normative prose, not doc links).
- **Forbidden facade tokens added to `LEGACY_TOKEN_SPECS`:**
  `` r"`App`" ``, `r"\bApp<[A-Za-z]"`, `r"\bapp::App\b"`, and `r"\bApp::"`
  (after cleanup, zero active hits; the old `App<Policy>`/`app::App` names are
  no longer accepted in docs or specs). Keep existing legacy patterns.
- **Allowlist:** add one reviewed `term` row for the illustrative `Infrastructure`
  / `nexigen-run` example in `openspec/specs/quality/docs-drift/spec.md`
  (`quality/docs-drift` scenario names forbidden tokens as examples). No broad
  whole-document suppression.
- **Tests:** extend `cmake/check_docs_links.py --self-test` and
  `tests/quality/docs_drift_gate_test.py` with article path/token failures,
  spec legacy-token failure, spec broken-link failure, spec retired-path-token
  non-finding, facade-token failures and clean-tree coverage across all scopes.
- **Docs update:** `docs/agents/quality-gates.md` table row and Docs drift
  section describe the expanded scope and path carve-out; replace the "`docs/articles/`
  stays outside this gate" sentence. Update `openspec/specs/quality/docs-drift`
  via the delta already in this change.

### D4. Word export test and release-checklist policy

- **CTest:** add `nexigen_regenerate_rus_docs_selftest` in the
  `if(NEXIGEN_COMPLEXITY_PYTHON)` quality block of `tests/CMakeLists.txt`:
  `${NEXIGEN_COMPLEXITY_PYTHON} ${PROJECT_SOURCE_DIR}/scripts/regenerate-rus-docs.py --self-test`
  with `LABELS "quality"` and `TIMEOUT 120`; add the matching
  `SKIP_RETURN_CODE 77` fallback in the `else()` block so Python-absent
  configurations keep the test name.
- **Spec and traceability:** new capability `quality/docs-export` (2
  requirements, 4 scenarios) with traceability row
  `quality/docs-export	nexigen_regenerate_rus_docs_selftest	russian Word export
  helper self-test; manual release-checklist binaries`; update the
  `quality/docs-drift` traceability note to mention articles/spec scope.
- **Explicit manual policy:** write the same statement in
  `docs/agents/quality-gates.md` (Docs drift / Word documentation exports
  section), `.opencode/skills/component-docs/SKILL.md`, and the helper's
  docstring/help text: `.doc` binaries are **not** generated or checked by
  fast gates/CI; after changing `docs/*-rus.md`, run
  `python3 scripts/regenerate-rus-docs.py` manually as a **release-checklist**
  step, commit the paired `.doc` files, and know that missing `soffice` fails
  before changing any target. The `--self-test` CTest needs no LibreOffice.
- Do not change conversion behavior, output format, or the 15 tracked `.doc`
  binaries.

### D5. Facts and counts

- Existing main capabilities: 197. New `quality/docs-export`: **198**.
- Requirements: 1515 + 2 added (`docs-export`) = **1517** (MODIFIED blocks do
  not change the count). **Post-archive amendment:** actual final requirements
  are `1519`; see [amendment.md](amendment.md).
- Scenarios: 4318 + 3 added (`docs-drift`: Article scope, Spec link-vs-path,
  Spec legacy token) + 4 added (`docs-export`) = **4325**.
- Archived changes: 328 + 1 = **329**; ADRs remain 56; all other facts
  (modules 19, headers 620/567/53, `source_cpp` 249, `cli_tools` 20) unchanged.
- Active-doc count after archive: previous 61 + 16 articles + 198 main specs =
  **275** documents audited by `check_docs_links.py`.
- Refresh fact blocks with `python3 cmake/check_architecture_docs.py --root .
  --write` only after the archive promotes the delta specs and update the
  traceability row after the new capability exists.

## Risks / Trade-offs

- **Article rewriting changes meaning.** Mitigation: use current headers and
  `docs/application.md`/`docs/telemetry-core.md` as authorities; preserve
  article structure and links; verify zero forbidden tokens and that all
  backticked paths resolve through the gate.
- **Spec deltas copy incomplete blocks and drop scenarios on archive.**
  Mitigation: deltas were generated from full requirement blocks; review every
  delta for only-token changes, preserve scenario titles/counts, and rely on
  `openspec validate --strict` plus post-archive grep and count check.
- **Spec direct edits bypass deltas.** Mitigation: exactly four documented
  files; re-check after archive that the direct edits survived the merge and
  no legacy tokens remain.
- **Gate scope change causes false positives.** Mitigation: specs deliberately
  skip backticked path resolution; every other check uses allowlist kinds and
  the reviewed example term; fixture tests cover both findings and exemptions.
  `docs/articles` are fully checked; their 16 files and internal links are
  already structurally clean, so only the five stale files need content work.
- **Word export still drifts silently.** Mitigation: policy is explicit in the
  release-checklist documentation and helper; `--self-test` is in CTest; no
  misleading automatic-regeneration claim. Future LibreOffice-freshness
  automation remains out of scope by design.
- **Archive ordering breaks traceability/facts.** Mitigation: promote/archive
  first, then add the `quality/docs-export` traceability row and run
  `check_architecture_docs --write`, then re-run gates.

## Verification

- `openspec validate docs-residual-sync-rus-export --strict`.
- `python3 cmake/check_docs_links.py --root .` (post-archive 275 documents,
  clean) and `--self-test`.
- `python3 tests/quality/docs_drift_gate_test.py` (all existing + new
  scenarios) and `python3 scripts/regenerate-rus-docs.py --self-test`.
- CTest invocation of `nexigen_regenerate_rus_docs_selftest` (and presence of
  its Python-absent fallback in `tests/CMakeLists.txt`).
- `scripts/run-quality-gates.sh` green; `python3
  cmake/check_architecture_docs.py --root .` ok after archive with facts
  `198 / 1517 / 4325 / 329`. **Post-archive amendment:** actual final
  requirements are `1519`; see [amendment.md](amendment.md).
- `git diff --stat`: no `include/`, `src/`, `tools/`, `quality/*.tsv` threshold,
  `cmake/release_bar.py`, `.doc` binary or production code changes beyond the
  listed docs/spec/gate/test/CMake/traceability files.
