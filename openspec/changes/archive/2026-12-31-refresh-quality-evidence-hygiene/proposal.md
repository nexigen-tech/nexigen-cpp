# Proposal

## Why

The committed point-in-time quality evidence no longer describes the current
`HEAD` (`74d91591`) and active documentation quotes older measurements. The
tracked `quality/header-cost.tsv` and `quality/release-bar.tsv` were last
refreshed in `b494a9c3` before ADR 0140 changed the CMake/packaging setup and
before three later changes landed, and active prose in `docs/` still cites the
2026-12-30 ADR 0137 numbers (for example max median 3 167.9 ms, worst spread
23.8 % on `logging/log_daemon_config.hpp`, release-bar median 472 ms/p95
2898 ms/19.2 % on `sm/sm_manifest.hpp`), while the committed artifacts already
show different values (max median 3 117.9 ms, worst spread 23.6 % on
`exec/suite/suite_manifest.hpp`, release-bar median 477 ms/p95 3069 ms/14.5 %
on `wire/can/can_message.hpp`). No gate checks those prose numbers, so the
drift accumulated silently. This is a cheap, low-risk evidence hygiene refresh
on the current `HEAD`; it changes no product, test or gate behavior.

## What Changes

- Reconfigure and build the existing `build-release-com` tree on the current
  `HEAD` (cached options: Release, COM enabled, iceoryx2 backend, Ninja; CMake
  minimum 3.28) so `compile_commands.json` reflects the post-ADR 0140
  configuration, using `-j 64` sequentially.
- Re-measure `quality/header-cost.tsv` with
  `python3 cmake/measure_header_cost.py --root . --build-dir build-release-com --runs 5 --warmup 1`
  (protocol `measure-header-cost-v1`, 48 headers, 288 compiles) on a quiet
  host; keep the 48-header sample, runs/warmup, 9-column schema and 5 000 ms
  hard bound unchanged.
- Refresh `quality/release-bar.tsv` with
  `python3 cmake/release_bar.py --root . --skip-heavy` sequentially after the
  header-cost measurement (internally 192 compiles); expect the existing
  shape: canonical twelve gates, 8 PASS / 0 FAIL / 4 SKIP (coverage, fuzzing,
  mutation, latency), live `header-cost PASS 48 header(s): ...`.
- Synchronize current-state prose with the freshly measured artifact values in
  `docs/agents/quality-gates.md` ("Sampled header cost"), `docs/architecture.md`,
  `docs/project-brief.md`, `docs/project-overview.md` and
  `docs/project-overview-rus.md` (header-cost date/median/p95/spread range and
  worst header; release-bar refresh date/row). Keep historical dated records
  untouched (ADR 0137 and other ADRs, earlier dated entries in
  `docs/agents/architecture-rules.md`, old `CHANGELOG.md` entries), and add a
  new `Refinement log` entry plus a `CHANGELOG.md` Unreleased entry for this
  change.
- Record change facts in
  `openspec/changes/refresh-quality-evidence-hygiene/expected-facts.tsv` with
  current computed `before` values; only `archived_changes` changes on archive
  (`433 -> 434`).
- **Explicit non-goals (decided during exploration):** do not touch
  `quality/latency-budget.tsv` (6 rows, slack 25 %, target date `2027-03-31`
  is valid; changing it requires a pinned-host nightly run plus 9-run history
  per ADR 0038/0039); do not create `quality/detail-budget.tsv` and do not add
  a `detail_headers` metric to `quality/build-budget.tsv` (no spec, ADR or gate
  defines that contract; detail headers are covered by closure/definitions
  support/packaging gates; a separate change would decide any new metric); do
  not address the two remaining `TODO.md` items (optional parser program;
  P3-38(b) `rename-machine-manifest`, a separate public-API change with the
  `2027-03-31` vocabulary-allowlist deadline).
- **No code, test, script, gate, schema, configuration, budget, spec or ADR
  changes**; `skip_specs: true`. No new prose-parity gate is introduced (the
  calibration test intentionally asserts schema/sample counts, never timing
  magnitudes; timing is point-in-time corroborating evidence per ADR 0060).

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None — this change has `.openspec.yaml` `skip_specs: true`. It refreshes
point-in-time evidence artifacts and synchronizes existing documentation with
them; no requirement or product/test/gate behavior changes, so no
specification delta is appropriate.

## Impact

- **Performance, latency, memory:** zero runtime impact — no production code,
  test code, binary, layout, API or hot path changes (0 ns, 0 bytes). The
  evidence run performs sequential `-fsyntax-only` header compilations on a
  quiet host (288 + 192 compiles) as a local measurement cost only; resulting
  timings remain corroborating, non-gating point-in-time evidence.
- **Code/API:** none; public headers, APIs, CMake, tests, quality scripts,
  budgets, ratchet rows and specs are unchanged.
- **Evidence/docs:** updates `quality/header-cost.tsv`,
  `quality/release-bar.tsv`, the five active docs listing current header-cost
  and release-bar evidence, `CHANGELOG.md`, and the
  `docs/agents/architecture-rules.md` Refinement log; docs-link,
  architecture-docs, quality-gates documentation and documentation-integrity
  gates must stay green. The generated numeric quality summary is unchanged.
- **Records:** requirements `1 918`, scenarios `5 897`, capabilities `249`,
  ADRs `139`, headers `534` (480 public + 54 detail), modules `18` and
  `source_cpp` `276` stay unchanged; archiving increments
  `archived_changes` `433 -> 434` only.
