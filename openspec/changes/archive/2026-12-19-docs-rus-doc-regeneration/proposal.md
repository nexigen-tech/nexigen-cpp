# Proposal

## Why

Fifteen tracked `docs/*-rus.doc` files are binary Word 97 copies of the Russian Markdown articles, and several lag behind the Markdown updated by the documentation sync work. There is no committed generator script in the repository, so the export step is manual and easy to skip.

## What Changes

- Add a reproducible repository export helper (`scripts/regenerate-rus-docs.py`) following the documented `component-docs` recipe: Markdown to HTML (headings, code blocks, inline markup, tables), then LibreOffice headless conversion with the explicit `doc:MS Word 97` filter and a fresh temporary profile.
- Regenerate all fifteen `docs/*-rus.doc` copies from their corresponding `docs/*-rus.md` sources and replace them atomically.
- Verify every output is a Word 97-2003 `Composite Document File V2` document and that the Markdown sources are unchanged.
- Update the `component-docs` skill instructions to point at the committed helper.

## Capabilities

None. This change regenerates binary documentation exports and adds an offline export helper; no runtime or normative behavior changes, so `.openspec.yaml` sets `skip_specs: true`.

## Impact

- New file: `scripts/regenerate-rus-docs.py`.
- Regenerated files: `docs/application-rus.doc`, `docs/chrono-in-apps-rus.doc`, `docs/chrono-time-scales-rus.doc`, `docs/exec-manifest-rus.doc`, `docs/exec-rus.doc`, `docs/exec-threads-rus.doc`, `docs/execution-manager-rus.doc`, `docs/metrics-deep-dive-rus.doc`, `docs/metrics-rus.doc`, `docs/phm-rus.doc`, `docs/project-overview-rus.doc`, `docs/telemetry-core-rus.doc`, `docs/time-base-rus.doc`, `docs/tracing-guide-rus.doc`, `docs/tracing-span-propagation-rus.doc`.
- Updated instructions: `.opencode/skills/component-docs/SKILL.md`.
- Generated graph refresh: `graphify-out/` metadata updated via `graphify update .` per repository policy.
- Tooling prerequisite: `soffice`/LibreOffice. Runtime/latency/memory impact: none; the helper runs offline and no production code, public header, CMake target, gate or runtime path changes.
