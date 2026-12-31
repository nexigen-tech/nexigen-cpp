# Design

## Context

See `proposal.md` – Why. Current state on `HEAD = 74d91591` (`2026-12-31`,
clean worktree before this change): `quality/header-cost.tsv` (protocol
`measure-header-cost-v1`, `warmup=1`, `rounds=5`, 48 rows dated 2026-12-31)
records max median 3 117.9 ms and max p95/max 3 222.4 ms on
`synchro/detail/sync_consumer_impl.hpp`, spread range 1.6 %–23.6 % with worst
23.6 % on `exec/suite/suite_manifest.hpp`; `quality/release-bar.tsv` has the
canonical twelve gates in order, 8 PASS / 0 FAIL / 4 SKIP and
`header-cost PASS 48 header(s): median 477 ms, p95 3069 ms, worst spread 14.5%
on wire/can/can_message.hpp (136.4s)`. Both files were last committed in
`b494a9c3`; `build-release-com/CMakeCache.txt` dates from 2026-12-29 and its
`compile_commands.json` from 2026-12-31 02:51, before ADR 0140
(`480e6779`, 07:33) changed the CMake minimum, iceoryx2 fetch and the
`nexigen::_com_backend_iceoryx2` wrapper. Active prose in
`docs/agents/quality-gates.md`, `docs/architecture.md`,
`docs/project-brief.md`, `docs/project-overview.md` and
`docs/project-overview-rus.md` still cites the 2026-12-30 ADR 0137
measurements.

Constraints: ADR 0060 defines sampled header cost as corroborating
point-in-time evidence decided by deterministic graph metrics; ADR 0137
calibrated the tracked release-bar report (exact header, twelve canonical
gates in `release_bar.py::gates(root, True)` order, three columns,
PASS/SKIP-only, one PASS `header-cost` row with sample count 48) and keeps
`measurement_calibration_test.py` free of timing assertions; AGENTS requires
`-j 64` local builds but strictly sequential heavy runs (no concurrent heavy
builds/tests), and quiet-host measurement; every active change requires
`expected-facts.tsv` with computed `before` values.

## Goals / Non-Goals

**Goals:**

- Refresh both tracked evidence artifacts from the current `HEAD` using the
  existing documented protocol and tools, without changing sample list,
  sample size, run counts, hard bound, gate order or verdict semantics.
- Make all active current-state documentation quote the refreshed artifact
  numbers exactly, while leaving dated historical records intact.
- Keep the change strictly docs/evidence-only with zero C++/CMake/test/gate/
  budget/spec/ADR impact and full static-gate compliance.

**Non-Goals:**

- Do not touch `quality/latency-budget.tsv`; its 6 rows (`slack_pct 25`,
  `target_date 2027-03-31`, ADR 0039) are valid and any tightening needs the
  pinned-host nightly `latency-nightly` artifact plus 9-run history, which
  does not exist locally.
- Do not create `quality/detail-budget.tsv` or add a new
  `detail_headers` metric/budget/ADR/spec; there is no existing contract for
  it, and detail headers are already covered by closure budget,
  definitions-support registration and packaging smoke checks. Adding such a
  metric is a separate decision/change with its own gate and spec work.
- Do not address the two remaining `TODO.md` items: the optional parser
  program (optional by its own text; JSON reach/direct ceilings are already
  shrink-only) and P3-38(b) `rename-machine-manifest` (132 occurrences in
  about 30 maintained files, public API rename, separate change with the
  `2027-03-31` vocabulary-allowlist deadline).
- Do not add tests, gates, scripts, dependencies, ADRs or spec deltas; do not
  auto-normalize or compare timing magnitudes.

## Decisions

### D1 — Refresh evidence on current HEAD instead of rewriting prose to old artifacts

Run the measurement again from the current `HEAD` rather than only copying
the existing committed 2026-12-31 artifact values into the docs. `b494a9c3`
predates ADR 0140 and later changes; evidence must describe the current tree,
and refreshing is cheap (sequential, minutes). Alternative: only sync prose to
the existing artifacts (less work but leaves evidence pre-ADR 0140); rejected.
Alternative: run a full validation matrix first (not needed for docs/evidence
and far more expensive); rejected — the change edits no code and `--tier ci`
afterwards is sufficient verification.

### D2 — Reconfigure/build `build-release-com`, then measure in fixed order

Reuse the existing `build-release-com` cache options (Release, COM enabled,
`NEXIGEN_COM_BACKEND=iceoryx2`, Ninja) and reconfigure/build with `-j 64` so
`compile_commands.json` reflects the current CMake setup. Then, sequentially
on a quiet host (no other heavy builds/tests running):

1. `python3 cmake/measure_header_cost.py --root . --build-dir build-release-com --runs 5 --warmup 1 --output quality/header-cost.tsv`
   (48 headers × (1 warmup + 5 measured) = 288 `-fsyntax-only` compiles;
   interleaved rotated order, protocol header `measure-header-cost-v1
   warmup=1 rounds=5`).
2. `python3 cmake/release_bar.py --root . --skip-heavy` (static gates plus
   its own `header-cost` measurement at defaults: 48 × (1 warmup + 3 runs) =
   192 compiles, writing to a temporary file and emitting the tracked
   twelve-gate report; ~136 s measured previously).

Do not parallelize these two measurements or overlap them with builds/tests;
ADR 0060 requires quiet-host sampling. If a run is visibly noisy (any sample
over the 5 000 ms hard bound or unstable spread), rerun on a quiet host
instead of changing sample/runs/bound.

### D3 — Synchronize only current-state prose and derive values from the artifacts

Edit only statements that present the current sample/report as live evidence:

- `docs/agents/quality-gates.md` "Sampled header cost" paragraph (currently
  lines ~1905–1920): replace the 2026-12-30 header-cost statistics and
  release-bar row with values read verbatim from the refreshed
  `quality/header-cost.tsv` and `quality/release-bar.tsv`, keeping the
  protocol/hard-bound/point-in-time caveats and ADR references accurate.
- Current-state compile-surface / release-bar rows in `docs/architecture.md`
  (~1669), `docs/project-brief.md` (~273), `docs/project-overview.md`
  (~267), `docs/project-overview-rus.md` (~172 and ~174): same refreshed
  numbers, date (`2026-12-31`) and worst-spread/header names.
- Add a new `Refinement log` entry in `docs/agents/architecture-rules.md` and
  a `CHANGELOG.md` Unreleased entry for the refresh; leave all earlier dated
  entries and ADR 0137 historical figures untouched (they record what was
  measured then).
- Do not hard-code numbers in tests or add a prose-parity gate: `ADR 0137`'s
  calibration test deliberately asserts schema/sample counts and never timing
  magnitudes, and timing drifts with host load. Alternatives: a gate comparing
  prose to `quality/header-cost.tsv` would re-introduce brittle timing
  assertions; rejected.

### D4 — Keep contracts and evidence schema unchanged; explicit follow-ups

No new ADR or spec; `.openspec.yaml` sets `skip_specs: true` because behavior
does not change. `quality/latency-budget.tsv`, `quality/detail-budget.tsv`
(not created), `quality/build-budget.tsv`, `quality/test-cycle-budget.tsv`,
quality scripts, tests and specs stay byte-identical. The two `TODO.md` items
remain open and untouched. Any future `detail_headers` budget, latency
tightening or manifest rename becomes its own change with evidence/ADR/spec
updates.

### D5 — Layout, concurrency and atomic design applicability

This change adds no concurrent or atomic component, no data layout and no hot
path; `alignas(64)` layouts, per-thread shard sizing and `std::memory_order`
choices are unchanged. Only local evidence files and Markdown docs are
rewritten.

## Risks / Trade-offs

- [Host load skews header-cost timings or spread] → run configure/build and
  both measurements strictly sequentially on a quiet host, use the existing
  warmup + interleaved rounds protocol, and treat values as point-in-time
  corroborating evidence; never derive thresholds from a noisy run.
- [A sample exceeds the 5 000 ms hard bound or release-bar returns FAIL] →
  rerun the measurement on a quiet host; do not change the sample, warmup,
  runs or hard bound. If a genuine regression is found, stop and report it as
  a separate issue rather than editing budgets in this change.
- [Prose drifts again after future changes] → documented point-in-time
  wording and periodic refresh; an automated timing-value gate is rejected as
  brittle under ADR 0060/0137. Future refreshes follow this same recipe.
- [Stale `build-release-com` tree fails after CMake 3.28/ADR 0140 changes] →
  reconfigure from the current HEAD using the cached options and let CMake
  refresh `compile_commands.json`; build with `-j 64` and confirm the tree is
  healthy before measuring.
- [Accidental scope creep into historical records or unrelated docs] →
  verification checks the diff touches only evidence artifacts, listed active
  docs, CHANGELOG and change records; historical ADRs/entries remain
  untouched.

## Migration Plan

No deployment or runtime migration. Implementation order: capture baseline
values/expected facts → reconfigure/build `build-release-com` → measure
`quality/header-cost.tsv` → run `cmake/release_bar.py --skip-heavy` → sync
active prose, CHANGELOG and Refinement log → run sequential verification
(`measurement_calibration_test.py`, `scripts/run-quality-gates.sh`,
`scripts/validate.sh --tier ci --j 64`) → commit and archive with
`expected-facts.tsv` closeout (`archived_changes 433 -> 434`). Rollback: revert
the commit; no production behavior or contract is affected.

## Open Questions

None.
